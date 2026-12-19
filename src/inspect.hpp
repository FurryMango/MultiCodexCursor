#pragma once
#include <objidl.h>
#include <gdiplus.h>
#include <wincrypt.h>
#include <wrl/client.h>
#include <UIAutomation.h>
#include <map>
using Microsoft::WRL::ComPtr;

struct GdiSession {
    ULONG_PTR token{};
    GdiSession(){
        Gdiplus::GdiplusStartupInput options;
        check(Gdiplus::GdiplusStartup(&token,&options,nullptr)==Gdiplus::Ok,"GDI+ unavailable");
    }
    ~GdiSession(){Gdiplus::GdiplusShutdown(token);}
};
#include "session.hpp"
void validate(){
    check(target.h && session::ctx->frame && inspect(target.h).key()==target.key(),"Bind or rebind a valid window");
}

// A DWM-cloaked window can keep serving an old surface from both
// PrintWindow and WGC. An unchanged visible window alone proves nothing.
bool isCloaked(HWND hwnd){
    DWORD flags=0;
    return hwnd && SUCCEEDED(DwmGetWindowAttribute(hwnd,DWMWA_CLOAKED,&flags,sizeof(flags))) && flags!=0;
}
void reportCloak(J& meta,bool cloaked){
    meta["cloaked"]=cloaked;
    if(cloaked){
        meta["frame_may_be_stale"]=true;
        meta["capture_warning"]="DWM cloaked. Verify via get_ui_tree(include_text=true) and wait_for(document_changed).";
    }
}
J status(){
    bool valid=false;
    try{validate();valid=true;}catch(const runtime_error&){}
    J result={{"version",version},{"server_pid",GetCurrentProcessId()},
             {"speed",session::ctx->speed==session::Speed::smooth?"smooth":session::ctx->speed==session::Speed::fast?"fast":"instant"},{"bound",target.h!=nullptr},{"valid",valid},{"hwnd",uintptr_t(target.h)},
             {"pid",target.pid},{"width",target.width},{"height",target.height},
             {"manual_pause",session::ctx->manual.load()},{"emergency",session::stopped()},
             {"paused",session::paused()},{"cursor",{LOWORD(session::ctx->coords.load()),HIWORD(session::ctx->coords.load())}},{"indicator_visible",session::ctx->visible.load()},{"cursor_visible",session::ctx->shown.load()},{"agent_id",*currentId},
             {"foreground",valid && target.h==GetForegroundWindow()}};
    if(valid)reportCloak(result,isCloaked(target.h));
    return result;
}

