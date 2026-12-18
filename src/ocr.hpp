#pragma once
// Minimal ABI from the Windows SDK's windows.media.ocr.idl,
// windows.storage.streams.idl and windows.graphics.imaging.idl. No network,
// microphone, clipboard, temporary files or dependency on a Python runtime.
namespace ocr {
struct Buffer : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Capacity(UINT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE Length(UINT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetLength(UINT32)=0;
};
struct Factory : IInspectable {virtual HRESULT STDMETHODCALLTYPE Create(UINT32,Buffer**)=0;};
struct Bytes : IUnknown {virtual HRESULT STDMETHODCALLTYPE Data(BYTE**)=0;};
struct Bitmaps : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Copy(IInspectable*,IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE Convert(IInspectable*,int,IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE ConvertAlpha(IInspectable*,int,int,IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE FromBuffer(Buffer*,int,int,int,IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE FromBufferAlpha(Buffer*,int,int,int,int,IInspectable**)=0;
};
struct Rect {float x,y,w,h;};
struct Word : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Bounds(Rect*)=0;
    virtual HRESULT STDMETHODCALLTYPE Text(HSTRING*)=0;
};
template<class T>struct List : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE At(UINT32,T**)=0;
    virtual HRESULT STDMETHODCALLTYPE Size(UINT32*)=0;
};
struct Line : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Words(List<Word>**)=0;
    virtual HRESULT STDMETHODCALLTYPE Text(HSTRING*)=0;
};
struct Result : IInspectable {virtual HRESULT STDMETHODCALLTYPE Lines(List<Line>**)=0;};
struct Operation : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE SetHandler(IUnknown*)=0;
    virtual HRESULT STDMETHODCALLTYPE Handler(IUnknown**)=0;
    virtual HRESULT STDMETHODCALLTYPE Results(Result**)=0;
};
struct Info : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Id(UINT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE Status(int*)=0;
    virtual HRESULT STDMETHODCALLTYPE Error(HRESULT*)=0;
    virtual HRESULT STDMETHODCALLTYPE Cancel()=0;
};
struct Engine : IInspectable {virtual HRESULT STDMETHODCALLTYPE Recognize(IInspectable*,Operation**)=0;};
struct Engines : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE MaxSize(UINT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE Languages(IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE Supports(IInspectable*,boolean*)=0;
    virtual HRESULT STDMETHODCALLTYPE ForLanguage(IInspectable*,Engine**)=0;
    virtual HRESULT STDMETHODCALLTYPE DefaultEngine(Engine**)=0;
};
struct Languages : IInspectable {virtual HRESULT STDMETHODCALLTYPE Create(HSTRING,IInspectable**)=0;};

J run(const Patch& p,string language){
    Timing timer{"ocr"};
    ComPtr<Engines> api;
    UINT32 maxSize=0;
    check(wgc::activate(L"Windows.Media.Ocr.OcrEngine",L"{5BFFA85A-3384-3540-9940-699120D428A8}",api)
       && SUCCEEDED(api->MaxSize(&maxSize)),"Windows OCR unavailable");
    check(max(p.w,p.h)<=int(maxSize),"OCR region too large; select a smaller region");
    ComPtr<Engine> engine;
    if(language.empty())api->DefaultEngine(&engine);
    else{
        ComPtr<Languages> factory;
        ComPtr<IInspectable> lang;
        HSTRING tag=nullptr;
        auto name=wide(language);
        check(wgc::activate(L"Windows.Globalization.Language",L"{9B0252AC-0C27-44F8-B792-9793FB66C63E}",factory)
           && SUCCEEDED(WindowsCreateString(name.c_str(),UINT32(name.size()),&tag)),"Language factory unavailable");
        HRESULT hr=factory->Create(tag,&lang);
        WindowsDeleteString(tag);
        if(SUCCEEDED(hr) && lang)api->ForLanguage(lang.Get(),&engine);
    }
    check(bool(engine),"No matching installed Windows OCR language");
    UINT32 n=UINT32(p.pixels.size()*4);
    ComPtr<Factory> factory;
    ComPtr<Buffer> buffer;
    ComPtr<Bytes> access;
    BYTE* out=nullptr;
    check(wgc::activate(L"Windows.Storage.Streams.Buffer",L"{71AF914D-C10F-484B-BC50-14BC623B3A27}",factory)
       && SUCCEEDED(factory->Create(n,&buffer)) && SUCCEEDED(buffer->SetLength(n))
       && SUCCEEDED(buffer->QueryInterface(wgc::guid(L"{905a0fef-bc53-11df-8c49-001e4fc686da}"),(void**)access.GetAddressOf()))
       && SUCCEEDED(access->Data(&out)) && out,"Cannot allocate OCR pixel buffer");
    memcpy(out,p.pixels.data(),n);
    ComPtr<Bitmaps> bitmaps;
    ComPtr<IInspectable> image;
    check(wgc::activate(L"Windows.Graphics.Imaging.SoftwareBitmap",L"{DF0385DB-672F-4A9D-806E-C2442F343E86}",bitmaps)
       && SUCCEEDED(bitmaps->FromBufferAlpha(buffer.Get(),87,p.w,p.h,2,&image)),"Cannot create OCR bitmap");
    ComPtr<Operation> op;
    ComPtr<Info> info;
    check(SUCCEEDED(engine->Recognize(image.Get(),&op))
       && SUCCEEDED(op->QueryInterface(wgc::guid(L"{00000036-0000-0000-C000-000000000046}"),(void**)info.GetAddressOf())),
       "OCR failed to start");
    auto end=GetTickCount64()+5000;
    for(int state=0;;){
        check(SUCCEEDED(info->Status(&state)),"OCR status unavailable");
        if(state)break;
        try{
            session::guard();
            check(GetTickCount64()<end,"OCR timed out");
        }catch(...){info->Cancel();throw;}
        WaitForSingleObject(session::ctx->signals->interrupt,5);
    }
    ComPtr<Result> result;
    ComPtr<List<Line>> lines;
    UINT32 count=0;
    check(SUCCEEDED(op->Results(&result)) && result && SUCCEEDED(result->Lines(&lines))
       && SUCCEEDED(lines->Size(&count)),"OCR did not complete");
    string text;
    J items=J::array();
    for(UINT32 i=0;i<count && i<512;++i){
        ComPtr<Line> line;
        ComPtr<List<Word>> words;
        UINT32 len=0;
        HSTRING value=nullptr;
        check(SUCCEEDED(lines->At(i,&line)) && SUCCEEDED(line->Words(&words))
           && SUCCEEDED(words->Size(&len)) && SUCCEEDED(line->Text(&value)),"OCR line unavailable");
        UINT32 chars=0;
        auto raw=WindowsGetStringRawBuffer(value,&chars);
        auto label=narrow(wstring(raw,chars));
        WindowsDeleteString(value);
        int l=p.w,t=p.h,r=0,b=0;
        for(UINT32 j=0;j<len;++j){
            ComPtr<Word> word;
            Rect a{};
            check(SUCCEEDED(words->At(j,&word)) && SUCCEEDED(word->Bounds(&a)),"OCR rectangle unavailable");
            l=min(l,int(a.x));t=min(t,int(a.y));
            r=max(r,int(ceil(a.x+a.w)));b=max(b,int(ceil(a.y+a.h)));
        }
        if(!len)continue;
        if(!text.empty())text+='\n';
        text+=label;
        items.push_back({{"text",label},{"rect",{l+p.x,t+p.y,r-l,b-t}}});
    }
    return {{"text",text},{"lines",items},{"limited",count>512}};
}

J recognizeRaw(const Patch& p,const string& language){
    // The Windows recognizer can miss tightly cropped lines. Enlarge small
    // crops and add a neutral margin, mapping boxes back to client pixels.
    if(p.w>1500 || p.h>1000)return run(p,language);
    constexpr int pad=32,scale=2;
    Patch enlarged{0,0,p.w*scale+2*pad,p.h*scale+2*pad};
    enlarged.pixels.assign(size_t(enlarged.w)*enlarged.h,0xffffffff);
    for(int y=0;y<p.h*scale;++y)for(int x=0;x<p.w*scale;++x)
        enlarged.pixels[(y+pad)*enlarged.w+x+pad]=p.at(x/scale,y/scale)|0xff000000;
    auto r=run(enlarged,language);
    for(auto& line:r["lines"]){
        auto& rect=line["rect"];
        int x=rect[0].get<int>()-pad,y=rect[1].get<int>()-pad;
        int right=clamp((x+rect[2].get<int>()+1)/scale,0,p.w);
        int bottom=clamp((y+rect[3].get<int>()+1)/scale,0,p.h);
        x=clamp(x/scale,0,p.w);y=clamp(y/scale,0,p.h);
        rect={p.x+x,p.y+y,right-x,bottom-y};
    }
    return r;
}
}
