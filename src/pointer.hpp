#pragma once
struct MouseButton { UINT down,up,twice,flag; };
MouseButton button(const string& b){
    if(b=="left")return {WM_LBUTTONDOWN,WM_LBUTTONUP,WM_LBUTTONDBLCLK,MK_LBUTTON};
    if(b=="right")return {WM_RBUTTONDOWN,WM_RBUTTONUP,WM_RBUTTONDBLCLK,MK_RBUTTON};
    if(b=="middle")return {WM_MBUTTONDOWN,WM_MBUTTONUP,WM_MBUTTONDBLCLK,MK_MBUTTON};
    throw runtime_error("Invalid mouse button");
}
J pointer(const J& a){
    Timing timing{"dispatch"};
    string action=a.value("action",a.value("click",false)?"click":"preview");
    auto& s=*session::ctx;
    if(action=="up"){
        session::releaseButton();
        return J{{"released",true}};
    }
    int x=bounded(a,"x",0,32767),y=bounded(a,"y",0,32767);
    auto pos=locate(x,y);
    auto [h,lp,sx,sy]=pos;
    auto b=button(a.value("button","left"));
    int count=a.contains("click_count")?bounded(a,"click_count",1,5):1;
    if(action=="double_click"){count=2;action="click";}
    bool press=action=="click" || action=="down";
    if(!press)session::point(x,y);
    J result={{"control",uintptr_t(h)},{"screen",{sx,sy}},{"posted",false}};
    if(action=="preview")return result;
    session::guard();

    auto verify=[&]{
        check(locate(x,y)==pos,"Window or control moved");
        session::guard();
    };
    verify();
    if(action=="down")check(focus::current().route!="pseudo_focus","Use atomic click or drag in pseudo_focus");
    bg::raw(h);
    if(bg::policy.strict && bg::cls(h,L"Button")){
        bg::allow(action=="click" && count==1 && a.value("button","left")=="left","Strict: single click only");
        bg::button(h);result["posted"]=true;return result;
    }
    focus::Pulse pulse(h,false);
    verify();
    if(press)session::point(x,y,true);
    lock_guard<mutex> lock(s.buttonLock);
    if(action=="move" || action=="hover"){
        UINT flag=0;
        if(s.heldControl){
            h=s.heldControl;
            DWORD pid=0;
            POINT p{sx,sy};
            check(GetWindowThreadProcessId(h,&pid) && pid==target.pid && GetAncestor(h,GA_ROOT)==target.h &&
                  ScreenToClient(h,&p) && p.x>=-32768 && p.y>=-32768 && p.x<=32767 && p.y<=32767,"Held control lost");
            lp=MAKELPARAM(p.x,p.y);
            s.buttonPos=lp;
            s.downTime=GetTickCount();
            flag=s.up==WM_LBUTTONUP?MK_LBUTTON:s.up==WM_RBUTTONUP?MK_RBUTTON:MK_MBUTTON;
        }
        post(h,WM_MOUSEMOVE,flag,lp);
        if(action=="hover")post(h,WM_MOUSEHOVER,flag,lp);
    }else{
        check(!s.heldControl,"Release the previous button first");
        check(action=="click"||action=="down","Unknown action");
        if(action=="down"){
            post(h,b.down,b.flag,lp);
            s.heldControl=h;s.up=b.up;s.buttonPos=lp;s.downTime=GetTickCount();
        }else{
            for(int i=0;i<count;++i){
                if(i){if(auto ms=s.stride(40))Sleep(ms);verify();}
                bool dbl=(i%2) && (GetClassLongPtrW(h,GCL_STYLE)&CS_DBLCLKS);
                post(h,dbl?b.twice:b.down,b.flag,lp);
                post(h,b.up,0,lp);
            }
        }
    }
    pulse.complete(result);
    result["posted"]=true;
    return result;
}

