#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <nlohmann/json.hpp>
#include <iostream>
#include <stdexcept>
#include <tuple>
using J=nlohmann::json;
using namespace std;

void check(bool ok,const char* why){ if(!ok) throw runtime_error(why); }
struct Window {
    HWND h{};
    DWORD pid{},tid{};
    LONG width{},height{};
    auto key() const {return make_tuple(h,pid,tid,width,height);}
};
thread_local Window target;
thread_local string agentId="default";
Window inspect(HWND h){
    Window v{h};
    RECT r{};
    v.tid=GetWindowThreadProcessId(h,&v.pid);
    check(v.tid && v.pid!=GetCurrentProcessId() && IsWindowVisible(h) &&
          IsWindowEnabled(h) && !IsIconic(h) && GetClientRect(h,&r),"Window unavailable");
    v.width=r.right;
    v.height=r.bottom;
    return v;
}
BOOL CALLBACK collect(HWND h,LPARAM data){
    wchar_t title[512]{};
    if(!GetWindowTextW(h,title,512)) return TRUE;
    try {
        auto v=inspect(h);
        char utf[2048]{};
        WideCharToMultiByte(CP_UTF8,0,title,-1,utf,sizeof utf,nullptr,nullptr);
        if(v.width && v.height) reinterpret_cast<J*>(data)->push_back({
            {"hwnd",uintptr_t(h)},{"pid",v.pid},{"title",utf},
            {"width",v.width},{"height",v.height}});
    } catch(const runtime_error&) {}
    return TRUE;
}

// Hit-test in client coordinates, independent of the physical cursor.
auto locate(int x,int y){
    HWND h=target.h;
    check(h && inspect(h).key()==target.key(),"Rebind window");
    check(x>=0 && y>=0 && x<target.width && y<target.height && x<32768 && y<32768,"Outside client area");
    POINT p{x,y},screen=p;
    check(ClientToScreen(h,&screen),"Invalid coordinates");
    for(;;){
        HWND child=ChildWindowFromPointEx(h,p,CWP_SKIPINVISIBLE|CWP_SKIPTRANSPARENT);
        check(child && inspect(child).pid==target.pid,"Invalid child");
        if(child==h) break;
        h=child;
        p=screen;
        check(ScreenToClient(h,&p),"Invalid control");
    }
    return make_tuple(h,MAKELPARAM(p.x,p.y),screen.x,screen.y);
}

#include "inspect.hpp"
LRESULT CALLBACK paint(HWND h,UINT m,WPARAM wp,LPARAM lp){
    if(m==WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(h,m,wp,lp);
}
bool drawPointer(HWND h,int x,int y,BYTE opacity,float scale){
    static GdiSession graphics;
    using namespace Gdiplus;
    wchar_t path[32768]{};
    DWORD n=GetModuleFileNameW(nullptr,path,32768);
    if(!n || n>=32768) return false;
    wstring file(path,n);
    file.resize(file.find_last_of(L"\\")+1);
    Bitmap image((file+L"cursor.png").c_str());
    bool custom=image.GetLastStatus()==Ok && image.GetWidth() && image.GetHeight()
        && image.GetWidth()<=256 && image.GetHeight()<=256;
    int w=custom?image.GetWidth():36, ht=custom?image.GetHeight():40;
    int offset=4;
    if(custom){
        auto ini=file+L"cursor.ini";
        offset=min<int>(min(w,ht)-1,GetPrivateProfileIntW(L"cursor",L"offset",0,ini.c_str()));
    }
    if(custom) offset=int(offset*scale+.5f);
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-ht,1,32,BI_RGB};
    void* bits=nullptr;
    HDC dc=CreateCompatibleDC(nullptr);
    if(!dc) return false;
    auto bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!bmp){DeleteDC(dc);return false;}
    auto old=SelectObject(dc,bmp);
    {
        Bitmap surface(w,ht,w*4,PixelFormat32bppPARGB,(BYTE*)bits);
        Graphics g(&surface);
        g.Clear(Color(0,0,0,0));
        if(custom){
            if(session::ctx->tilt){
                g.TranslateTransform(float(offset),float(offset));
                g.RotateTransform(float(session::ctx->tilt));
                g.TranslateTransform(float(-offset),float(-offset));
            }
            if(scale!=1 || session::ctx->tilt) g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(&image,0,0,int(w*scale+.5f),int(ht*scale+.5f));
        }
        else {
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            PointF shape[]={{4,4},{8,30},{14,23},{20,34},{26,31},{20,20},{30,19}};
            GraphicsPath arrow;
            arrow.AddPolygon(shape,7);
            Pen shadow(Color(50,0,20,60),5),edge(Color(255,255,255),3),rim(Color(13,112,244),1);
            for(auto pen:{&shadow,&edge,&rim}) pen->SetLineJoin(LineJoinRound);
            g.TranslateTransform(0,1);
            g.DrawPath(&shadow,&arrow);
            g.ResetTransform();
            g.DrawPath(&edge,&arrow);
            SolidBrush blue(Color(13,112,244));
            g.FillPath(&blue,&arrow);
            g.DrawPath(&rim,&arrow);
        }
    }
    session::ctx->offset=offset;
    POINT dest{x-offset,y-offset},origin{};
    SIZE size{w,ht};
    BLENDFUNCTION blend{AC_SRC_OVER,0,opacity,AC_SRC_ALPHA};
    bool ok=UpdateLayeredWindow(h,nullptr,&dest,&size,dc,&origin,0,&blend,ULW_ALPHA);
    SelectObject(dc,old);
    DeleteObject(bmp);
    DeleteDC(dc);
    return ok;
}
long long number(const J& a,const char* name){
    auto& n=a.at(name);
    check(n.is_number_integer() && n>=0 && n<=UINT32_MAX,"Invalid integer");
    return n.get<long long>();
}

