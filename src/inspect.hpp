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
    check(target.h && inspect(target.h).key()==target.key(),"Bind or rebind a valid window");
}

J status(){
    bool valid=false;
    try{validate();valid=true;}catch(const runtime_error&){}
    return J{{"version","0.4.0"},{"server_pid",GetCurrentProcessId()},
             {"bound",target.h!=nullptr},{"valid",valid},{"hwnd",uintptr_t(target.h)},
             {"pid",target.pid},{"width",target.width},{"height",target.height},
             {"paused",valid && session::paused()},{"indicator_visible",session::ctx->visible.load()},{"cursor_visible",session::ctx->shown.load()},{"agent_id",agentId},
             {"foreground",valid && target.h==GetForegroundWindow()}};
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
J screenshot(){
    validate();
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
    // Request only the bound client. Never substitute a desktop grab.
    check(cap.old && PrintWindow(target.h,cap.dc, PW_CLIENTONLY | 2),"PrintWindow failed");
    GdiFlush();
    validate();
    Gdiplus::Bitmap image(w,h,w*4,PixelFormat32bppRGB,(BYTE*)bits);
    ComPtr<IStream> stream;
    check(SUCCEEDED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)),"Stream allocation failed");
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    check(image.Save(stream.Get(),&png,nullptr)==Gdiplus::Ok,"PNG encoding failed");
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

string utf8(BSTR b){
    if(!b) return {};
    int len=min<int>(SysStringLen(b),256);
    string out(WideCharToMultiByte(CP_UTF8,0,b,len,nullptr,0,nullptr,nullptr),0);
    WideCharToMultiByte(CP_UTF8,0,b,len,out.data(),(int)out.size(),nullptr,nullptr);
    SysFreeString(b);
    return out;
}
struct Tree {
    ComPtr<IUIAutomationTreeWalker> walker;
    POINT origin{};
    int remaining=150;
    bool limited=false;
    J read(IUIAutomationElement* node,int depth){
        --remaining;
        RECT r{};
        node->get_CurrentBoundingRectangle(&r);
        BOOL pass=TRUE,enabled=FALSE;
        node->get_CurrentIsPassword(&pass);
        node->get_CurrentIsEnabled(&enabled);
        BSTR label=nullptr,type=nullptr,id=nullptr;
        if(!pass) node->get_CurrentName(&label);
        node->get_CurrentLocalizedControlType(&type);
        node->get_CurrentAutomationId(&id);
        J result={{"name",utf8(label)},{"type",utf8(type)},{"id",utf8(id)},
            {"enabled",enabled!=FALSE},{"password",pass!=FALSE},
            {"rect",{r.left-origin.x,r.top-origin.y,r.right-r.left,r.bottom-r.top}},
            {"children",J::array()}};
        ComPtr<IUIAutomationElement> child;
        walker->GetFirstChildElement(node,&child);
        while(child){
            if(depth>=10 || remaining<=0){limited=true;break;}
            result["children"].push_back(read(child.Get(),depth+1));
            ComPtr<IUIAutomationElement> next;
            walker->GetNextSiblingElement(child.Get(),&next);
            child=move(next);
        }
        return result;
    }
};
J uiTree(){
    validate();
    Tree t;
    ComPtr<IUIAutomation> api;
    ComPtr<IUIAutomationElement> root;
    check(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,
          IID_PPV_ARGS(&api))) && api && SUCCEEDED(api->ElementFromHandle(target.h,&root)) &&
          root && SUCCEEDED(api->get_ControlViewWalker(&t.walker)) && t.walker,"UI Automation unavailable");
    check(ClientToScreen(target.h,&t.origin),"Invalid window");
    auto data=t.read(root.Get(),0);
    validate();
    return J{{"root",move(data)},{"limited",t.limited},{"count",150-t.remaining}};
}

