#pragma once
#include <shobjidl.h>
#include <ctime>

string processPath(DWORD pid){
    HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!proc)return {};
    wchar_t path[32768]{};DWORD n=32768;
    BOOL ok=QueryFullProcessImageNameW(proc,0,path,&n);
    CloseHandle(proc);
    return ok?narrow(path):"";
}
string titleOf(HWND h){
    wchar_t name[1024]{};
    GetWindowTextW(h,name,1024);
    return narrow(name);
}
J describe(HWND h){
    static auto dpi=(UINT(WINAPI*)(HWND))GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");
    DWORD pid=0;
    GetWindowThreadProcessId(h,&pid);
    RECT r{},outer{};POINT pt{};
    GetWindowRect(h,&outer);GetClientRect(h,&r);ClientToScreen(h,&pt);
    wchar_t cls[256]{};GetClassNameW(h,cls,256);
    return J{{"hwnd",uintptr_t(h)},{"pid",pid},{"path",processPath(pid)},{"class",narrow(cls)},
        {"title",titleOf(h)},{"width",r.right},{"height",r.bottom},{"dpi",dpi?dpi(h):96u},
        {"origin",{pt.x,pt.y}},{"bounds",{outer.left,outer.top,outer.right,outer.bottom}},
        {"owner",uintptr_t(GetWindow(h,GW_OWNER))},{"minimized",!!IsIconic(h)},
        {"enabled",!!IsWindowEnabled(h)},{"foreground",h==GetForegroundWindow()}};
}
bool identity(Window w){
    DWORD pid=0;
    return w.h && GetWindowThreadProcessId(w.h,&pid)==w.tid && pid==w.pid;
}
J windows(bool related=false){
    J out=J::array();
    if(related)check(identity(target),"Target closed");
    struct Context{bool related;J* result;} context{related,&out};
    EnumDesktopWindows(GetThreadDesktop(GetCurrentThreadId()),[](HWND h,LPARAM p)->BOOL{
        auto& c=*(Context*)p;
        DWORD pid=0;
        DWORD tid=GetWindowThreadProcessId(h,&pid);
        if(!tid || pid==GetCurrentProcessId() || !IsWindowVisible(h))return TRUE;
        wchar_t cls[128]{};
        GetClassNameW(h,cls,128);
        if(!wcscmp(cls,L"MultiCodexIndicator")||!wcscmp(cls,L"MultiCodexCursor"))return TRUE;
        bool menu=!wcscmp(cls,L"#32768");
        if(c.related){
            if(h==target.h || pid!=target.pid ||
               (GetAncestor(h,GA_ROOTOWNER)!=GetAncestor(target.h,GA_ROOTOWNER) && !(menu && tid==target.tid)))return TRUE;
        }else if(!GetWindowTextLengthW(h) && !menu)return TRUE;
        auto d=describe(h);d["z_index"]=c.result->size();
        c.result->push_back(move(d));
        return TRUE;
    },(LPARAM)&context);
    return out;
}

