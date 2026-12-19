#pragma once
// UI Automation for standard controls, with explicit QQ accessibility adapters.
// The request never switches foreground, types global keys or touches the clipboard.
namespace chat {
using qqdraft::prop;
struct Context;
void invokeQQ(Context& c,Element e);
HWND native(Element e,const wchar_t* cls){
    UIA_HWND raw{};
    if(FAILED(e->get_CurrentNativeWindowHandle(&raw)))return nullptr;
    HWND h=(HWND)raw;
    wchar_t buf[128]{};
    return focus::owned(h) && h!=target.h && GetClassNameW(h,buf,128) && !_wcsicmp(buf,cls)?h:nullptr;
}
struct Context {
    const J& a;
    bool qq=focus::current().profile=="qq";
    uint64_t epoch=session::ctx->userEpoch.load();
    ComPtr<IUIAutomation> api;
    explicit Context(const J& args):a(args){
        check(!a.value("request_id","").empty(),"Require a fresh request_id");
        check(session::ctx->monitorReady,"Foreground monitor unavailable");
        session::ctx->watchForeground=true;
        guard();
        check(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))),
              "UI Automation unavailable");
    }
    void guard(){
        session::guard();validate();
        check(epoch==session::ctx->userEpoch && !isCloaked(target.h) &&
              !session::foregroundTarget(GetForegroundWindow()) && !blockingPopup(),
              "Chat window changed or blocked");
    }
    void tick(){
        WaitForSingleObject(session::ctx->signals->interrupt,75);
        guard();
    }
    vector<Element> find(const string& role){
        guard();
        string id,name;
        if(!qq){
            const auto& filter=a.at(role+"_selector");
            id=filter.value("automation_id","");name=filter.value("name","");
            check(!id.empty() || !name.empty(),"Require exact UIA name or automation_id");
        }
        Element root;
        ComPtr<IUIAutomationCondition> condition;
        ComPtr<IUIAutomationElementArray> all;
        int n=0;
        if(qq)check(SUCCEEDED(api->CreateTrueCondition(&condition)),"UIA condition failed");
        else{
            qqdraft::Variant v;
            v.v.vt=VT_BSTR;v.v.bstrVal=SysAllocString(wide(id.empty()?name:id).c_str());
            check(v.v.bstrVal && SUCCEEDED(api->CreatePropertyCondition(id.empty()?UIA_NamePropertyId:UIA_AutomationIdPropertyId,
                v.v,&condition)),"UIA filter failed");
        }
        check(SUCCEEDED(api->ElementFromHandle(target.h,&root)) && root &&
              SUCCEEDED(root->FindAll(TreeScope_Descendants,condition.Get(),&all)) && all &&
              SUCCEEDED(all->get_Length(&n)) && n<=3000,"Chat UI tree unavailable or too large");
        vector<Element> result;
        for(int i=0;i<n;i++){
            Element e;
            CONTROLTYPEID kind=0;
            if(FAILED(all->GetElement(i,&e)) || !e || FAILED(e->get_CurrentControlType(&kind)))continue;
            if(qq){
                if(role=="search" && kind!=UIA_EditControlTypeId)continue;
                if(role=="result" && kind!=UIA_ListItemControlTypeId)continue;
                if((role=="send" || role=="header") && kind!=UIA_ButtonControlTypeId)continue;

                string cls=prop(e.Get());
                if(role=="search" && prop(e.Get(),true)!=u8"搜索")continue;
                if(role=="result" && cls.rfind("search-result-list ",0)!=0 && cls!="search-result-list")continue;
                if(role=="header" && cls.find("chat-header__contact-name")==string::npos)continue;
                if(role=="send" && (cls!="send-msg" || prop(e.Get(),true)!=u8"发送"))continue;

            }else{
                if(!id.empty()){
                    BSTR value=nullptr;
                    if(FAILED(e->get_CurrentAutomationId(&value)) || utf8(value,4096)!=id)continue;
                }
                if(!name.empty() && prop(e.Get(),true)!=name)continue;
            }
            BOOL hidden=TRUE;
            int pid=0;
            if(FAILED(e->get_CurrentProcessId(&pid)) || DWORD(pid)!=target.pid ||
               FAILED(e->get_CurrentIsOffscreen(&hidden)) || hidden || privateNode(e.Get()))continue;
            result.push_back(move(e));
        }
        guard();
        return result;
    }
    Element one(const string& role){
        auto list=find(role);
        check(list.size()==1,"Control missing or ambiguous");
        return list.front();
    }
    void header(){
        check(!a.value("title","").empty() && prop(one("header").Get(),true)==a.at("title"),
              "Conversation title mismatch");
    }
    void invoke(Element e){
        auto p=pattern<IUIAutomationInvokePattern>(e.Get(),UIA_InvokePatternId);
        BOOL enabled=FALSE;
        check(p && SUCCEEDED(e->get_CurrentIsEnabled(&enabled)) && enabled,"Invoke unavailable or disabled");
        guard();
        if(qq)return invokeQQ(*this,e);
        if(bg::policy.strict){
            adapterInvoke(e.Get());
            return;
        }
        if(auto button=native(e,L"Button")){
            auto parent=GetParent(button);
            check(focus::owned(parent) && IsWindowEnabled(button),"Invalid button parent");
            post(parent,WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(button),BN_CLICKED),LPARAM(button));
            return;
        }
        bg::action.mark("uia_invoke");
        check(SUCCEEDED(p->Invoke()),"Invoke uncertain; inspect, never replay");
    }
};
string valueOf(Element e){
    auto p=pattern<IUIAutomationValuePattern>(e.Get(),UIA_ValuePatternId);
    BSTR b=nullptr;
    check(p && SUCCEEDED(p->get_CurrentValue(&b)),"No readable ValuePattern");
    return utf8(b,32768);
}
void setValue(Context& c,Element e,const string& value){
    auto p=pattern<IUIAutomationValuePattern>(e.Get(),UIA_ValuePatternId);
    BOOL ro=TRUE;
    check(p && SUCCEEDED(p->get_CurrentIsReadOnly(&ro)) && !ro && valueOf(e).empty(),"Expected empty writable field");
    if(bg::policy.strict){adapterWrite(e.Get(),value,"");return;}
    auto w=wide(value);
    c.guard();
    if(auto h=native(e,L"Edit")){
        DWORD_PTR result=0;
        bg::action.mark("native_edit");
        check(!(GetWindowLongPtrW(h,GWL_STYLE)&(ES_READONLY|ES_PASSWORD)) &&
              SendMessageTimeoutW(h,WM_SETTEXT,0,LPARAM(w.c_str()),SMTO_ABORTIFHUNG|SMTO_BLOCK,500,&result) && result,
              "Native value change uncertain; inspect first");
        return;
    }
    BSTR b=SysAllocStringLen(w.data(),UINT(w.size()));
    check(b,"Allocation failed");
    bg::action.mark("uia_value");
    auto hr=p->SetValue(b);SysFreeString(b);
    check(SUCCEEDED(hr),"Value change uncertain; inspect first");
}
void invokeQQ(Context& c,Element e){
    const bool send=c.a.at("action")=="send";
    auto field=qqdraft::accessible(e,send?ROLE_SYSTEM_PUSHBUTTON:ROLE_SYSTEM_LISTITEM);
    qqdraft::Variant self,flags;
    self.v.vt=VT_I4;self.v.lVal=CHILDID_SELF;
    BSTR label=nullptr;
    string expected=send?u8"发送":c.a.at("result_name").get<string>();
    check(SUCCEEDED(field->get_accName(self.v,&label)) && utf8(label,4096)==expected &&
          SUCCEEDED(field->get_accState(self.v,&flags.v)) && flags.v.vt==VT_I4 &&
          !(flags.v.lVal&(STATE_SYSTEM_UNAVAILABLE|STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_OFFSCREEN)),
          "QQ action target changed");
    if(send){
        auto t=qqdraft::inspectEditor(c.api.Get(),c.a.at("title").get<string>(),{},true);
        check(t.text==c.a.at("text") && !qqdraft::empty(t),"QQ draft changed");
    }
    c.guard();
    bg::action.mark("qq_action");
    check(SUCCEEDED(field->accDoDefaultAction(self.v)),"QQ action uncertain; inspect, never replay");
}
void searchQQ(Context& c,Element e,const string& query){
    auto field=qqdraft::accessible(e,ROLE_SYSTEM_TEXT);
    qqdraft::Variant self;
    self.v.vt=VT_I4;self.v.lVal=CHILDID_SELF;
    BSTR label=nullptr;
    check(field && SUCCEEDED(field->get_accName(self.v,&label)) && utf8(label)==u8"搜索" &&
          (valueOf(e).empty() || (query.empty() && valueOf(e)==c.a.at("query"))),"Unexpected QQ search value");
    auto w=wide(query);
    c.guard();
    BSTR b=SysAllocStringLen(w.data(),UINT(w.size()));
    check(b,"Allocation failed");
    bg::action.mark("qq_search");
    HRESULT hr=field->put_accValue(self.v,b);SysFreeString(b);
    check(SUCCEEDED(hr),"Search uncertain; inspect first");
}
J run(const J& a){
    Context c(a);
    auto action=a.at("action").get<string>();
    if(action=="search" || action=="switch"){
        string q=a.at("query");
        check(!q.empty() && q.size()<=256 && q.find_first_of("\r\n")==string::npos,"Invalid search");
        if(action=="search"){
            auto field=c.one("search");
            auto old=valueOf(field);
            if(c.qq && old==q && c.find("result").empty()){
                searchQQ(c,field,"");
                c.tick();field=c.one("search");old=valueOf(field);
                check(old.empty(),"Search changed during refresh");
            }
            if(old!=q){
                check(old.empty(),"Search contains another query");
                if(c.qq)searchQQ(c,field,q);else setValue(c,field,q);
            }
            for(int i=0;i<12;i++){
                c.tick();
                if(valueOf(c.one("search"))!=q)continue;
                J names=J::array();
                for(auto& e:c.find("result")){
                    auto label=prop(e.Get(),true);
                    if(label.find(q)!=string::npos && names.size()<20)names.push_back(label);
                }
                if(!names.empty())return {{"results",names},{"verified",true}};
            }
            throw runtime_error("No matching visible results; inspect search before retry");
        }
        string title=a.at("title"),label=a.at("result_name");
        check(!title.empty() && !label.empty() && label.find(q)!=string::npos &&
              valueOf(c.one("search"))==q,"Search changed");
        if(c.qq)check(label==title+u8" 联系人" || label==title+" ("+q+u8") 联系人",
                      "Expected a QQ contact with matching title");
        Element result;
        for(auto& e:c.find("result"))if(prop(e.Get(),true)==label){
            check(!result,"Duplicate result");result=e;
        }
        check(result && prop(result.Get(),true)==label,"No exact match");
        c.invoke(result);
        if(c.qq){
            c.tick();
            auto headers=c.find("header");
            if(headers.size()==1 && prop(headers[0].Get(),true)==title && !c.find("result").empty()){
                auto search=c.one("search");
                if(valueOf(search)==q)searchQQ(c,search,"");
            }
        }
        for(int i=0;i<18;++i){
            c.tick();
            auto headers=c.find("header");
            if(headers.size()==1 && prop(headers[0].Get(),true)==title &&
               (!c.qq || c.find("result").empty()))return {{"verified",true},{"title",title}};
        }
        throw runtime_error("Switch not verified; inspect conversation");
    }
    check(action=="draft" || action=="send","Unknown chat action");
    string text=a.at("text");
    check(!text.empty() && text.size()<=4096 && text.find_first_of("\r\n")==string::npos &&
          text.find('\0')==string::npos,"Require single-line text");
    if(action=="send")check(a.value("confirm",false),"Explicit send confirmation required");
    c.header();
    if(c.qq)check(c.find("result").empty(),"Close search before composing");
    if(action=="draft"){
        if(c.qq)return qqdraft::write({{"qq_chat",a.at("title")},{"text",text}},POINT{},true,a.value("expected_draft",""));
        auto field=c.one("editor");
        check(!a.contains("expected_draft"),"Generic editors require empty draft");
        c.header();setValue(c,field,text);
        c.tick();c.header();
        check(valueOf(field)==text,"Draft not verified");
        return {{"verified",true},{"sent",false}};
    }
    auto send=c.one("send");
    auto title=a.at("title").get<string>();
    auto draft=[&]()->string{
        if(!c.qq)return valueOf(c.one("editor"));
        auto t=qqdraft::inspectEditor(c.api.Get(),title,POINT{},true);
        return qqdraft::empty(t)?"":t.text;
    };
    check(draft()==text,"Draft mismatch; no send");
    c.header();
    c.invoke(send); // exactly once, including on a failed or delayed acknowledgement
    J result={{"invoked",true},{"delivery","unknown"},{"draft_cleared",false}};
    try{
        for(int i=0;i<(c.qq?8:2);i++){
            c.tick();c.header();
            if(draft().empty()){result["draft_cleared"]=true;break;}
        }
    }catch(const exception&){result["warning"]="Inspect before any further action";}
    return result;
}
}
