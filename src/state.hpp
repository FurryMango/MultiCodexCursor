#pragma once
#include "windows.hpp"

atomic<unsigned long long> sequence{0};

string digest(const J& value){
    return to_string(hash<string>{}(value.dump()));
}
string layout(const Elements& data){
    auto win=describe(target.h);
    win.erase("foreground");
    return digest(J::array({win,data.flat}));
}
string documentStamp(const Elements& tree){
    check(tree.documentAvailable,"No readable UIA Document TextPattern. Check include_text and max_nodes.");
    return "doc-"+digest(J::array({uintptr_t(target.h),target.pid,tree.document}));
}
void discard(){
    observation->snapshot.clear();observation->signature.clear();
    observation->elements=Elements{};
}
void remember(){
    observation->windowTitle=titleOf(target.h);
    observation->signature=layout(observation->elements);
    observation->snapshot=*currentId+"-"+to_string(GetCurrentProcessId())+"-"+to_string(++sequence);

}
void ensureState(const J& a,bool required){
    if(!a.contains("state_id")){
        check(!required,"Pass the latest state_id for element commands");
        return;
    }
    check(!observation->snapshot.empty() && a["state_id"]==observation->snapshot,"Expired state_id");
    Elements current;current.scan(false,observation->elements.limit);
    if(observation->signature!=layout(current)){
        check(required && a.contains("element_id") && observation->windowTitle==titleOf(target.h) &&
              observation->elements.origin.x==current.origin.x &&
              observation->elements.origin.y==current.origin.y,"Stale layout; refresh state");
        locateSame(observation->elements,current,a.at("element_id"));
        bg::action.revalidated=true;
    }
}
// Search the whole bound subtree independently of the paginated control tree.
J passwordMasks(){
    Timing timing{"mask_check"};
    // Reuse the COM client, never the mask list. Query all fields afresh,
    // fetching the rectangles together to avoid per-field provider calls.
    auto& api=runtime->maskApi;
    auto& password=runtime->password;
    auto& cache=runtime->maskCache;
    Element root;
    ComPtr<IUIAutomationElementArray> fields;
    if(!cache){
        VARIANT yes{};yes.vt=VT_BOOL;yes.boolVal=VARIANT_TRUE;
        ComPtr<IUIAutomationCacheRequest> request;
        check(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))) &&
            SUCCEEDED(api->CreatePropertyCondition(UIA_IsPasswordPropertyId,yes,&password)) &&
            SUCCEEDED(api->CreateCacheRequest(&request)) &&
            SUCCEEDED(request->AddProperty(UIA_BoundingRectanglePropertyId)),"Cannot prepare password masks");
        cache.Swap(request);
    }
    check(SUCCEEDED(api->ElementFromHandle(target.h,&root)) && root &&
        SUCCEEDED(root->FindAllBuildCache(TreeScope_SubTree,password.Get(),cache.Get(),&fields)) && fields,"Cannot check password fields");
    int count=0;
    POINT pt{};
    check(SUCCEEDED(fields->get_Length(&count)) && ClientToScreen(target.h,&pt),"Cannot locate password fields");
    J masks=privacyMasks();
    for(int i=0;i<count;++i){
        Element field;RECT r{};
        check(SUCCEEDED(fields->GetElement(i,&field)) && field && SUCCEEDED(field->get_CachedBoundingRectangle(&r)),
              "Cannot mask password field");
        masks.push_back({r.left-pt.x,r.top-pt.y,r.right-r.left,r.bottom-r.top});
    }
    return masks;
}
J observeTree(const string& name,const J& a){
    discard();
    observation->elements.scan(a.value("include_text",true),a.value("max_nodes",150));
    remember();
    if(name=="find_element"){
        J matches=observation->elements.find(a);
        int start=a.value("offset",0),limit=a.value("limit",50);
        check(start>=0 && limit>=1 && limit<=500,"Invalid page");
        J page=J::array();
        for(int i=min<int>(start,matches.size());i<(int)matches.size() && int(page.size())<limit;++i)page.push_back(matches[i]);
        return J{{"matches",page},{"total",matches.size()},{"limited",observation->elements.limited},{"state_id",observation->snapshot}};
    }
    if(a.value("compact",false)){
        J rows=J::array();
        for(auto& n:observation->elements.flat){
            if(n["password"]==true || n["enabled"]!=true)continue;
            rows.push_back(J::array({n["element_id"],n["type"],n["name"],n["rect"]}));
        }
        J data={{"state_id",observation->snapshot},{"limited",observation->elements.limited},
                {"columns",{"ref","type","name","rect"}},{"rows",move(rows)}};
        reportCloak(data,isCloaked(target.h));
        return data;
    }
    auto result=observation->elements.report();
    reportCloak(result,isCloaked(target.h));
    result["document_available"]=observation->elements.documentAvailable;
    if(observation->elements.documentAvailable)result["document_id"]=documentStamp(observation->elements);
    result["state_id"]=observation->snapshot;
    return result;
}
J view(const string& name,const J& a){
    bool state=name=="get_window_state";
    bool capture=!state || a.value("include_screenshot",true);
    bool redact=a.value("redact_passwords",true);
    J content=J::array();
    J metadata=status();
    validate();
    metadata["window"]=describe(target.h);
    if(state || a.value("metadata",false)){
        auto tree=observeTree("get_ui_tree",a);
        if(state && a.value("include_ui_tree",true))metadata["accessibility"]=move(tree);
        metadata["state_id"]=observation->snapshot;
    }
    if(capture){
        J masks=redact?passwordMasks():privacyMasks();
        auto image=screenshot(a,masks);
        metadata["screenshot"]=observation->image;
        metadata["screenshot"]["id"]=observation->snapshot;
        content.push_back(move(image));
        // Preserve the image at content[0] for clients requesting a plain PNG.
        if(!state && !a.value("metadata",false) && observation->image.value("cloaked",false))
            content.push_back({{"type","text"},{"text",observation->image.dump()}});
    }
    if(state && a.value("include_related",false)){
        metadata["related"]=J::array();
        auto related=windows(true);
        for(auto item:related){
            if(content.size()>=5)break;
            auto saved=target;
            try{
                auto next=inspect(HWND(uintptr_t(item["hwnd"].get<uint64_t>())));
                check(next.pid==saved.pid,"Related window changed");
                target=next;
                auto image=screenshot(J::object(),redact?passwordMasks():privacyMasks());
                item["image_index"]=content.size();
                content.push_back(move(image));
            }catch(const exception& e){item["error"]=e.what();}
            target=saved;
            metadata["related"].push_back(item);
        }
    }
    if(state || a.value("metadata",false))content.insert(content.begin(),J{{"type","text"},{"text",metadata.dump()}});
    return J{{"content",move(content)}};
}

