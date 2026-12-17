#include <cmath>
#pragma once
#include <atomic>
#include <thread>
#include <future>
#include <dwmapi.h>
#include <gdiplus.h>

#include <mutex>
#include <set>
bool drawPointer(HWND,int,int,BYTE,float);
namespace session {
constexpr DWORD quietMs=350;
constexpr wchar_t label[]=L"ChatGPT 正在使用此窗口  ·  按 Esc 暂停";
struct State {
    std::atomic<DWORD> last{0};
    std::atomic<HWND> frame{nullptr};
    std::atomic<bool> visible{false},shown{false};
    Window watched{};
    std::thread worker;
    int dpi=96;
    HWND cursor=nullptr;
    wstring title=label;
    HANDLE lease=nullptr;
    POINT from{},to{},pos{};
    DWORD began=0,duration=0,pressed=0;
    bool active=false;
    int opacity=-1,scale=100,offset=0,tilt=0;
};
thread_local State local;
thread_local State* ctx=&local;
std::mutex inputLock;
std::set<State*> listeners;
bool route(HWND h){
    DWORD mode=h?RIDEV_INPUTSINK:RIDEV_REMOVE;
    RAWINPUTDEVICE devices[]={{1,2,mode,h},{1,6,mode,h}};
    return !!RegisterRawInputDevices(devices,2,sizeof(RAWINPUTDEVICE));
}
bool same(HWND h){
    return h && GetAncestor(h,GA_ROOT)==ctx->watched.h;
}
HWND mouseRecipient(){
    GUITHREADINFO info{sizeof(info)};
    if(GetGUIThreadInfo(0,&info) && info.hwndCapture) return info.hwndCapture;
    POINT p{};
    return GetCursorPos(&p)?WindowFromPoint(p):nullptr;
}
bool held(){
    if(same(mouseRecipient())){
        for(int k:{1,2,4,5,6}) if(GetAsyncKeyState(k)&0x8000) return true;
    }
    if(same(GetForegroundWindow())){
        for(int k=8;k<255;++k) if(GetAsyncKeyState(k)&0x8000) return true;
    }
    return false;
}
bool paused(){
    DWORD stamp=ctx->last.load();
    return ctx->watched.h && ((stamp && DWORD(GetTickCount()-stamp)<quietMs) || held());
}
void guard(){
    check(ctx->frame.load()!=nullptr,"Binding indicator closed; rebind window");
    check(!paused(),"User input in bound window; retry after idle");
}

// A short tap or wheel event can end between two MCP calls. Only remember
// the timestamp. Never retain key codes, text, coordinates or device IDs.
void observe(HRAWINPUT handle){
    RAWINPUTHEADER header{};
    UINT size=sizeof(header);
    if(GetRawInputData(handle,RID_HEADER,&header,&size,sizeof(header))!=sizeof(header)) return;
    if(header.dwType==RIM_TYPEKEYBOARD){
        if(same(GetForegroundWindow())) ctx->last=GetTickCount();
    }else if(header.dwType==RIM_TYPEMOUSE){
        RAWINPUT raw{};
        size=sizeof(raw);
        if(GetRawInputData(handle,RID_INPUT,&raw,&size,sizeof(header))==UINT(-1)) return;
        if(raw.data.mouse.usButtonFlags && same(mouseRecipient())) ctx->last=GetTickCount();
    }
}

bool drawFrame(HWND hwnd,RECT r,int dpi,HDC print=nullptr){
    using namespace Gdiplus;
    int w=r.right-r.left,h=r.bottom-r.top;
    if(w<1 || h<1 || 1LL*w*h>50000000) return false;
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    void* bits=nullptr;
    HDC dc=CreateCompatibleDC(nullptr);
    if(!dc) return false;
    HBITMAP dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!dib){DeleteDC(dc);return false;}
    HGDIOBJ old=SelectObject(dc,dib);
    {
        Bitmap surface(w,h,w*4,PixelFormat32bppPARGB,(BYTE*)bits);
        Graphics g(&surface);
        g.Clear(Color(0,0,0,0));
        const float unit=dpi/96.f;
        const int stroke=max(1,int(2*unit+.5f));
        const int depth=min(int(28*unit),min(w,h)/4);
        // Nested pixel-aligned outlines keep the corners at the same opacity.
        g.SetCompositingMode(CompositingModeSourceCopy);
        for(int i=0;i<min((min(w,h)+1)/2,stroke+depth);++i){
            float t=1.f-(i-stroke)/float(max(1,depth));
            BYTE alpha=i<stroke?255:BYTE(85*t*t+.5f);
            SolidBrush b(Color(alpha,124,189,255));
            g.FillRectangle(&b,i,i,w-2*i,1);
            g.FillRectangle(&b,i,h-1-i,w-2*i,1);
            if(h>2*i+2){
                g.FillRectangle(&b,i,i+1,1,h-2*i-2);
                g.FillRectangle(&b,w-1-i,i+1,1,h-2*i-2);
            }
        }
        // Follow the rounded corners of floating Windows 11 frames.
        int radius=min(int(9*unit+.5f),min(w,h)/2);
        if(radius>1){
            g.Flush(FlushIntentionSync);
            auto pixels=static_cast<DWORD*>(bits);
            for(int y=0;y<radius;++y) for(int x=0;x<radius;++x){
                float dx=radius-x-.5f,dy=radius-y-.5f;
                float d=radius-std::sqrt(dx*dx+dy*dy);
                float t=clamp(1.f-(d-stroke)/max(1,depth),0.f,1.f);
                float edge=clamp(stroke+.5f-d,0.f,1.f);
                int a=int(clamp(d+.5f,0.f,1.f)*(255*edge+85*t*t*(1-edge))+.5f);
                DWORD c=(DWORD(a)<<24)|((124*a/255)<<16)|((189*a/255)<<8)|a;
                for(int row:{y,h-1-y}) pixels[row*w+x]=pixels[row*w+w-1-x]=c;
            }
        }
        if(w>=160 && h>=54){
            g.SetCompositingMode(CompositingModeSourceOver);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            float bw=min(284.f*unit,w-16.f),bh=min(42.f*unit,h*.48f);
            float x=(w-bw)*.5f,y=min(12.f*unit,h*.16f);
            auto rounded=[&](GraphicsPath& p,float pad){
                float d=min(bh,14.f*unit)+2*pad;
                p.AddArc(x-pad,y-pad,d,d,180,90);
                p.AddArc(x+bw+pad-d,y-pad,d,d,270,90);
                p.AddArc(x+bw+pad-d,y+bh+pad-d,d,d,0,90);
                p.AddArc(x-pad,y+bh+pad-d,d,d,90,90);
                p.CloseFigure();
            };
            for(int i=10;i>0;--i){
                GraphicsPath halo;
                rounded(halo,unit*i);
                SolidBrush glow(Color(3+(10-i)*3,28,126,255));
                g.FillPath(&glow,&halo);
            }
            GraphicsPath pill;
            rounded(pill,0);
            SolidBrush blue(Color(250,0,99,222)),white(Color(255,255,255,255));
            g.FillPath(&blue,&pill);
            Pen outline(Color(225,146,204,255),1.4f*unit);
            g.DrawPath(&outline,&pill);
            Font font(L"Microsoft YaHei UI",min({14.f*unit,bw/max(20.f,float(ctx->title.size())*.66f),bh*.47f}),FontStyleRegular,UnitPixel);
                        StringFormat format;
            format.SetAlignment(StringAlignmentCenter);
            format.SetLineAlignment(StringAlignmentCenter);
            format.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(ctx->title.c_str(),-1,&font,RectF(x,y,bw,bh),&format,&white);
        }
    }
    BLENDFUNCTION blend={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    POINT dest{r.left,r.top},origin{};
    SIZE size{w,h};
    BOOL ok=print?GdiAlphaBlend(print,0,0,w,h,dc,0,0,w,h,blend):
        UpdateLayeredWindow(hwnd,nullptr,&dest,&size,dc,&origin,0,&blend,ULW_ALPHA);
    SelectObject(dc,old);
    DeleteObject(dib);
    DeleteDC(dc);
    return !!ok;
}
// Only the indicator thread owns animation state. Client coordinates follow window moves.
constexpr UINT moveMsg=WM_APP+41;
void point(int x,int y,bool press=false,bool direct=false){
    HWND h=ctx->frame.load();
    check(h && SendMessageW(h,moveMsg,(press?1:0)|(direct?2:0),MAKELPARAM(x,y)),"Cursor unavailable");
}
void animate(HWND h){
    auto& s=*ctx;
    if(!s.cursor || !s.active) return;
    DWORD now=GetTickCount(),elapsed=now-s.began;
    float t=s.duration?min(1.f,float(elapsed)/s.duration):1.f;
    float ease=t*t*(3-2*t);
    s.pos={LONG(lround(s.from.x+(s.to.x-s.from.x)*ease)),LONG(lround(s.from.y+(s.to.y-s.from.y)*ease))};
    POINT p=s.pos;
    RECT client{};
    bool show=s.visible && !paused() && GetClientRect(s.watched.h,&client) &&
              PtInRect(&client,p) && ClientToScreen(s.watched.h,&p);
    int alpha=elapsed<2600?255:elapsed>=2950?0:int((2950-elapsed)*255/350);
    if(!alpha || !show){
        if(s.shown.exchange(false)) ShowWindow(s.cursor,SW_HIDE);
        if(!alpha) s.active=false;
        return;
    }
    int scale=100;
    DWORD since=now-s.pressed;
    if(s.pressed && since<210) scale-=int(15*sin(3.14159265*since/210));
    int angle=int(14*sin(3.14159265*t)*clamp((s.to.x-s.from.x)/120.f,-1.f,1.f));
    if(alpha!=s.opacity || scale!=s.scale || angle!=s.tilt){
        s.tilt=angle;
        if(!drawPointer(s.cursor,p.x,p.y,BYTE(alpha),scale*.01f)) return;
        s.opacity=alpha;s.scale=scale;
    }
    RECT r{};
    GetWindowRect(s.cursor,&r);
    int x=p.x-s.offset,y=p.y-s.offset;
    if(!s.shown || r.left!=x || r.top!=y || GetWindow(h,GW_HWNDPREV)!=s.cursor){
        HWND prev=GetWindow(h,GW_HWNDPREV);
        UINT flags=SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOOWNERZORDER;
        if(prev==s.cursor) flags|=SWP_NOZORDER;
        else if(!prev || (GetWindowLongPtrW(prev,GWL_EXSTYLE)&WS_EX_TOPMOST))
            prev=(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST)?HWND_TOPMOST:HWND_NOTOPMOST;
        s.shown=!!SetWindowPos(s.cursor,prev,x,y,0,0,flags);
    }
}
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INPUT){
        // Raw input has one registered recipient per process. Fan out to live bindings.
        lock_guard<mutex> lock(inputLock);
        auto saved=ctx;
        for(auto state:listeners){ctx=state;observe((HRAWINPUT)lp);}
        ctx=saved;
    }
    if(msg==moveMsg){
        auto& s=*ctx;
        POINT dest{LOWORD(lp),HIWORD(lp)};
        s.from=s.active?s.pos:dest;
        s.to=dest;
        s.began=GetTickCount();
        s.duration=(wp&2)?0:DWORD(min(220.,hypot(dest.x-s.from.x,dest.y-s.from.y)*.32+45));
        if(wp&1) s.pressed=s.began;
        s.active=true;
        animate(h);
        return TRUE;
    }
    if(msg==WM_NCHITTEST) return HTTRANSPARENT;
    if(msg==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if(msg==WM_ERASEBKGND) return 1;
    if(msg==WM_PRINT || msg==WM_PRINTCLIENT){
        RECT r{};
        GetClientRect(h,&r);
        drawFrame(h,r,ctx->dpi,(HDC)wp);
        GdiFlush();
        return 0;
    }
    if(msg==WM_CLOSE){PostQuitMessage(0);return 0;}
    return DefWindowProcW(h,msg,wp,lp);
}

