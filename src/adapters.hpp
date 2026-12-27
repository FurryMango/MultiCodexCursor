#pragma once
// Shared providers for Win32, Chromium/Electron/CloudMusic and Qt/Weixin.
// Never use AccessibleObjectFromPoint: the visible window can belong to the user.
namespace adapters {
string value(IUIAutomationElement* e){
    auto p=pattern<IUIAutomationValuePattern>(e,UIA_ValuePatternId);
    BSTR b=nullptr;
    check(p && !privateNode(e) && SUCCEEDED(p->get_CurrentValue(&b)),"Cannot verify value");
    if(SysStringLen(b)>32768){SysFreeString(b);throw runtime_error("Value too long");}
    return utf8(b,32768);
}
ComPtr<IAccessible> accessible(IUIAutomationElement* e,LONG role){
    RECT rect{};
    check(SUCCEEDED(e->get_CurrentBoundingRectangle(&rect)) && !IsRectEmpty(&rect),"Missing geometry");
    ComPtr<IAccessible> match;
    auto scan=[&](HWND h){
        ComPtr<IAccessible> root;
        if(!focus::owned(h) || !IsWindowVisible(h))return;
        if(SUCCEEDED(AccessibleObjectFromWindow(h,OBJID_CLIENT,IID_IAccessible,
                reinterpret_cast<void**>(root.GetAddressOf()))) && root){
            int budget=2500;
            qqdraft::descend(root.Get(),rect,role,0,budget,match);
        }
    };
    if(bg::policy.web()){
        vector<HWND> hosts;
        EnumChildWindows(target.h,[](HWND h,LPARAM p)->BOOL{
            if(bg::cls(h,L"Chrome_RenderWidgetHostHWND") && IsWindowVisible(h))
                reinterpret_cast<vector<HWND>*>(p)->push_back(h);
            return TRUE;
        },LPARAM(&hosts));
        check(hosts.size()<=8,"Too many renderer windows");
        for(HWND h:hosts)scan(h);
    }else if(bg::policy.opaque())scan(target.h);
    bg::allow(bool(match),"Strict: no unique MSAA target; use visual inspection");
    check(match,"No accessible target");
    return match;
}
void checkField(IAccessible* field,VARIANT self,const string& expected){
    qqdraft::Variant state;
    BSTR b=nullptr;
    check(SUCCEEDED(field->get_accState(self,&state.v)) && state.v.vt==VT_I4 &&
        !(state.v.lVal&(STATE_SYSTEM_READONLY|STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_PROTECTED|
          STATE_SYSTEM_UNAVAILABLE|STATE_SYSTEM_OFFSCREEN)) &&
        field->get_accValue(self,&b)==S_OK && utf8(b,32768)==expected,"MSAA value mismatch");
}
// Look only in the upper-left search area. A visual hint never grants edit
// permission. Do not expose surrounding contact names, pixels or OCR output.
J qtSearchHint(){
    if(target.width<360 || target.height<240 || isCloaked(target.h))return nullptr;
    J info=J::object();
    auto patch=vision::observe({{"backend","wgc"},{"region",{{"x",0},{"y",0},{"width",min<LONG>(target.width/2,MulDiv(380,describe(target.h).value("dpi",96),96))},{"height",min<LONG>(target.height/3,MulDiv(104,describe(target.h).value("dpi",96),96))}}}},info);
    for(int pass=0;pass<2;pass++){
        if(pass)for(auto& pixel:patch.pixels){
            int level=((pixel>>16)&255)+((pixel>>8)&255)+(pixel&255);
            pixel=level>305?0xff000000:0xffffffff;
        }
        auto o=ocr::recognizeRaw(patch,"");
        for(auto& line:o.at("lines")){
            string s=line.at("text");
            if(s=="Search" || s=="Q Search" || s=="search" || s==u8"搜索" || s==u8"搜 索")
                return {{"rect",line.at("rect")},{"source","ocr"},{"editable",false}};
        }
    }
    return nullptr;
}
J probe(const J& a){
    validate();
    auto& p=bg::policy;
    Elements t;
    bool ok=true,edit=false,invoke=false,legacy=false,search=false;
    int fields=0;
    try{
        t.scan(false,a.value("max_nodes",180));
        for(size_t i=0;i<t.nodes.size();++i){
            auto& n=t.flat[i];
            if(n["password"]==true || n["enabled"]!=true)continue;
            auto e=t.nodes[i].Get();
            if(n["control_type_id"]==UIA_EditControlTypeId){
                ++fields;
                if(!edit)edit=bool(pattern<IUIAutomationValuePattern>(e,UIA_ValuePatternId));
                if(!legacy)legacy=bool(pattern<IUIAutomationLegacyIAccessiblePattern>(e,UIA_LegacyIAccessiblePatternId));
                if(n["name"]=="Search" || n["name"]==u8"搜索")search=true;
            }
            if(!invoke && n["control_type_id"]==UIA_ButtonControlTypeId)
                invoke=bool(pattern<IUIAutomationInvokePattern>(e,UIA_InvokePatternId));
        }
    }catch(const exception&){ok=false;}
    validate();
    struct Native{bool edit=false,renderer=false;} native;
    EnumChildWindows(target.h,[](HWND h,LPARAM ptr)->BOOL{
        auto& n=*reinterpret_cast<Native*>(ptr);
        if(IsWindowVisible(h)){
            if(bg::cls(h,L"Edit") && !(GetWindowLongPtrW(h,GWL_STYLE)&(ES_READONLY|ES_PASSWORD)))n.edit=true;
            if(bg::cls(h,L"Chrome_RenderWidgetHostHWND"))n.renderer=true;
        }
        return TRUE;
    },LPARAM(&native));
    J hint=nullptr;
    if(p.profile=="wechat" && !fields && a.value("visual_search",false)){
        try{hint=qtSearchHint();}catch(const exception&){hint={{"source","unavailable"}};}
    }
    auto route=p.profile=="qq"?"qq_msaa":native.edit?"native_edit":
        (p.web() && native.renderer && edit)?"renderer_msaa":
        (p.opaque() && edit && legacy)?"qt_msaa":hint.contains("rect")?"visual_only":"inspect_only";
    return {{"profile",p.profile},{"background_policy",p.strict?"strict":"compatible"},
        {"adapter",route},{"uia_available",ok},{"nodes",t.nodes.size()},{"limited",!ok||t.limited},
        {"search_hint",hint},{"edit_count",fields},{"named_search",search},{"native_edit",native.edit},{"renderer",native.renderer},
        {"uia_value",edit},{"uia_invoke",invoke},{"legacy_edit",legacy},
        {"background_keyboard","unknown"},{"background_pointer","unknown"},
        {"foreground_risk",p.web()||p.opaque()||p.profile=="qq"||!p.riskyAction.empty()?"high":"unknown"},
        {"last_risky_route",p.riskyAction},{"monitor_ready",session::ctx->monitorReady.load()}};
}
}
J adapterInvoke(IUIAutomationElement* e){
    bg::guard();
    UIA_HWND raw{};
    if(SUCCEEDED(e->get_CurrentNativeWindowHandle(&raw)) && bg::cls((HWND)raw,L"Button")){
        bg::button((HWND)raw);
        return {{"action","invoke"},{"accepted",true}};
    }
    CONTROLTYPEID type=0;BOOL hidden=TRUE,enabled=FALSE;
    bg::allow(bg::policy.web() && SUCCEEDED(e->get_CurrentControlType(&type)) &&
        (type==UIA_ButtonControlTypeId || type==UIA_MenuItemControlTypeId) &&
        SUCCEEDED(e->get_CurrentIsOffscreen(&hidden)) && !hidden &&
        SUCCEEDED(e->get_CurrentIsEnabled(&enabled)) && enabled && !privateNode(e),
        "Strict: custom invoke may activate window");
    string name=qqdraft::prop(e,true);
    auto item=adapters::accessible(e,type==UIA_ButtonControlTypeId?ROLE_SYSTEM_PUSHBUTTON:ROLE_SYSTEM_MENUITEM);
    qqdraft::Variant self;
    self.v.vt=VT_I4;self.v.lVal=CHILDID_SELF;
    BSTR label=nullptr;
    check(!name.empty() && item->get_accName(self.v,&label)==S_OK && utf8(label,4096)==name &&
          qqdraft::prop(e,true)==name,"MSAA label changed");
    bg::guard();
    bg::action.mark("renderer_action");
    check(item->accDoDefaultAction(self.v)==S_OK,"Action uncertain; inspect before retry");
    return {{"action","invoke"},{"accepted",true}};
}
J adapterWrite(IUIAutomationElement* e,const string& value,const string& expected){
    bg::guard();
    int pid=0;
    BOOL enabled=FALSE,hidden=TRUE;
    CONTROLTYPEID type=0;
    check(SUCCEEDED(e->get_CurrentProcessId(&pid)) && DWORD(pid)==target.pid &&
        SUCCEEDED(e->get_CurrentControlType(&type)) && type==UIA_EditControlTypeId &&
        SUCCEEDED(e->get_CurrentIsEnabled(&enabled)) && enabled &&
        SUCCEEDED(e->get_CurrentIsOffscreen(&hidden)) && !hidden &&
        !privateNode(e) && adapters::value(e)==expected,"Target or value changed");
    auto w=wide(value);
    check(w.size()<=32768 && value.find('\0')==string::npos,"Invalid editor value");
    UIA_HWND raw{};e->get_CurrentNativeWindowHandle(&raw);
    HWND h=(HWND)raw;
    if(bg::cls(h,L"Edit")){
        DWORD_PTR result=0;
        check(!(GetWindowLongPtrW(h,GWL_STYLE)&(ES_READONLY|ES_PASSWORD)) &&
            IsWindowEnabled(h) && IsWindowVisible(h),"Protected edit");
        bg::guard();
        check(adapters::value(e)==expected && bg::cls(h,L"Edit"),"Original value changed");
        bg::guard();
        bg::action.mark("native_edit");
        check(SendMessageTimeoutW(h,WM_SETTEXT,0,LPARAM(w.c_str()),SMTO_ABORTIFHUNG|SMTO_BLOCK,500,&result)
              && result,"Write uncertain; do not replay");
    }else{
        bg::allow(bg::policy.web() || bg::policy.opaque(),"Strict: no safe editor adapter");
        auto field=adapters::accessible(e,ROLE_SYSTEM_TEXT);
        qqdraft::Variant self,arg;
        self.v.vt=VT_I4;self.v.lVal=CHILDID_SELF;
        adapters::checkField(field.Get(),self.v,expected);
        check(adapters::value(e)==expected,"Edit changed");
        arg.v.vt=VT_BSTR;arg.v.bstrVal=SysAllocStringLen(w.data(),UINT(w.size()));
        check(arg.v.bstrVal,"Allocation failed");
        bg::guard();
        bg::action.mark(bg::policy.web()?"renderer_msaa":"qt_msaa");
        check(field->put_accValue(self.v,arg.v.bstrVal)==S_OK,"MSAA result uncertain");
    }
    for(int i=0;i<6;++i){
        Sleep(35);
        if(adapters::value(e)==value){bg::action.verified=true;break;}
        bg::guard();
    }
    bg::guard();
    check(bg::action.verified,"Write unverified; inspect before retry");
    return {{"accepted",true},{"verified",true},{"action","set_value"}};
}
