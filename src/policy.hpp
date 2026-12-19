#pragma once
#include <future>

// Only immutable feature vectors reach this pool. HWNDs, COM and all input
// stay on the owning lane. Each of the 16 lanes can enqueue at most one job.
namespace policy {
using Features=vector<int>;
struct Sample {Features rgb; int action,after;};
struct Decision {int index=-1; int distance=256;};
struct Model {
    vector<Sample> samples;
    int tolerance;
    Decision predict(const Features& rgb,int posted)const{
        Decision best;
        bool tie=false;
        for(int i=0;i<int(samples.size());++i){
            int d=0;
            auto& sample=samples[i];
            if(sample.after>=0 && sample.after!=posted)continue;
            for(size_t j=0;j<rgb.size();++j){
                d=max(d,abs(rgb[j]-sample.rgb[j]));
                if(d>tolerance || d>best.distance)break;
            }
            if(d>tolerance)continue;
            if(d<best.distance){best={i,d};tie=false;}
            else if(d==best.distance && samples[best.index].action!=sample.action)tie=true;
        }
        return tie?Decision{}:best;
    }
};
class Scheduler {
    mutex lock;
    condition_variable ready;
    bool closing=false;
    deque<packaged_task<Decision()>> jobs;
    vector<thread> workers;
    void work(){
        for(;;){
            unique_lock<mutex> guard(lock);
            ready.wait(guard,[&]{return closing || !jobs.empty();});
            if(jobs.empty())return;
            auto job=move(jobs.front());
            jobs.pop_front();
            guard.unlock();
            job();
        }
    }
    void finish(){
        {lock_guard<mutex> guard(lock);closing=true;}
        ready.notify_all();
        for(auto& t:workers)t.join();
    }
public:
    Scheduler(){
        try{for(int i=0;i<2;i++)workers.emplace_back([this]{work();});}
        catch(...){finish();throw;}
    }
    ~Scheduler(){finish();}
    future<Decision> submit(shared_ptr<const Model> model,Features rgb,int posted){
        packaged_task<Decision()> job([model,rgb=move(rgb),posted]{return model->predict(rgb,posted);});
        auto result=job.get_future();
        {lock_guard<mutex> guard(lock);jobs.push_back(move(job));}
        ready.notify_one();
        return result;
    }
};
Scheduler& pool(){static Scheduler shared;return shared;}

J schema(J point,J region){
    auto integer=[](int lo,int hi){return J{{"type","integer"},{"minimum",lo},{"maximum",hi}};};
    auto arrayOf=[](J item,int limit){return J{{"type","array"},{"items",item},{"maxItems",limit}};};
    J s={{"type","string"}},n=integer(0,32767);
    auto input=objectSpec({{"action",{{"type","string"},{"enum",{"key","click","scroll"}}}},
        {"key",s},{"x",n},{"y",n},{"steps",integer(-100,100)}},{"action","x","y"});
    auto example=objectSpec({{"rgb",arrayOf(integer(0,255),192)},{"action",integer(0,16)},{"after",integer(0,64)}},{"rgb","action"});
    return {{"request_id",s},{"state_id",s},{"region",region},{"points",arrayOf(point,64)},
        {"examples",arrayOf(example,1024)},{"actions",arrayOf(input,16)},{"initial",input},
        {"max_actions",integer(0,64)},{"timeout_ms",integer(50,60000)},
        {"settle_ms",integer(0,2000)},{"min_interval_ms",integer(8,250)},{"max_interval_ms",integer(8,1000)},
        {"tolerance",integer(0,32)}};
}
void delay(int ms){
    HANDLE wake[]={session::emergency,session::ctx->signals->interrupt};
    WaitForMultipleObjects(2,wake,FALSE,ms);
    session::guard();
}
// Reuse the lane's BGRA staging buffer. The caller rejects every masked
// point before entering this function. No unredacted frame leaves the lane.
Features read(const vector<POINT>& points){
    Timing timing{"capture"};
    session::guard();
    validate();
    int w=target.width,h=target.height;
    check(1LL*w*h<=24000000 && !IsHungAppWindow(target.h),"Unavailable client");
    auto& video=runtime->video;
    J meta=J::object();
    check(video.capture(target.h,w,h,nullptr,meta),"WGC sample failed");
    ++runtime->frames;
    if(meta.at("cached")==true)++runtime->cacheHits;
    session::guard();
    validate();
    Features v;
    for(auto pt:points){
        auto* p=video.stream->pixels.data()+4*(pt.y*w+pt.x);
        v.insert(v.end(),{p[2],p[1],p[0]});
    }
    return v;
}
J run(const J& a,const J& spec,const J& planSpec){
    auto start=Clock::now();
    session::guard();validate();
    check(!session::ctx->dragging,"Finish current drag first");
    {lock_guard<mutex> g(session::ctx->buttonLock);check(!session::ctx->heldControl,"Release held button first");}
    plans::Scope scope(60000);
    plans::Plan plan;
    plan.expectedTitle=titleOf(target.h);
    plans::precheck(a,spec);
    session::ctx->deadline=GetTickCount64()+a.value("timeout_ms",10000);
    check(!a.at("request_id").empty()&&!a.at("examples").empty()&&!a.at("points").empty(),"Missing model or request_id");
    int limit=a.at("max_actions"),fast=a.value("min_interval_ms",12),slow=a.value("max_interval_ms",160);
    check(fast<=slow,"Inverted polling limits");
    J actions=a.at("actions");
    check(limit>0 || (!a.contains("initial") && actions.empty()),"Observation only");
    J inputs=actions;
    if(a.contains("initial"))inputs.push_back(a.at("initial"));
    int count=0;
    plans::validateList(inputs,planSpec.at("properties").at("steps").at("items"),0,count);
    plans::region(a);
    J region=a.at("region");
    int x=region["x"],y=region["y"];
    vector<POINT> points;
    for(auto& p:a.at("points"))points.push_back({bounded(p,"x",x,x+region["width"].get<int>()-1),
        bounded(p,"y",y,y+region["height"].get<int>()-1)});
    auto model=make_shared<Model>();
    model->tolerance=a.value("tolerance",0);
    for(auto& e:a.at("examples")){
        check(e.at("rgb").size()==3*points.size() && e.at("action")<=int(actions.size()),"Invalid example dimension or action");
        model->samples.push_back({e.at("rgb").get<Features>(),e.at("action"),e.value("after",-1)});
    }
    int settle=a.value("settle_ms",0);
    J result={{"agent_id",*currentId},{"ok",false},{"events",J::array()}};
    int posted=0,frames=0,backoffs=0,interval=fast,last=-1;
    Features previous;
    int confirmations=0;
    bool pending=false;
    auto send=[&](const J& step){
        check(!isCloaked(target.h),"DWM cloaked. Cannot act on potentially stale pixels.");
        check(posted<limit,"Action budget exhausted");
        plan.inputStep(step,step.at("action"));
        previous.clear();
        ++posted;pending=true;plan.partial=false;
        // Skip known animation lead-in, without delaying cancellation.
        auto until=GetTickCount64()+settle;
        for(auto now=GetTickCount64();now<until;now=GetTickCount64())
            delay(int(min<ULONGLONG>(25,until-now)));
    };
    reserveRequest(a);
    try{
        if(a.contains("initial"))send(a.at("initial"));
        for(;;){
            plan.safe();
            auto tick=Clock::now();
            // Check current privacy masks before sampling. A masked point
            // must never be confused with a legitimate black prototype.
            auto masks=passwordMasks();
            for(auto& r:masks)for(auto p:points){
                long long dx=p.x-r.at(0).get<long long>(),dy=p.y-r.at(1).get<long long>();
                check(dx<0||dy<0||dx>=r.at(2).get<int>()||dy>=r.at(3).get<int>(),"Private sample point");
            }
            auto rgb=read(points);
            ++frames;
            auto decision=pool().submit(model,rgb,posted);
            // Pipeline model execution with change detection and the safety
            // checks for the next input. Never dispatch speculatively.
            bool changed=rgb!=previous;
            if(changed)interval=fast;
            if(pending)plan.safe();
            Decision d;
            {Timing t{"policy_join"};d=decision.get();}
            session::guard();
            if(d.index<0 || d.index==last){
                if(!changed){
                    interval=min(slow,interval*2);
                    ++backoffs;
                }
                previous=move(rgb);
                int remain=interval-int(elapsedMs(tick));
                if(remain>0)delay(remain);
                continue;
            }
            // Only confirm a recognized candidate. A second read may veto
            // the first, never authorize another action from the same mask.
            delay(min(fast,20));
            auto confirmation=read(points);
            ++frames;
            ++confirmations;
            if(rgb!=confirmation && pool().submit(model,move(confirmation),posted).get().index!=d.index){
                interval=fast;
                previous.clear();
                continue;
            }
            plan.safe();
            last=d.index;
            auto action=model->samples[last].action;
            result["events"].push_back({{"example",last},{"action",action},{"distance",d.distance},{"ms",elapsedMs(start)}});
            if(!action){result["ok"]=true;pending=false;break;}
            send(actions.at(action-1));
            interval=fast;
        }
    }catch(const exception& e){result["error"]=e.what();}
    result["posted"]=posted;
    result["operation_may_be_partial"]=pending||plan.partial;
    result["frames"]=frames;
    result["backoffs"]=backoffs;
    result["confirmations"]=confirmations;
    result["elapsed_ms"]=elapsedMs(start);
    bool failed=result["ok"]!=true;
    result["transaction"]=bg::action.report(failed);
    return plans::response(move(result),nullptr,failed);
}
}
