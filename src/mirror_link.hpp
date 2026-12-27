#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <memory>
#include <string>
#include <vector>
#include <deque>
#include <thread>
#include <stdexcept>
namespace mirror {
inline HDESK primary=nullptr;
enum Mode { Hidden,Preview,Windowed,Pip };
inline const char* modeName(int m){return m==Windowed?"window":m==Pip?"pip":m==Preview?"preview":"hidden";}
inline int modeOf(const std::string& s){
    if(s=="hidden")return Hidden;if(s=="preview")return Preview;
    if(s=="window")return Windowed;if(s=="pip")return Pip;
    throw std::runtime_error("Invalid mirror mode");
}
// Binding-scoped, user-session IPC. The browser only receives the masked JPEG.
// No raw input from the web endpoint or from MCP is accepted by the takeover queue.
constexpr DWORD Capacity=1024*1024;
struct Page {
    volatile LONG mode,through,top,slot,manual,request,alive,minimized,renderer;
    volatile LONG viewersUntil;
    DWORD width,height,cursorX,cursorY,color,serial,bytes,rate,backend;
    ULONGLONG at;
    BYTE jpeg[Capacity];
};
struct Mapping {
    HANDLE map=nullptr,guard=nullptr;
    Page* p=nullptr;
    Mapping()=default;
    Mapping(const Mapping&)=delete;
    bool open(const std::wstring& name,bool create){
        map=create?CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Page),name.c_str()):
                   OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name.c_str());
        if(!map || (create&&GetLastError()==ERROR_ALREADY_EXISTS))return false;
        guard=CreateMutexW(nullptr,FALSE,(name+L".frame").c_str());
        p=(Page*)MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Page));
        return p&&guard;
    }
    bool lock(){auto v=WaitForSingleObject(guard,20);return v==WAIT_OBJECT_0||v==WAIT_ABANDONED;}
    void unlock(){ReleaseMutex(guard);}
    ~Mapping(){if(p)UnmapViewOfFile(p);if(map)CloseHandle(map);if(guard)CloseHandle(guard);}
};
inline void configure(Page& p,int mode,int slot,bool top,bool through){
    if(p.manual||p.request)throw std::runtime_error("Return control in the native window first");
    if(slot<0||slot>15)throw std::runtime_error("Invalid tile");
    InterlockedExchange(&p.slot,slot);InterlockedExchange(&p.through,through);
    InterlockedExchange(&p.top,top);InterlockedExchange(&p.mode,mode);
}
struct Shared;
struct Frame {
    std::shared_ptr<Shared> gpu;
    uint64_t fingerprint=0;
    std::vector<DWORD> pixels;
    int w=0,h=0,x=-1,y=-1;
    DWORD color=0x327bf5;
    uint64_t sequence=0;
};
struct Input {
    UINT msg; WPARAM wp;
    int x,y,w,h;
    ULONGLONG when;
};
struct Channel {
    Mapping link;
    std::wstring label;
    HDESK normal=nullptr;
    std::atomic<bool> finish{false},unavailable{false},paused{false};
    std::atomic<HWND> view{nullptr};
    std::atomic<uint64_t> fresh{0},presents{0},forwarded{0},rejected{0};
    std::shared_ptr<Frame> frame;
    const std::atomic<DWORD>* position=nullptr;
    const std::atomic<DWORD>* tint=nullptr;
    std::atomic<uint64_t> cursorDraws{0},gpuPresents{0},videoPresents{0};
    std::atomic<bool> cpuOnly{false},blocked{false};
    HANDLE inputReady=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ~Channel(){if(inputReady)CloseHandle(inputReady);}
    void wake(){SetEvent(inputReady);}
    std::mutex queueLock;
    std::deque<Input> queue;
    void push(Input i){
        std::lock_guard<std::mutex> g(queueLock);
        if(!link.p->manual||link.p->request!=1)return;
        if(i.msg==WM_MOUSEMOVE&&!queue.empty()&&queue.back().msg==WM_MOUSEMOVE)queue.back()=i;
        else if(queue.size()<256)queue.push_back(i);
        else {queue.clear();InterlockedExchange(&link.p->request,2);}
        wake();
    }
    bool showing()const{return link.p->mode>=Windowed&&!link.p->minimized;}
    bool subscribed()const{return LONG(DWORD(link.p->viewersUntil)-GetTickCount())>0 && link.p->viewersUntil!=0;}
    void repaint(){if(auto h=view.load())PostMessageW(h,WM_APP+108,0,0);}
};
void display(Channel& c);
}