struct Capture {
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP bitmap=nullptr;
    HGDIOBJ old=nullptr;
    ~Capture(){
        if(old) SelectObject(dc,old);
        if(bitmap) DeleteObject(bitmap);
        if(dc) DeleteDC(dc);
    }
};
#include "wgc.hpp"
#include "runtime.hpp"
thread_local J* imageReport=nullptr;
Patch readPatch(const J& args,const J& masks,J& infoOut){
    Timing timer{"capture"};
    validate();
    bool cloaked=isCloaked(target.h);
    int w=target.width,h=target.height;
    check(w>0 && h>0 && 1LL*w*h<=24000000,"Unsupported client dimensions");
    check(!IsHungAppWindow(target.h),"Target not responding");
    static GdiSession session;
    Capture cap;
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    void* bits=nullptr;
    cap.bitmap=CreateDIBSection(cap.dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    check(cap.dc && bits,"Cannot allocate capture");
    cap.old=SelectObject(cap.dc,cap.bitmap);
    check(cap.old,"Cannot select bitmap");
    string backend=args.value("backend","auto");
    check(backend=="auto"||backend=="print"||backend=="wgc","Unknown capture backend");
    auto flat=[&]{
        DWORD* p=(DWORD*)bits;
        return all_of(p,p+w*h,[&](DWORD v){return ((v^p[0])&0xffffff)==0;});
    };
    wgc::Cache temporary;
    auto& source=session::ctx->watched.h==target.h ? runtime->video : temporary;
    bool used=backend!="print" && source.capture(target.h,w,h,(BYTE*)bits,infoOut);
    ++runtime->frames;
    if(used && infoOut.value("cached",false))++runtime->cacheHits;
    if(!used || (backend=="auto" && flat())){
        check(backend!="wgc","WGC could not capture the bound client");
        check(PrintWindow(target.h,cap.dc,PW_CLIENTONLY|2),"PrintWindow failed");
        GdiFlush();
        used=false;infoOut=J::object();
    }
    validate();
    for(auto& rect:masks){
        RECT r{rect.at(0),rect.at(1),0,0};
        r.right=r.left+rect.at(2).get<int>();r.bottom=r.top+rect.at(3).get<int>();
        FillRect(cap.dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
    }
    GdiFlush();

    auto region=args.value("region",J::object());
    int x=region.value("x",0),y=region.value("y",0),cw=region.value("width",w),ch=region.value("height",h);
    check(x>=0 && y>=0 && cw>0 && ch>0 && x<=w-cw && y<=h-ch,"Invalid capture region");
    reportCloak(infoOut,cloaked || isCloaked(target.h));
    infoOut["backend"]=used?"wgc":"print";
    infoOut["uniform"]=flat();
    infoOut["redacted"]=masks.size();
    Patch p{x,y,cw,ch};
    p.pixels.resize(size_t(cw)*ch);
    for(int row=0;row<ch;++row)memcpy(p.pixels.data()+row*cw,(DWORD*)bits+(row+y)*w+x,cw*4);
    return p;
}
J encodePNG(const Patch& p,const J& args,J& meta){
    Timing timer{"encode"};
    static GdiSession graphics;
    int cw=p.w,ch=p.h;
    Gdiplus::Bitmap image(cw,ch,cw*4,PixelFormat32bppRGB,(BYTE*)p.pixels.data());
    int ow=min(cw,args.value("max_width",cw));
    check(ow>0,"Invalid max_width");
    int oh=max(1,int(1LL*ch*ow/cw));
    Gdiplus::Bitmap scaled(ow,oh,PixelFormat32bppRGB);
    {
        Gdiplus::Graphics g(&scaled);
        check(g.DrawImage(&image,Gdiplus::Rect(0,0,ow,oh),0,0,cw,ch,Gdiplus::UnitPixel)==Gdiplus::Ok,"Scale failed");
    }
    meta["origin"]={p.x,p.y};meta["width"]=ow;meta["height"]=oh;
    meta["client_per_pixel"]={double(cw)/ow,double(ch)/oh};
    ComPtr<IStream> stream;
    check(SUCCEEDED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)),"Stream allocation failed");
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    check(scaled.Save(stream.Get(),&png,nullptr)==Gdiplus::Ok,"PNG encoding failed");
    STATSTG stat{};
    check(SUCCEEDED(stream->Stat(&stat,STATFLAG_NONAME)) && stat.cbSize.QuadPart<=16*1024*1024,"PNG too large");
    vector<BYTE> bytes(stat.cbSize.LowPart);
    ULONG count=0;
    check(SUCCEEDED(stream->Seek({},STREAM_SEEK_SET,nullptr)) &&
          SUCCEEDED(stream->Read(bytes.data(),(ULONG)bytes.size(),&count)) && count==bytes.size(),"PNG read failed");
    DWORD size=0, flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
    check(CryptBinaryToStringA(bytes.data(),count,flags,nullptr,&size),"Base64 size failed");
    string data(size,0);
    check(CryptBinaryToStringA(bytes.data(),count,flags,data.data(),&size),"Base64 failed");
    data.resize(size);
    return J{{"type","image"},{"mimeType","image/png"},{"data",move(data)}};
}

J screenshot(const J& args=J::object(),const J& masks=J::array()){
    J meta=J::object();
    auto pixels=readPatch(args,masks,meta);
    auto result=encodePNG(pixels,args,meta);
    if(imageReport)*imageReport=move(meta);
    return result;
}
string utf8(BSTR b,int limit=256){
    if(!b) return {};
    int len=min<int>(SysStringLen(b),limit);
    string out(WideCharToMultiByte(CP_UTF8,0,b,len,nullptr,0,nullptr,nullptr),0);
    WideCharToMultiByte(CP_UTF8,0,b,len,out.data(),(int)out.size(),nullptr,nullptr);
    SysFreeString(b);
    return out;
}
#include "background_policy.hpp"
#include "accessibility.hpp"
