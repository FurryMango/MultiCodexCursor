#pragma once
// Bound to a lane, never shared between agents. Only numeric diagnostics are kept.
using Clock=chrono::steady_clock;
double elapsedMs(Clock::time_point begin){
    return chrono::duration<double,milli>(Clock::now()-begin).count();
}
struct Samples {
    double total=0,peak=0,last=0;
    uint64_t count=0;
    deque<double> recent;
    double pct(double fraction)const{
        if(recent.empty())return 0;
        auto v=recent;auto i=size_t(ceil(v.size()*fraction))-1;
        nth_element(v.begin(),v.begin()+i,v.end());return v[i];
    }
    void add(double ms){recent.push_back(ms);if(recent.size()>256)recent.pop_front();++count;last=ms;total+=ms;peak=max(peak,ms);}
    J report()const{return {{"p50_ms",pct(.5)},{"p95_ms",pct(.95)},{"p99_ms",pct(.99)},{"count",count},{"mean_ms",total/max<uint64_t>(1,count)},{"max_ms",peak},{"last_ms",last},{"total_ms",total}};}
};
struct Patch {
    int x=0,y=0,w=0,h=0;
    vector<DWORD> pixels;
    DWORD at(int col,int row)const{return pixels[row*w+col];}
};
struct Digest {
    int x=0,y=0,w=0,h=0;
    vector<uint64_t> tiles;
    string id;
};
struct Runtime {
    wgc::Cache video;
    ComPtr<IUIAutomation> maskApi;
    ComPtr<IUIAutomationCondition> password;
    ComPtr<IUIAutomationCacheRequest> maskCache;
    Digest last,delivered,prepared;
    J watch;
    Patch preparedPixels;
    uint64_t preparedHits=0;
    int interval=100,updates=0;
    uint64_t samples=0,changes=0,watchErrors=0,ocrHits=0,received=0,sent=0;
    double cadence=40;
    deque<pair<string,J>> recognized;
    Clock::time_point updated{};
    bool watching()const{return watch.is_object();}
    deque<pair<string,Patch>> templates;
    map<string,Samples> times;
    uint64_t cacheHits=0,frames=0,plans=0,aborted=0;
    size_t queued=0;
    void release(){
        video.stream.reset();last={};templates.clear();
        watch=nullptr;preparedPixels={};prepared={};delivered={};recognized.clear();
        interval=100;updates=0;cadence=40;updated={};
    }
    J report(){
        J stages=J::object();
        for(auto& [name,s]:times)stages[name]=s.report();
        return {{"agent_id",*currentId},{"timings",stages},{"wgc_starts",video.starts},
            {"stream_open",bool(video.stream)},{"frames_read",frames},{"cache_hits",cacheHits},
            {"request_bytes",received},{"reply_bytes",sent},{"ocr_hits",ocrHits},
            {"watching",watching()},{"idle_samples",samples},{"idle_changes",changes},{"idle_errors",watchErrors},
            {"interval_ms",interval},{"cadence_ms",cadence},{"prepared_id",prepared.id},{"prepared_hits",preparedHits},
            {"plans",plans},{"aborted",aborted},{"queued_at_submit",queued}};
    }
};
thread_local Runtime* runtime=nullptr;
struct Timing {
    const char* stage;
    Clock::time_point begin=Clock::now();
    ~Timing(){if(runtime)runtime->times[stage].add(elapsedMs(begin));}
};
struct SpeedScope {
    bool changed=false;
    session::Speed previous=session::ctx->speed;
    explicit SpeedScope(const J& args){
        changed=args.contains("speed");
        if(changed)session::ctx->speed=session::speedOf(args.at("speed"));
    }
    ~SpeedScope(){if(changed)session::ctx->speed=previous;}
};
