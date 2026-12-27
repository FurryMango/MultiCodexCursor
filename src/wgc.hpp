#pragma once
#include <roapi.h>
#include <winstring.h>
#include <d3d11.h>


// MinGW exposes only a subset of Windows.Graphics.Capture. These minimal
// WinRT ABI declarations follow Windows.Graphics.winmd (Windows 10 1903+).
namespace wgc {
struct Item : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE DisplayName(HSTRING*)=0;
    virtual HRESULT STDMETHODCALLTYPE Size(SIZE*)=0;
};
struct Factory : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateForWindow(HWND,REFIID,void**)=0;
};
struct Surface : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID,void**)=0;
};
struct Frame : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetSurface(IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE Time(INT64*)=0;
    virtual HRESULT STDMETHODCALLTYPE ContentSize(SIZE*)=0;
};
struct Session : IInspectable {virtual HRESULT STDMETHODCALLTYPE StartCapture()=0;};
struct Cursor : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Get(boolean*)=0;
    virtual HRESULT STDMETHODCALLTYPE Set(boolean)=0;
};
struct Pool : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Recreate(IInspectable*,int,int,SIZE)=0;
    virtual HRESULT STDMETHODCALLTYPE Next(Frame**)=0;
    virtual HRESULT STDMETHODCALLTYPE Add(IUnknown*,INT64*)=0;
    virtual HRESULT STDMETHODCALLTYPE Remove(INT64)=0;
    virtual HRESULT STDMETHODCALLTYPE Create(Item*,Session**)=0;
};
struct Statics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateFreeThreaded(IInspectable*,int,int,SIZE,Pool**)=0;
};
struct Closable : IInspectable {virtual HRESULT STDMETHODCALLTYPE Close()=0;};
GUID guid(const wchar_t* s){GUID id{};CLSIDFromString(s,&id);return id;}
struct Close {
    IUnknown* obj;
    ~Close(){
        ComPtr<Closable> c;
        if(obj && SUCCEEDED(obj->QueryInterface(guid(L"{30d5a829-7fa4-4026-83bb-d75bae4ea99e}"),(void**)c.GetAddressOf()))) c->Close();
    }
};
template<class T> bool activate(const wchar_t* name,const wchar_t* id,ComPtr<T>& out){
    HSTRING str{};
    if(FAILED(WindowsCreateString(name,(UINT32)wcslen(name),&str))) return false;
    HRESULT hr=RoGetActivationFactory(str,guid(id),(void**)out.GetAddressOf());
    WindowsDeleteString(str);
    return SUCCEEDED(hr);
}

