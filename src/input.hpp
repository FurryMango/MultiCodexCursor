#pragma once
void post(HWND h,UINT msg,WPARAM key,LPARAM data){
    check(PostMessageW(h,msg,key,data),"Message delivery failed; operation may be partial");
}
int bounded(const J& args,const char* field,int low,int high){
    const auto& n=args.at(field);
    check(n.is_number_integer() && n>=low && n<=high,"Integer out of range");
    return n.get<int>();
}
J input(const string& name,const J& args){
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
    J result={{"control",uintptr_t(h)},{"posted",true}};
    if(name=="scroll"){
        int delta=bounded(args,"steps",-100,100)*WHEEL_DELTA;
        check(delta!=0 && sx>=-32768 && sx<=32767 && sy>=-32768 && sy<=32767,"Invalid wheel input");
        session::point(x,y);
        post(h,WM_MOUSEWHEEL,MAKEWPARAM(0,delta),MAKELPARAM(sx,sy));
    }else if(name=="drag"){
        int dx=bounded(args,"to_x",0,32767)-x,dy=bounded(args,"to_y",0,32767)-y;
        check(x+dx<target.width && y+dy<target.height,"Endpoint outside client");
        int steps=args.contains("steps")?bounded(args,"steps",1,100):16;
        session::point(x,y,true,true);
        post(h,WM_LBUTTONDOWN,MK_LBUTTON,lp);
        try{
            for(int i=1;i<=steps;++i){
                Sleep(10);
                guard();
                POINT pt{sx+dx*i/steps,sy+dy*i/steps};
                check(ScreenToClient(h,&pt) && pt.x>=-32768 && pt.x<=32767 &&
                      pt.y>=-32768 && pt.y<=32767,"Invalid drag coordinate");
                lp=MAKELPARAM(pt.x,pt.y);
                session::point(x+dx*i/steps,y+dy*i/steps,false,true);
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
        static const map<string,int> keys={{"enter",VK_RETURN},{"tab",VK_TAB},{"escape",VK_ESCAPE},
            {"backspace",VK_BACK},{"space",VK_SPACE},{"delete",VK_DELETE},{"home",VK_HOME},{"end",VK_END},
            {"left",VK_LEFT},{"right",VK_RIGHT},{"up",VK_UP},{"down",VK_DOWN},
            {"pageup",VK_PRIOR},{"pagedown",VK_NEXT}};
        string key=args.at("key");
        auto it=keys.find(key);
        check(it!=keys.end(),"Unsupported key");
        int vk=it->second;
        LPARAM flags=1|(MapVirtualKeyW(vk,MAPVK_VK_TO_VSC)<<16);
        if(vk>=VK_PRIOR) flags|=1<<24;
        post(h,WM_KEYDOWN,vk,flags);
        post(h,WM_KEYUP,vk,flags|0xc0000000u);
    }
    return result;
}