void refresh(HWND h){
    HWND t=ctx->watched.h;
    DWORD pid=0,cloaked=0;
    RECT r{},old{};
    DwmGetWindowAttribute(t,DWMWA_CLOAKED,&cloaked,sizeof(cloaked));
    if(GetWindowThreadProcessId(t,&pid)!=ctx->watched.tid || pid!=ctx->watched.pid){PostQuitMessage(0);return;}
    if(
       !IsWindowVisible(t) || IsIconic(t) || cloaked || !GetWindowRect(t,&r)){
        if(ctx->visible.exchange(false)) ShowWindow(h,SW_HIDE);
        return;
    }
    RECT visual{};
    if(SUCCEEDED(DwmGetWindowAttribute(t,DWMWA_EXTENDED_FRAME_BOUNDS,&visual,sizeof(visual)))) r=visual;
    using DpiFn=UINT(WINAPI*)(HWND);
    static auto getDpi=(DpiFn)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");
    int nextDpi=getDpi?int(getDpi(t)):96;
    GetWindowRect(h,&old);
    bool redraw=!ctx->visible || !EqualRect(&old,&r) || ctx->dpi!=nextDpi;
    bool dpiChanged=ctx->dpi!=nextDpi;
    ctx->dpi=nextDpi;
    // Place the indicator immediately above the target, below covering apps.
    HWND prev=GetWindow(t,GW_HWNDPREV);
    if(prev!=h || redraw){
        UINT flags=SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOOWNERZORDER;
        if(prev==h) flags|=SWP_NOZORDER;
        else if(GetWindowLongPtrW(t,GWL_EXSTYLE)&WS_EX_TOPMOST){
            if(!prev) prev=HWND_TOPMOST;
        }else if(!prev || (GetWindowLongPtrW(prev,GWL_EXSTYLE)&WS_EX_TOPMOST)) prev=HWND_NOTOPMOST;
        bool resize=!ctx->visible || old.right-old.left!=r.right-r.left ||
                    old.bottom-old.top!=r.bottom-r.top || dpiChanged;
        if(resize && !drawFrame(h,r,ctx->dpi)){
            ShowWindow(h,SW_HIDE);
            ctx->visible=false;
            return;
        }
        ctx->visible=!!SetWindowPos(h,prev,r.left,r.top,r.right-r.left,r.bottom-r.top,flags);

    }
}
void run(std::promise<bool> ready){
    HINSTANCE module=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=module;
    wc.lpszClassName=L"MultiCodexIndicator";
    RegisterClassW(&wc);
    HWND h=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        wc.lpszClassName,ctx->title.c_str(),WS_POPUP,0,0,0,0,nullptr,nullptr,module,nullptr);
    ctx->cursor=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        L"MultiCodexCursor",ctx->title.c_str(),WS_POPUP,0,0,0,0,nullptr,nullptr,module,nullptr);
    bool ok=h && ctx->cursor && SetTimer(h,1,16,nullptr);
    if(ok){
        lock_guard<mutex> lock(inputLock);
        ctx->frame=h;
        ok=route(h);
        if(ok) listeners.insert(ctx);
    }
    if(ok){ctx->frame=h;refresh(h);}
    ready.set_value(ok);
    if(ok){
        MSG msg{};
        while(GetMessageW(&msg,nullptr,0,0)>0){
            if(msg.message==WM_TIMER){refresh(h);animate(h);}
            else DispatchMessageW(&msg);
        }
    }
    {
        lock_guard<mutex> lock(inputLock);
        if(listeners.erase(ctx)) route(listeners.empty()?nullptr:(*listeners.begin())->frame.load());
    }
    if(ctx->cursor) DestroyWindow(ctx->cursor);
    ctx->cursor=nullptr;
    ctx->shown=false;
    ctx->active=false;
    ctx->opacity=-1;
    ctx->pressed=0;
    if(h) DestroyWindow(h);
    ctx->visible=false;
    ctx->frame=nullptr;
}
void stop(){
    if(ctx->worker.joinable()){
        if(HWND h=ctx->frame.load()) PostMessageW(h,WM_CLOSE,0,0);
        ctx->worker.join();
    }
    if(ctx->lease){CloseHandle(ctx->lease);ctx->lease=nullptr;}
    ctx->watched={};
    ctx->last=0;
}
void start(Window w){
    static GdiSession graphics;
    auto name=L"Local\\MultiCodexCursor-"+to_wstring(uintptr_t(w.h));
    HANDLE lease=CreateMutexW(nullptr,FALSE,name.c_str());
    if(!lease || GetLastError()==ERROR_ALREADY_EXISTS){
        if(lease) CloseHandle(lease);
        throw runtime_error("Window is already reserved or unavailable");
    }
    ctx->lease=lease;
    ctx->watched=w;
    std::promise<bool> signal;
    auto ready=signal.get_future();
    ctx->worker=std::thread([state=ctx](promise<bool> p){ctx=state;run(move(p));},move(signal));
    if(!ready.get()){stop();throw runtime_error("Cannot start binding indicator");}
}
}