#include "wait.hpp"
#include "adapters.hpp"
#include "chat.hpp"

J agents(){
    J rows=J::array();
    {
        lock_guard<mutex> lock(session::inputLock);
        for(auto* s:session::listeners){
            rows.push_back({{"agent_id",s->id},{"hwnd",uintptr_t(s->watched.h)},{"pid",s->watched.pid},
            {"manual_pause",s->manual.load()},{"waiting",s->waiting.load()},{"cursor_visible",s->shown.load()},
            {"dragging",s->dragging.load()}});
        }
    }
    J peers=J::array();
    EnumWindows([](HWND h,LPARAM ptr)->BOOL{
        wchar_t cls[64]{};
        GetClassNameW(h,cls,64);
        DWORD pid=0;GetWindowThreadProcessId(h,&pid);
        HWND bound=HWND(GetPropW(h,L"MCC.Bound"));
        if(pid!=GetCurrentProcessId() && bound && wcscmp(cls,L"MultiCodexIndicator")==0 &&
           processPath(pid)==processPath(GetCurrentProcessId())){
            reinterpret_cast<J*>(ptr)->push_back({{"server_pid",pid},{"hwnd",uintptr_t(bound)},{"indicator",titleOf(h)}});
        }
        return TRUE;
    },(LPARAM)&peers);
    PROCESS_MEMORY_COUNTERS counters{sizeof(counters)};
    GetProcessMemoryInfo(GetCurrentProcess(),&counters,sizeof(counters));
    FILETIME create{},exit{},kernel{},user{};
    GetProcessTimes(GetCurrentProcess(),&create,&exit,&kernel,&user);
    auto ticks=[](FILETIME ft){return (uint64_t(ft.dwHighDateTime)<<32)+ft.dwLowDateTime;};
    return J{{"server_pid",GetCurrentProcessId()},{"agents",rows},{"other_servers",peers},{"emergency",session::stopped()},
             {"working_set_bytes",counters.WorkingSetSize},{"cpu_ms",(ticks(kernel)+ticks(user))/10000}};
}

