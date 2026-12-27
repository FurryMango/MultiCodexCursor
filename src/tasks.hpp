#pragma once
namespace automation {
inline J recording(string op,const J& a){
    auto& c=*session::ctx;
    lock_guard<mutex> g(c.clickLock);
    if(op=="start_recording"){
        check(a.value("confirm",false)&&!c.desktop,"Only record clicks with user consent on the visible desktop");
        c.clicks.clear();c.captureClicks=true;
        return {{"recording",true},{"max_clicks",64}};
    }
    if(op=="stop_recording")c.captureClicks=false;
    J steps=J::array();for(auto pt:c.clicks)steps.push_back({{"action","click"},{"x",pt.x},{"y",pt.y}});
    return {{"recording",c.captureClicks.load()},{"steps",steps},{"width",target.width},{"height",target.height}};
}
inline void substitute(J& j,const J& parameters,bool preview=false){
    if(j.is_string()){
        auto s=j.get<string>();
        if(s.size()>=4&&s.rfind("$""{",0)==0&&s.back()=='}'){
            auto name=s.substr(2,s.size()-3);check(local::valid(name),"Invalid parameter");
            if(!preview){check(parameters.contains(name)&&parameters[name].is_string(),"Missing workflow parameter");j=parameters[name];}
        }
    }else if(j.is_array()||j.is_object()){
        for(auto& item:j)substitute(item,parameters,preview);
    }
}
inline J workflow(string op,const J& a){
    auto all=local::read("workflows");if(op=="list_workflows")return all;
    string name=a.at("name");check(local::valid(name),"Invalid template name");
    if(op=="save_workflow"||op=="delete_workflow"){
        check(a.value("confirm",false),"Confirm editing this local template");
        local::Lock l;all=local::read("workflows");
        if(op=="delete_workflow")all.erase(name);
        else{
            auto steps=a.at("steps");check(steps.is_array()&&steps.size()<=64&&!steps.empty(),"Expected 1 to 64 steps");
            substitute(steps,J::object(),true);
            for(auto& s:steps){
                string act=s.at("action");check(plans::actions.count(act)&&act!="if","Workflow uses flat plan steps");
                for(auto k:{"value","text","expected_value","qq_chat"})if(s.contains(k)&&s.at(k)!=""){
                    auto value=s.at(k).get<string>();
                    check(value.size()>3&&value[0]=='$'&&value[1]=='{'&&value.back()=='}',"Store text inputs as parameters");
                }
            }
            all[name]={{"steps",steps},{"profile",lane->key},{"width",target.width},{"height",target.height}};
        }
        local::save("workflows",all);return {{"saved",op=="save_workflow"}};
    }
    auto tpl=all.at(name);auto steps=tpl.at("steps");
    if(a.value("preview",false))return tpl;
    check(tpl.at("profile")==lane->key&&tpl.at("width")==target.width&&tpl.at("height")==target.height,"Template target changed");
    check(a.value("confirm",false),"Inspect and confirm template before replay");
    auto params=a.value("parameters",J::object());substitute(steps,params);
    auto fingerprint=digest(J::array({tpl,params}));int begin=0;
    int count=0;
    plans::precheck(steps,planSchema().at("properties").at("steps"));
    plans::validateList(steps,planSchema().at("properties").at("steps").at("items"),0,count,false);
    check(steps.size()<=setting(local::settings()).value("max_steps",64u),"Workflow exceeds lane budget");
    if(op=="resume_task"){
        auto prev=operations(op,a);
        check(prev.at("status")=="paused"&&prev.at("fingerprint")==fingerprint&&prev.at("hwnd")==uintptr_t(target.h)&&
            prev.at("target_pid")==target.pid&&prev.at("title")==digest(titleOf(target.h)),"Only resume a matching, paused checkpoint");
        begin=prev.at("completed");
        check(steps.at(begin).contains("require"),"Next step needs an explicit precondition");
        local::Lock lock;auto logs=local::log();
        for(auto& p:logs)if(p["id"]==prev["id"]){
            check(p["status"]=="paused","Checkpoint has already been consumed");p["status"]="resumed";local::save("operations",logs);
        }
    }
    lane->row["fingerprint"]=fingerprint;lane->row["completed"]=begin;lane->row["title"]=digest(titleOf(target.h));
    auto start=GetTickCount64(),epoch=session::ctx->userEpoch.load();
    string title=titleOf(target.h);auto total=steps.size();
    for(size_t i=begin;i<total;i++){
        if(session::paused()||session::ctx->cancel||session::ctx->shutdown||epoch!=session::ctx->userEpoch||GetTickCount64()-start>=60000){
            lane->row["status"]="paused";throw runtime_error("Stopped at workflow checkpoint");
        }
        check(titleOf(target.h)==title,"Window title changed");
        lane->row["step"]=i;local::put(lane->row);
        bg::action={};bg::guard();
        auto result=plans::execute({{"request_id",lane->row.at("id").get<string>()+"-"+to_string(i)},{"steps",J::array({steps[i]})}},planSchema());
        if(result.value("isError",false)){
            auto summary=J::parse(result["content"][0]["text"].get<string>());
            if(!bg::action.dispatched&&!summary.value("operation_may_be_partial",false))lane->row["status"]="paused";
            throw runtime_error("Workflow stopped; inspect operation status");
        }
        if(bg::action.dispatched&&!bg::action.verified&&i+1<total&&!steps.at(i+1).contains("require"))
            throw runtime_error("Unverified step: require a postcondition or next-step guard");
        lane->row["completed"]=i+1;
        local::put(lane->row);
    }
    return {{"completed",total},{"transaction",bg::action.report(false)}};
}
inline J smart(J a){
    auto selector=a.at("selector");string intent=a.at("intent");
    check(intent=="fill"||intent=="click","Invalid intent");
    check(!selector.contains("offset")&&!selector.contains("limit"),"Require a unique selector");
    string group=intent+"-"+digest(selector);
    if(!a.value("preview",false))lane->row["control"]=group;
    auto routes=local::read("profiles").value(lane->key,J::object()).value("routes",J::object()).value(group,J::object());
    auto score=[&](string name){
        auto r=routes.value(name,J::object());
        return r.value("verified",0)-2*r.value("failed",0)-100*r.value("focus_risk",0);
    };
    J step={{"selector",selector}};
    if(intent=="fill"){
        check(a.contains("expected_value"),"Supply current value for compare-and-set");
        step["action"]="set_value";step["value"]=a.at("value");step["expected_value"]=a.at("expected_value");lane->route="set_value";
    }else{
        auto mode=local::read("profiles").value(lane->key,J::object()).value("preferred","auto");
        lane->route=mode=="background"?"click":mode=="accessibility"?"invoke_element":
              score("click")>score("activate")?"click":"activate";
        if(mode=="auto"&&routes.value(lane->route,J::object()).value("focus_risk",0)>0)
            throw runtime_error("Known focus risk: inspect profile first");
        step["action"]=lane->route;
    }
    if(a.contains("verify"))step["verify"]=a["verify"];
    if(a.contains("require"))step["require"]=a["require"];
    if(a.value("preview",false))return plans::response({{"route",lane->route},{"history",routes}},nullptr);
    lane->row["choice"]=lane->route;
    J request={{"request_id",a.at("request_id")},{"steps",J::array({step})}};
    if(a.contains("state_id"))request["state_id"]=a.at("state_id");
    return plans::execute(request,planSchema());
}
}
