#pragma once
#include "ocr.hpp"

// 16px tiles make a compact, reproducible visual baseline. Ignore unused
// alpha bytes in GDI frames. Hashes are change detectors, not trust tokens.
namespace vision {
constexpr int tile=16;
uint64_t mix(uint64_t n,uint64_t value){return (n^value)*1099511628211ULL;}
Digest fingerprint(const Patch& p){
    Timing timer{"fingerprint"};
    Digest d{p.x,p.y,p.w,p.h};
    uint64_t total=14695981039346656037ULL;
    for(int n:{p.x,p.y,p.w,p.h})total=mix(total,n);
    for(int y=0;y<p.h;y+=tile)for(int x=0;x<p.w;x+=tile){
        uint64_t h=14695981039346656037ULL;
        for(int j=y;j<min(y+tile,p.h);++j)for(int i=x;i<min(x+tile,p.w);++i)
            h=mix(h,p.at(i,j)&0xffffff);
        d.tiles.push_back(h);
        total=mix(total,h);
    }
    d.id=to_string(total);
    return d;
}
struct Diff {
    int left=0,top=0,w=0,h=0,count=0;
    bool reset=false;
};
Diff changed(const Digest& prev,const Digest& now,const string& since){
    if(since.empty() || since!=prev.id || prev.w!=now.w || prev.h!=now.h ||
       prev.x!=now.x || prev.y!=now.y)return {0,0,now.w,now.h,int(now.tiles.size()),true};
    int l=now.w,t=now.h,r=0,b=0,count=0,cols=(now.w+tile-1)/tile;
    for(int i=0;i<int(now.tiles.size());++i){
        if(now.tiles[i]==prev.tiles[i])continue;
        int x=i%cols*tile,y=i/cols*tile;
        l=min(l,x);t=min(t,y);r=max(r,x+tile);b=max(b,y+tile);++count;
    }
    if(!count)return {};
    return {l,t,min(r,now.w)-l,min(b,now.h)-t,count};
}
Patch crop(const Patch& p,Diff d){
    Patch out{p.x+d.left,p.y+d.top,d.w,d.h};
    out.pixels.resize(size_t(d.w)*d.h);
    for(int y=0;y<d.h;++y)copy_n(&p.pixels[(y+d.top)*p.w+d.left],d.w,&out.pixels[y*d.w]);
    return out;
}
bool similar(DWORD a,DWORD b,int tolerance){
    for(int shift:{0,8,16})if(abs(int((a>>shift)&255)-int((b>>shift)&255))>tolerance)return false;
    return true;
}
// Exact scale. Use sparse anchors for early rejection, then verify every
// pixel. Bound worst-case work for repeated patterns.
J match(const Patch& src,const string& id,int tolerance){
    Timing timer{"match"};
    auto& store=runtime->templates;
    auto it=find_if(store.begin(),store.end(),[&](auto& pair){return pair.first==id;});
    check(it!=store.end(),"Unknown or expired template_id");
    auto& t=it->second;
    check(tolerance>=0 && tolerance<=64,"Invalid channel tolerance");
    int comparisons=0;
    auto test=[&](int x,int y,int col,int row){
        check(++comparisons<=80000000,"Template search too broad; narrow the region");
        return similar(src.at(x+col,y+row),t.at(col,row),tolerance);
    };
    for(int y=0;y<=src.h-t.h;++y){
        if(!(y%32))session::guard();
        for(int x=0;x<=src.w-t.w;++x){
            if(!test(x,y,0,0)||!test(x,y,t.w-1,t.h-1)||!test(x,y,t.w/2,t.h/2))continue;
            bool ok=true;
            for(int j=0;j<t.h && ok;++j)for(int i=0;i<t.w;++i)
                if(!test(x,y,i,j)){ok=false;break;}
            if(ok)return {{"matched",true},{"rect",{x+src.x,y+src.y,t.w,t.h}}};
        }
    }
    return {{"matched",false}};
}
Patch observe(const J& args,J& meta){
    session::guard();
    validate();
    auto p=readPatch(args,passwordMasks(),meta);
    session::guard();
    return p;
}
J inspectFrame(const J& args,J* image=nullptr){
    J info=J::object();
    auto p=observe(args,info);
    auto digest=fingerprint(p);
    auto delta=changed(runtime->last,digest,args.value("since",""));
    info["frame_id"]=digest.id;
    info["region"]={p.x,p.y,p.w,p.h};
    info["reset"]=delta.reset;
    info["changed_tiles"]=delta.count;
    if(delta.count)info["changed_region"]={p.x+delta.left,p.y+delta.top,delta.w,delta.h};
    if(args.contains("template_id"))info["match"]=match(p,args["template_id"],args.value("tolerance",0));
    if(args.value("ocr",false))info["ocr"]=ocr::recognize(p,args.value("language",""));
    if(args.contains("points")){
        auto& points=args.at("points");
        check(points.is_array() && points.size()<=256,"Expected up to 256 sample points");
        J colors=J::array();
        for(auto& point:points){
            int x=bounded(point,"x",p.x,p.x+p.w-1),y=bounded(point,"y",p.y,p.y+p.h-1);
            DWORD color=p.at(x-p.x,y-p.y);
            colors.push_back({(color>>16)&255,(color>>8)&255,color&255});
        }
        info["rgb"]=move(colors);
    }
    if(image && args.value("include_image",false) && delta.count){
        auto reduced=crop(p,delta);
        *image=encodePNG(reduced,args,info);
    }
    if(args.value("save_template",false)){
        check(p.w<=512 && p.h<=512,"Template region must fit 512x512");
        auto id=*currentId+"-patch-"+to_string(++sequence);
        runtime->templates.emplace_back(id,move(p));
        if(runtime->templates.size()>4)runtime->templates.pop_front();
        info["template_id"]=id;
    }
    runtime->last=move(digest);
    return info;
}
}
