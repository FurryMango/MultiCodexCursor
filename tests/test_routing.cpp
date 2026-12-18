// Deterministic input routing tests. No global input is synthesized.
#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <algorithm>
#include <cassert>
#include <stdexcept>
using namespace std;
struct Window { HWND h; DWORD pid,tid; };
void check(bool ok,const char* reason){ if(!ok) throw runtime_error(reason); }
struct GdiSession{};
HWND bound=(HWND)100,other=(HWND)101,child=(HWND)102;
HWND front=other,hit=other,captured=nullptr;
int pressed=0;
RAWINPUT eventData{};
UINT sample(HRAWINPUT,UINT code,void* data,UINT*,UINT){
    UINT n=code==RID_HEADER?sizeof(RAWINPUTHEADER):sizeof(RAWINPUT);
    memcpy(data,&eventData,n);
    return n;
}
HWND dialog=(HWND)103;
#define GetWindow(win,cmd) ((win)==dialog ? bound : nullptr)
#define GetForegroundWindow() front
#define GetGUIThreadInfo(thread,p) (((p)->hwndCapture=captured),TRUE)
#define GetCursorPos(p) TRUE
#define WindowFromPoint(p) hit
#define GetAncestor(h,flag) ((h)==child?bound:(h))
#define GetAsyncKeyState(k) ((k)==pressed?0x8000:0)
#define GetRawInputData sampleRawInput
UINT sampleRawInput(HRAWINPUT h,UINT c,void* d,UINT* n,UINT s){return ::sample(h,c,d,n,s);}
#include "../src/session.hpp"
bool drawPointer(HWND,int,int,BYTE,float){return true;}
int main(){
    session::ctx->watched.h=bound;
    for(int k:{VK_SHIFT,VK_ESCAPE,VK_CONTROL,65}){
        pressed=k;
        front=other; hit=child; assert(!session::paused());
        front=bound; hit=other; assert(session::paused());
    }
    pressed=VK_LBUTTON;
    front=bound; hit=other; assert(!session::paused());
    front=other; hit=child; assert(session::paused());
    captured=other; assert(!session::paused());
    captured=child; hit=other; assert(session::paused());
    captured=nullptr; pressed=0;
    eventData.header.dwType=RIM_TYPEKEYBOARD;
    session::observe(nullptr); assert(!session::paused());
    front=bound; session::observe(nullptr); assert(session::paused());
    session::ctx->last=GetTickCount()-400; assert(!session::paused());
    eventData.header.dwType=RIM_TYPEMOUSE;
    eventData.data.mouse.usButtonFlags=RI_MOUSE_WHEEL;
    session::observe(nullptr);assert(!session::paused());
    hit=child;session::observe(nullptr);assert(session::paused());
    session::ctx->last=0;
    eventData.data.mouse.usButtonFlags=0;
    session::observe(nullptr);assert(!session::paused());
    session::onForeground(bound);
    assert(!session::paused());
    session::ctx->watchForeground=true;
    session::onForeground(other);
    assert(!session::paused());
    session::onForeground(dialog);
    assert(session::paused() && session::ctx->foregroundAlert);
    puts("PASS target, child, other, capture, ESC, modifiers, wheel, hover, cooldown");
}