int virtualKey(string key){
    static const map<string,int> codes={{"enter",VK_RETURN},{"tab",VK_TAB},{"escape",VK_ESCAPE},
        {"backspace",VK_BACK},{"space",VK_SPACE},{"delete",VK_DELETE},{"home",VK_HOME},{"end",VK_END},
        {"left",VK_LEFT},{"right",VK_RIGHT},{"up",VK_UP},{"down",VK_DOWN},{"insert",VK_INSERT},
        {"pageup",VK_PRIOR},{"pagedown",VK_NEXT},{"ctrl",VK_CONTROL},{"control_l",VK_CONTROL},
        {"control",VK_CONTROL},{"shift",VK_SHIFT},{"shift_l",VK_SHIFT},{"alt",VK_MENU},{"alt_l",VK_MENU}};
    if(codes.count(key))return codes.at(key);
    if(key.size()==1 && isalnum((unsigned char)key[0]))return toupper(key[0]);
    for(int i=1;i<=12;++i)if(key=="f"+to_string(i))return VK_F1+i-1;
    throw runtime_error("Unsupported key");
}
// Trigger an enabled native menu command only when the application itself
// advertises the requested accelerator. Do not synthesize global modifiers.
UINT menuCommand(HMENU menu,const wstring& chord,int depth=0){
    if(!menu || depth>10)return 0;
    for(int i=0;i<GetMenuItemCount(menu);++i){
        if(GetMenuState(menu,i,MF_BYPOSITION)&(MF_DISABLED|MF_GRAYED))continue;
        if(auto child=GetSubMenu(menu,i)){
            if(auto id=menuCommand(child,chord,depth+1))return id;
            continue;
        }
        wchar_t text[512]{};
        GetMenuStringW(menu,i,text,512,MF_BYPOSITION);
        auto suffix=wcschr(text,L'\t');
        if(suffix && !_wcsicmp(suffix+1,chord.c_str())){
            auto id=GetMenuItemID(menu,i);
            if(id>0 && id<=65535)return id;
        }
    }
    return 0;
}
LRESULT editMessage(HWND h,UINT message,WPARAM wp,LPARAM lp){
    DWORD_PTR out=0;
    bg::action.mark("edit_message");
    check(SendMessageTimeoutW(h,message,wp,lp,SMTO_ABORTIFHUNG|SMTO_BLOCK,800,&out)!=0,"Edit request timed out; verify before retrying");
    return LRESULT(out);
}
void privateEdit(HWND h,int vk,J& result){
    check(!(GetWindowLongPtrW(h,GWL_STYLE)&ES_PASSWORD),"Password control");
    if(vk!='V'){
        DWORD start=0,end=0;
        auto packed=editMessage(h,EM_GETSEL,(WPARAM)&start,(LPARAM)&end);
        if(packed!=-1 && start==end){start=LOWORD(packed);end=HIWORD(packed);}
        auto length=editMessage(h,WM_GETTEXTLENGTH,0,0);
        check(start<end && length>=0 && length<1048576 && end-start<=32768,"Select 1-32768 characters");
        wstring text(length+1,L'\0');
        auto read=editMessage(h,WM_GETTEXT,text.size(),(LPARAM)text.data());
        check(read>=0 && end<=DWORD(read),"Selection changed");
        observation->clipboard.assign(text,start,end-start);
    }
    if(vk!='C'){
        check(!observation->clipboard.empty(),"Agent clipboard empty");
        check(!(GetWindowLongPtrW(h,GWL_STYLE)&ES_READONLY),"Read-only edit control");
        session::guard();
        editMessage(h,EM_REPLACESEL,TRUE,(LPARAM)(vk=='V'?observation->clipboard.c_str():L""));
    }
    result["method"]="agent_clipboard";
}
void chord(HWND h,string key,J& result){
    for(auto& c:key)c=char(tolower((unsigned char)c));
    vector<int> keys;
    check(!key.empty() && key.back()!='+',"Invalid chord");
    stringstream stream(key);
    for(string part;getline(stream,part,'+');){
        int vk=virtualKey(part);
        check(find(keys.begin(),keys.end(),vk)==keys.end(),"Repeated key");
        keys.push_back(vk);
    }
    for(size_t i=0;i+1<keys.size();++i)
        check(keys[i]==VK_CONTROL || keys[i]==VK_SHIFT || keys[i]==VK_MENU,"Invalid modifier");
    check(keys.back()!=VK_CONTROL && keys.back()!=VK_SHIFT && keys.back()!=VK_MENU,"Missing base key");
    wchar_t cls[64]{};
    GetClassNameW(h,cls,64);
    if(keys.size()==2 && keys[0]==VK_CONTROL && !_wcsicmp(cls,L"Edit")){
        if(keys[1]=='C'||keys[1]=='X'||keys[1]=='V'){privateEdit(h,keys[1],result);return;}
        if(keys[1]=='A'){editMessage(h,EM_SETSEL,0,-1);return;}
        if(keys[1]=='Z'){editMessage(h,WM_UNDO,0,0);return;}
    }
    if(keys.size()>1){
        check(keys.back()!='C' && keys.back()!='X' && keys.back()!='V',"Clipboard chords require a native Edit control");
        wstring canonical;
        for(size_t i=0;i+1<keys.size();++i)
            canonical+=keys[i]==VK_CONTROL?L"Ctrl+":keys[i]==VK_SHIFT?L"Shift+":L"Alt+";
        canonical+=wide(key.substr(key.rfind('+')+1));
        UINT id=menuCommand(GetMenu(target.h),canonical);
        if(id){
            session::guard();
            post(target.h,WM_COMMAND,MAKEWPARAM(id,1),0);
            result["method"]="menu_accelerator";return;
        }
        // A background WM_KEYDOWN cannot update another thread's physical modifier state.
        // Sending the base key alone could type into or submit an unrelated field.
        throw runtime_error("No safe background mapping for this chord; use a UIA action");
    }
    int vk=keys.back();
    LPARAM flags=1|(MapVirtualKeyW(vk,MAPVK_VK_TO_VSC)<<16);
    if(vk>=VK_PRIOR && vk<=VK_DELETE)flags|=1<<24;
    post(h,WM_KEYDOWN,vk,flags);
    post(h,WM_KEYUP,vk,flags|0xc0000000u);
}
