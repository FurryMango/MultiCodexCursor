#pragma once
#include <fstream>
#include <filesystem>
#include <random>
#include <sstream>
#include <mutex>
#include <chrono>
#include <algorithm>
#include <vector>
#include <set>
#include <map>
#include <versionhelpers.h>
namespace local {
namespace fs=std::filesystem;
inline fs::path bin(){
    wchar_t exe[32768]={};GetModuleFileNameW(nullptr,exe,32768);
    return fs::path(exe).parent_path();
}
inline fs::path root(){
    static fs::path p=[]{
        wchar_t name[32768]={};
        if(GetEnvironmentVariableW(L"MCC_HOME",name,32768))return fs::path(name);
        if(!GetEnvironmentVariableW(L"LOCALAPPDATA",name,32768))throw runtime_error("LOCALAPPDATA missing");
        return fs::path(name)/"MultiCodexCursor";
    }();return p;
}
inline string token(){
    unsigned char data[16];
    HCRYPTPROV key=0;
    if(!CryptAcquireContextW(&key,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))throw runtime_error("RNG unavailable");
    bool ok=CryptGenRandom(key,16,data);CryptReleaseContext(key,0);
    if(!ok)throw runtime_error("RNG failure");
    string s;for(auto c:data){s+="0123456789abcdef"[c>>4];s+="0123456789abcdef"[c&15];}return s;
}
inline bool valid(const string& s){return !s.empty()&&s.size()<=96&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==string::npos;}
inline long long now(){return chrono::duration_cast<chrono::milliseconds>(chrono::system_clock::now().time_since_epoch()).count();}
struct Lock {
    HANDLE h=CreateMutexW(nullptr,FALSE,L"Local\\MCC.Settings.v2");
    Lock(){auto x=WaitForSingleObject(h,4000);if(x!=WAIT_OBJECT_0&&x!=WAIT_ABANDONED){if(h)CloseHandle(h);throw runtime_error("Store busy");}}
    ~Lock(){ReleaseMutex(h);CloseHandle(h);}
};
inline J read(const string& k,J fallback=J::object()){
    auto path=root()/(k+".json");
    for(int i=0;i<4;i++){
        ifstream f(path,ios::binary);
        if(f)return J::parse(f);
        if(!fs::exists(path))return fallback;
        Sleep(2);
    }
    throw runtime_error("Local state unavailable");
}
inline void save(const string& k,const J& j){
    auto path=root()/(k+".json");
    fs::create_directories(path.parent_path());
    auto temp=path.wstring()+L"."+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(GetCurrentThreadId())+L".tmp";
    {ofstream f(fs::path(temp),ios::binary);f<<j.dump(-1,' ',false,J::error_handler_t::replace);f.close();if(!f)throw runtime_error("Local state write failed");}
    for(int i=0;i<12;i++){
        if(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return;
        Sleep(3);
    }
    DeleteFileW(temp.c_str());throw runtime_error("Cannot replace local state");
}
inline void remove(const string& k){DeleteFileW((root()/(k+".json")).c_str());}
inline bool alive(DWORD pid){
    auto h=OpenProcess(SYNCHRONIZE,FALSE,pid);if(!h)return GetLastError()==ERROR_ACCESS_DENIED;
    bool result=WaitForSingleObject(h,0)==WAIT_TIMEOUT;CloseHandle(h);return result;
}
inline J live(){
    J out=J::array();error_code ec;
    for(auto& e:fs::directory_iterator(root()/"live",ec))if(e.path().extension()==".json"){
        auto name="live/"+e.path().stem().string();
        try{auto j=read(name);if(j.empty())continue;if(alive(j.at("pid")))out.push_back(j);else remove(name);}catch(...){}
    }
    return out;
}
inline string group(){return to_string(hash<wstring>{}(root().wstring()));}
inline wstring eventName(string name){
    string s="Local\\MCC."+group()+"."+name;
    return wstring(s.begin(),s.end());
}
inline void panel(bool open=false){
    if(!open && (GetEnvironmentVariableW(L"MCC_NO_PANEL",nullptr,0)||GetEnvironmentVariableW(L"MCC_HOME",nullptr,0)))return;
    auto signal=OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName("open").c_str());
    if(signal){if(open)SetEvent(signal);CloseHandle(signal);return;}
    auto exe=bin()/L"MCCPanel.exe";if(!fs::exists(exe))return;
    auto cmd=L"\""+exe.wstring()+L"\""+(open?L" --open":L"");
    STARTUPINFOW si{sizeof(si)};si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;
    PROCESS_INFORMATION pi{};
    if(CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_NEW_PROCESS_GROUP,nullptr,nullptr,&si,&pi)){
        CloseHandle(pi.hProcess);CloseHandle(pi.hThread);
    }
}
inline J settings(){return read("settings");}
inline J masks(const string& app){
    J list=settings().value("masks",J::object()).value(app,J::array());
    if(!list.is_array()||list.size()>64)throw runtime_error("Invalid privacy masks");
    for(auto& rect:list){
        if(!rect.is_array()||rect.size()!=4)throw runtime_error("Expected x y width height");
        for(auto& v:rect)if(!v.is_number_integer()||v<0||v>65535)throw runtime_error("Invalid mask coordinate");
    }
    return list;
}
inline string account(string id){return to_string(GetCurrentProcessId())+"-"+id;}
inline J log(){
    auto a=read("operations",J::array());
    for(auto& r:a)if(r["status"]=="running"&&!alive(r.value("pid",0ul)))r["status"]="uncertain";
    return a;
}
inline void put(J row,bool initial=false){
    Lock l;auto a=log();
    for(auto& r:a)if(r["id"]==row["id"]){r=row;save("operations",a);return;}
    if(initial&&row.contains("request"))for(auto& r:a)
        if(r.value("request","")==row.at("request"))throw runtime_error("Duplicate request: inspect receipts first");
    while(a.size()>=512){
        auto it=find_if(a.begin(),a.end(),[](auto& r){return r["status"]!="running";});
        if(it==a.end())throw runtime_error("Journal busy");
        a.erase(it);
    }
    a.push_back(row);save("operations",a);
}
}