mutex usageLock;
map<string,pair<int,time_t>> usage;
J listApps(const J& a){
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> list;
    check(SUCCEEDED(SHCreateItemFromParsingName(L"shell:AppsFolder",nullptr,IID_PPV_ARGS(&folder))) &&
        SUCCEEDED(folder->BindToHandler(nullptr,BHID_EnumItems,IID_PPV_ARGS(&list))),"AppsFolder unavailable");
    auto opened=windows();
    J result=J::array();
    auto match=wide(a.value("query",""));
    auto nameOf=[](IShellItem* app,SIGDN mode){
        PWSTR str=nullptr;
        if(FAILED(app->GetDisplayName(mode,&str)))return wstring();
        wstring s(str);CoTaskMemFree(str);return s;
    };
    for(int i=0;i<4096;i++){
        ComPtr<IShellItem> app;
        if(list->Next(1,&app,nullptr)!=S_OK)break;
        auto title=nameOf(app.Get(),SIGDN_NORMALDISPLAY);
        auto id=nameOf(app.Get(),SIGDN_PARENTRELATIVEPARSING);
        if(id.empty())continue;
        if(!match.empty() && FindNLSStringEx(LOCALE_NAME_INVARIANT,FIND_FROMSTART|NORM_IGNORECASE,
            title.c_str(),-1,match.c_str(),-1,nullptr,nullptr,nullptr,0)<0)continue;
        auto path=nameOf(app.Get(),SIGDN_FILESYSPATH);
        ComPtr<IShellItem2> props;
        if(SUCCEEDED(app.As(&props))){
            const PROPERTYKEY linkTarget={{0xb9b4b3fc,0x2b51,0x4a42,{0xb5,0xd8,0x32,0x41,0x46,0xaf,0xcf,0x25}},2};
            PWSTR dest=nullptr;
            if(SUCCEEDED(props->GetString(linkTarget,&dest)) && dest){
                if(*dest)path=dest;
                CoTaskMemFree(dest);
            }
        }
        J handles=J::array();
        for(auto& win:opened){
            string exe=win.at("path");
            if(!exe.empty() && !_wcsicmp(wide(exe).c_str(),path.c_str()))handles.push_back(win["hwnd"]);
        }
        string key=narrow(id);
        lock_guard<mutex> lock(usageLock);
        auto u=usage.find(key);
        result.push_back({{"name",narrow(title)},{"app_id",key},{"path",narrow(path)},{"windows",handles},
            {"running",handles.empty()?J(nullptr):J(true)},{"launch_count",u==usage.end()?0:u->second.first},
            {"last_launch_unix",u==usage.end()?0:u->second.second}});
    }
    return result;
}
J launchApp(const J& a){
    check(!session::stopped()&&!session::paused(),"Paused");
    string id=a.at("app");
    auto file=wide(id);
    filesystem::path path(file);
    if(!path.is_absolute()){
        bool found=false;
        for(auto& item:listApps(J::object()))if(item["app_id"]==id){found=true;break;}
        check(found,"Unknown app ID");
        file=L"shell:AppsFolder\\"+file;
    }else{
        check(!_wcsicmp(path.extension().c_str(),L".exe") && filesystem::is_regular_file(path),"Expected an absolute EXE path");
    }
    SHELLEXECUTEINFOW info{sizeof(info)};
    info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_FLAG_NO_UI|SEE_MASK_NOASYNC;
    info.lpFile=file.c_str();
    info.nShow=SW_SHOWNOACTIVATE;
    bg::action.mark("launch");
    check(ShellExecuteExW(&info),"Windows could not launch application");
    DWORD pid=info.hProcess?GetProcessId(info.hProcess):0;
    if(info.hProcess)CloseHandle(info.hProcess);
    lock_guard<mutex> guard(usageLock);
    auto& u=usage[id];++u.first;u.second=time(nullptr);
    return J{{"requested",true},{"pid",pid},{"activation","no_activate_requested"}};
}
J windowAction(const J& a){
    check(identity(target),"Window closed");
    string act=a.at("action");
    if(act=="inspect")return describe(target.h);
    session::guard();
    HWND h=target.h;
    if(act=="close"){
        check(a.value("confirm",false),"Closing requires confirm=true");
        post(h,WM_CLOSE,0,0);
    }else if(act=="minimize")ShowWindowAsync(h,SW_SHOWMINNOACTIVE);
    else if(act=="restore")ShowWindowAsync(h,SW_SHOWNOACTIVATE);
    else if(act=="activate")throw runtime_error("Activation disabled for background isolation");
    else{
        RECT r{};GetWindowRect(h,&r);
        if(act=="maximize"){
            MONITORINFO mi{sizeof(mi)};
            check(GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mi),"Monitor unavailable");
            r=mi.rcWork;
        }else check(act=="move"||act=="resize","Unknown window action");
        bool mv=act=="move",sz=act=="resize";
        check(SetWindowPos(h,nullptr,mv?bounded(a,"x",-65535,65535):r.left,mv?bounded(a,"y",-65535,65535):r.top,
           sz?bounded(a,"width",1,32767):r.right-r.left,sz?bounded(a,"height",1,32767):r.bottom-r.top,
           SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_ASYNCWINDOWPOS|(mv?SWP_NOSIZE:sz?SWP_NOMOVE:0)),"Window change failed");
    }
    if(!bg::action.dispatched)bg::action.mark("window");
    return J{{"requested",act},{"reobserve",true}};
}