#include "input.hpp"
J call(const string& name,const J& a){
    if(name=="windows"){
        J list=J::array();
        EnumWindows(collect,LPARAM(&list));
        return list;
    }
    if(name=="bind"){
        session::stop();
        target={};
        auto h=HWND(uintptr_t(number(a,"hwnd")));
        auto pid=number(a,"pid");
        if(!h && !pid) return "unbound";
        auto w=inspect(h);
        check(w.pid==pid && GetAncestor(h,GA_ROOT)==h && GetWindowTextLengthW(h)>0,"Invalid target");
        session::start(w);
        target=w;
        return "bound";
    }
    if(name=="status") return status();
    if(name=="get_ui_tree") return uiTree();
    if(name!="pointer") return input(name,a);
    int x=number(a,"x"),y=number(a,"y");
    bool click=a.value("click",false);
    auto pos=locate(x,y);
    auto [h,lp,sx,sy]=pos;
    if(click) session::guard();
    session::point(x,y);
    if(click){
        Sleep(225);
        check(locate(x,y)==pos,"Target changed");
        session::guard();
        session::point(x,y,true,true);
        check(PostMessage(h,WM_LBUTTONDOWN,MK_LBUTTON,lp),"Down failed");
        check(PostMessage(h,WM_LBUTTONUP,0,lp),"Release failed after down");
    }
    return J{{"posted",click},{"control",uintptr_t(h)},{"screen",{sx,sy}}};
}

