#pragma once
#include "observe.hpp"
#include "browser.hpp"
#include "mirror.hpp"
namespace automation {
struct Context {
    string key,app,route,toolName,task,bindingId;
    long long lastRequest=0,started=0,published=0;
    J row;
    unique_ptr<observer::Watch> watch;
    unique_ptr<mirror::Stream> stream;
};
inline thread_local Context* lane=nullptr;
struct Profile {
    string id;
    J data;
    explicit Profile(HWND h,DWORD pid){
        wchar_t cls[256]={};GetClassNameW(h,cls,256);
        auto path=processPath(pid);
        DWORD dummy=0;auto file=wide(path);
        DWORD n=GetFileVersionInfoSizeW(file.c_str(),&dummy);
        vector<BYTE> bytes(n<1048576?n:0);
        VS_FIXEDFILEINFO* r=nullptr;UINT len=0;string v="unknown";
        if(!bytes.empty()&&GetFileVersionInfoW(file.c_str(),0,n,bytes.data())&&
           VerQueryValueW(bytes.data(),L"\\",(LPVOID*)&r,&len)&&len>=sizeof(*r)){
            v=to_string(HIWORD(r->dwFileVersionMS))+"."+to_string(LOWORD(r->dwFileVersionMS))+"."+
              to_string(HIWORD(r->dwFileVersionLS))+"."+to_string(LOWORD(r->dwFileVersionLS));
        }
        id=digest(J::array({path,v,narrow(cls)}));
        data={{"app",appName(pid)},{"class",narrow(cls)},{"version",v},{"routes",J::object()}};
    }
};
inline string account(){return local::account(*currentId);}
inline J setting(const J& settings){
    return settings.value("agents",J::object()).value(*currentId,J::object());
}
inline string permission(const J& settings,const string& exe){
    auto agent=setting(settings);
    auto a=agent.value("access","allow");
    auto b=settings.value("apps",J::object()).value(exe,"allow");
    for(auto mode:{"deny","observe","approve"})if(a==mode||b==mode)return mode;
    return "allow";
}
inline void access(const string& op,const J& args,bool write,string exe){
    auto cfg=local::settings();
    auto p=permission(cfg,exe);
    check(p!="deny" && !(p=="observe"&&write),"Permission denied by local policy");
    if(!write)return;
    auto st=setting(cfg);
    if(st.value("max_steps",64u)<64 && (op=="execute_plan"||op=="run_policy")){
        auto decoded=compact::decode(args);
        auto steps=decoded.value("steps",J::array());
        size_t count=0;
        function<void(const J&,int)> tally=[&](const J& list,int d){
            check(d<=3,"Excessive nesting");
            for(auto& step:list){
                ++count;for(auto branch:{"then","else"})if(step.contains(branch))tally(step.at(branch),d+1);
            }
        };
        tally(steps,0);
        check(count<=st.value("max_steps",64u)&&op!="run_policy","Action budget exceeded");
    }
    bool send=(op=="chat_control"&&args.value("action","")=="send");
    if(p=="approve"||(send&&cfg.value("approve_send",false))){
        local::Lock lock;
        auto all=local::read("grants");auto grant=all.value(account(),J::object());
        check(!lane->bindingId.empty()&&grant.value("binding","")==lane->bindingId&&grant.value("until",0LL)>=local::now()&&
            (grant.value("tool","")==op||grant.value("tool","")=="*"),"Approve this action in the local panel first");
        if(grant.value("once",true)){all.erase(account());local::save("grants",all);}
    }
}
inline bool active();
inline void publish(bool force=true){
    auto now=local::now();
    if(!force&&now-lane->published<900)return;
    lane->published=now;
    if(!target.h&&!active()&&lane->toolName.empty()){local::remove("live/"+account());return;}
    auto& ctx=*session::ctx;
    DWORD xy=ctx.coords.load();POINT pt{short(LOWORD(xy)),short(HIWORD(xy))};
    if(target.h&&xy)ScreenToClient(target.h,&pt);
    auto& times=runtime->times["request"];
    char rgb[10]={};snprintf(rgb,sizeof(rgb),"%06lx",ctx.color.load());
    J j={{"agent",*currentId},{"id",account()},{"pid",GetCurrentProcessId()},{"app",lane->app},{"hwnd",uintptr_t(target.h)},
         {"binding",lane->bindingId},{"task",lane->task},{"action",lane->toolName},{"route",lane->route},{"risk",bg::policy.riskyAction},
         {"queue",runtime->queued},{"p95",times.pct(.95)},{"ms",times.last},{"x",pt.x},{"y",pt.y},{"started",lane->started},
         {"at",now},{"updated",lane->lastRequest},{"strict",bg::policy.strict},{"paused",session::paused()},
         {"reason",session::stopped()?"global":ctx.foregroundAlert?"foreground":ctx.manual?"manual":session::userActive()?"input":""},
         {"desktop",ctx.desktop!=nullptr},{"color",rgb},{"watch",bool(lane->watch)},{"record",ctx.captureClicks.load()},
         {"speed",ctx.speed==session::Speed::fast?"fast":ctx.speed==session::Speed::instant?"instant":"smooth"}};
    if(lane->stream){
        j["mirror"]=lane->stream->report();
        if(ctx.takeover){j["reason"]="takeover";j["paused"]=true;}
    }
    local::save("live/"+account(),j);
}
inline bool active(){return workspace::space->handle!=nullptr&&!workspace::space->closing;}
inline void cleanup(){
    lane->stream.reset();lane->watch.reset();local::remove("live/"+account());
    lane->key.clear();lane->app.clear();lane->bindingId.clear();lane->task.clear();lane->route.clear();
}
inline void adjust(){
    auto cfg=local::settings();
    auto opt=setting(cfg);
    if(opt.contains("speed"))session::ctx->speed=session::speedOf(opt.at("speed"));
    if(opt.contains("color")){
        string rgb=opt.at("color");
        if(rgb.size()==6&&rgb.find_first_not_of("0123456789abcdefABCDEF")==string::npos)session::ctx->color=stoul(rgb,nullptr,16);
    }
    if(target.h&&permission(cfg,lane->app)=="deny")session::ctx->panelStop=true;
    if(target.h&&!session::ctx->takeover&&opt.value("idle_seconds",0)>0&&local::now()-lane->lastRequest>=1000LL*opt.value("idle_seconds",0))
        session::ctx->panelStop=true;
}
inline void tick(){
    if(local::now()-lane->published>=900)adjust();
    if(target.h&&(session::ctx->panelStop||!identity(target))){
        cleanup();bindWindow({{"hwnd",0},{"pid",0}});
    }
    if(lane->watch&&!session::paused())lane->watch->sample();
    publish(false);
}
inline void cancel(const J& args,const string& id){
    auto op=args.value("operation_id","");
    if(!local::valid(op))return;
    for(auto& r:local::log())if(r["id"]==op&&r["agent"]==id&&r["status"]=="running"){
        auto h=OpenEventW(EVENT_MODIFY_STATE,FALSE,local::eventName("cancel-"+op).c_str());
        if(h){SetEvent(h);CloseHandle(h);}
    }
}
inline J operations(string op,const J& args){
    auto all=local::log();J result=J::array();auto n=clamp(args.value("limit",20),1,512);
    for(auto it=all.rbegin();it!=all.rend();++it){
        auto& r=*it;if(r["agent"]!=*currentId)continue;
        if(op=="list_operations"){result.push_back(r);if(int(result.size())>=n)break;}
        else if(r["id"]==args.at("operation_id"))return r;
    }
    check(op=="list_operations","Unknown operation");return result;
}
struct Ticket {
    string name;
    ~Ticket(){if(!name.empty())local::remove(name);}
    void wait(const J& args){
        unsigned ms=min(60000u,args.value("queue_ms",0u));if(!ms)return;
        auto hwnd=number(args,"hwnd");int prio=clamp(args.value("priority",0),0,9);
        auto start=local::now();
        name="queue/"+account();
        J t={{"hwnd",hwnd},{"at",start},{"priority",prio},{"pid",GetCurrentProcessId()},{"id",account()}};
        local::save(name,t);
        while(true){
            session::checkRun();bool first=true;error_code ec;
            for(auto& f:filesystem::directory_iterator(local::root()/"queue",ec))if(f.path().extension()==".json"){
                string path="queue/"+f.path().stem().string();auto j=local::read(path);
                if(j.empty()||j["hwnd"]!=hwnd)continue;
                if(!local::alive(j.at("pid"))){local::remove(path);continue;}
                if(j["priority"]>prio||(j["priority"]==prio&&make_pair(j["at"],j["id"])<make_pair(t["at"],t["id"])))first=false;
            }
            HANDLE lease=OpenMutexW(SYNCHRONIZE,FALSE,(L"Local\\MultiCodexCursor-"+to_wstring(hwnd)).c_str());
            if(lease)CloseHandle(lease);else if(first)return;
            check(local::now()-start<ms,"Window queue timeout");Sleep(50);
        }
    }
};
inline J bind(J args){
    auto h=(HWND)uintptr_t(number(args,"hwnd"));DWORD pid=number(args,"pid");
    Ticket t;
    if(!h){
        lane->stream.reset();lane->watch.reset();
        auto out=bindWindow(args);cleanup();return out;
    }
    check(workspace::space->contains(h),"Outside private desktop");
    check(inspect(h,true).pid==pid,"Window identity changed");
    Profile p(h,pid);
    auto exe=appName(pid);
    access("bind",args,false,exe);
    auto data=local::read("profiles").value(p.id,p.data);
    if(!args.contains("input_mode")&&data.contains("preferred")){
        auto mode=data.value("preferred","auto");
        if(mode=="auto"||mode=="accessibility"||mode=="background")args["input_mode"]=mode;
    }
    if(active()){args["tray"]=false;args["background_policy"]="strict";args["input_mode"]="background";}
    auto m=mirror::modeOf(args.value("mirror","hidden"));int slot=args.value("slot",0);
    check((active()||m==mirror::Hidden)&&slot>=0&&slot<=15,"Mirroring requires private desktop and valid slot");
    t.wait(args);
    lane->stream.reset();lane->watch.reset();
    auto out=bindWindow(args);
    lane->bindingId=local::token();lane->app=exe;lane->key=p.id;lane->route=focus::current().route;lane->task=args.value("task","");
    lane->lastRequest=local::now();
    {local::Lock lock;auto all=local::read("profiles");if(!all.contains(lane->key)){all[lane->key]=p.data;local::save("profiles",all);}}
    adjust();
    session::ctx->recheck=false;
    if(active())lane->stream=make_unique<mirror::Stream>(lane->bindingId,exe,m,slot,args.value("mirror_backend","auto")=="print");
    return out;
}
inline void learn(string action,string path,bool failed){
    if(lane->key.empty()||path.empty())return;
    local::Lock lock;auto all=local::read("profiles");if(!all.contains(lane->key))return;
    auto& stats=all[lane->key]["routes"][action][path];
    if(stats.is_null())stats=J::object();
    string outcome=session::ctx->foregroundAlert?"focus_risk":failed?"failed":bg::action.verified?"verified":"unverified";
    stats[outcome]=stats.value(outcome,0)+1;stats["last"]=local::now();
    local::save("profiles",all);
}
}