// Free-threaded WGC callbacks drain the pool even between MCP calls. Only
// the newest surface is retained. No GPU download or encoding on idle frames.
struct Arrival : IUnknown {
    atomic<ULONG> refs{1};
    mutex lock;
    shared_ptr<session::Signals> signals;
    ComPtr<Frame> latest;
    uint64_t serial=0,stamp=0;
    bool closed=false;
    explicit Arrival(shared_ptr<session::Signals> s):signals(move(s)){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
        if(!out)return E_POINTER;
        *out=nullptr;
        static auto typed=guid(L"{51a947f7-79cf-5a3e-a3a5-1289cfa6dfe8}");
        if(id!=IID_IUnknown && id!=__uuidof(IAgileObject) && id!=typed)return E_NOINTERFACE;
        *out=this;AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{ULONG left=--refs;if(!left)delete this;return left;}
    virtual HRESULT STDMETHODCALLTYPE Invoke(Pool* pool,IInspectable*) {
        lock_guard<mutex> guard(lock);
        if(closed)return S_OK;
        ComPtr<Frame> next;
        if(SUCCEEDED(pool->Next(&next)) && next){
            if(latest){Close old{latest.Get()};}
            latest.Swap(next);
            ++serial;stamp=GetTickCount64();
            SetEvent(signals->frame);
        }
        return S_OK;
    }
};
struct Stream {
    HWND hwnd{};
    int w=0,h=0;
    SIZE size{};
    ComPtr<Item> item;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> staging;
    ComPtr<Pool> pool;
    ComPtr<Session> session;
    ComPtr<Arrival> arrival;
    INT64 token=0;
    bool registered=false;
    uint64_t serial=0,stamp=0;
    vector<BYTE> pixels;
    ~Stream(){
        if(arrival){
            lock_guard<mutex> guard(arrival->lock);
            arrival->closed=true;
            if(arrival->latest){Close last{arrival->latest.Get()};}
            arrival->latest.Reset();
        }
        if(registered)pool->Remove(token);
        {Close c{session.Get()};}
        {Close c{pool.Get()};}
    }
    bool start(HWND window,int width,int height){
        hwnd=window;w=width;h=height;
        ComPtr<Factory> factory;
        ComPtr<Statics> statics;
        if(!activate(L"Windows.Graphics.Capture.GraphicsCaptureItem",L"{3628e81b-3cac-4c60-b7f4-23ce0e0c3356}",factory) ||
           !activate(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool",L"{589b103f-6bbc-5df5-a991-02e28b3b66d5}",statics))return false;
        if(FAILED(factory->CreateForWindow(hwnd,guid(L"{79c3f95b-31f7-4ec2-a464-632ef5d30760}"),(void**)item.GetAddressOf())) ||
           FAILED(item->Size(&size)) || size.cx<w || size.cy<h || 1LL*size.cx*size.cy>32000000)return false;
        ComPtr<IDXGIDevice> dx;
        ComPtr<IInspectable> rt;
        using Convert=HRESULT(WINAPI*)(IDXGIDevice*,IInspectable**);
        auto convert=(Convert)GetProcAddress(GetModuleHandleW(L"d3d11.dll"),"CreateDirect3D11DeviceFromDXGIDevice");
        if(!convert || FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)) || FAILED(device.As(&dx)) ||
            FAILED(convert(dx.Get(),&rt)))return false;
        if(FAILED(statics->CreateFreeThreaded(rt.Get(),DXGI_FORMAT_B8G8R8A8_UNORM,3,size,&pool)))return false;
        if(FAILED(pool->Create(item.Get(),&session)))return false;
        ComPtr<Cursor> cursor;
        if(SUCCEEDED(session->QueryInterface(guid(L"{2c39ae40-7d2e-5044-804e-8b6799d4cf9e}"),(void**)cursor.GetAddressOf())))cursor->Set(false);
        arrival.Attach(new Arrival(session::ctx->signals));
        registered=SUCCEEDED(pool->Add(arrival.Get(),&token));
        return registered && SUCCEEDED(session->StartCapture());
    }
    bool extract(Frame* frame,ComPtr<ID3D11Texture2D>& texture,D3D11_BOX& region){
        ComPtr<IInspectable> surface;
        ComPtr<Surface> access;
        SIZE actual{};
        if(FAILED(frame->ContentSize(&actual)) || actual.cx!=size.cx || actual.cy!=size.cy ||
           FAILED(frame->GetSurface(&surface)) ||
           FAILED(surface->QueryInterface(guid(L"{a9b3d012-3df2-4ee3-b8d1-8695f457d3c1}"),(void**)access.GetAddressOf())) ||
           FAILED(access->GetInterface(IID_PPV_ARGS(&texture))))return false;
        RECT bounds{};
        POINT origin{};
        if(FAILED(DwmGetWindowAttribute(hwnd,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof bounds)) ||
           bounds.right-bounds.left!=size.cx || bounds.bottom-bounds.top!=size.cy){
            if(!GetWindowRect(hwnd,&bounds)||bounds.right-bounds.left!=size.cx||bounds.bottom-bounds.top!=size.cy)return false;
        }
        if(!ClientToScreen(hwnd,&origin))return false;
        int x=origin.x-bounds.left,y=origin.y-bounds.top;
        if(x<0||y<0||x+w>size.cx||y+h>size.cy)return false;
        region={UINT(x),UINT(y),0,UINT(x+w),UINT(y+h),1};
        return true;
    }
    bool download(Frame* frame){
        pixels.resize(size_t(w)*h*4);
        BYTE* out=pixels.data();
        ComPtr<ID3D11Texture2D> texture;
        D3D11_BOX region{};
        if(!extract(frame,texture,region))return false;
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        desc.Width=w;desc.Height=h;desc.Usage=D3D11_USAGE_STAGING;
        desc.BindFlags=desc.MiscFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(!staging && FAILED(device->CreateTexture2D(&desc,nullptr,&staging)))return false;
        context->CopySubresourceRegion(staging.Get(),0,0,0,0,texture.Get(),0,&region);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)))return false;
        for(int row=0;row<h;++row)memcpy(out+row*w*4,(BYTE*)mapped.pData+row*mapped.RowPitch,w*4);
        context->Unmap(staging.Get(),0);
        return true;
    }
    bool take(ComPtr<Frame>& frame){
        auto end=GetTickCount64()+650;
        for(;;){
            {
                lock_guard<mutex> guard(arrival->lock);
                if(arrival->latest){
                    // Use explicit transfer. Some MinGW WRL versions copy on move assignment.
                    frame.Swap(arrival->latest);
                    serial=arrival->serial;stamp=arrival->stamp;
                    break;
                }
                if(serial)break; // a static window need not produce new frames
            }
            if(GetTickCount64()>=end || session::stopped() || session::ctx->manual)return false;
            session::checkRun();
            WaitForSingleObject(arrival->signals->frame,20);
        }
        return true;
    }
    bool read(BYTE* out,bool& cached){
        ComPtr<Frame> frame;
        if(!take(frame))return false;
        if(frame){
            Close close{frame.Get()};
            if(!download(frame.Get()))return false;
        }
        cached=!frame;
        if(out)memcpy(out,pixels.data(),pixels.size()); // sparse sampling reads the lane buffer directly
        return true;
    }
};
struct Cache {
    unique_ptr<Stream> stream;
    uint64_t starts=0;
    bool capture(HWND hwnd,int w,int h,BYTE* out,J& info){
        if(stream && (stream->hwnd!=hwnd || stream->w!=w || stream->h!=h))stream.reset();
        if(!stream){
            auto candidate=make_unique<Stream>();
            if(!candidate->start(hwnd,w,h))return false;
            ++starts;
            stream=move(candidate);
        }
        bool cached=false;
        if(!stream->read(out,cached)){stream.reset();return false;}
        info={{"sequence",stream->serial},{"session",starts},{"cached",cached},
              {"frame_age_ms",GetTickCount64()-stream->stamp}};
        return true;
    }
};
}
