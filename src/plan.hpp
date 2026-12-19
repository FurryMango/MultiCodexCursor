#pragma once
#include "compact.hpp"
// A plan is a bounded program on exactly one existing lease. No shell, focus,
// arbitrary tool dispatch, recursive plans, bind, launch, clipboard or audio.
namespace plans {
const set<string> actions={"click","double_click","move","hover","scroll","drag","key","type_text",
    "activate","invoke_element","set_value","wait_for","if","stop","delay","inspect_frame","screenshot"};
const set<string> conditions={"window_appears","window_closed","popup_appears","element_exists","element_disappears",
    "title_changed","title_contains","document_changed","document_contains","text_changed","text_contains","ui_stable","image_changed","image_equals",
    "image_stable","motion","animation_finished","template_present","ocr_contains"};

bool hasFilter(const J& a){
    for(auto key:{"name","contains","automation_id","control_type","control_type_id"})if(a.contains(key))return true;
    return false;
}
void precheck(const J& spec,const J& schema){
    auto type=schema.value("type","");
    if(type=="object"){
        check(spec.is_object(),"Expected object");
        if(schema.contains("required"))for(auto& k:schema.at("required"))check(spec.contains(k.get<string>()),"Missing plan parameter");
        if(schema.contains("properties")){
            auto& props=schema.at("properties");
            for(auto& [name,value]:spec.items()){
                check(props.contains(name),"Unknown plan parameter");
                precheck(value,props.at(name));
            }
        }
    }else if(type=="array"){
        check(spec.is_array() && spec.size()<=schema.value("maxItems",256u),"Invalid array");
        for(auto& v:spec)precheck(v,schema.at("items"));
    }else if(type=="string"){
        check(spec.is_string() && spec.get_ref<const string&>().size()<=32768,"Expected bounded string");
        if(schema.contains("enum")){
            const auto& values=schema.at("enum");
            check(find(values.begin(),values.end(),spec)!=values.end(),"Unsupported parameter value");
        }
    }else if(type=="boolean")check(spec.is_boolean(),"Expected boolean");
    else if(type=="integer"){
        check(spec.is_number_integer() && spec>=schema.value("minimum",-2147483647LL) &&
            spec<=schema.value("maximum",4294967295LL),"Invalid plan integer");
    }
}
void region(const J& a){
    if(!a.contains("region"))return;
    auto& r=a.at("region");
    int x=bounded(r,"x",0,target.width-1),y=bounded(r,"y",0,target.height-1);
    bounded(r,"width",1,target.width-x);bounded(r,"height",1,target.height-y);
}
void conditionCheck(const J& a){
    string c=a.at("condition");
    check(conditions.count(c),"Unknown plan condition");
    region(a);
    if(c=="element_exists" || c=="element_disappears")check(hasFilter(a),"Use a specific element filter");
    if(c=="window_appears")check(a.contains("pid") || !a.value("title","").empty(),"Specify PID or title");
    if(c=="image_equals")check(!a.value("baseline","").empty(),"image_equals needs a frame_id baseline");
    if(c=="template_present")check(!a.value("template_id","").empty(),"Missing template_id");
    if(c=="title_contains" || c=="document_contains" || c=="text_contains" || c=="ocr_contains")check(!a.value("contains","").empty(),"Empty contains");
}
void validateList(const J& list,const J& stepSchema,int depth,int& count,bool refs=false){
    check(list.is_array() && depth<=3,"Invalid plan or excessive nesting");
    for(auto& s:list){
        check(++count<=64,"At most 64 steps across all branches");
        precheck(s,stepSchema);
        const string act=s.at("action");
        check(actions.count(act),"Unsupported step");
        if(s.value("pattern","")=="scroll_text_into_view")
            check(!s.value("contains","").empty(),"Missing scroll target text");
        if(s.contains("qq_chat"))check(act=="type_text" && focus::current().profile=="qq" &&
            !s.at("qq_chat").get<string>().empty() && s.at("text").get<string>().find_first_of("\r\n")==string::npos,
            "Invalid QQ draft step");
        bool conditional=act=="if" || act=="wait_for";
        bool read=conditional || act=="delay" || act=="stop" || act=="inspect_frame" || act=="screenshot";
        check(conditional==s.contains("condition"),"Use a condition only with if or wait_for");
        if(conditional)conditionCheck(s["condition"]);
        if(s.contains("require"))conditionCheck(s["require"]);
        if(s.contains("verify")){check(!read,"Only input steps can use verify");conditionCheck(s["verify"]);}
        if(s.contains("retries"))check(conditional || s.contains("require"),"Retries only apply to conditions");
        if(act=="if"){
            validateList(s.at("then"),stepSchema,depth+1,count,refs);
            if(s.contains("else"))validateList(s["else"],stepSchema,depth+1,count,refs);
        }else check(!s.contains("then") && !s.contains("else"),"Branches require if");
        if(act=="screenshot" || act=="inspect_frame"){
            if(s.contains("max_width"))bounded(s,"max_width",1,32768);
            if(s.contains("points"))for(auto& p:s.at("points")){
                J r=s.value("region",J::object());
                int x=r.value("x",0),y=r.value("y",0);
                region(s);
                bounded(p,"x",x,x+r.value("width",int(target.width))-1);
                bounded(p,"y",y,y+r.value("height",int(target.height))-1);
            }
        }
        if(act=="delay")bounded(s,"duration_ms",1,5000);
        if(act=="screenshot" || act=="inspect_frame"){
            region(s);
            if(act=="screenshot")check(depth==0 && &s==&list.back(),"Only a final screenshot is allowed");
        }
        if(s.contains("ref")){
            check(refs && act=="activate" && !s.contains("selector") && !s.contains("x") && !s.contains("y"),"ref only supports activate");
            int id=bounded(s,"ref",0,int(observation->elements.nodes.size())-1);
            auto& node=observation->elements.flat.at(id);
            check(node["enabled"]==true && node["password"]==false,"Disabled or private reference");
            continue;
        }
        if(read)continue;
        bool selector=s.contains("selector");
        if(selector){
            check(hasFilter(s.at("selector")) && !s.contains("x") && !s.contains("y"),"Use a selector or coordinates");
        }else{
            check(act!="activate" && act!="invoke_element" && act!="set_value","Missing selector");
            bounded(s,"x",0,target.width-1);bounded(s,"y",0,target.height-1);
        }
        if(act=="set_value"){
            check(s.contains("value"),"Missing value");
            check(!bg::policy.strict || s.contains("expected_value"),"Strict plan requires expected_value");
        }
        if(act=="type_text"){
            auto text=s.at("text").get<string>();
            check(!text.empty()&&text.size()<=4096&&wide(text).size()<=1024,"Invalid text");
        }
        if(act=="key"){
            auto name=s.at("key").get<string>();
            for(auto& c:name)c=char(tolower((unsigned char)c));
            int vk=virtualKey(name);
            check(vk!=VK_SHIFT&&vk!=VK_CONTROL&&vk!=VK_MENU,"Only single nonmodifier keys in a plan");
        }
        if(act=="scroll")check(bounded(s,"steps",-100,100)!=0,"Zero scroll");
        if(act=="drag"){
            bounded(s,"to_x",0,target.width-1);bounded(s,"to_y",0,target.height-1);
            if(s.contains("steps"))bounded(s,"steps",1,100);
        }
    }
}
struct Scope {
    session::State& lane=*session::ctx;
    Scope(int timeout){
        lane.planEpoch=lane.userEpoch.load();
        lane.deadline=GetTickCount64()+timeout;
        lane.inPlan=true;
    }
    ~Scope(){lane.inPlan=false;discard();}
};
struct Plan {
    J log=J::array(),image;
    int active=0;
    string expectedTitle;
    bool partial=false;
    Elements refs;
    void safe(){
        session::guard();
        validate();
        check(!blockingPopup(),"Unexpected related popup; inspect before continuing");
        check(titleOf(target.h)==expectedTitle,"Window title changed unexpectedly");
    }
    J observe(J test,int retries){
        if(retries && deltaCondition(test.at("condition")))test=baselineFor(test);
        for(int i=0;;++i){
            J answer=waitFor(test);
            answer["attempts"]=i+1;
            if(answer.at("matched")==true || i>=retries)return answer;
        }
    }
    J inputStep(J s,string action){
        safe();
        if(s.contains("ref")){
            // Keep the original COM identity for the entire batch. elementAction
            // rechecks process, privacy, live properties and CompareElements.
            observation->elements=refs;
            s["element_id"]=s.at("ref");
            s["action"]="invoke";
            safe();
            partial=true;
            focus::uia();
            return elementAction("invoke_element",s);
        }
        if(s.contains("selector")){
            auto& filter=s.at("selector");
            discard();
            observation->elements.scan(false,filter.value("max_nodes",150));
            auto& tree=observation->elements;
            auto matches=tree.find(filter);
            check(!tree.limited && matches.size()==1,"Selector missing, ambiguous or incomplete");
            auto& n=matches.front();
            check(n["enabled"]==true && n["password"]==false,"Disabled or private element");
            int index=n.at("element_id");
            auto e=tree.nodes[index];
            check(!privateNode(e.Get()),"Private control");
            if(action=="click" && s.value("button","left")=="left" &&
               (focus::current().requested=="auto" || focus::current().route=="accessibility"))action="activate";
            if(action=="activate"){
                // Choose before dispatch. A failed Invoke may already have acted.
                action=pattern<IUIAutomationInvokePattern>(e.Get(),UIA_InvokePatternId)?"invoke_element":"click";
            }
            if(action=="invoke_element" || action=="set_value"){
                s["element_id"]=index;
                s["action"]=s.value("pattern","invoke");
                safe();
                partial=true;
                focus::uia();
                return elementAction(action,s);
            }
            auto rect=n.at("rect");
            check(rect[2]>0 && rect[3]>0,"Element is offscreen");
            s["x"]=rect[0].get<int>()+rect[2].get<int>()/2;
            s["y"]=rect[1].get<int>()+rect[3].get<int>()/2;
            remember();
            ensureState({{"state_id",observation->snapshot}},true);
        }
        safe();
        discard();
        if(action=="key" || action=="type_text"){
            auto h=get<0>(locate(s.at("x"),s.at("y")));
            wchar_t cls[64]{};
            GetClassNameW(h,cls,64);
            check(_wcsicmp(cls,L"Edit") || !(GetWindowLongPtrW(h,GWL_STYLE)&ES_PASSWORD),"Password control");
        }
        partial=true;
        s["action"]=action;
        if(action=="click" || action=="double_click" || action=="move" || action=="hover")return pointer(s);
        return input(action,s);
    }
    void run(const J& list){
        for(const auto& s:list){
            session::guard();
            auto start=Clock::now();
            string act=s.at("action");
            active=int(log.size())+1;
            J entry={{"index",active},{"action",act}};
            int attempts=s.value("retries",0);
            if(s.contains("require")){
                auto r=observe(s.at("require"),attempts);
                check(r["matched"]==true,"Required condition failed");
                entry["require"]=r;
            }
            if(act=="stop")throw runtime_error("Stopped by plan");
            else if(act=="if" || act=="wait_for"){
                J cond=s.at("condition");
                if(act=="if" && !cond.contains("timeout_ms"))cond["timeout_ms"]=1;
                auto r=observe(cond,attempts);
                bool ok=r["matched"];
                entry["condition"]=r;
                entry["elapsed_ms"]=elapsedMs(start);
                log.push_back(entry);
                if(act=="if"){
                    if(ok)run(s.at("then"));
                    else if(s.contains("else"))run(s.at("else"));
                }else check(ok,"Wait timed out");
                continue;
            }else if(act=="delay"){
                int delay=s.at("duration_ms");
                while(elapsedMs(start)<delay){
                    session::guard();
                    HANDLE wake[]={session::emergency,session::ctx->signals->interrupt};
                    WaitForMultipleObjects(2,wake,FALSE,DWORD(clamp(delay-elapsedMs(start),1.,25.)));
                }
            }else if(act=="screenshot"){
                image=screenshot(s,passwordMasks());
                entry["screenshot"]=*imageReport;
            }else if(act=="inspect_frame")entry["frame"]=vision::inspectFrame(s);
            else{
                auto test=s.contains("verify")?baselineFor(s.at("verify")):J::object();
                entry["result"]=inputStep(s,act);
                if(!test.empty()){
                    auto r=waitFor(test);
                    entry["verification"]=r;
                    if(!r["matched"].get<bool>()){
                        entry["elapsed_ms"]=elapsedMs(start);
                        log.push_back(entry);
                        throw runtime_error("Postcondition failed; input not retried");
                    }
                    bg::action.verified=true;
                    if(test["condition"]=="title_changed" || test["condition"]=="title_contains")expectedTitle=titleOf(target.h);
                }
                partial=false;
            }
            entry["elapsed_ms"]=elapsedMs(start);
            log.push_back(move(entry));
        }
    }
};
J response(J metadata,J image,bool fail=false){
    J content=J::array({J{{"type","text"},{"text",metadata.dump()}}});
    if(!image.is_null())content.push_back(move(image));
    return {{"content",move(content)},{"isError",fail}};
}
J execute(const J& raw,const J& schema){
    auto args=compact::decode(raw);
    auto start=Clock::now();
    session::guard();validate();
    check(!session::ctx->dragging,"Finish current drag first");
    {lock_guard<mutex> g(session::ctx->buttonLock);check(!session::ctx->heldControl,"Release held button before plan");}
    precheck(args,schema);
    check(!args.at("steps").empty() && !args.value("request_id","").empty(),"Provide steps and a unique request_id");
    int count=0;
    validateList(args.at("steps"),schema.at("properties").at("steps").at("items"),0,count,args.contains("state_id"));
    Scope scope(args.value("timeout_ms",30000));
    Plan plan;
    plan.expectedTitle=titleOf(target.h);
    reserveRequest(args);
    if(args.contains("state_id"))plan.refs=observation->elements;
    ++runtime->plans;
    J summary;
    bool failed=false;
    try{
        plan.run(args.at("steps"));
        session::guard();
    }catch(const exception& e){
        failed=true;
        ++runtime->aborted;
        summary["error"]=e.what();
        summary["stopped_at"]=plan.active;
        summary["operation_may_be_partial"]=plan.partial;
        plan.image=nullptr;
    }
    summary["transaction"]=bg::action.report(failed);
    summary["ok"]=!failed;
    summary["agent_id"]=*currentId;
    compact::summarize(summary,plan.log,args.value("response","debug"),failed);
    summary["elapsed_ms"]=elapsedMs(start);
    return response(move(summary),move(plan.image),failed);
}
}
