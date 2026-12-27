#pragma once
namespace dom {
inline wstring pipeName(string id){
    if(!local::valid(id))throw runtime_error("Invalid tab");
    return L"\\\\.\\pipe\\MCC-DOM-"+wstring(id.begin(),id.end());
}
struct Channel {
    HANDLE h=INVALID_HANDLE_VALUE;
    ~Channel(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
};
inline bool transfer(HANDLE h,void* buffer,DWORD n,bool write){
    DWORD done=0;
    while(n){
        DWORD size=0;
        if(!(write?WriteFile(h,(char*)buffer+done,n,&size,nullptr):ReadFile(h,(char*)buffer+done,n,&size,nullptr))||!size)return false;
        n-=size;done+=size;
    }
    return true;
}
inline bool send(HANDLE h,const J& payload){
    auto s=payload.dump();DWORD n=DWORD(s.size());
    return n<=512*1024&&transfer(h,&n,4,true)&&transfer(h,s.data(),n,true);
}
inline J receive(HANDLE h){
    DWORD n=0;
    if(!transfer(h,&n,4,false)||!n||n>512*1024)throw runtime_error("DOM connection ended");
    string s(n,0);if(!transfer(h,s.data(),n,false))throw runtime_error("Incomplete DOM response");
    return J::parse(s);
}
inline int host(){
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE),out=GetStdHandle(STD_OUTPUT_HANDLE);
    string id=local::token(),path="tabs/"+id;
    try{
        auto init=receive(in);
        string agent=init.at("agent_id");
        if(!local::valid(agent))return 1;
        auto origin=init.value("origin","");
        if(origin.size()>512||!(origin.rfind("https://",0)==0||origin.rfind("http://",0)==0))return 1;
        Channel server;
        server.h=CreateNamedPipeW(pipeName(id).c_str(),PIPE_ACCESS_DUPLEX|FILE_FLAG_FIRST_PIPE_INSTANCE,
            PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_NOWAIT|PIPE_REJECT_REMOTE_CLIENTS,1,65536,65536,200,nullptr);
        if(server.h==INVALID_HANDLE_VALUE)return 2;
        local::save(path,{{"tab",id},{"agent_id",agent},{"pid",GetCurrentProcessId()},{"origin",origin}});
        send(out,{{"ready",true},{"tab",id}});
        for(;;){
            DWORD n=0;if(!PeekNamedPipe(in,nullptr,0,nullptr,&n,nullptr)||n)break;
            if(!ConnectNamedPipe(server.h,nullptr)&&GetLastError()!=ERROR_PIPE_CONNECTED){Sleep(40);continue;}
            DWORD mode=PIPE_WAIT;SetNamedPipeHandleState(server.h,&mode,nullptr,nullptr);
            try{
                auto req=receive(server.h);
                if(req.value("agent_id","")==agent&&send(out,req))send(server.h,receive(in));
                else send(server.h,{{"error","Lane mismatch"}});
                FlushFileBuffers(server.h);
            }catch(...){break;}
            DisconnectNamedPipe(server.h);mode=PIPE_NOWAIT;SetNamedPipeHandleState(server.h,&mode,nullptr,nullptr);
        }
    }catch(...){}
    local::remove(path);return 0;
}
#ifndef MCC_PANEL
inline J tabs(){
    J a=J::array();error_code ec;
    for(auto& e:filesystem::directory_iterator(local::root()/"tabs",ec))if(e.path().extension()==".json"){
        string p="tabs/"+e.path().stem().string();auto r=local::read(p);
        if(!local::alive(r.value("pid",0ul))){local::remove(p);continue;}
        if(r.value("agent_id","")==*currentId)a.push_back(r);
    }
    return a;
}
inline J execute(J a){
    string id=a.at("tab");auto pipe=pipeName(id);
    auto info=local::read("tabs/"+id);
    check(info.value("agent_id","")==*currentId,"Tab not granted to this agent");
    a["agent_id"]=*currentId;
    Channel c;c.h=CreateFileW(pipe.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,nullptr);
    check(c.h!=INVALID_HANDLE_VALUE,"Tab busy or revoked");
    ULONG pid=0;check(GetNamedPipeServerProcessId(c.h,&pid)&&pid==info.at("pid"),"Tab host changed");
    check(!session::paused(),"Agent paused");session::checkRun();
    if(a.at("action")=="click"||a.at("action")=="fill")bg::action.mark("extension");
    check(send(c.h,a),"Tab disconnected; inspect before retry");
    auto deadline=GetTickCount64()+16000;
    for(;;){
        DWORD bytes=0;
        check(PeekNamedPipe(c.h,nullptr,0,nullptr,&bytes,nullptr)&&GetTickCount64()<deadline,"No tab receipt; inspect before retry");
        if(bytes>=4)break;
        session::checkRun();check(!session::paused(),"Paused");Sleep(25);
    }
    auto r=receive(c.h);
    check(!r.contains("error"),r.value("error","Tab error").c_str());
    bg::action.verified=r.value("verified",false);return r;
}
#endif
}
