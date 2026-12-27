#pragma once
#include "guest.hpp"
// One desktop per isolated lane. The lane attaches before COM creates any HWND.
// No SwitchDesktop, input injection or window-station changes.
namespace workspace {
struct Desktop {
    HDESK original=nullptr,handle=nullptr;
    wstring name;
    HANDLE job=nullptr;
    string error;
    bool closing=false;
    guest::Profile browser;
    explicit Desktop(bool requested){
        if(!requested)return;
        original=GetThreadDesktop(GetCurrentThreadId());
        name=L"MCC-"+wide(local::token());
        handle=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
        if(!handle||!SetThreadDesktop(handle)){error="Unable to attach private desktop";return;}
        job=CreateJobObjectW(nullptr,nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!job||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&info,sizeof(info)))error="Desktop job unavailable";
    }
    bool closeJob(){
        if(job){
            TerminateJobObject(job,0);
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION stats{};
            for(int i=0;i<40;i++){
                if(QueryInformationJobObject(job,JobObjectBasicAccountingInformation,&stats,sizeof(stats),nullptr)&&!stats.ActiveProcesses)break;
                Sleep(50);
            }
            CloseHandle(job);job=nullptr;
        }
        return browser.cleanup();
    }
    ~Desktop(){
        closeJob();
        if(handle){SetThreadDesktop(original);CloseDesktop(handle);}
    }
    DWORD launch(string app,const J& options){
        check(handle && job && error.empty(),"Create an isolated lane first");
        wstring args;filesystem::path exe;
        if(app=="fixture"){exe=local::bin()/"MultiCodexCursor.exe";args=L" --fixture";}
        else if(app=="chrome" || app=="edge"){
            for(auto env:{L"ProgramFiles",L"ProgramFiles(x86)",L"LOCALAPPDATA"}){
                wchar_t p[32768]={};
                if(!GetEnvironmentVariableW(env,p,32768))continue;
                exe=filesystem::path(p)/(app=="edge"?L"Microsoft\\Edge\\Application\\msedge.exe":L"Google\\Chrome\\Application\\chrome.exe");
                if(filesystem::exists(exe))break;
            }
            args=browser.arguments(app,options);
        }else{
            auto apps=local::read("desktop-apps");
            check(local::valid(app)&&apps.contains(app),"Only explicitly enrolled desktop applications can start");
            exe=filesystem::path(wide(apps.at(app)));
            check(exe.is_absolute()&&exe.extension()==L".exe","Expected an enrolled exe");
        }
        check(filesystem::is_regular_file(exe),"Application not found");
        auto cmd=L"\""+exe.wstring()+L"\""+args;
        STARTUPINFOW si{sizeof(si)};si.lpDesktop=name.data();
        PROCESS_INFORMATION pi{};
        check(CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED|CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi),"Private process creation failed");
        bool ok=AssignProcessToJobObject(job,pi.hProcess)&&ResumeThread(pi.hThread)!=DWORD(-1);
        if(!ok)TerminateProcess(pi.hProcess,1);
        CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
        check(ok,"Job membership required");return pi.dwProcessId;
    }
    bool contains(HWND h){
        if(!handle)return true;
        struct Test{HWND target;bool found;} t{h,false};
        EnumDesktopWindows(handle,[](HWND h,LPARAM data)->BOOL{
            auto p=(Test*)data;if(h==p->target)p->found=true;return !p->found;
        },(LPARAM)&t);return t.found;
    }
};
inline thread_local Desktop* space=nullptr;
inline int fixture(){
    auto h=CreateWindowExW(0,L"Static",L"MCC private desktop",WS_OVERLAPPEDWINDOW|WS_VISIBLE,32,32,480,300,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!h)return 2;
    CreateWindowExW(WS_EX_CLIENTEDGE,L"Edit",L"",WS_VISIBLE|WS_CHILD|ES_AUTOHSCROLL,30,50,320,40,h,(HMENU)101,GetModuleHandleW(nullptr),nullptr);
    CreateWindowExW(0,L"Button",L"Toggle",WS_VISIBLE|WS_CHILD|BS_PUSHBUTTON,30,110,180,40,h,(HMENU)102,GetModuleHandleW(nullptr),nullptr);
    MSG m{};while(IsWindow(h)&&GetMessageW(&m,nullptr,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}
    return 0;
}
}
