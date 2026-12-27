#define UNICODE
#define NOMINMAX
#define MCC_PANEL
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <wincrypt.h>
#include <psapi.h>
#include <nlohmann/json.hpp>
#include <iostream>
#include <thread>
using namespace std;
using J=nlohmann::json;
#include "local.hpp"
#include "appearance.hpp"
#include "browser.hpp"
#include "mirror_link.hpp"
#include "preview_socket.hpp"
namespace {
HANDLE panicEvent,openEvent,shortcutReady=nullptr;
string host,secret;
bool registered=false,panicKey=false,diagnostic=false;
char letter='C';
void require(bool ok){if(!ok)throw runtime_error("Invalid request");}
void hotkey(char c){
    require(c>='A'&&c<='Z'&&c!='X');
    if(registered&&c==letter)return;
    static int slot=100;
    int next=slot==100?101:100;
    if(RegisterHotKey(nullptr,next,MOD_CONTROL|MOD_SHIFT|MOD_ALT|MOD_NOREPEAT,c)){
        if(registered)UnregisterHotKey(nullptr,slot);slot=next;letter=c;registered=true;
        if(!shortcutReady)shortcutReady=CreateEventW(nullptr,TRUE,TRUE,local::eventName("shortcut").c_str());
    }else throw runtime_error("Hotkey in use");
}
void open(){
    auto url="http://"+host+"/#"+secret;
    ShellExecuteW(nullptr,L"open",wstring(url.begin(),url.end()).c_str(),nullptr,nullptr,SW_SHOWNORMAL);
}
J resources(const J& agents){
    set<DWORD> pids={GetCurrentProcessId()};
    for(auto& a:agents)pids.insert(a.at("pid").get<DWORD>());
    static map<DWORD,uint64_t> old;
    static auto then=GetTickCount64();
    auto now=GetTickCount64();
    uint64_t mem=0,delta=0;
    map<DWORD,uint64_t> current;
    for(auto pid:pids){
        auto h=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);if(!h)continue;
        PROCESS_MEMORY_COUNTERS stats{sizeof(stats)};
        if(GetProcessMemoryInfo(h,&stats,sizeof(stats)))mem+=stats.WorkingSetSize;
        FILETIME a,b,k,u;
        if(GetProcessTimes(h,&a,&b,&k,&u)){
            auto ticks=[](FILETIME f){return (uint64_t(f.dwHighDateTime)<<32)+f.dwLowDateTime;};
            auto x=ticks(k)+ticks(u);current[pid]=x;
            if(old.count(pid)&&old[pid]<x)delta+=x-old[pid];
        }
        CloseHandle(h);
    }
    double cpu=delta/100./max<ULONGLONG>(now-then,1)/max(1u,thread::hardware_concurrency());
    old=move(current);then=now;
    return {{"cpu",cpu},{"memory",mem/1048576.},{"processes",pids.size()}};
}
J snapshot(){
    auto a=local::live(),logs=local::log();
    if(logs.size()>100)logs.erase(logs.begin(),logs.end()-100);
    return {{"agents",a},{"resources",resources(a)},{"settings",local::settings()},{"profiles",local::read("profiles")},
        {"operations",logs},{"templates",local::read("workflows")},{"appearance",appearance::current()},
        {"hotkey",string(1,letter)},{"registered",registered},{"panicKey",panicKey},
        {"paused",WaitForSingleObject(panicEvent,0)==WAIT_OBJECT_0},{"version","2.0.0-mirror.2"}};
}
J update(const J& j){
    string op=j.at("op");
    if(op=="panic"){if(j.at("value").get<bool>())SetEvent(panicEvent);else ResetEvent(panicEvent);return true;}
    local::Lock lock;
    string id=j.value("id","");
    if(op=="control"||op=="grant"||op=="mirror"){
        require(local::valid(id));
        J a;for(auto& v:local::live())if(v.at("id")==id)a=v;
        require(!a.empty()&&a.at("binding")==j.at("binding")&&a["binding"]!="");
        if(op=="mirror"){
            require(a.contains("mirror")&&a.value("desktop",false));
            mirror::Mapping map;
            require(map.open(local::eventName("mirror."+a.at("binding").get<string>()),false)&&map.p->alive);
            auto& p=*map.p;
            int mode=mirror::modeOf(j.at("mode"));
            mirror::configure(p,mode,j.value("slot",int(p.slot)),j.value("topmost",mode==mirror::Pip),j.value("click_through",false));
        }else if(op=="control"){
            int n=j.at("value");require(n>=0&&n<=3);
            auto event=OpenEventW(EVENT_MODIFY_STATE,FALSE,local::eventName(id+"-"+to_string(n)).c_str());
            require(event!=nullptr);bool ok=SetEvent(event);CloseHandle(event);require(ok);
        }else{
            auto g=local::read("grants");bool once=j.at("once");
            g[id]={{"binding",a.at("binding")},{"once",once},{"until",local::now()+60000},{"tool",j.value("tool","*")}};
            local::save("grants",g);
        }
        return true;
    }
    auto cfg=local::settings();
    if(op=="hotkey"){
        string s=j.at("value");require(s.size()==1);hotkey(s[0]);cfg["hotkey"]=s;
    }else if(op=="agent"||op=="app"){
        auto v=j.at("value");auto permission=v.value("access","allow");
        require(permission=="allow"||permission=="deny"||permission=="observe"||permission=="approve");
        if(op=="agent"){
            require(local::valid(id));
            auto speed=v.value("speed","smooth");require(speed=="fast"||speed=="smooth"||speed=="instant");
            string rgb=v.value("color","0063de");require(rgb.size()==6&&rgb.find_first_not_of("0123456789abcdefABCDEF")==string::npos);
            cfg["agents"][id]={{"speed",speed},{"color",rgb},{"access",permission},
                {"max_steps",clamp(v.value("max_steps",64),1,64)},{"idle_seconds",clamp(v.value("idle_seconds",0),0,86400)}};
        }else{
            require(id.size()<=180&&!id.empty()&&id.find_first_of("/\\:")==string::npos);
            auto masks=v.value("masks",J::array());require(masks.is_array()&&masks.size()<=64);
            for(auto& r:masks){
                require(r.is_array()&&r.size()==4&&r[2]>0&&r[3]>0);
                for(auto& c:r)require(c.is_number_integer()&&c>=0&&c<=65535);
            }
            cfg["apps"][id]=permission;cfg["masks"][id]=masks;
        }
    }else if(op=="profiles"){
        auto profiles=local::read("profiles");
        if(j.contains("import")){
            auto incoming=j.at("import");require(incoming.is_object()&&incoming.size()<=512);
            for(auto& [key,profile]:incoming.items()){
                require(local::valid(key)&&profile.at("app").is_string()&&profile.at("class").is_string()&&profile.at("version").is_string());
                auto mode=profile.value("preferred","auto");
                require(mode=="auto"||mode=="background"||mode=="accessibility");
                auto routes=profile.at("routes");require(routes.is_object());
                for(auto& group:routes)for(auto& entry:group){
                    require(entry.is_object());for(auto& count:entry)require(count.is_number_integer()&&count>=0);
                }
                profiles[key]={{"app",profile["app"]},{"version",profile["version"]},{"class",profile["class"]},{"routes",routes},{"preferred",mode}};
            }
        }else if(j.at("value")=="reset")profiles.erase(id);
        else{
            auto v=j.at("value");require(profiles.contains(id)&&(v=="auto"||v=="background"||v=="accessibility"));profiles[id]["preferred"]=v;
        }
        local::save("profiles",profiles);return true;
    }else if(op=="template"){
        auto all=local::read("workflows");require(all.contains(id));
        if(j["value"].is_null())all.erase(id);
        else{
            auto list=j.at("value");require(list.is_array()&&!list.empty()&&list.size()<=64);
            for(auto& step:list){
                require(step.at("action").is_string()&&step.at("action")!="if");
                for(auto k:{"text","value","expected_value","qq_chat"})if(step.contains(k)&&step.at(k)!=""){
                    auto v=step.at(k).get<string>();require(v.size()>3&&v[0]=='$'&&v[1]=='{'&&v.back()=='}');
                }
            }
            all[id]["steps"]=list;
        }
        local::save("workflows",all);return true;
    }else if(op=="approve_send"||op=="sync"){cfg[op]=j.at("value").get<bool>();}
    else throw runtime_error("Unknown command");
    local::save("settings",cfg);return true;
}
string response(SOCKET s){
    string request;char buffer[8192];size_t end;
    while((end=request.find("\r\n\r\n"))==string::npos){
        int n=recv(s,buffer,sizeof(buffer),0);require(n>0&&request.size()<16384);request.append(buffer,n);
    }
    istringstream lines(request.substr(0,end));string line,method,path,proto;
    getline(lines,line);istringstream first(line);first>>method>>path>>proto;
    map<string,string> headers;
    while(getline(lines,line)){
        auto i=line.find(':');require(i!=string::npos);auto key=line.substr(0,i);
        for(auto& c:key)c=char(tolower((unsigned char)c));
        string value=line.substr(i+1);if(!value.empty()&&value.back()=='\r')value.pop_back();
        while(value.size()&&value[0]==' ')value.erase(0,1);
        require(!headers.count(key));headers[key]=value;
    }
    require(headers["host"]==host&&(!headers.count("origin")||headers["origin"]=="http://"+host)&&!headers.count("transfer-encoding"));
    if(method=="GET"&&path.rfind("/preview/",0)==0){
        require(headers["origin"]=="http://"+host&&headers["upgrade"]=="websocket"&&
                headers["sec-websocket-version"]=="13"&&headers["sec-websocket-protocol"]=="mcc-"+secret);
        preview::acceptSocket(s,path.substr(9),"mcc-"+secret,headers.at("sec-websocket-key"));
        return {};
    }
    string type="application/json",body;
    if(method=="GET"&&(path=="/"||path=="/app.js"||path=="/style.css")){
        type=path=="/"?"text/html":path=="/app.js"?"text/javascript":"text/css";
        auto dir=local::bin()/"panel";if(!filesystem::exists(dir))dir=local::bin().parent_path()/"panel";
        ifstream f(dir/(path=="/"?"index.html":path.substr(1)),ios::binary);require(bool(f));body.assign(istreambuf_iterator<char>(f),{});
    }else{
        require(headers["x-mcc"]==secret);
        if(method=="GET"&&path=="/state")body=snapshot().dump();
        else{
            require(method=="POST"&&path=="/action"&&headers["content-type"]=="application/json");
            auto length=stoul(headers.at("content-length"));require(length<=512*1024);
            string data=request.substr(end+4);
            while(data.size()<length){int n=recv(s,buffer,sizeof(buffer),0);require(n>0);data.append(buffer,n);}
            require(data.size()==length);body=update(J::parse(data)).dump();
        }
    }
    return "HTTP/1.1 200 OK\r\nConnection: close\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\nX-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'none'; connect-src 'self' ws://"+host+"; style-src 'self' 'unsafe-inline'; script-src 'self'; img-src 'self' data:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\nContent-Type: "+type+"; charset=utf-8\r\nContent-Length: "+to_string(body.size())+"\r\n\r\n"+body;
}
void serve(SOCKET listener){
    for(;;){
        SOCKET client=accept(listener,nullptr,nullptr);if(client==INVALID_SOCKET)break;
        DWORD t=300;setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,(char*)&t,sizeof(t));setsockopt(client,SOL_SOCKET,SO_SNDTIMEO,(char*)&t,sizeof(t));
        string data;
        try{data=response(client);}catch(...){data="HTTP/1.1 403 Forbidden\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";}
        if(data.empty())return; // handed off to the authenticated preview writer
        for(size_t pos=0;pos<data.size();){
            int n=send(client,data.data()+pos,int(data.size()-pos),0);if(n<=0)break;pos+=n;
        }
        shutdown(client,SD_BOTH);closesocket(client);break;
    }
}
}
int main(int argc,char** argv){
    if(argc>1&&string(argv[1]).rfind("chrome-extension://",0)==0)return dom::host();
    string arg=argc>1?argv[1]:"";
    if(arg=="--exit"){
        auto event=OpenEventW(EVENT_MODIFY_STATE,FALSE,local::eventName("exit").c_str());
        if(event){SetEvent(event);CloseHandle(event);}return 0;
    }
    if(arg=="--status"){
        for(string name:{"open","shortcut","panicKey"}){
            auto h=OpenEventW(SYNCHRONIZE,FALSE,local::eventName(name).c_str());
            cout<<name<<"="<<(h?"ready":"unavailable")<<endl;
            if(h)CloseHandle(h);
        }
        return 0;
    }
    diagnostic=arg=="--test"&&GetEnvironmentVariableW(L"MCC_HOME",nullptr,0);
    openEvent=CreateEventW(nullptr,FALSE,FALSE,local::eventName("open").c_str());
    if(!openEvent)return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS){if(arg=="--open")SetEvent(openEvent);return 0;}
    panicEvent=CreateEventW(nullptr,TRUE,FALSE,diagnostic?local::eventName("test-pause").c_str():L"Local\\MultiCodexCursor.Pause.v1");
    WSADATA wsa{};if(WSAStartup(MAKEWORD(2,2),&wsa))return 1;
    SOCKET server=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    BOOL yes=TRUE;setsockopt(server,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char*)&yes,sizeof(yes));
    sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);int n=sizeof(address);
    if(bind(server,(sockaddr*)&address,n)||getsockname(server,(sockaddr*)&address,&n)||listen(server,16))return 2;
    host="127.0.0.1:"+to_string(ntohs(address.sin_port));secret=local::token();
    if(diagnostic)cout<<"http://"<<host<<"/#"<<secret<<endl;
    else{
        try{hotkey(local::settings().value("hotkey","C").at(0));}catch(...){}
        panicKey=RegisterHotKey(nullptr,2,MOD_ALT|MOD_SHIFT|MOD_CONTROL|MOD_NOREPEAT,'X');
        if(panicKey)CreateEventW(nullptr,TRUE,TRUE,local::eventName("panicKey").c_str());
    }
    auto quit=CreateEventW(nullptr,FALSE,FALSE,local::eventName("exit").c_str());
    if(arg=="--open")open();
    MSG msg{};
    for(;;){
        if(WaitForSingleObject(quit,0)==WAIT_OBJECT_0)break;
        if(WaitForSingleObject(openEvent,0)==WAIT_OBJECT_0)open();
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_HOTKEY){if(msg.wParam==2)SetEvent(panicEvent);else open();}
            if(msg.message==WM_QUIT)return 0;
        }
        fd_set readSet;FD_ZERO(&readSet);FD_SET(server,&readSet);timeval wait{0,50000};
        if(select(0,&readSet,nullptr,nullptr,&wait)>0)serve(server);
    }
}
