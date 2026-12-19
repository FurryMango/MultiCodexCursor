#pragma once
// Per-lane policy. The only shared state is a bounded, process-local cache
// of explicit preferences. Never retain control contents or window titles.
namespace focus {
struct Config {
    string requested="background",route="background",profile="generic";
    string last="none",diagnostic="idle",key;
    HWND control=nullptr;
    string failure;
    bool cached=false;
    unsigned pulses=0;
};
thread_local Config* lane=nullptr;
Config& current(){return *lane;}
mutex cacheLock;
map<string,string> preferences;
string classify(string exe,const string& cls){
    for(char& c:exe)c=char(tolower((unsigned char)c));
    if(exe=="qq.exe")return "qq";
    if(exe=="wechat.exe"||exe=="weixin.exe")return "wechat";
    if(exe=="chrome.exe"||exe=="msedge.exe"||exe=="brave.exe")return "chromium";
    if(exe=="cloudmusic.exe" || cls=="OrpheusBrowserHost")return "cloudmusic";
    if(cls.rfind("Qt",0)==0)return "qt";
    if(cls.rfind("Chrome_WidgetWin_",0)==0)return "electron-compatible";
    return "generic";
}
Config configure(Window w,const J& a){
    Config c;
    if(!w.h)return c;
    auto path=processPath(w.pid);
    wchar_t cls[256]{};
    check(GetClassNameW(w.h,cls,256)>0,"Cannot identify target class");
    auto name=narrow(cls);
    c.profile=classify(path.substr(path.find_last_of("\\/")+1),name);
    if(!path.empty())c.key=path+"|"+name;
    c.requested=a.value("input_mode","background");
    check(c.requested=="auto" || c.requested=="accessibility" || c.requested=="pseudo_focus" ||
          c.requested=="background","Unsupported input_mode");
    c.route=c.requested;
    if(c.requested=="auto"){
        lock_guard<mutex> g(cacheLock);
        auto it=preferences.find(c.key);
        c.cached=it!=preferences.end();
        c.route=c.cached?it->second:"background";
    }
    if(a.value("remember_mode",false))
        check(!c.key.empty() && c.requested!="auto","Remember an explicit mode for an identified executable");
    return c;
}
void save(){
    lock_guard<mutex> g(cacheLock);
    if(preferences.size()>=64 && !preferences.count(current().key))preferences.erase(preferences.begin());
    preferences[current().key]=current().route;
}
HWND owned(HWND h){
    DWORD pid=0;
    return h && GetWindowThreadProcessId(h,&pid) && pid==target.pid &&
        GetAncestor(h,GA_ROOT)==target.h?h:nullptr;
}
J report(){
    GUITHREADINFO gui{sizeof(gui)};
    bool known=target.h && GetGUIThreadInfo(target.tid,&gui);
    return {{"background_policy",bg::policy.strict?"strict":"compatible"},{"last_risky_route",bg::policy.riskyAction},{"input_mode",current().requested},{"route",current().route},{"profile",current().profile},
        {"focus_scope",current().profile=="generic"?"pointer_and_keyboard":"keyboard"},
        {"failure",current().failure},{"cached",current().cached},{"last_method",current().last},{"diagnostic",current().diagnostic},
        {"pulses",current().pulses},{"control",uintptr_t(owned(current().control))},
        {"gui_available",known},{"focus",uintptr_t(owned(gui.hwndFocus))},
        {"active",uintptr_t(owned(gui.hwndActive))},{"caret",uintptr_t(owned(gui.hwndCaret))},
        {"monitor_ready",session::ctx->monitorReady.load()},{"foreground_alert",session::ctx->foregroundAlert.load()}};
}
void arm(){
    auto& s=*session::ctx;
    if(!bg::policy.strict && current().requested=="background")return;
    check(s.monitorReady,"Foreground monitoring unavailable");
    check(!s.foregroundAlert,"Target took foreground; inspect and resume explicitly");
    s.watchForeground=true;
    if(session::foregroundTarget(GetForegroundWindow())){
        s.foregroundAlert=true;s.pause();
        throw runtime_error("Target in foreground; no background action");
    }
    session::guard();
}
void uia(){
    current().failure.clear();current().control=nullptr;current().last="accessibility";current().diagnostic="UIA action requested";
    arm();
}
// Send paired notifications to one target queue. Never attach input queues,
// activate a window or change OS focus. Suppress teardown after real takeover.
class Pulse {
    HWND receiver=nullptr;
    HANDLE lease=nullptr;
    uint64_t epoch=0;
    void finish() noexcept {
        if(receiver && owned(receiver) && !session::foregroundTarget(GetForegroundWindow())){
            GUITHREADINFO g{sizeof(g)};
            DWORD tid=GetWindowThreadProcessId(receiver,nullptr);
            if(tid && GetGUIThreadInfo(tid,&g) && g.hwndFocus!=receiver){
                if(!PostMessageW(receiver,WM_KILLFOCUS,0,0))session::ctx->pause();
            }
        }
        if(lease)CloseHandle(lease);
    }
public:
    Pulse(const Pulse&)=delete;
    Pulse& operator=(const Pulse&)=delete;
    explicit Pulse(HWND h,bool keyboard){
        current().failure.clear();current().last=current().route;current().control=h;current().diagnostic="dispatch pending";
        check(current().route!="accessibility","Accessibility mode requires a UIA element or selector");
        arm();
        if(current().route!="pseudo_focus")return;
        check(!isCloaked(target.h) && owned(h),"Hidden or invalid pseudo-focus target");
        GUITHREADINFO g{sizeof(g)};
        DWORD tid=GetWindowThreadProcessId(h,nullptr);
        check(tid && GetGUIThreadInfo(tid,&g),"Cannot inspect GUI thread");
        check(!g.hwndCapture && !(g.flags&(GUI_INMENUMODE|GUI_INMOVESIZE)),"Target busy with capture/menu");
        auto name=L"Local\\MultiCodexCursor.Focus."+to_wstring(target.pid);
        lease=CreateMutexW(nullptr,FALSE,name.c_str());
        if(!lease || GetLastError()==ERROR_ALREADY_EXISTS){
            if(lease)CloseHandle(lease);
            throw runtime_error("Pseudo-focus conflict in target process");
        }
        try{
            session::guard();
            epoch=session::ctx->userEpoch;
            check(owned(h) && !session::foregroundTarget(GetForegroundWindow()),"Focus target changed");
            // Chromium hosts may activate on a focus notification followed
            // by a pointer press. Limit notifications to keyboard input.
            if(!keyboard && current().profile!="generic"){
                current().last="background_pointer";
                return;
            }
            post(h,WM_SETFOCUS,0,0);
            receiver=h;
            ++current().pulses;
            WaitForSingleObject(session::ctx->signals->interrupt,12);
            validate();arm();
            check(owned(h) && epoch==session::ctx->userEpoch,"Interrupted pseudo-focus");
        }catch(...){finish();throw;}
    }
    void complete(J& result){
        if(lease){
            WaitForSingleObject(session::ctx->signals->interrupt,12);
            arm();
            check(epoch==session::ctx->userEpoch,"User intervened; input may be partial");
        }
        current().diagnostic="posted; verify application state";
        result["input_method"]=current().last;
    }
    ~Pulse(){finish();}
};
}
