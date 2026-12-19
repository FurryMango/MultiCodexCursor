#pragma once
#include <oleacc.h>

// QQ's ProseMirror editor exposes UIA TextPattern but no ValuePattern.
// Use the renderer's own accessible focus, never the desktop focus.
namespace qqdraft {
struct Variant {
    VARIANT v{};
    ~Variant(){VariantClear(&v);}
};
// Resolve a background Chromium edit by its own renderer subtree and exact
// UIA geometry. Never use a desktop hit-test (another app may cover it).
void descend(IAccessible* obj,RECT rect,LONG expected,int depth,int& budget,ComPtr<IAccessible>& match){
    check(depth<32 && --budget>=0,"Search tree too deep or large");
    qqdraft::Variant self,role;
    self.v.vt=VT_I4;self.v.lVal=CHILDID_SELF;
    LONG x=0,y=0,w=0,h=0;
    if(FAILED(obj->accLocation(&x,&y,&w,&h,self.v)))return;
    if(x>=rect.right || y>=rect.bottom || x+w<=rect.left || y+h<=rect.top)return;
    if(x==rect.left && y==rect.top && x+w==rect.right && y+h==rect.bottom &&
       SUCCEEDED(obj->get_accRole(self.v,&role.v)) && role.v.vt==VT_I4 && role.v.lVal==expected){
        qqdraft::Variant state;
        if(SUCCEEDED(obj->get_accState(self.v,&state.v)) && state.v.vt==VT_I4 &&
           !(state.v.lVal&(STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_UNAVAILABLE|STATE_SYSTEM_PROTECTED)) &&
           (expected!=ROLE_SYSTEM_GROUPING || (state.v.lVal&STATE_SYSTEM_FOCUSABLE))){
            check(!match,"Ambiguous accessible control");match=obj;
        }
    }
    LONG count=0;
    if(FAILED(obj->get_accChildCount(&count)) || count<=0)return;
    check(count<=1024,"Too many accessible children");
    struct Children : vector<VARIANT> {
        using vector<VARIANT>::vector;
        ~Children(){for(auto& v:*this)VariantClear(&v);}
    } children(count);
    LONG got=0;
    check(SUCCEEDED(AccessibleChildren(obj,0,count,children.data(),&got)),"Search traversal failed");
    for(int i=0;i<got;i++){
        auto& v=children[i];
        ComPtr<IAccessible> child;
        if(v.vt==VT_DISPATCH && v.pdispVal && SUCCEEDED(v.pdispVal->QueryInterface(IID_PPV_ARGS(&child))))
            descend(child.Get(),rect,expected,depth+1,budget,match);

    }
}
ComPtr<IAccessible> accessible(Element e,LONG role){
    HWND renderer=FindWindowExW(target.h,nullptr,L"Chrome_RenderWidgetHostHWND",nullptr);
    RECT rect{};
    ComPtr<IAccessible> root,field;
    check(focus::owned(renderer) && SUCCEEDED(e->get_CurrentBoundingRectangle(&rect)) && !IsRectEmpty(&rect) &&
          SUCCEEDED(AccessibleObjectFromWindow(renderer,OBJID_CLIENT,IID_IAccessible,
              reinterpret_cast<void**>(root.GetAddressOf()))) && root,"QQ renderer unavailable");
    int budget=3000;
    descend(root.Get(),rect,role,0,budget,field);
    check(field,"Accessible target not found");
    return field;
}

struct Target {
    Element editor,header;
    RECT rect{};
    string title,text,cls;
};
string prop(IUIAutomationElement* e,bool name=false){
    BSTR b=nullptr;
    HRESULT hr=name?e->get_CurrentName(&b):e->get_CurrentClassName(&b);
    check(SUCCEEDED(hr),"QQ property unavailable");
    return utf8(b,4096);
}
Target inspectEditor(IUIAutomation* api,const string& chat,POINT pt,bool automatic=false){
    Element root;
    ComPtr<IUIAutomationCondition> yes;
    ComPtr<IUIAutomationElementArray> all;
    int n=0;
    check(SUCCEEDED(api->ElementFromHandle(target.h,&root)) && root &&
          SUCCEEDED(api->CreateTrueCondition(&yes)) &&
          SUCCEEDED(root->FindAll(TreeScope_Descendants,yes.Get(),&all)) && all &&
          SUCCEEDED(all->get_Length(&n)) && n<=3000,"QQ accessibility tree unavailable or too large");
    Target out;
    for(int i=0;i<n;++i){
        Element e;
        if(FAILED(all->GetElement(i,&e)) || !e)continue;
        CONTROLTYPEID type=0;
        if(FAILED(e->get_CurrentControlType(&type)) ||
           (type!=UIA_ButtonControlTypeId && type!=UIA_GroupControlTypeId))continue;
        RECT r{};
        if(FAILED(e->get_CurrentBoundingRectangle(&r)) || IsRectEmpty(&r))continue;
        if(!automatic && type==UIA_GroupControlTypeId && !PtInRect(&r,pt))continue;
        auto cls=prop(e.Get());
        if(cls.find("chat-header__contact-name")!=string::npos){
            check(!out.header,"Ambiguous QQ conversation");
            out.header=e;out.title=prop(e.Get(),true);
        }else if(cls.find("ExEditor-qq-msg-editor")!=string::npos && (automatic || PtInRect(&r,pt))){
            check(!out.editor,"Ambiguous QQ editor");
            out.editor=e;out.rect=r;out.cls=cls;
        }
    }
    check(out.header && out.title==chat,"QQ conversation changed or unrecognized");
    BOOL enabled=FALSE,focused=FALSE,offscreen=TRUE;
    check(out.editor && !privateNode(out.editor.Get()) &&
          SUCCEEDED(out.editor->get_CurrentIsEnabled(&enabled)) && enabled &&
          SUCCEEDED(out.editor->get_CurrentIsOffscreen(&offscreen)) && !offscreen &&
          (automatic || (SUCCEEDED(out.editor->get_CurrentHasKeyboardFocus(&focused)) && focused)),
          "Expected a focused QQ editor at this point");
    bool readable=false;
    out.text=elementText(out.editor.Get(),false,true,&readable);
    check(readable,"Cannot read QQ draft");
    return out;
}
bool empty(const Target& t){
    return t.cls.find("is-empty")!=string::npos &&
           (t.text.empty() || t.text=="\r" || t.text=="\n" || t.text=="\r\n");
}
J write(const J& args,POINT pt,bool automatic=false,const string& expected=""){
    check(focus::current().profile=="qq","qq_chat requires QQ");
    string chat=args.at("qq_chat"),text=args.at("text");
    check(!chat.empty() && chat.size()<=512 && !text.empty() && text.size()<=4096 &&
          text.find_first_of("\r\n")==string::npos && text.find('\0')==string::npos,
          "Provide an exact QQ title and a single-line draft");
    auto value=wide(text);
    check(value.size()<=1024,"QQ draft too long");
    auto& state=*session::ctx;
    check(state.monitorReady,"Foreground monitor unavailable");
    auto epoch=state.userEpoch.load();
    state.watchForeground=true;
    auto guard=[&]{
        session::guard();validate();
        check(epoch==state.userEpoch && !isCloaked(target.h) &&
              !session::foregroundTarget(GetForegroundWindow()),"QQ target changed");
    };
    guard();
    HWND renderer=FindWindowExW(target.h,nullptr,L"Chrome_RenderWidgetHostHWND",nullptr);
    check(focus::owned(renderer) && !FindWindowExW(target.h,renderer,L"Chrome_RenderWidgetHostHWND",nullptr),
          "Expected one QQ renderer");
    ComPtr<IUIAutomation> api;
    check(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))),
          "QQ accessibility unavailable");
    auto before=inspectEditor(api.Get(),chat,pt,automatic);
    if(expected.empty())check(empty(before),"QQ draft is not empty; no replacement");
    else check(!empty(before) && before.text==expected && expected!=text,
               "Expected draft differs; no replacement");
    ComPtr<IAccessible> root,editor;
    Variant focusVar,self,flags;
    self.v.vt=VT_I4;self.v.lVal=CHILDID_SELF;
    if(automatic)editor=accessible(before.editor,ROLE_SYSTEM_GROUPING);
    else check(SUCCEEDED(AccessibleObjectFromWindow(renderer,OBJID_CLIENT,IID_IAccessible,
          reinterpret_cast<void**>(root.GetAddressOf()))) && root &&
          SUCCEEDED(root->get_accFocus(&focusVar.v)) && focusVar.v.vt==VT_DISPATCH && focusVar.v.pdispVal &&
          SUCCEEDED(focusVar.v.pdispVal->QueryInterface(IID_PPV_ARGS(&editor))) && editor,
          "QQ accessible focus unavailable");
    LONG x=0,y=0,w=0,h=0;
    check(SUCCEEDED(editor->accLocation(&x,&y,&w,&h,self.v)) &&
          x==before.rect.left && y==before.rect.top && w==before.rect.right-x && h==before.rect.bottom-y &&
          SUCCEEDED(editor->get_accState(self.v,&flags.v)) && flags.v.vt==VT_I4 &&
          (flags.v.lVal&(automatic?STATE_SYSTEM_FOCUSABLE:STATE_SYSTEM_FOCUSED)) &&
          !(flags.v.lVal&(STATE_SYSTEM_PROTECTED|STATE_SYSTEM_UNAVAILABLE|STATE_SYSTEM_READONLY)),
          "QQ accessibility target mismatch");
    BSTR old=nullptr;
    auto hr=editor->get_accValue(self.v,&old);
    auto previous=utf8(old,4096);
    bool blank=previous==before.text || (expected.empty() && previous.empty());
    check(SUCCEEDED(hr) && blank,"QQ value is occupied or unreadable");
    check(prop(before.header.Get(),true)==chat && prop(before.editor.Get())==before.cls &&
          elementText(before.editor.Get(),false,true)==before.text,"QQ draft changed");
    guard();
    BSTR b=SysAllocStringLen(value.data(),UINT(value.size()));
    check(b!=nullptr,"Allocation failed");
    bg::action.mark("qq_msaa");
    hr=editor->put_accValue(self.v,b);
    SysFreeString(b);
    check(SUCCEEDED(hr),"QQ write uncertain; inspect before retry");
    for(int i=0;i<12;++i){
        WaitForSingleObject(state.signals->interrupt,40);
        guard();
        if(elementText(before.editor.Get(),false,true)!=text)continue;
        auto after=inspectEditor(api.Get(),chat,pt,automatic);
        guard();
        check(after.text==text,"QQ write uncertain; inspect before retry");
        auto& cfg=focus::current();
        cfg.last="qq_msaa";cfg.control=renderer;cfg.failure.clear();cfg.diagnostic="QQ draft verified";
        return {{"input_method",cfg.last},{"verified",true},{"sent",false},{"units",value.size()}};
    }
    throw runtime_error("QQ write unverified; inspect before retry");
}
}