J tool(string name,string desc,J props,J required){
    props["agent_id"]={{"type","string"},{"pattern","^[A-Za-z0-9_-]{1,32}$"},
        {"description","Use a unique stable ID per subagent on every call. Omit for default."}};
    return J{{"name",name},{"description",desc},{"inputSchema",{
        {"type","object"},{"properties",props},{"required",required},{"additionalProperties",false}}}};
}
J dispatch(const J& msg){
    string method=msg.at("method");
    if(method=="initialize"){
        string v=msg.at("params").at("protocolVersion");
        if(v!="2024-11-05" && v!="2025-03-26" && v!="2025-06-18") v="2025-11-25";
        return J{{"protocolVersion",v},{"capabilities",{{"tools",J::object()}}},
            {"serverInfo",{{"name","MultiCodexCursor"},{"version","0.4.0"}}}};
    }
    if(method=="ping") return J::object();
    if(method=="tools/list"){
        J n={{"type","integer"},{"minimum",0}};
        J xy={{"x",n},{"y",n}}, drag=xy,scroll=xy,text=xy,key=xy;
        drag["to_x"]=drag["to_y"]=n;
        drag["steps"]={{"type","integer"},{"minimum",1},{"maximum",100}};
        scroll["steps"]={{"type","integer"},{"minimum",-100},{"maximum",100}};
        text["text"]={{"type","string"},{"minLength",1},{"maxLength",1024}};
        key["key"]={{"type","string"},{"enum",{"enter","tab","escape","backspace","space","delete","home","end","left","right","up","down","pageup","pagedown"}}};
        return J{{"tools",J::array({
            tool("windows","List visible Windows clients",J::object(),J::array()),
            tool("bind","Bind user-selected window. Zero both to release.",{{"hwnd",n},{"pid",n}},{"hwnd","pid"}),
            tool("status","Show binding validity and client size",J::object(),J::array()),
            tool("screenshot","Capture bound client as PNG. GPU windows may be blank.",J::object(),J::array()),
            tool("get_ui_tree","UI Automation control tree. rect = client x,y,width,height.",J::object(),J::array()),
            tool("scroll","Wheel at client pixels. Positive steps up, negative down.",scroll,{"x","y","steps"}),
            tool("drag","Left drag in client pixels. Optional steps at 10 ms each.",drag,{"x","y","to_x","to_y"}),
            tool("type_text","Post Unicode text at client pixels. Does not focus or clear control.",text,{"x","y","text"}),
            tool("key","Post one named key at client pixels.",key,{"x","y","key"}),
            tool("pointer","Preview in client pixels. click=true posts left click. App may activate.",
                {{"x",n},{"y",n},{"click",{{"type","boolean"}}}},{"x","y"})})}};
    }
    if(method=="tools/call"){
        bool error=false;
        string text;
        try{
            const auto& p=msg.at("params");
            if(p.at("name")=="screenshot") return J{{"content",J::array({screenshot()})}};
            text=call(p.at("name"),p.value("arguments",J::object())).dump();
        }catch(const exception& e){error=true;text=e.what();}
        return J{{"isError",error},{"content",J::array({J{{"type","text"},{"text",text}}})}};
    }
    throw runtime_error("Method not found");
}
#include <deque>
#include <condition_variable>
mutex outputLock;
void sendReply(const J& j){
    auto line=j.dump();
    lock_guard<mutex> lock(outputLock);
    cout<<line<<endl;
}
void respond(const J& msg){
    J reply={{"jsonrpc","2.0"},{"id",msg.at("id")}};
    try{reply["result"]=dispatch(msg);}
    catch(const exception& e){reply["error"]={{"code",-32601},{"message",e.what()}};}
    sendReply(reply);
}
struct Lane {
    mutex m;
    condition_variable cv;
    deque<J> pending;
    bool closing=false,busy=false,bound=false;
    thread worker;
    explicit Lane(string id):worker([this,id]{
        agentId=id;
        if(id!="default") session::ctx->title=L"ChatGPT · "+wstring(id.begin(),id.end())+L"  ·  Esc 暂停";
        HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        unique_lock<mutex> lock(m);
        for(;;){
            cv.wait(lock,[&]{return closing || !pending.empty();});
            if(pending.empty()) break;
            auto msg=move(pending.front());pending.pop_front();
            busy=true;
            lock.unlock();
            respond(msg);
            lock.lock();
            busy=false;bound=target.h!=nullptr;
        }
        lock.unlock();
        session::stop();
        if(SUCCEEDED(hr)) CoUninitialize();
    }){}
    bool idle(){lock_guard<mutex> lock(m);return !busy && !bound && pending.empty();}
    void submit(const J& msg){
        lock_guard<mutex> lock(m);
        check(pending.size()<64,"Agent queue full");
        pending.push_back(msg);cv.notify_one();
    }
    ~Lane(){
        {lock_guard<mutex> lock(m);closing=true;cv.notify_one();}
        worker.join();
    }
};
int main(){
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return 2;
    using Dpi=BOOL(WINAPI*)(HANDLE);
    auto dpi=reinterpret_cast<Dpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetProcessDpiAwarenessContext"));
    if(dpi) dpi(HANDLE(-4));
    WNDCLASS wc{};
    wc.lpfnWndProc=paint;
    wc.hInstance=GetModuleHandle(nullptr);
    wc.lpszClassName=L"MultiCodexCursor";
    if(!RegisterClass(&wc)) return 1;
    cin.tie(nullptr);
    map<string,unique_ptr<Lane>> lanes;
    for(string line;getline(cin,line);){
        J msg;
        try{
            msg=J::parse(line);
            if(!msg.contains("id")) continue;
            if(msg.value("method","")!="tools/call"){respond(msg);continue;}
            auto args=msg.at("params").value("arguments",J::object());
            string id=args.value("agent_id","default");
            check(!id.empty() && id.size()<=32 &&
                id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==string::npos,
                "Invalid agent_id");
            for(auto i=lanes.begin();i!=lanes.end();){
                if(i->first!=id && i->second->idle()) i=lanes.erase(i);
                else ++i;
            }
            if(!lanes.count(id)){
                check(lanes.size()<16,"16 active agents; release unused bindings");
                lanes.emplace(id,make_unique<Lane>(id));
            }
            lanes.at(id)->submit(msg);
        }catch(const exception& e){
            sendReply({{"jsonrpc","2.0"},{"id",msg.is_object()?msg.value("id",J(nullptr)):J(nullptr)},
                      {"error",{{"code",-32602},{"message",e.what()}}}});
        }
    }
    lanes.clear();
    CoUninitialize();
    return 0;
}
