#pragma once
#include "events.hpp"
#include "vision.hpp"

bool deltaCondition(string c){
    return c=="title_changed" || c=="document_changed" || c=="text_changed" || c=="image_changed";
}
bool visualCondition(string c){
    return c=="image_equals" || c=="image_changed" || c=="image_stable" || c=="animation_finished" || c=="motion" || c=="template_present" || c=="ocr_contains";
}
string textStamp(const Elements& t){
    string text;
    for(size_t i=0;i<t.nodes.size();++i){
        auto& n=t.flat[i];
        if(n["password"]==true)continue;
        text+=n["name"].get<string>();
        if(n["control_type_id"]==UIA_EditControlTypeId)text+=elementText(t.nodes[i].Get(),false);
        text+='\n';
    }
    return text;
}
J baselineFor(J condition){
    if(condition.contains("baseline"))return condition;
    string c=condition.at("condition");
    if(c=="image_changed"){
        J info=J::object();
        condition["baseline"]=vision::fingerprint(vision::observe(condition,info)).id;
    }else if(c=="title_changed")condition["baseline"]=titleOf(target.h);
    else if(c=="document_changed"){
        Elements t;t.scan(true,condition.value("max_nodes",150));
        condition["baseline"]=documentStamp(t);
    }else if(c=="text_changed"){
        Elements t;t.scan(false,condition.value("max_nodes",150));
        condition["baseline"]=textStamp(t);
    }
    return condition;
}
bool blockingPopup(){
    auto popup=GetLastActivePopup(target.h);
    if(popup && popup!=target.h && IsWindowVisible(popup) && GetAncestor(popup,GA_ROOTOWNER)==target.h)return true;
    for(auto& w:windows(true)){
        string cls=w["class"];
        if(w["owner"]==uintptr_t(target.h) || cls=="#32768" || cls=="#32770")return true;
    }
    return false;
}
J waitFor(const J& a){
    Timing timer{"wait"};
    const string c=a.at("condition");
    const bool visual=visualCondition(c);
    const bool document=c=="document_changed" || c=="document_contains";
    const bool stable=c=="ui_stable" || c=="image_stable" || c=="animation_finished";
    const auto start=Clock::now();
    int timeout=clamp(a.value("timeout_ms",5000),1,60000);
    int fallback=clamp(a.value("interval_ms",visual?50:150),10,2000);
    int stableMs=clamp(a.value("stable_ms",visual?250:500),20,60000);
    bool adaptive=a.value("adaptive",false) && visual && stable && !a.contains("stable_ms");
    if(adaptive)stableMs=clamp(int(2.5*runtime->cadence),80,400);
    int changes=0,wakes=0;
    int need=clamp(a.value("min_changes",2),1,100);
    double lastChange=0;
    string base,last;
    UIEvents events;
    WindowEvents windowsWatch(c=="window_appears",a.value("pid",0u));
    struct Waiting {
        Waiting(){session::ctx->waiting=true;}
        ~Waiting(){session::ctx->waiting=false;}
    } waiting;
    for(int attempt=0;;++attempt){
        session::checkRun();
        check(!session::stopped()&&!session::ctx->manual,"Paused while waiting");
        if(session::ctx->inPlan)session::guard();
        bool ok=false,wgc=false;
        string stamp;
        if(c=="window_appears"){
            for(auto& w:windows())if((!a.contains("pid")||w["pid"]==a["pid"]) &&
                w["title"].get<string>().find(a.value("title",""))!=string::npos){ok=true;break;}
        }else if(c=="window_closed")ok=!identity(target);
        else if(c=="popup_appears"){check(identity(target),"Window closed");ok=blockingPopup();}
        else{
            validate();
            if(c=="title_changed")stamp=titleOf(target.h);
            else if(c=="title_contains"){
                auto part=a.at("contains").get<string>();
                ok=!part.empty()&&titleOf(target.h).find(part)!=string::npos;
            }else if(visual){
                J meta=J::object();
                auto p=vision::observe(a,meta);
                check(!meta.value("cloaked",false),"DWM cloaked. Cannot verify stale pixels. Use document_changed or document_contains.");
                wgc=meta["backend"]=="wgc";
                if(c=="template_present")ok=vision::match(p,a.at("template_id"),a.value("tolerance",0))["matched"];
                else if(c=="ocr_contains"){
                    auto part=a.at("contains").get<string>();
                    check(!part.empty(),"Empty OCR condition");
                    auto text=ocr::recognize(p,a.value("language",""))["text"].get<string>();
                    ok=text.find(part)!=string::npos;
                }else stamp=vision::fingerprint(p).id;
            }else{
                if(!attempt && timeout>1)events.subscribe();
                Elements t;t.scan(document,a.value("max_nodes",150));
                if(document){
                    stamp=documentStamp(t);
                    if(c=="document_contains"){
                        auto part=a.at("contains").get<string>();
                        check(!part.empty(),"Empty document condition");
                        ok=t.document.find(part)!=string::npos;
                    }
                }else if(c=="element_exists"||c=="element_disappears"){
                    bool found=!t.find(a).empty();
                    ok=c=="element_exists"?found:(!found && !t.limited);
                }else if(c=="ui_stable")stamp=layout(t);
                else if(c=="text_changed")stamp=textStamp(t);
                else if(c=="text_contains"){
                    auto part=a.at("contains").get<string>();
                    check(!part.empty(),"Empty text condition");
                    ok=textStamp(t).find(part)!=string::npos;
                }else throw runtime_error("Unknown wait condition");
            }
            if(!attempt)base=a.value("baseline",stamp);
            if(stable || c=="motion"){
                if(!attempt || last!=stamp){
                    if(attempt){
                        ++changes;
                        double gap=elapsedMs(start)-lastChange;
                        if(adaptive && gap<500){
                            runtime->cadence=.75*runtime->cadence+.25*gap;
                            stableMs=clamp(int(2.5*runtime->cadence),80,400);
                        }
                    }
                    lastChange=elapsedMs(start);
                    last=stamp;
                }
                ok=stable?elapsedMs(start)-lastChange>=stableMs:changes>=need;
                if(c=="animation_finished")ok=ok && changes>=need;
            }else if(c=="image_equals")ok=stamp==a.at("baseline").get<string>();
            else if(deltaCondition(c))ok=stamp!=base;
        }
        session::checkRun();
        if(session::ctx->inPlan)session::guard();
        double elapsed=elapsedMs(start);
        if(ok || elapsed>=timeout){
            J r={{"matched",ok},{"timed_out",!ok},{"elapsed_ms",elapsed},{"checks",attempt+1},
                 {"event_wakes",wakes},{"changes",changes},{"uia_subscribed",events.structure||events.properties}};
            if(stable)r["stable_ms"]=stableMs;
            if(document)r["document_id"]=stamp;
            if(visual && !stamp.empty())r["frame_id"]=stamp;
            return r;
        }
        double remaining=min<double>(fallback,timeout-elapsed);
        if(stable && (c!="animation_finished" || changes>=need))
            remaining=min(remaining,stableMs-(elapsed-lastChange));
        if(session::ctx->inPlan){
            auto now=GetTickCount64();
            remaining=min(remaining,double(session::ctx->deadline>now?session::ctx->deadline-now:0));
        }
        if(windowsWatch.wait(DWORD(max(1.,ceil(remaining))),wgc))++wakes;
    }
}
