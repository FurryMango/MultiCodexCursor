#pragma once
void post(HWND h,UINT msg,WPARAM key,LPARAM data){
    check(PostMessageW(h,msg,key,data),"Message delivery failed; operation may be partial");
    bg::action.mark("window_message");
}
int bounded(const J& args,const char* field,int low,int high){
    const auto& n=args.at(field);
    check(n.is_number_integer() && n>=low && n<=high,"Integer out of range");
    return n.get<int>();
}
#include "windows.hpp"
#include "focus.hpp"
#include "pointer.hpp"
#include "qq_draft.hpp"
J input(const string& name,const J& args){
    Timing timing{"dispatch"};
    int x=bounded(args,"x",0,32767),y=bounded(args,"y",0,32767);
    auto [h,lp,sx,sy]=locate(x,y);
    auto guard=[&](){
        session::guard();
        validate();
        POINT pt{x,y};
        check(ClientToScreen(target.h,&pt) && pt.x==sx && pt.y==sy &&
              inspect(h).pid==target.pid && GetAncestor(h,GA_ROOT)==target.h,"Window changed");
    };
    guard();
    if(name=="type_text" && args.contains("qq_chat"))return qqdraft::write(args,{sx,sy});
    bg::raw(h,name=="type_text"||name=="key");
    focus::Pulse pulse(h,name=="type_text"||name=="key");
    guard();
    J result={{"control",uintptr_t(h)},{"posted",true}};
    if(name=="scroll"){
        int delta=bounded(args,"steps",-100,100)*WHEEL_DELTA;
        check(delta!=0 && sx>=-32768 && sx<=32767 && sy>=-32768 && sy<=32767,"Invalid wheel input");
        session::point(x,y);
        post(h,args.value("axis","vertical")=="horizontal"?WM_MOUSEHWHEEL:WM_MOUSEWHEEL,MAKEWPARAM(0,delta),MAKELPARAM(sx,sy));
    }else if(name=="drag"){
        int dx=bounded(args,"to_x",0,32767)-x,dy=bounded(args,"to_y",0,32767)-y;
        check(x+dx<target.width && y+dy<target.height,"Endpoint outside client");
        int steps=args.contains("steps")?bounded(args,"steps",1,100):16;
        if(args.contains("path")){
            auto& path=args.at("path");
            check(path.is_array() && path.size()<100,"Invalid drag path");
            for(auto& p:path){bounded(p,"x",0,target.width-1);bounded(p,"y",0,target.height-1);}
            steps=(int)path.size()+1;
        }
        struct DragFlag{
            DragFlag(){session::ctx->dragging=true;}
            ~DragFlag(){session::ctx->dragging=false;}
        } flag;
        session::point(x,y,true,true);
        post(h,WM_LBUTTONDOWN,MK_LBUTTON,lp);
        try{
            for(int i=1;i<=steps;++i){
                if(auto ms=session::ctx->stride(10))Sleep(ms);
                guard();
                int tx=x+dx*i/steps,ty=y+dy*i/steps;
                if(args.contains("path") && i<steps){
                    auto& p=args.at("path").at(i-1);
                    tx=bounded(p,"x",0,target.width-1);
                    ty=bounded(p,"y",0,target.height-1);
                }
                POINT pt{sx+tx-x,sy+ty-y};
                check(ScreenToClient(h,&pt) && pt.x>=-32768 && pt.x<=32767 &&
                      pt.y>=-32768 && pt.y<=32767,"Invalid drag coordinate");
                lp=MAKELPARAM(pt.x,pt.y);
                session::point(tx,ty,false,true);
                post(h,WM_MOUSEMOVE,MK_LBUTTON,lp);
            }
        }catch(...){
            DWORD pid=0;
            if(GetWindowThreadProcessId(h,&pid) && pid==target.pid) PostMessageW(h,WM_LBUTTONUP,0,lp);
            throw;
        }
        post(h,WM_LBUTTONUP,0,lp);
    }else if(name=="type_text"){
        auto text=args.at("text").get<string>();
        check(!text.empty() && text.size()<=4096 && text.find(char(0))==string::npos && IsWindowUnicode(h),
              "Expected nonempty UTF-8 text and a Unicode window");
        wstring units(1024,0);
        int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),(int)text.size(),units.data(),1024);
        check(count>0,"Invalid UTF-8 or over 1024 UTF-16 units");
        for(int i=0;i<count;++i){
            guard();
            if(units[i]=='\n' && i && units[i-1]=='\r') continue;
            post(h,WM_CHAR,units[i]=='\n'?'\r':units[i],1);
        }
        result["units"]=count;
    }else{
        check(name=="key","Unknown tool");
        chord(h,args.at("key").get<string>(),result);
    }
    pulse.complete(result);
    return result;
}