J bindWindow(const J& a){
    auto h=HWND(uintptr_t(number(a,"hwnd")));
    auto pid=number(a,"pid");
    Window w{};
    if(h || pid){
        w=inspect(h,true);
        check(w.pid==pid && GetAncestor(h,GA_ROOT)==h,"Invalid target");
    }
    auto config=focus::configure(w,a);
    auto speed=session::speedOf(a.value("speed","smooth"));
    auto task=wide(a.value("task",""));
    check(task.size()<=28,"Task label too long");
    auto color=a.value("color","0063de");
    check(color.size()==6 && color.find_first_not_of("0123456789abcdefABCDEF")==string::npos,"Invalid RGB color");
    auto mode=a.value("background_policy","compatible");
    check(mode=="compatible"||mode=="strict","Unknown background policy");
    check(mode!="strict"||config.route!="pseudo_focus","Strict mode forbids focus notifications");
    runtime->release();
    session::stop();
    bg::policy={};
    target={};focus::current()={};discard();
    if(!h && !pid){
        observation->clipboard.clear();
        return "unbound";
    }
    if(!a.contains("color") && *currentId!="main" && *currentId!="default"){
        const char* palette[]={"0063de","00856e","7545c9","b14c17","3454b4","a82e68"};
        color=palette[hash<string>{}(*currentId)%6];
    }
    session::ctx->speed=speed;
    session::ctx->color=stoul(color,nullptr,16);
    session::ctx->task=task;
    session::ctx->tray=a.value("tray",true);
    session::start(w);
    target=w;focus::current()=move(config);
    bg::policy.profile=focus::current().profile;
    bg::policy.strict=mode=="strict";
    if(bg::policy.strict)session::ctx->watchForeground=true;
    if(a.value("remember_mode",false))focus::save();
    return "bound";
}

void reserveRequest(const J& a,bool read=false,bool element=false){
    string token=a.value("request_id","");
    if(!read && !token.empty()){
        check(token.size()<=128 && find(observation->requests.begin(),observation->requests.end(),token)==observation->requests.end(),"Duplicate or invalid request_id");
    }
    ensureState(a,element);
    if(!read && !token.empty()){
        observation->requests.push_back(token);
        if(observation->requests.size()>128)observation->requests.pop_front();
    }
}
J call(const string& name,const J& a){
    if(name=="probe_capabilities")return adapters::probe(a);
    if(name=="performance")return runtime->report();
    if(name=="windows")return windows();
    if(name=="list_apps")return listApps(a);
    if(name=="list_agents")return agents();
    if(name=="bind")return bindWindow(a);
    if(name=="get_related_windows")return windows(true);
    if(name=="status"){auto r=status();r["input"]=focus::report();return r;}
    if(name=="pause"||name=="resume"){
        bool pause=name=="pause";
        if(a.value("all",false)){
            check(pause?SetEvent(session::emergency):ResetEvent(session::emergency),"Cannot change emergency state");
        }else{
            check(target.h,"Bind a window first");
            if(!pause && session::ctx->foregroundAlert){
                check(!session::foregroundTarget(GetForegroundWindow()),"Switch away before resuming");
                session::ctx->foregroundAlert=false;
            }
            session::ctx->manual=pause;
        }
        if(pause)session::releaseButton();
        return status();
    }
    if(name=="wait_for")return waitFor(a);
    if(name=="get_ui_tree"||name=="find_element")return observeTree(name,a);
    bool element=name=="get_text"||name=="set_value"||name=="invoke_element"||name=="perform_secondary_action";
    bool read=name=="get_text" || (name=="pointer" && a.value("action",a.value("click",false)?"click":"preview")=="preview");
    reserveRequest(a,read,element);
    struct Invalidate {bool active;~Invalidate(){if(active)discard();}} invalidate{!read};
    if(element){if(!read)focus::uia();return elementAction(name,a);}
    if(name=="launch_app")return launchApp(a);
    if(name=="window_action")return windowAction(a);
    if(name=="pointer"){
        if(!a.contains("element_id"))return pointer(a);
        check(a.contains("state_id"),"Element actions require state_id");
        auto id=bounded(a,"element_id",0,int(observation->elements.flat.size())-1);
        auto node=observation->elements.flat.at(id);
        check(node["enabled"]==true && node["password"]==false,"Disabled or private element");
        auto action=a.value("action",a.value("click",false)?"click":"preview");
        if((focus::current().requested=="auto"||focus::current().route=="accessibility") &&
           action=="click" && a.value("button","left")=="left" && a.value("click_count",1)==1 &&
           pattern<IUIAutomationInvokePattern>(observation->elements.nodes[id].Get(),UIA_InvokePatternId)){
            focus::uia();
            J invoke=a;invoke["action"]="invoke";
            return elementAction("invoke_element",invoke);
        }
        auto r=node["rect"];
        J pos=a;
        pos["x"]=r[0].get<int>()+r[2].get<int>()/2;
        pos["y"]=r[1].get<int>()+r[3].get<int>()/2;
        return pointer(pos);
    }
    {
        lock_guard<mutex> lock(session::ctx->buttonLock);
        check(!session::ctx->heldControl,"Release the virtual button before another input");
    }
    if(name=="chat_control")return chat::run(a);
    return input(name,a);
}
