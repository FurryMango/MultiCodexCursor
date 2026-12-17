#pragma once
#include <mmdeviceapi.h>
#include <audioclient.h>

// Windows process-loopback activation, include only the selected process tree.
// Older MinGW releases omit audioclientactivationparams.h.
namespace loopback {
struct Parameters {
    DWORD type=1;
    DWORD pid=0;
    DWORD mode=0;
};
struct Completion final : IActivateAudioInterfaceCompletionHandler {
    atomic<ULONG> refs{1};
    HANDLE ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    ComPtr<IAudioClient> client;
    ~Completion(){if(ready)CloseHandle(ready);}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;
        *out=nullptr;
        if(iid!=IID_IUnknown && iid!=__uuidof(IActivateAudioInterfaceCompletionHandler) &&
           iid!=__uuidof(IAgileObject))return E_NOINTERFACE;
        *out=static_cast<IActivateAudioInterfaceCompletionHandler*>(this);
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation* op) override{
        HRESULT hr=E_FAIL;
        ComPtr<IUnknown> obj;
        if(SUCCEEDED(op->GetActivateResult(&hr,&obj)) && SUCCEEDED(hr) && obj)obj.As(&client);
        SetEvent(ready);
        return S_OK;
    }
};
J record(const J& a){
    check(a.value("confirm",false),"Requires explicit user permission for process audio");
    validate();session::guard();
    int ms=bounded(a,"duration_ms",100,10000);
    static HMODULE dll=LoadLibraryExW(L"Mmdevapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    static auto activate=dll?(decltype(&ActivateAudioInterfaceAsync))GetProcAddress(dll,"ActivateAudioInterfaceAsync"):nullptr;
    check(activate,"Process audio unavailable");
    struct Recording {
        Recording(){session::ctx->recording=true;}
        ~Recording(){session::ctx->recording=false;}
    } recording;
    Parameters params{1,target.pid,0};
    PROPVARIANT v{};
    v.vt=VT_BLOB;v.blob.cbSize=sizeof(params);v.blob.pBlobData=(BYTE*)&params;
    ComPtr<Completion> done;
    done.Attach(new Completion());
    ComPtr<IActivateAudioInterfaceAsyncOperation> op;
    check(done->ready && SUCCEEDED(activate(L"VAD\\Process_Loopback",__uuidof(IAudioClient),&v,done.Get(),&op)) &&
          WaitForSingleObject(done->ready,3000)==WAIT_OBJECT_0 && done->client,"Process loopback unavailable");
    WAVEFORMATEX format{WAVE_FORMAT_PCM,2,44100,176400,4,16,0};
    auto& client=done->client;
    ComPtr<IAudioCaptureClient> reader;
    check(SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK|
         AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,1000000,0,&format,nullptr)) &&
         SUCCEEDED(client->GetService(IID_PPV_ARGS(&reader))),"Loopback initialization failed");
    validate();session::guard();
    check(SUCCEEDED(client->Start()),"Audio stream start failed");
    struct Stop {IAudioClient* c;~Stop(){c->Stop();}} stop{client.Get()};
    DWORD length=DWORD(ms*44100/1000)*4;
    vector<BYTE> wav(44+length,0);
    memcpy(wav.data(),"RIFF",4);
    memcpy(wav.data()+8,"WAVEfmt ",8);
    memcpy(wav.data()+20,&format,16);
    memcpy(wav.data()+36,"data",4);
    auto put=[&](int offset,DWORD data){memcpy(wav.data()+offset,&data,4);};
    put(4,length+36);put(16,16);put(40,length);
    auto start=GetTickCount64();
    DWORD offset=0;
    while(GetTickCount64()-start<DWORD(ms) && offset<length){
        validate();session::guard();
        UINT32 frames=0;DWORD flags=0;BYTE* data=nullptr;
        HRESULT hr=reader->GetBuffer(&data,&frames,&flags,nullptr,nullptr);
        if(hr==AUDCLNT_S_BUFFER_EMPTY){Sleep(5);continue;}
        check(SUCCEEDED(hr),"Capture interrupted");
        DWORD bytes=min<DWORD>(frames*4,length-offset);
        if(data && !(flags&AUDCLNT_BUFFERFLAGS_SILENT))memcpy(wav.data()+44+offset,data,bytes);
        offset+=bytes;
        reader->ReleaseBuffer(frames);
    }
    DWORD size=0,flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
    check(CryptBinaryToStringA(wav.data(),DWORD(wav.size()),flags,nullptr,&size),"Cannot encode audio");
    string encoded(size,0);
    check(CryptBinaryToStringA(wav.data(),DWORD(wav.size()),flags,encoded.data(),&size),"Cannot encode audio");
    encoded.resize(size);
    J audio={{"type","audio"},{"mimeType","audio/wav"},{"data",move(encoded)}};
    return J{{"content",J::array({move(audio)})}};
}
}
