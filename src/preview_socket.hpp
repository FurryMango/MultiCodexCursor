#pragma once
namespace preview {
inline atomic<int> clients{0};
inline string wsAccept(string key){
    if(key.size()!=24||key.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+/=")!=string::npos)
        throw runtime_error("Invalid handshake");
    key+="258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    // RFC 6455 handshake via Windows CryptoAPI.
    BYTE digest[20]={};DWORD length=sizeof(digest);
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;
    bool ok=CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)&&
        CryptCreateHash(provider,CALG_SHA1,0,0,&hash)&&CryptHashData(hash,(BYTE*)key.data(),DWORD(key.size()),0)&&
        CryptGetHashParam(hash,HP_HASHVAL,digest,&length,0);
    if(hash)CryptDestroyHash(hash);if(provider)CryptReleaseContext(provider,0);
    char encoded[64]={};DWORD size=sizeof(encoded);
    if(!ok||!CryptBinaryToStringA(digest,length,CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,encoded,&size))
        throw runtime_error("Cannot perform handshake");
    return encoded;
}
inline bool writeAll(SOCKET s,const void* buffer,size_t length){
    for(size_t pos=0;pos<length;){
        int n=::send(s,(const char*)buffer+pos,int(length-pos),0);
        if(n<=0)return false;
        pos+=n;
    }
    return true;
}
inline bool packet(SOCKET s,const vector<BYTE>& bytes){
    size_t n=bytes.size();
    BYTE head[10]={0x82};int size=2;
    if(n<126)head[1]=BYTE(n);
    else{
        int count=n<=65535?2:8;
        head[1]=count==2?126:127;
        for(int i=count-1;i>=0;i--)head[size++]=BYTE(uint64_t(n)>>(8*i));
    }
    return writeAll(s,head,size)&&writeAll(s,bytes.data(),bytes.size());
}
inline void stream(SOCKET s,string header,shared_ptr<mirror::Mapping> link,HANDLE process){
    try{
        DWORD timeout=1000;setsockopt(s,SOL_SOCKET,SO_SNDTIMEO,(char*)&timeout,sizeof(timeout));
        if(!writeAll(s,header.data(),header.size()))throw runtime_error("Disconnected");
        auto& p=*link->p;DWORD previous=0;
        while(p.alive&&p.mode!=mirror::Hidden&&WaitForSingleObject(process,0)==WAIT_TIMEOUT){
            fd_set fds;FD_ZERO(&fds);FD_SET(s,&fds);timeval t{0,0};
            // The socket is output-only. End on client data, close or failure.
            if(select(0,&fds,nullptr,nullptr,&t)!=0)break;
            InterlockedExchange(&p.viewersUntil,LONG(GetTickCount()+600));
            vector<BYTE> bytes;bool changed=false;
            if(link->lock()){
                if(previous!=p.serial){
                    changed=true;previous=p.serial;
                    if(p.bytes<=mirror::Capacity&&GetTickCount64()-p.at<2000){
                        bytes.reserve(20+p.bytes);
                        for(auto v:{p.width,p.height,p.cursorX,p.cursorY,p.color})
                            for(int i=0;i<4;i++)bytes.push_back(BYTE(v>>(i*8)));
                        bytes.insert(bytes.end(),p.jpeg,p.jpeg+p.bytes);
                    }
                }
                link->unlock();
            }
            if(changed&&!packet(s,bytes))break;
            Sleep(110);
        }
    }catch(...){}
    CloseHandle(process);shutdown(s,SD_BOTH);closesocket(s);--clients;
}
inline void acceptSocket(SOCKET s,const string& binding,const string& protocol,const string& key){
    if(!local::valid(binding)||binding.size()!=32||clients>=32)throw runtime_error("Invalid stream");
    DWORD pid=0;for(auto& lane:local::live())if(lane.value("binding","")==binding&&lane.contains("mirror"))pid=lane.at("pid");
    auto link=make_shared<mirror::Mapping>();
    if(!pid||!link->open(local::eventName("mirror."+binding),false))throw runtime_error("Binding unavailable");
    string response="HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+wsAccept(key)+
        "\r\nSec-WebSocket-Protocol: "+protocol+"\r\n\r\n";
    auto process=OpenProcess(SYNCHRONIZE,FALSE,pid);
    if(!process)throw runtime_error("Server gone");
    ++clients;
    try{thread(stream,s,response,link,process).detach();}
    catch(...){CloseHandle(process);--clients;throw;}
}
}
