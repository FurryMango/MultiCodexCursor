#pragma once
namespace observer {
// Nearest-neighbour model with small colour and texture features. No image files.
J features(const Patch& p){
    check(p.w>=8&&p.h>=8,"Region too small");
    vector<int> f;
    for(int y=0;y<8;y++)for(int x=0;x<8;x++){
        int sum[3]={},n=0;
        for(int iy=y*p.h/8;iy<(y+1)*p.h/8;iy++)for(int ix=x*p.w/8;ix<(x+1)*p.w/8;ix++){
            DWORD c=p.at(ix,iy);for(int k=0;k<3;k++)sum[k]+=(c>>(8*k))&255;n++;
        }
        for(auto v:sum)f.push_back((v/n)/16);
    }
    return f;
}
J visual(const J& a){
    auto mode=a.value("mode","classify");
    J info=J::object();
    auto p=vision::observe(a,info);
    if(mode=="progress"){
        auto color=a.value("rgb","");
        check(color.size()==6&&color.find_first_not_of("0123456789abcdefABCDEF")==string::npos,"Supply RGB fill color");
        DWORD rgb=stoul(color,nullptr,16);
        int total=0,tol=clamp(a.value("tolerance",30),0,120);
        for(int x=0;x<p.w;x++){
            int filled=0;
            for(int y=0;y<p.h;y++){
                DWORD px=p.at(x,y);int d=0;
                for(int k=0;k<24;k+=8)d=max(d,abs(int((px>>k)&255)-int((rgb>>k)&255)));
                if(d<=tol)filled++;
            }
            if(filled*2>=p.h)total++;
        }
        return {{"fraction",double(total)/p.w},{"columns",p.w},{"method","fill_color"}};
    }
    auto f=features(p);auto app=appName(target.pid);
    local::Lock lock;
    auto model=local::read("vision");
    auto examples=model.value(app,J::object());
    if(mode=="learn"||mode=="forget"){
        string label=a.at("label");check(local::valid(label)&&a.value("confirm",false),"Confirm named local template");
        if(mode=="learn"){
            check(examples.size()<128||examples.contains(label),"Template limit reached");
            examples[label]=f;
        }else examples.erase(label);
        model[app]=examples;local::save("vision",model);
        return {{"classes",examples.size()}};
    }
    double best=-1;string label;
    for(auto& [name,v]:examples.items()){
        if(v.size()!=f.size())continue;
        double d=0;for(int i=0;i<192;i++)d+=abs(f[i].get<int>()-v[i].get<int>());
        double score=1-d/(15*192);
        if(score>best){best=score;label=name;}
    }
    return {{"matched",best>=.92},{"closest",label},{"similarity",max(0.,best)},{"method","nearest_8x8_rgb4"}};
}
struct Watch{
    unique_ptr<UIEvents> uia;
    J config;
    string title,frame,layoutId,dialogs,progress;
    uint64_t sequence=0,seen=0,dropped=0,last=0;
    deque<J> changes;
    void sample(bool first=false){
        auto now=GetTickCount64();
        if(!first&&now-last<(unsigned)config.value("interval_ms",250))return;
        last=now;
        J kinds=J::array(),percent=nullptr;
        if(!identity(target)){if(title!="closed"){kinds.push_back("closed");title="closed";}}
        else{
            auto epoch=session::ctx->signals->changes.load();
            if(epoch!=seen){kinds.push_back("accessibility");seen=epoch;}
            auto detect=[&](string& old,const string& value,const char* name){
                if(old!=value){kinds.push_back(name);old=value;}
            };
            detect(title,digest(titleOf(target.h)),"title");
            detect(dialogs,digest(windows(true)),"dialogs");
            if(config.value("elements",false)){
                Elements e;e.scan(false,120);detect(layoutId,digest(e.flat),"elements");
            }
            if(config.contains("rgb")){
                auto fields=config;fields["mode"]="progress";
                auto state=visual(fields);percent=lround(100.*state.at("fraction").get<double>());
                detect(progress,percent.dump(),"progress");
            }
            if(config.value("frames",false)){
                J meta=J::object();auto p=vision::observe(config,meta);
                detect(frame,vision::fingerprint(p).id,"frame");
            }
        }
        if(first||kinds.empty())return;
        if(changes.size()>=128){changes.pop_front();dropped++;}
        changes.push_back({{"seq",++sequence},{"at",local::now()},{"changes",kinds},{"progress_percent",percent}});
    }
    J poll(const J& args,bool wait){
        auto timeout=wait?clamp(args.value("timeout_ms",3000),0,60000):0;
        auto end=GetTickCount64()+timeout;
        do{
            session::guard();sample();
            if(!changes.empty()||GetTickCount64()>=end)break;
            HANDLE handles[]={session::emergency,session::ctx->signals->interrupt,session::ctx->signals->ui};
            WaitForMultipleObjects(3,handles,FALSE,50);
        }while(true);
        J result=J::array();
        while(!changes.empty()){
            result.push_back(changes.front());changes.pop_front();if(wait)break;
        }
        return {{"events",result},{"dropped",dropped},{"remaining",changes.size()}};
    }
};
J start(J args,unique_ptr<Watch>& watch){
    args["interval_ms"]=clamp(args.value("interval_ms",250),100,5000);
    check(!args.contains("rgb")||args.contains("region"),"Supply a progress ROI");
    auto w=make_unique<Watch>();
    w->config=args;w->uia=make_unique<UIEvents>();w->uia->subscribe();w->sample(true);
    watch=move(w);
    return {{"watching",true},{"uia",watch->uia->structure||watch->uia->properties},{"interval_ms",args["interval_ms"]}};
}
}
