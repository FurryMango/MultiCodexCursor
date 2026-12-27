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
thread_local const string* currentId=nullptr;
Window inspect(HWND h,bool relaxed=false){
    Window v{h};
    RECT r{};
    v.tid=GetWindowThreadProcessId(h,&v.pid);
    check(v.tid && v.pid!=GetCurrentProcessId() && IsWindowVisible(h) &&
          (relaxed || (IsWindowEnabled(h) && !IsIconic(h))) && GetClientRect(h,&r),"Window unavailable");
    v.width=r.right;
    v.height=r.bottom;
    return v;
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

#include <shellapi.h>
#include <shlobj.h>
#include <psapi.h>
#include <filesystem>
#include <sstream>
#include <deque>
#include <condition_variable>
constexpr char version[]="2.0.0-mirror.2";
wstring wide(const string& s){
    if(s.empty())return {};
    check(s.size()<=131072 && s.find('\0')==string::npos,"Invalid string");
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0);
    check(n>0,"Invalid UTF-8");
    wstring result(n,0);
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),result.data(),n);
    return result;
}
string narrow(const wstring& s){
    string out(WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr),0);
    WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),out.data(),(int)out.size(),nullptr,nullptr);
    return out;
}
#include "local.hpp"
#include "desktop.hpp"
#include "mirror_link.hpp"
string processPath(DWORD);
string appName(DWORD pid){
    auto s=filesystem::path(wide(processPath(pid))).filename().u8string();
    for(auto& c:s)c=char(tolower((unsigned char)c));
    return s.empty()?"unknown":s;
}
J privacyMasks(){return local::masks(appName(target.pid));}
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
            g.ResetTransform();
            auto& state=*session::ctx;
            auto rgb=state.color.load();
            if(rgb!=0x0063de){
                for(int r=12;r<=32;r+=4){
                    SolidBrush tint(Color(12,(rgb>>16)&255,(rgb>>8)&255,rgb&255));
                    g.FillEllipse(&tint,offset-r,offset-r,2*r,2*r);
                }
            }
            DWORD since=GetTickCount()-state.pressed;
            if(state.dragging || (state.pressed && since<210)){
                int radius=state.dragging?14:8+int(since/8);
                Pen pulse(Color(state.dragging?195:210-int(since),(rgb>>16)&255,(rgb>>8)&255,rgb&255),2.f);
                g.DrawEllipse(&pulse,offset-radius,offset-radius,radius*2,radius*2);
            }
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
#include "state.hpp"
#include "audio.hpp"
J tool(string name,string desc,J props,J required){
    props["agent_id"]={{"type","string"},{"pattern","^[A-Za-z0-9_-]{1,32}$"},
        {"description","Use a unique stable ID per subagent on every call. Omit for default."}};
    return J{{"name",name},{"description",desc},{"inputSchema",{
        {"type","object"},{"properties",props},{"required",required},{"additionalProperties",false}}}};
}
#include "plan.hpp"
#include "tools.hpp"
J coreDispatch(const J& msg){
    string method=msg.at("method");
    if(method=="initialize"){
        string v=msg.at("params").at("protocolVersion");
        if(v!="2024-11-05" && v!="2025-03-26" && v!="2025-06-18") v="2025-11-25";
        return J{{"protocolVersion",v},{"capabilities",{{"tools",J::object()}}},
            {"serverInfo",{{"name","MultiCodexCursor"},{"version",version}}}};
    }
    if(method=="ping") return J::object();
    if(method=="tools/list")return toolsList();
    if(method=="tools/call"){
        bool error=false,track=false;
        bg::action={};
        string text;
        try{
            const auto& p=msg.at("params");
            SpeedScope speed(p.at("name")=="bind"?J::object():p.value("arguments",J::object()));
            if(p.at("name")=="capture_audio")return loopback::record(p.at("arguments"));
            if(p.at("name")=="screenshot"||p.at("name")=="get_window_state")
                return view(p.at("name"),p.value("arguments",J::object()));
            const auto args=p.value("arguments",J::object());
            string op=p.at("name");
            track=bg::mutating(op,args);
            if(track && target.h)bg::action.startedOnTarget=session::foregroundTarget(GetForegroundWindow());
            if(track && bg::policy.strict && !(op=="pointer" && args.value("action","")=="up")){
                bg::allow(op!="launch_app","Strict: launch may activate");
                bg::guard();
            }
            if(p.at("name")=="run_policy")return policy::run(args,policySchema(),planSchema());
            if(p.at("name")=="execute_plan")return plans::execute(args,planSchema());
            if(p.at("name")=="inspect_frame"){
                J image;
                auto data=vision::inspectFrame(args,&image);
                return plans::response(move(data),move(image));
            }
            if(args.contains("verify"))check(args["verify"].is_object() && args["verify"].contains("condition"),"Invalid verification");
            auto condition=args.contains("verify")?baselineFor(args["verify"]):J::object();
            J result=call(p.at("name"),args);
            if(track && bg::action.dispatched && result.is_object() && result.value("verified",false))bg::action.verified=true;
            if(args.contains("verify")){
                J verification;
                try{verification=waitFor(condition);}
                catch(const exception& e){verification={{"matched",false},{"error",e.what()}};}
                if(bg::action.dispatched)bg::action.verified=verification.value("matched",false);
                result={{"operation",move(result)},{"verification",move(verification)}};
            }
            if(track && result.is_object()){
                if(bg::policy.strict && bg::action.dispatched){
                    WaitForSingleObject(session::ctx->signals->interrupt,45);
                    auto foreground=GetForegroundWindow();
                    if(session::foregroundTarget(foreground))session::onForeground(foreground);
                    error=session::ctx->foregroundAlert || session::paused();
                }
                result["transaction"]=bg::action.report(error);
            }
            text=result.dump();
        }catch(const exception& e){error=true;text=e.what();
            auto& info=focus::current();
            info.diagnostic="Request failed; inspect before retry";
            info.failure=info.diagnostic;
            for(auto word:{"foreground","User input","conflict","intervened","paused","UIA","clipboard","changed","capture","focus","private","Password","message","cancelled","Duplicate"})
                if(text.find(word)!=string::npos){info.failure=word;break;}
        }
        if(track && error && (text.empty() || text.front()!='{'))
            text=J{{"error",text},{"transaction",bg::action.report(true)}}.dump();
        return J{{"isError",error},{"content",J::array({J{{"type","text"},{"text",text}}})}};
    }
    throw runtime_error("Method not found");
}
#include "automation.hpp"
mutex outputLock;
void sendReply(const J& j){
    auto line=j.dump(-1,' ',false,J::error_handler_t::replace);
    if(runtime)runtime->sent+=line.size()+1;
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
    struct Job {
        J request;
        Clock::time_point enqueued;
        size_t ahead,bytes;
        uint64_t epoch;
        bool cancelled=false;
    };
    deque<Job> pending;
    session::State binding;
    J runningId;
    bool closing=false,busy=false,bound=false;atomic<bool> isolated{false},retired{false};
    thread worker;
    explicit Lane(string id,bool privateLane):isolated(privateLane),worker([this,id,privateLane]{
        automation::Context laneMemory;automation::lane=&laneMemory;
        workspace::Desktop desktop(privateLane);workspace::space=&desktop;
        binding.desktop=desktop.handle;
        for(int i=0;i<4;i++)binding.commands[i]=CreateEventW(nullptr,FALSE,FALSE,local::eventName(local::account(id)+"-"+to_string(i)).c_str());
        session::ctx=&binding;
        currentId=&id;
        binding.id=id;
        if(id!="default") session::ctx->title=L"ChatGPT · "+wstring(id.begin(),id.end())+L"  ·  Esc 暂停";
        HRESULT hr=RoInitialize(RO_INIT_MULTITHREADED);
        {
        Runtime rt;runtime=&rt;
        focus::Config profile;focus::lane=&profile;
        Observation memory;
        observation=&memory;
        imageReport=&memory.image;
        unique_lock<mutex> lock(m);
        for(;;){
            auto ready=[&]{return closing || !pending.empty();};
            while((target.h || rt.video.stream || rt.watching() || automation::active()) && !cv.wait_for(lock,chrono::milliseconds(rt.watching()?rt.interval:250),ready)){
                lock.unlock();
                try{automation::tick();}catch(...){binding.pause();}

                if(!binding.frame || session::paused() || !identity(target) || IsIconic(target.h) ||
                   !IsWindowVisible(target.h)){
                    rt.video.stream.reset();
                    rt.interval=500;
                }else if(rt.watching())vision::prepare();

                lock.lock();bound=target.h!=nullptr;
            }
            cv.wait(lock,ready);
            if(pending.empty()) break;
            auto job=move(pending.front());pending.pop_front();
            auto& msg=job.request;
            runningId=msg.at("id");busy=true;
            binding.cancel=job.cancelled;
            lock.unlock();
            rt.received+=job.bytes;
            rt.queued=job.ahead;
            rt.times["queue"].add(elapsedMs(job.enqueued));
            auto name=msg.at("params").at("name");
            if(job.cancelled || (job.epoch!=binding.userEpoch && (name=="bind" || name=="close_desktop" || name=="desktop_launch" || name=="set_mirror" || name=="smart_action" || name=="run_workflow" || name=="resume_task" || name=="browser_action" || name=="chat_control" || name=="execute_plan" || name=="run_policy" ||
               name=="pointer" || name=="key" || name=="type_text" || name=="drag" || name=="scroll" ||
               name=="invoke_element" || name=="set_value" || name=="perform_secondary_action" || name=="window_action"))){
                sendReply({{"jsonrpc","2.0"},{"id",runningId},{"result",plans::response(
                    {{"ok",false},{"error","Cancelled or user intervened while queued"},
                     {"transaction",{{"status","not_dispatched"},{"dispatched",false},{"effect_verified",false},
                          {"foreground_changed",binding.foregroundAlert.load()},{"retry_safe",false},{"dispatch_count",0}}}},nullptr,true)}});
            }else{Timing timing{"request"};respond(msg);}
            if(desktop.closing){isolated=false;retired=true;}
            lock.lock();
            busy=false;bound=target.h!=nullptr;
        }
        lock.unlock();
        automation::cleanup();
        discard();
        rt.release();runtime=nullptr;
        session::stop();
        observation=nullptr;focus::lane=nullptr;
        }
        for(auto h:binding.commands)if(h)CloseHandle(h);
        session::ctx=nullptr;
        if(SUCCEEDED(hr)) RoUninitialize();
    }){}
    bool idle(){lock_guard<mutex> lock(m);return !isolated && !busy && !bound && pending.empty();}
    void submit(const J& msg,size_t bytes){
        lock_guard<mutex> lock(m);
        check(pending.size()<64,"Agent queue full");
        pending.push_back({msg,Clock::now(),pending.size()+size_t(busy),bytes,binding.userEpoch.load()});cv.notify_one();
    }
    void cancel(const J& requestId){
        lock_guard<mutex> lock(m);
        if(busy && runningId==requestId){
            binding.cancel=true;
            lock_guard<mutex> l(session::inputLock);
            if(session::listeners.count(&binding))binding.interrupt();
        }
        for(auto& job:pending)if(job.request.at("id")==requestId)job.cancelled=true;
    }
    void disconnect(){
        lock_guard<mutex> lock(m);
        binding.shutdown=true;
        lock_guard<mutex> l(session::inputLock);
        if(session::listeners.count(&binding))binding.interrupt();
    }
    ~Lane(){
        {lock_guard<mutex> lock(m);closing=true;cv.notify_one();}
        worker.join();
    }
};
int main(int argc,char** argv){
    if(argc>1&&string(argv[1])=="--fixture")return workspace::fixture();
#ifndef MCC_TEST_CONTROL
    local::panel();
#endif
    mirror::primary=GetThreadDesktop(GetCurrentThreadId());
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
            if(!msg.contains("id")){
                if(msg.value("method","")=="notifications/cancelled"){
                    auto& requestId=msg.at("params").at("requestId");
                    for(auto& entry:lanes)entry.second->cancel(requestId);
                }
                continue;
            }
            if(msg.value("method","")!="tools/call"){respond(msg);continue;}
            check(msg.at("params").at("name").is_string(),"Expected tool name");
            auto args=msg.at("params").value("arguments",J::object());
            string id=args.value("agent_id","default");
            check(!id.empty() && id.size()<=32 &&
                id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==string::npos,
                "Invalid agent_id");
            for(auto i=lanes.begin();i!=lanes.end();){
                if((i->first!=id || i->second->retired || msg["params"]["name"]=="create_desktop") && i->second->idle()) i=lanes.erase(i);
                else ++i;
            }
            if(!lanes.count(id)){
                check(lanes.size()<16,"16 active agents; release unused bindings");
                lanes.emplace(id,make_unique<Lane>(id,msg["params"]["name"]=="create_desktop"));
            }
            // Preempt a long-running wait or drag before queuing the acknowledgement.
            if(msg["params"].at("name")=="cancel_task")automation::cancel(args,id);
            if(msg["params"].at("name")=="pause"){
                if(args.value("all",false))SetEvent(session::emergency);
                else{
                    lock_guard<mutex> lock(session::inputLock);
                    for(auto s:session::listeners)if(s->id==id)s->pause();
                }
            }
            lanes.at(id)->submit(msg,line.size()+1);
        }catch(const exception& e){
            sendReply({{"jsonrpc","2.0"},{"id",msg.is_object()?msg.value("id",J(nullptr)):J(nullptr)},
                      {"error",{{"code",-32602},{"message",e.what()}}}});
        }
    }
    for(auto& entry:lanes)entry.second->disconnect();
    lanes.clear();
    CoUninitialize();
    return 0;
}
