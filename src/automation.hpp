#pragma once
#include "control.hpp"
#include "tasks.hpp"
namespace automation {
inline bool extraWrite(string op,const J& a){
    return (op=="smart_action"&&!a.value("preview",false))||((op=="run_workflow"||op=="resume_task")&&!a.value("preview",false))||
        op=="desktop_launch"||op=="close_desktop"||(op=="browser_action"&&(a.value("action","")=="click"||a.value("action","")=="fill"));
}
inline J run(string op,const J& args,const J& msg){
    auto ok=[](J j){return plans::response(move(j),nullptr);};
    auto& d=*workspace::space;
    check(d.error.empty(),"Private desktop unavailable");
    if(d.closing)throw runtime_error("Desktop closed; use a new lane");
    if(op=="create_desktop"){
        check(active()&&!target.h,"Use a fresh unused agent_id");
        if(lane->bindingId.empty())lane->bindingId=local::token();return ok({{"desktop",narrow(d.name)},{"isolation","window_station_desktop"},{"shared_account",true}});
    }
    if(op=="desktop_launch"){
        check(active()&&args.value("confirm",false)&&!session::paused(),"Confirm isolated launch");
        auto pid=d.launch(args.at("app"),args);bg::action.mark("desktop_launch");bg::action.verified=local::alive(pid);
        return ok({{"pid",pid},{"desktop",narrow(d.name)},{"guest_requested",!d.browser.path.empty()},{"sync_disabled_requested",!d.browser.path.empty()}});
    }
    if(op=="close_desktop"){
        check(active()&&args.value("confirm",false),"Confirm ending isolated processes and unsaved work");
        cleanup();bindWindow({{"hwnd",0},{"pid",0}});
        bool removed=d.closeJob();d.closing=true;return ok({{"closed",true},{"profile_cleanup_ok",removed},{"keep_profile",d.browser.keep}});
    }
    if(op=="bind")return ok(automation::bind(args));
    if(op=="mirror_status"||op=="set_mirror"){
        check(bool(lane->stream),"Bind a private window first");
        auto& page=*lane->stream->ui.link.p;
        if(op=="set_mirror"){
            auto mode=mirror::modeOf(args.at("mode"));
            mirror::configure(page,mode,args.value("slot",int(page.slot)),args.value("topmost",mode==mirror::Pip),args.value("click_through",false));
            publish();
        }
        return ok(lane->stream->report());
    }
    if(op=="windows"||op=="get_related_windows"){
        auto list=windows(op=="get_related_windows");auto settings=local::settings();
        J out=J::array();
        for(auto& w:list)if(permission(settings,appName(w.at("pid")))!="deny")out.push_back(w);
        return ok(out);
    }
    if(op=="open_panel"){local::panel(true);return ok({{"requested",true}});}
    if(op=="get_profiles")return ok(local::read("profiles"));
    if(op=="browser_tabs")return ok(dom::tabs());
    if(op=="browser_action")return ok(dom::execute(args));
    if(op=="get_operation_status"||op=="list_operations"||op=="cancel_task")return ok(operations(op,args));
    if(op=="list_workflows")return ok(workflow(op,args));
    if(op=="stop_watch"){lane->watch.reset();return ok({{"watching",false}});}
    if(op=="watch_window"||op=="next_event"||op=="get_changes"||op=="smart_action"||op=="visual_state"||
        op=="run_workflow"||op=="save_workflow"||op=="delete_workflow"||op=="resume_task"||
        op=="start_recording"||op=="stop_recording"||op=="recording_preview"){
        check(target.h&&identity(target),"Bind window first");
        if(op=="stop_recording"||op=="start_recording"||op=="recording_preview")return ok(recording(op,args));
        session::guard();
        if(op=="watch_window")return ok(observer::start(args,lane->watch));
        if(op=="next_event"||op=="get_changes"){
            check(bool(lane->watch),"Start a watch first");return ok(lane->watch->poll(args,op=="next_event"));
        }
        if(op=="visual_state")return ok(observer::visual(args));
        if(op=="smart_action"){bg::guard();return smart(args);}
        return ok(workflow(op,args));
    }
    if(active()){
        check(op!="launch_app"&&op!="chat_control"&&op!="capture_audio","Unavailable on isolated desktop");
        if(op=="type_text")check(!args.contains("qq_chat"),"No clipboard on private desktop");
    }
    return coreDispatch(msg);
}
inline J dispatch(const J& msg){
    const auto& p=msg.at("params");string op=p.at("name");
    auto args=p.value("arguments",J::object());
    bg::action={};lane->row=nullptr;
    bool write=bg::mutating(op,args)||extraWrite(op,args);
    lane->lastRequest=lane->started=local::now();lane->toolName=op;
    J result;
    unique_lock<mutex> gate(session::ctx->actionGate);
    try{
        auto& state=*session::ctx;
        if(state.takeover)check(op=="mirror_status"||op=="status"||op=="pause"||op=="cancel_task"||
            op=="list_operations"||op=="get_operation_status"||op=="stop_watch","User takeover active; wait for handback");
        if(state.recheck){
            discard();
            if(op=="status"||op=="get_window_state"||op=="get_ui_tree"||op=="screenshot"){
                check(identity(target)&&inspect(target.h).key()==target.key(),"Rebind after user changes");
                state.recheck=false;
            }else check(!write||op=="close_desktop","Recheck window status after user takeover");
        }
        if(session::ctx->panelStop&&target.h)tick();
        if(op=="smart_action"||op=="browser_action"||op=="run_workflow"||op=="resume_task")
            check(!args.value("request_id","").empty(),"Pass a unique request_id");
        if(op=="bind"&&args.value("hwnd",0u)&&target.h&&args.value("queue_ms",0u)>0)
            throw runtime_error("Release current window before queuing");
        if(op!="bind"&&op!="pause"&&op!="status"&&op!="close_desktop"&&op!="cancel_task"&&op!="list_operations"&&op!="get_operation_status"&&op!="open_panel")
            access(op,args,write,op=="browser_action"?"browser":lane->app);
        if(write){
            auto token=args.value("request_id","");
            lane->row={{"id",local::token()},{"agent",*currentId},{"channel",account()},{"pid",GetCurrentProcessId()},
                {"app",lane->app},{"tool",op},{"hwnd",uintptr_t(target.h)},{"target_pid",target.pid},{"at",lane->started},{"status","running"}};
            if(!token.empty())lane->row["request"]=digest(J::array({*currentId,token}));
            auto h=CreateEventW(nullptr,TRUE,FALSE,local::eventName("cancel-"+lane->row["id"].get<string>()).c_str());
            check(h!=nullptr,"Cannot allocate operation signal");
            session::ctx->operationCancel=h;
            try{local::put(lane->row,extraWrite(op,args));}
            catch(...){lane->row=nullptr;throw;}
            publish();
        }else if(op=="next_event"||op=="wait_for")publish();
        result=run(op,args,msg);
    }catch(const exception& e){
        result=plans::response({{"error",e.what()},{"transaction",bg::action.report(true)}},nullptr,true);
    }
    if(session::ctx->operationCancel){CloseHandle(session::ctx->operationCancel);session::ctx->operationCancel=nullptr;}
    bool failed=result.value("isError",false);
    if(lane->row.is_object()){
        if(!bg::action.method.empty())lane->route=bg::action.method;
        if(session::ctx->cancel&&failed&&!bg::action.dispatched&&lane->row["status"]=="running")lane->row["status"]="cancelled";
        if(lane->row["status"]=="running")lane->row["status"]=failed?(bg::action.dispatched?"uncertain":"failed"):
            bg::action.dispatched&&!bg::action.verified?"dispatched":"completed";
        lane->row["duration"]=local::now()-lane->started;lane->row["route"]=lane->route;
        lane->row["verified"]=bg::action.verified;lane->row["foreground_changed"]=session::ctx->foregroundAlert.load();
        try{
            local::put(lane->row);
            if(bg::action.dispatched||op=="smart_action")learn(lane->row.value("control",op),lane->row.value("choice",lane->route),failed);
        }catch(...){result=plans::response({{"error","Receipt unavailable; inspect before retry"},{"operation_id",lane->row["id"]}},nullptr,true);}
        if(extraWrite(op,args)){
            auto& text=result["content"][0]["text"];auto data=J::parse(text.get<string>(),nullptr,false);
            if(data.is_object()){data["operation_id"]=lane->row["id"];text=data.dump();}
        }
    }
    lane->toolName.clear();lane->lastRequest=local::now();

    try{publish(write||op=="bind"||op=="pause"||op=="resume");}catch(...){}
    return result;
}
}
J dispatch(const J& msg){
    if(msg.at("method")!="tools/call")return coreDispatch(msg);
    return automation::dispatch(msg);
}
