#pragma once
#include "mirror_surface.hpp"
namespace mirror {
// Capture and input both run on the private desktop. The foreground UI thread
// has no target HWND and can only send data while its own view is in control.
struct Receiver {
    HWND down=nullptr,focus=nullptr;
    POINT last{};
    UINT up=0;
    bool handled=false;
    void release(){
        if(down&&IsWindow(down))PostMessageW(down,up,0,MAKELPARAM(last.x,last.y));
        down=focus=nullptr;handled=false;
    }
    // Use only the bound renderer's hit test. Validate its current role, state
    // and bounds. The desktop at this point may show a completely different app.
    bool rendererButton(int x,int y){
        POINT pt{x,y};
        if(!ClientToScreen(target.h,&pt))return false;
        struct Hit{POINT pt;HWND hwnd=nullptr;unsigned matches=0;} hit{pt};
        EnumChildWindows(target.h,[](HWND h,LPARAM data)->BOOL{
            auto& point=*(Hit*)data;
            RECT r{};
            if(bg::cls(h,L"Chrome_RenderWidgetHostHWND")&&IsWindowVisible(h)&&
               GetWindowRect(h,&r)&&PtInRect(&r,point.pt)){point.hwnd=h;++point.matches;}
            return TRUE;
        },LPARAM(&hit));
        if(hit.matches!=1||!focus::owned(hit.hwnd))return false;
        ComPtr<IAccessible> item;
        if(FAILED(AccessibleObjectFromWindow(hit.hwnd,OBJID_CLIENT,IID_IAccessible,
             (void**)item.GetAddressOf()))||!item)return false;
        qqdraft::Variant self;self.v.vt=VT_I4;self.v.lVal=CHILDID_SELF;
        for(int i=0;i<12;i++){
            qqdraft::Variant role,state,child;
            if(FAILED(item->get_accRole(self.v,&role.v))||role.v.vt!=VT_I4)return false;
            if(role.v.lVal==ROLE_SYSTEM_PUSHBUTTON){
                LONG l=0,t=0,w=0,h=0;
                check(item->get_accState(self.v,&state.v)==S_OK&&state.v.vt==VT_I4&&
                      !(state.v.lVal&(STATE_SYSTEM_PROTECTED|STATE_SYSTEM_UNAVAILABLE|STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_OFFSCREEN))&&
                      item->accLocation(&l,&t,&w,&h,self.v)==S_OK&&pt.x>=l&&pt.y>=t&&pt.x<l+w&&pt.y<t+h&&
                      GetAncestor(hit.hwnd,GA_ROOT)==target.h&&focus::owned(hit.hwnd),"Changed renderer target");
                check(item->accDoDefaultAction(self.v)==S_OK,"Manual action uncertain");
                return true;
            }
            if(item->accHitTest(pt.x,pt.y,&child.v)!=S_OK||child.v.vt!=VT_DISPATCH||!child.v.pdispVal)return false;
            ComPtr<IAccessible> next;
            if(FAILED(child.v.pdispVal->QueryInterface(IID_PPV_ARGS(&next)))||!next||next.Get()==item.Get())return false;
            item.Swap(next);
        }
        return false;
    }
    bool webButton(int x,int y){
        if(rendererButton(x,y))return true;
        // On Chromium, use the renderer's unique accessible button where possible.
        // Never look up a point on the user's desktop or retry an ambiguous invoke.
        Elements tree;tree.scan(false,240);
        if(tree.limited)return false;
        int found=-1;
        for(auto& node:tree.flat){
            if(node["control_type_id"]!=UIA_ButtonControlTypeId||node["enabled"]!=true||node["password"]!=false)continue;
            auto& r=node.at("rect");int l=r[0],t=r[1],w=r[2],h=r[3];
            if(x>=l&&y>=t&&x<l+w&&y<t+h){if(found>=0)return false;found=node.at("element_id");}
        }
        if(found<0)return false;
        auto e=tree.nodes.at(found);
        check(!privateNode(e.Get()),"Private button");
        auto native=adapters::accessible(e.Get(),ROLE_SYSTEM_PUSHBUTTON);
        qqdraft::Variant self;self.v.vt=VT_I4;self.v.lVal=CHILDID_SELF;
        auto label=qqdraft::prop(e.Get(),true);BSTR confirm=nullptr;
        check(native&& !label.empty()&&native->get_accName(self.v,&confirm)==S_OK&&
            utf8(confirm,4096)==label&&qqdraft::prop(e.Get(),true)==label,"Button changed");
        check(native->accDoDefaultAction(self.v)==S_OK,"Manual button action uncertain");return true;
    }
    void handle(const Input& i,const J& masks,bool web){
        check(i.w==target.width&&i.h==target.height&&(GetTickCount64()-i.when<1000||(handled&&i.msg==WM_LBUTTONUP))&&
            !session::stopped()&&IsWindowEnabled(target.h)&&!IsIconic(target.h),"Stale user input");
        if(i.msg==WM_CHAR||i.msg==WM_KEYDOWN||i.msg==WM_KEYUP){
            GUITHREADINFO gt{sizeof(gt)};
            HWND dest=focus;
            if(GetGUIThreadInfo(target.tid,&gt)&&gt.hwndFocus&&GetAncestor(gt.hwndFocus,GA_ROOT)==target.h&&gt.hwndFocus!=target.h)dest=gt.hwndFocus;
            check(dest&&GetAncestor(dest,GA_ROOT)==target.h&&inspect(dest).pid==target.pid,"Click an editor first");
            wchar_t cls[128]={};GetClassNameW(dest,cls,128);
            check(_wcsicmp(cls,L"Edit")||!(GetWindowLongW(dest,GWL_STYLE)&ES_PASSWORD),"Private control");
            // Keyboard events originate exclusively at the focused mirror.
            check(PostMessageW(dest,i.msg,i.wp,i.msg==WM_KEYUP?0xc0000001:1),"User key declined");return;
        }
        for(auto& r:masks){
            int x=r[0],y=r[1],w=r[2],h=r[3];
            if(i.x>=x&&i.y>=y&&i.x<x+w&&i.y<y+h){
                check(i.msg==WM_MOUSEMOVE&&!down,"Masked field");
                return;
            }
        }
        auto [h,l,sx,sy]=locate(i.x,i.y);
        POINT pt{sx,sy};
        if(i.msg==WM_MOUSEWHEEL||i.msg==WM_MOUSEHWHEEL)l=MAKELPARAM(sx,sy);
        else if(down){
            check(GetAncestor(down,GA_ROOT)==target.h&&inspect(down).pid==target.pid&&ScreenToClient(down,&pt),"Control changed");
            h=down;l=MAKELPARAM(pt.x,pt.y);
        }
        last={short(LOWORD(l)),short(HIWORD(l))};
        if(i.msg==WM_LBUTTONDOWN||i.msg==WM_RBUTTONDOWN){
            focus=h;
            if(web&&i.msg==WM_LBUTTONDOWN&&webButton(i.x,i.y)){handled=true;return;}
            down=h;up=i.msg==WM_LBUTTONDOWN?WM_LBUTTONUP:WM_RBUTTONUP;
        }else if(i.msg==WM_LBUTTONUP||i.msg==WM_RBUTTONUP){
            if(handled){handled=false;return;}
            check(down&&i.msg==up,"No matching user press");down=nullptr;
        }
        check(PostMessageW(h,i.msg,i.wp,l),"User input declined");
    }
};
inline vector<BYTE> thumbnail(const Frame& f){
    using namespace Gdiplus;
    static GdiSession graphics;
    int w=min(f.w,740),h=max(1,int(double(w)*f.h/f.w));
    if(h>640){h=640;w=max(1,int(double(h)*f.w/f.h));}
    Bitmap src(f.w,f.h,f.w*4,PixelFormat32bppRGB,(BYTE*)f.pixels.data()),scaled(w,h,PixelFormat24bppRGB);
    {Graphics g(&scaled);g.SetInterpolationMode(InterpolationModeBilinear);
     check(g.DrawImage(&src,0,0,w,h)==Ok,"Cannot scale frame");}
    ComPtr<IStream> stream;check(SUCCEEDED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)),"Preview allocation");
    const CLSID jpeg={0x557cf401,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    check(scaled.Save(stream.Get(),&jpeg,nullptr)==Ok,"JPEG");
    STATSTG st{};check(SUCCEEDED(stream->Stat(&st,STATFLAG_NONAME))&&st.cbSize.QuadPart<=Capacity,"Thumbnail limit");
    vector<BYTE> bytes(st.cbSize.LowPart);ULONG n=0;
    check(SUCCEEDED(stream->Seek({},STREAM_SEEK_SET,nullptr))&&SUCCEEDED(stream->Read(bytes.data(),DWORD(bytes.size()),&n))&&n==bytes.size(),"JPEG data");
    return bytes;
}
struct Stream {
    Channel ui;
    Window source;
    session::State& owner;
    string app;
    bool web;
    thread viewer,worker,controller,inspector;
    atomic<bool> inspecting{false},refreshMasks{false},auditError{false};
    struct Proof{
        Window window;
        uint64_t revision=0,at=0;
        bool empty=false;
    };
    shared_ptr<Proof> proof;
    uint64_t revision()const{return owner.layoutRevision.load()+audit->changes.load();}
    void privacyLoop(){
        // Only a fresh negative result can skip a scan. Never reuse secret field
        // coordinates. Store no text, names, roles, or accessibility interfaces.
        while(!ui.finish){
            if(!inspecting||!refreshMasks){WaitForSingleObject(audit->ui,35);continue;}
            try{
                auto item=make_shared<Proof>();item->revision=revision();
                target=inspect(source.h);item->window=target;
                ++maskScans;
                item->empty=passwordMasks()==local::masks(app);
                item->at=GetTickCount64();
                if(item->revision==revision()&&target.key()==inspect(source.h).key()){
                    atomic_store(&proof,item);auditError=false;
                }
            }catch(...){atomic_store(&proof,shared_ptr<Proof>{});auditError=true;}
            WaitForSingleObject(audit->ui,cadence>=93?120:38);
        }
    }
    atomic<uint64_t> changedFrames{0},maskScans{0},maskHits{0},readbacks{0},gpuFailures{0},inputTicks{0};
    atomic<unsigned> cadence{0};
    atomic<bool> allowInput{false},gpuActive{false},subscribedMasks{false};
    mutex maskLock;
    shared_ptr<session::Signals> audit=make_shared<session::Signals>();
    uint64_t validated=0;
    Window checkedWindow{};
    void privateThread(int role){
        if(!SetThreadDesktop(owner.desktop)){ui.unavailable=true;return;}
        auto hr=RoInitialize(RO_INIT_MULTITHREADED);
        {
            session::State state;state.desktop=owner.desktop;state.frame=owner.frame.load();state.watched=source;
            if(!role)state.signals=audit;
            focus::Config policy;focus::lane=&policy;
            if(web)bg::policy.profile="chromium";
            session::ctx=&state;target=source;Runtime rt;runtime=&rt;currentId=&owner.id;
            try{if(role==2)privacyLoop();else if(role==1)controls();else loop();}
            catch(...){ui.unavailable=true;if(role==1)giveBack(true);else if(!role)clearFrame();else auditError=true;}
            rt.release();runtime=nullptr;session::ctx=nullptr;currentId=nullptr;focus::lane=nullptr;
        }
        if(SUCCEEDED(hr))RoUninitialize();
    }
    Receiver input;
    atomic<unsigned> fps{0},backend{0};
    atomic<uint64_t> samples{0},errors{0};
    bool forcePrint=false;
    J masks=J::array();
    Stream(const string& key,const string& exe,int mode,int slot,bool print):source(target),owner(*session::ctx),app(exe),
        web(bg::policy.web()),forcePrint(print){
        check(owner.desktop&&primary&&owner.frame&&workspace::space->contains(target.h),"Private desktop required");
        ui.label=wide(owner.id+"   /   "+app);ui.normal=primary;
        check(ui.link.open(local::eventName("mirror."+key),true),"Cannot allocate mirror channel");
        auto& p=*ui.link.p;p.alive=1;
        configure(p,mode,slot,mode==Pip,false);
        ui.position=&owner.coords;ui.tint=&owner.color;
        check(ui.inputReady!=nullptr,"Mirror input event unavailable");
        worker=thread([this]{privateThread(0);});
        try{
            controller=thread([this]{privateThread(1);});
            inspector=thread([this]{privateThread(2);});
        }catch(...){
            ui.finish=true;ui.wake();worker.join();if(controller.joinable())controller.join();
            if(viewer.joinable())viewer.join();throw;
        }
    }
    ~Stream(){
        ui.finish=true;ui.link.p->alive=0;ui.wake();
        SetEvent(audit->ui);
        if(controller.joinable())controller.join();
        if(inspector.joinable())inspector.join();
        if(worker.joinable())worker.join();
        if(viewer.joinable())viewer.join();
        owner.takeover=false;ui.link.p->bytes=0;
    }
    J report()const{
        auto& p=*ui.link.p;
        return {{"mode",modeName(p.mode)},{"slot",int(p.slot)},{"topmost",bool(p.top)},{"click_through",bool(p.through)},
            {"takeover",owner.takeover.load()},{"manual_ready",bool(p.manual)},{"window",uintptr_t(ui.view.load())},
            {"frames",samples.load()},{"fps",fps.load()},{"draws",ui.presents.load()},{"capture_errors",errors.load()},
            {"frame_available",!ui.unavailable&&ui.fresh&&GetTickCount64()-ui.fresh<1700},
            {"backend",backend==1?"wgc":backend==2?"print":"idle"},{"transport",gpuActive?"dxgi-shared":backend?"cpu-dib":"idle"},
            {"gpu_presents",ui.gpuPresents.load()},{"gpu_fallbacks",gpuFailures.load()},{"full_readbacks",readbacks.load()},
            {"distinct_frames",changedFrames.load()},{"video_draws",ui.videoPresents.load()},{"cursor_draws",ui.cursorDraws.load()},
            {"mask_scans",maskScans.load()},{"mask_reuses",maskHits.load()},{"mask_events",subscribedMasks.load()},{"layout_watch",owner.layoutMonitor.load()},
            {"interval_ms",cadence.load()},{"renderer",p.renderer==3?"d2d-dxgi":p.renderer==1?"d2d-hardware":p.renderer==2?"d2d-software":"idle"},
            {"forwarded",ui.forwarded.load()},{"rejected",ui.rejected.load()}};
    }
    void clearFrame(){
        atomic_store(&ui.frame,shared_ptr<Frame>{});ui.fresh=0;backend=0;fps=0;gpuActive=false;cadence=0;
        auto& m=ui.link;if(m.lock()){m.p->bytes=0;m.p->at=0;++m.p->serial;m.unlock();}
        ui.repaint();
    }
    void giveBack(bool pause){
        auto& p=*ui.link.p;input.release();
        {lock_guard<mutex> g(ui.queueLock);ui.queue.clear();}
        p.manual=0;p.request=0;
        if(owner.takeover){
            if(pause)owner.pause();
            owner.recheck=true;++owner.userEpoch;owner.takeover=false;owner.interrupt();
        }
        ui.repaint();
    }
    bool handshake(bool allowed){
        auto& p=*ui.link.p;
        if(p.request!=1||!allowed||ui.unavailable||!ui.showing()||p.through||session::stopped()||owner.manual||owner.foregroundAlert){
            if(p.request||owner.takeover)giveBack(p.request!=3);
            return false;
        }
        if(!owner.takeover.exchange(true)){++owner.userEpoch;owner.interrupt();}
        if(!p.manual){
            unique_lock<mutex> idle(owner.actionGate,try_to_lock);
            if(!idle.owns_lock())return false;
            if(!identity(source)||!owner.frame||!ui.fresh||ui.unavailable||GetTickCount64()-ui.fresh>=1700){giveBack(true);return false;}
            p.manual=1;ui.repaint();
        }
        return true;
    }
    void inputBatch(){
        deque<Input> pending;
        {lock_guard<mutex> g(ui.queueLock);pending.swap(ui.queue);}
        if(pending.empty())return;
        if(!identity(source)||!ui.fresh||GetTickCount64()-ui.fresh>=1200||ui.unavailable||owner.foregroundAlert){giveBack(true);return;}
        for(auto& event:pending){
            if(ui.link.p->request!=1||ui.finish||owner.manual||session::stopped())break;
            try{
                target=inspect(source.h);
                J safe;
                {
                    lock_guard<mutex> guard(maskLock);
                    check(target.key()==checkedWindow.key()&&!isCloaked(source.h),"Window changed");
                    safe=masks;
                }
                if(event.msg!=WM_MOUSEMOVE&&event.msg!=WM_LBUTTONUP&&event.msg!=WM_RBUTTONUP){
                    check(permitted(),"Input permission changed");
                    auto manual=local::masks(app);
                    for(auto& rect:manual)safe.push_back(rect);
                }
                input.handle(event,safe,web);++ui.forwarded;inputTicks=GetTickCount64();
                if(event.msg!=WM_MOUSEMOVE&&event.msg!=WM_LBUTTONUP&&event.msg!=WM_RBUTTONUP)audit->changed();
            }catch(...){++ui.rejected;giveBack(true);break;}
        }
    }
    bool permitted(){
        auto settings=local::settings();
        auto a=settings.value("agents",J::object()).value(owner.id,J::object()).value("access","allow");
        auto b=settings.value("apps",J::object()).value(app,"allow");
        check(a!="deny"&&b!="deny","Access revoked");
        return a=="allow"&&b=="allow";
    }
    void controls(){
        auto& p=*ui.link.p;
        while(!ui.finish){
            ui.paused=owner.manual||owner.foregroundAlert||session::stopped();
            if(p.request||owner.takeover){
                try{
                    bool allowed=allowInput&&(!p.manual?permitted():true);
                    if(handshake(allowed))inputBatch();
                }catch(...){giveBack(true);}
            }
            WaitForSingleObject(ui.inputReady,owner.takeover&&!p.manual?2:30);
        }
        giveBack(true);
    }
    void sendPreview(const Frame& f){
        auto bytes=thumbnail(f);auto& m=ui.link;
        if(!m.lock())return;
        auto& p=*m.p;memcpy(p.jpeg,bytes.data(),bytes.size());p.bytes=DWORD(bytes.size());
        p.width=f.w;p.height=f.h;p.cursorX=f.x;p.cursorY=f.y;p.color=f.color;
        p.at=GetTickCount64();p.backend=backend;p.rate=fps;++p.serial;m.unlock();
    }
    void loop(){
        auto& p=*ui.link.p;
        Surfaces surfaces;
        CpuCapture cpu;
        UIEvents events;
        struct Timer {
            HANDLE event=CreateWaitableTimerExW(nullptr,nullptr,2,TIMER_ALL_ACCESS);
            ~Timer(){if(event)CloseHandle(event);}
            void wait(int ms){
                LARGE_INTEGER relative{};relative.QuadPart=-10000LL*ms;
                if(event&&SetWaitableTimer(event,&relative,0,nullptr,nullptr,FALSE))WaitForSingleObject(event,ms+10);
                else Sleep(ms);
            }
        } timer;
        auto tick=[](){return uint64_t(chrono::duration_cast<chrono::milliseconds>(Clock::now().time_since_epoch()).count());};
        uint64_t next=0,webNext=0,changed=0,seq=0,rateStart=GetTickCount64(),lastScan=0,inputSeen=0;
        unsigned count=0;
        bool usePrint=forcePrint,off=false;
        J cachedMasks=J::array();
        Window previousWindow{};
        DWORD previousCursor=0;
        auto fullCheck=[&](){
            ++maskScans;
            return passwordMasks();
        };
        while(!ui.finish){
            auto now=GetTickCount64(),start=tick();
            if(p.mode>=Windowed&&!viewer.joinable())viewer=thread([this]{display(ui);});
            if(p.mode==Hidden||(!ui.showing()&&!ui.subscribed())){
                if(ui.fresh){clearFrame();runtime->video.stream.reset();surfaces.reset();cpu.reset();}
                allowInput=false;inspecting=false;lastScan=0;rateStart=now;count=0;Sleep(35);continue;
            }
            if(start<next&&inputSeen==inputTicks){
                timer.wait(int(min<uint64_t>(16,next-start)));continue;
            }
            inputSeen=inputTicks;
            try{
                allowInput=permitted();
                ui.blocked=!allowInput;
                check(owner.frame&&identity(source)&&!isCloaked(source.h)&&!owner.panelStop&&!IsHungAppWindow(source.h),"Closed or cloaked");
                target=inspect(source.h);
                int w=target.width,h=target.height;
                check(w>0&&h>0&&1LL*w*h<=24000000,"Unsupported mirror dimensions");
                // Reuse only an empty password result with a working UIA pair or
                // private WinEvent tracker, bounded age and matching geometry.
                // Explicit masks are read every frame. Positive or unsupported cases
                // retain full pre/post scans. The input queue cannot publish frames.
                if(!events.listener)events.subscribe(true);
                subscribedMasks=(events.structure&&events.properties)||owner.layoutMonitor;
                inspecting=subscribedMasks.load();
                auto before=revision();
                auto localMasks=local::masks(app);
                auto known=atomic_load(&proof);
                bool newer=known&&known->at>=lastScan&&known->revision==before&&known->window.key()==target.key();
                bool clean=newer?known->empty&&now-known->at<165:
                      lastScan&&validated==before&&now-lastScan<145&&previousWindow.key()==target.key()&&cachedMasks==localMasks;
                J activeMasks;
                if(subscribedMasks&&clean&&!auditError){activeMasks=localMasks;++maskHits;}
                else{
                    activeMasks=fullCheck();
                    cachedMasks=activeMasks;previousWindow=target;
                    validated=before;lastScan=GetTickCount64();auditError=false;
                }
                bool strict=!subscribedMasks||activeMasks!=localMasks;
                refreshMasks=!strict;
                vector<RECT> clipped;
                for(auto& m:activeMasks){
                    int x=m[0],y=m[1],rw=m[2],rh=m[3];
                    RECT r{max(0,x),max(0,y),min(w,x+rw),min(h,y+rh)};
                    if(!IsRectEmpty(&r))clipped.push_back(r);
                }
                auto prev=atomic_load(&ui.frame);
                auto f=make_shared<Frame>();f->w=w;f->h=h;
                auto xy=owner.coords.load();f->x=xy?short(LOWORD(xy)):-1;f->y=xy?short(HIWORD(xy)):-1;f->color=owner.color;
                bool panel=ui.subscribed()&&now>=webNext;
                bool update=true,changedPixels=false;
                if(!usePrint&&!ui.cpuOnly){
                    try{
                        auto& stream=runtime->video.stream;
                        if(!stream||stream->w!=w||stream->h!=h){
                            stream=make_unique<wgc::Stream>();
                            check(stream->start(source.h,w,h),"WGC unavailable");
                        }
                        ComPtr<wgc::Frame> frame;
                        check(stream->take(frame)&&GetTickCount64()-stream->stamp<380,"No current WGC frame");
                        if(!frame){
                            next=tick()+8;cadence=8;continue;
                        }
                        wgc::Close close{frame.Get()};
                        ComPtr<ID3D11Texture2D> texture;
                        D3D11_BOX box{};
                        check(stream->extract(frame.Get(),texture,box),"Bad WGC extent");
                        surfaces.prepare(w,h,stream->device.Get());
                        surfaces.capture(*f,source.h,clipped,texture.Get(),&box,panel);
                    }catch(...){
                        runtime->video.stream.reset();surfaces.reset();usePrint=true;
                    }
                }
                if(!f->gpu&&!ui.cpuOnly&&!off){
                    try{
                        surfaces.prepare(w,h);
                        surfaces.capture(*f,source.h,clipped,nullptr,nullptr,panel);
                    }catch(...){++gpuFailures;off=true;surfaces.reset();}
                }
                if(f->gpu){
                    changedPixels=!prev||!prev->gpu||prev->fingerprint!=f->fingerprint;
                    readbacks=surfaces.downloads;
                }else{
                    usePrint=true;runtime->video.stream.reset();
                    update=changedPixels=cpu.read(*f,source.h,clipped,prev.get());
                }
                check(identity(source)&&inspect(source.h).key()==target.key()&&owner.frame&&
                      !isCloaked(source.h)&&!owner.panelStop,"Source changed");
                if(p.mode==Hidden||ui.finish)continue;
                if((strict&&fullCheck()!=activeMasks)||localMasks!=local::masks(app)||
                   revision()!=before||auditError){
                    lastScan=0;next=0;
                    if(ui.fresh&&GetTickCount64()-ui.fresh>400)clearFrame();
                    continue;
                }
                {
                    lock_guard<mutex> guard(maskLock);
                    checkedWindow=target;masks=activeMasks;
                }
                backend=usePrint?2:1;gpuActive=bool(f->gpu);
                if(changedPixels){++changedFrames;changed=GetTickCount64();}
                if(update){
                    f->sequence=++seq;atomic_store(&ui.frame,f);
                }
                ui.fresh=GetTickCount64();ui.unavailable=false;
                if(update)ui.repaint();
                if(panel){
                    webNext=now+125;
                    if(!update&&prev){f->pixels=prev->pixels;}
                    if(!f->pixels.empty()&&p.mode!=Hidden)sendPreview(*f);
                }
                ++samples;++count;
                auto end=GetTickCount64();
                if(end-rateStart>=1000){fps=unsigned(1000ULL*count/(end-rateStart));count=0;rateStart=end;}
                if(previousCursor!=xy||inputTicks>changed)changed=end;
                previousCursor=xy;
                int gap=!ui.showing()?125:owner.takeover?17:end-changed>1800?250:end-changed>640?93:p.mode==Pip?50:33;
                cadence=gap;next=start+gap;
            }catch(...){
                ++errors;allowInput=false;ui.unavailable=true;clearFrame();ui.wake();
                lastScan=0;usePrint=true;runtime->video.stream.reset();Sleep(100);
            }
        }
        inspecting=false;clearFrame();
    }
};
}
