#pragma once
// One worker thread owns one binding. No process-wide input flags or cached data.
namespace bg {
struct Policy {
    bool strict=false;
    string profile="generic";
    string riskyAction;
    bool web() const {
        return profile=="chromium" || profile=="electron-compatible" || profile=="cloudmusic";
    }
    bool opaque() const {return profile=="wechat" || profile=="qt";}
};
thread_local Policy policy;
struct Action {
    bool dispatched=false,verified=false,blocked=false,revalidated=false;
    string method;
    bool startedOnTarget=false;
    unsigned count=0;
    void mark(const char* route){
        dispatched=true;verified=false;method=route;++count;
    }
    J report(bool failed){
        bool changed=target.h && (session::ctx->foregroundAlert ||
            (dispatched && !startedOnTarget && session::foregroundTarget(GetForegroundWindow())));
        if(changed && dispatched)policy.riskyAction=method;
        string status=blocked&&!dispatched?"blocked":
            !dispatched?"not_dispatched":changed?(verified?"applied_with_interruption":"interrupted"):
            failed?"uncertain":verified?"verified":"dispatched";
        return {{"dispatched",dispatched},{"effect_verified",verified},{"status",status},
                {"foreground_changed",changed},{"retry_safe",false},{"route",method},
                {"locally_revalidated",revalidated},{"dispatch_count",count}};
    }
};
thread_local Action action;
void allow(bool permitted,const char* why){
    if(policy.strict && !permitted){action.blocked=true;throw runtime_error(why);}
}
void guard(){
    if(!policy.strict)return;
    validate();
    auto& s=*session::ctx;
    allow(s.monitorReady && !isCloaked(target.h) && !IsIconic(target.h),"Strict: monitor or window unavailable");
    s.watchForeground=true;
    session::guard();
}
bool cls(HWND h,const wchar_t* expected){
    wchar_t c[128]{};
    DWORD pid=0;
    return h && h!=target.h && GetWindowThreadProcessId(h,&pid) && pid==target.pid &&
        GetAncestor(h,GA_ROOT)==target.h && GetClassNameW(h,c,128) && !_wcsicmp(c,expected);
}
void raw(HWND h,bool keyboard=false){
    if(!policy.strict)return;
    guard();
    allow(!policy.web() && !policy.opaque() && policy.profile!="qq",
        "Strict: unverified input route; use a verified accessible control");
    allow(!keyboard || (cls(h,L"Edit") && !(GetWindowLongPtrW(h,GWL_STYLE)&ES_PASSWORD)),
        "Strict: keyboard requires a native non-password Edit");
    allow(keyboard || cls(h,L"Edit") || cls(h,L"Button") || cls(h,L"ToolbarWindow32") || cls(h,L"SysListView32"),
        "Strict: unknown pointer recipient");
}
void button(HWND h){
    guard();
    auto parent=GetParent(h);
    auto style=GetWindowLongPtrW(h,GWL_STYLE)&BS_TYPEMASK;
    allow(cls(h,L"Button") && (style==BS_PUSHBUTTON || style==BS_DEFPUSHBUTTON) &&
          IsWindowEnabled(h) && IsWindowVisible(h) && parent && GetAncestor(parent,GA_ROOT)==target.h,
          "Strict: unsupported native button");
    check(PostMessageW(parent,WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(h),BN_CLICKED),LPARAM(h)),
          "Button command failed");
    action.mark("native_button");
}
bool mutating(const string& n,const J& a){
    return n=="chat_control" || n=="execute_plan" || n=="run_policy" || n=="launch_app" ||
        (n=="window_action" && a.value("action","inspect")!="inspect") ||
        (n=="pointer" && a.value("action",a.value("click",false)?"click":"preview")!="preview") ||
        n=="type_text" || n=="drag" || n=="scroll" || n=="key" || n=="set_value" ||
        n=="invoke_element" || n=="perform_secondary_action";
}
}
