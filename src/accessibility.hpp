#pragma once

using Element=ComPtr<IUIAutomationElement>;
template<typename T> ComPtr<T> pattern(IUIAutomationElement* e,int id){
    ComPtr<T> p;
    e->GetCurrentPatternAs(id,IID_PPV_ARGS(&p));
    return p;
}
bool privateNode(IUIAutomationElement* e){
    BOOL pass=TRUE;
    return FAILED(e->get_CurrentIsPassword(&pass)) || pass;
}
string elementText(IUIAutomationElement* e,bool selection,bool strict=false,bool* readRange=nullptr){
    check(!privateNode(e),"Password or unavailable element");
    BSTR b=nullptr;
    auto text=pattern<IUIAutomationTextPattern>(e,UIA_TextPatternId);
    if(text){
        ComPtr<IUIAutomationTextRange> range;
        if(selection){
            ComPtr<IUIAutomationTextRangeArray> ranges;
            if(SUCCEEDED(text->GetSelection(&ranges)) && ranges){
                int n=0;ranges->get_Length(&n);
                if(n)ranges->GetElement(0,&range);
            }
        }else text->get_DocumentRange(&range);
        if(range && SUCCEEDED(range->GetText(32768,&b))){
            if(readRange)*readRange=true;
            return utf8(b,32768);
        }
    }
    if(!selection){
        auto value=pattern<IUIAutomationValuePattern>(e,UIA_ValuePatternId);
        if(value && SUCCEEDED(value->get_CurrentValue(&b)))return utf8(b,32768);
        if(SUCCEEDED(e->get_CurrentName(&b)))return utf8(b);
    }
    if(strict)throw runtime_error("Text pattern unsupported");
    return {};
}
struct Elements {
    ComPtr<IUIAutomation> api;
    ComPtr<IUIAutomationTreeWalker> walker;
    ComPtr<IUIAutomationCacheRequest> cache;
    vector<Element> nodes;
    vector<int> parents;
    J flat=J::array(),selected=J::array(),focus=nullptr,root;
    string selection,document;
    bool documentAvailable=false;
    POINT origin{};
    bool limited=false,details=false;
    int limit=150;
    J read(IUIAutomationElement* node,int depth,int parent=-1){
        parents.push_back(parent);
        int index=(int)nodes.size();
        nodes.emplace_back(node);
        RECT r{};
        node->get_CachedBoundingRectangle(&r);
        BOOL enabled=FALSE,focused=FALSE;
        BOOL password=TRUE;
        bool pass=FAILED(node->get_CachedIsPassword(&password)) || password;
        node->get_CachedIsEnabled(&enabled);
        node->get_CachedHasKeyboardFocus(&focused);
        CONTROLTYPEID kind=0;
        node->get_CachedControlType(&kind);
        BSTR label=nullptr,type=nullptr,id=nullptr;
        if(!pass) node->get_CachedName(&label);
        node->get_CachedLocalizedControlType(&type);
        node->get_CachedAutomationId(&id);
        J result={{"element_id",index},{"name",utf8(label)},{"type",utf8(type)},{"id",utf8(id)},
            {"control_type_id",kind},{"enabled",enabled!=FALSE},{"password",pass},{"focused",focused!=FALSE},
            {"rect",{r.left-origin.x,r.top-origin.y,r.right-r.left,r.bottom-r.top}}};
        if(focused)focus=index;
        if(details && !pass){
            ComPtr<IUIAutomationSelectionItemPattern> item;
            if(kind==UIA_ListItemControlTypeId || kind==UIA_TabItemControlTypeId || kind==UIA_TreeItemControlTypeId ||
               kind==UIA_RadioButtonControlTypeId || kind==UIA_DataItemControlTypeId)
                item=pattern<IUIAutomationSelectionItemPattern>(node,UIA_SelectionItemPatternId);
            BOOL sel=FALSE;
            if(item && SUCCEEDED(item->get_CurrentIsSelected(&sel)) && sel)selected.push_back(index);
            if(focused)selection=elementText(node,true);
            if(kind==UIA_DocumentControlTypeId && !documentAvailable)
                document=elementText(node,false,false,&documentAvailable);
        }
        flat.push_back(result);
        result["children"]=J::array();
        if(pass)return result;
        Element child;
        walker->GetFirstChildElementBuildCache(node,cache.Get(),&child);
        while(child){
            if(depth>=32 || (int)nodes.size()>=limit){limited=true;break;}
            result["children"].push_back(read(child.Get(),depth+1,index));
            Element next;
            walker->GetNextSiblingElementBuildCache(child.Get(),cache.Get(),&next);
            child=move(next);
        }
        return result;
    }
    void scan(bool detailed=false,int maxNodes=150){
        Timing timing{"uia"};
        validate();
        details=detailed;limit=clamp(maxNodes,1,500);
        Element first;
        check(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,
             IID_PPV_ARGS(&api))) && api && SUCCEEDED(api->CreateCacheRequest(&cache)) && cache,"UIA cache unavailable");
        ComPtr<IUIAutomation2> timed;
        if(SUCCEEDED(api.As(&timed))){
            timed->put_ConnectionTimeout(1500);
            timed->put_TransactionTimeout(2000);
        }
        for(int id:{UIA_BoundingRectanglePropertyId,UIA_IsPasswordPropertyId,UIA_IsEnabledPropertyId,
            UIA_HasKeyboardFocusPropertyId,UIA_ControlTypePropertyId,UIA_NamePropertyId,
            UIA_LocalizedControlTypePropertyId,UIA_AutomationIdPropertyId})
            check(SUCCEEDED(cache->AddProperty(id)),"UIA cache property failed");
        check(SUCCEEDED(api->ElementFromHandleBuildCache(target.h,cache.Get(),&first)) &&
             first && SUCCEEDED(api->get_ControlViewWalker(&walker)) && walker,"UI Automation unavailable");
        check(ClientToScreen(target.h,&origin),"Invalid window");
        root=read(first.Get(),0);
        validate();
    }
    J report() const {
        return J{{"root",root},{"limited",limited},{"count",nodes.size()},{"focused_element",focus},
            {"selected_elements",selected},{"selected_text",selection},{"document_text",document}};
    }
    J find(const J& a) const {
        J result=J::array();
        for(auto& n:flat){
            if(a.contains("name") && a["name"]!=n["name"])continue;
            if(a.contains("automation_id") && a["automation_id"]!=n["id"])continue;
            if(a.contains("control_type") && a["control_type"]!=n["type"])continue;
            if(a.contains("control_type_id") && a["control_type_id"]!=n["control_type_id"])continue;
            if(a.contains("enabled") && a["enabled"]!=n["enabled"])continue;
            if(a.contains("contains") && n.at("name").get<string>().find(a.at("contains").get<string>())==string::npos)continue;
            result.push_back(n);
        }
        return result;
    }
};
struct Observation {
    Elements elements;
    string snapshot,signature,windowTitle;
    wstring clipboard;
    deque<string> requests;
    J image;
};
thread_local Observation* observation=nullptr;

// The range is private to this request. Moving its endpoints does not move
// the keyboard caret or change the user's selection.
template<class Range> void lastCharacter(Range* range){
    check(SUCCEEDED(range->MoveEndpointByRange(TextPatternRangeEndpoint_Start,
          range,TextPatternRangeEndpoint_End)),"Cannot collapse document range");
    int moved=0;
    check(SUCCEEDED(range->MoveEndpointByUnit(TextPatternRangeEndpoint_Start,
          TextUnit_Character,-1,&moved)) && moved==-1,"No final character in document");
}
HRESULT scrollDocument(IUIAutomationElement* e,const J& a,bool byText){
    auto text=pattern<IUIAutomationTextPattern>(e,UIA_TextPatternId);
    ComPtr<IUIAutomationTextRange> range;
    check(text && SUCCEEDED(text->get_DocumentRange(&range)) && range,"Document range unavailable");
    if(byText){
        auto part=wide(a.at("contains").get<string>());
        check(!part.empty() && part.size()<=32768,"Expected nonempty bounded text");
        BSTR query=SysAllocStringLen(part.data(),UINT(part.size()));
        check(query!=nullptr,"Cannot allocate search string");
        ComPtr<IUIAutomationTextRange> found;
        auto hr=range->FindText(query,TRUE,FALSE,&found);
        SysFreeString(query);
        check(SUCCEEDED(hr) && found,"Text range not found");
        range.Swap(found);
    }else lastCharacter(range.Get());
    session::guard();
    validate();
    check(!privateNode(e),"Private document");
    return range->ScrollIntoView(FALSE);
}

// Identity is scoped to the bound window and the last snapshot. Do not
// substitute a similarly named element if the original provider disappeared.
int locateSame(const Elements& before,const Elements& now,int old){
    check(old>=0 && old<int(before.nodes.size()),"Invalid element");
    auto key=before.flat[old];key.erase("element_id");
    int found=-1;
    for(int i=0;i<int(now.nodes.size());++i){
        auto candidate=now.flat[i];candidate.erase("element_id");
        if(candidate!=key)continue;
        BOOL same=FALSE;
        if(FAILED(now.api->CompareElements(before.nodes[old].Get(),now.nodes[i].Get(),&same))||!same)continue;
        int a=before.parents[old],b=now.parents[i];
        if(a!=b && (a<0||b<0))continue;
        if(a>=0 && (FAILED(now.api->CompareElements(before.nodes[a].Get(),now.nodes[b].Get(),&same))||!same))continue;
        check(found<0,"Ambiguous element identity");
        found=i;
    }
    check(found>=0,"Element changed; observe again");
    return found;
}
J adapterInvoke(IUIAutomationElement* e);
J adapterWrite(IUIAutomationElement* e,const string& value,const string& expected);
J elementAction(const string& name,const J& a){
    int index=a.at("element_id").get<int>();
    check(index>=0 && index<(int)observation->elements.nodes.size(),"Observe the element first");
    Elements current; current.scan(false,observation->elements.limit);
    index=locateSame(observation->elements,current,index);
    auto e=current.nodes[index];
    int pid=0;
    check(SUCCEEDED(e->get_CurrentProcessId(&pid)) && DWORD(pid)==target.pid && !privateNode(e.Get()),"Foreign or protected element");
    if(name=="get_text")return J{{"text",elementText(e.Get(),a.value("selection_only",false),true)}};
    check(current.flat[index]["enabled"]==true,"Disabled element");
    string action=name=="set_value"?"set_value":a.value("action","invoke");
    HRESULT hr=E_NOINTERFACE;
    session::guard();
    if(action=="set_value" && a.contains("expected_value"))
        check(elementText(e.Get(),false,true)==a.at("expected_value"),"Original text changed");
    if(bg::action.revalidated && action=="set_value")
        check(a.contains("expected_value"),"Stale write requires expected_value");
    if(bg::policy.strict){
        if(action=="set_value"){
            check(a.contains("expected_value"),"Pass expected_value in strict mode");
            auto result=adapterWrite(e.Get(),a.at("value"),a.at("expected_value"));
            result["element_id"]=index;
            return result;
        }
        bg::allow(action=="invoke","Strict: UIA action may activate");
        auto result=adapterInvoke(e.Get());
        result["element_id"]=index;
        return result;
    }
    if(action=="set_value"){
        auto value=wide(a.at("value").get<string>());
        check(value.size()<=32768,"Value too long");
        auto p=pattern<IUIAutomationValuePattern>(e.Get(),UIA_ValuePatternId);
        if(p){
            BSTR arg=SysAllocStringLen(value.data(),(UINT)value.size());
            check(arg!=nullptr,"Cannot allocate value");
            bg::action.mark("uia_value");
            hr=p->SetValue(arg);
            SysFreeString(arg);
        }
    }else if(action=="invoke"){
        auto p=pattern<IUIAutomationInvokePattern>(e.Get(),UIA_InvokePatternId);
        if(p){bg::action.mark("uia_invoke");hr=p->Invoke();}
    }else if(action=="toggle"){
        auto p=pattern<IUIAutomationTogglePattern>(e.Get(),UIA_TogglePatternId);
        if(p){bg::action.mark("uia_pattern");hr=p->Toggle();}
    }else if(action=="expand" || action=="collapse"){
        auto p=pattern<IUIAutomationExpandCollapsePattern>(e.Get(),UIA_ExpandCollapsePatternId);
        if(p)bg::action.mark("uia_pattern");
        if(p)hr=action=="expand"?p->Expand():p->Collapse();
    }else if(action=="select" || action=="add_to_selection" || action=="remove_from_selection"){
        auto p=pattern<IUIAutomationSelectionItemPattern>(e.Get(),UIA_SelectionItemPatternId);
        if(p)bg::action.mark("uia_pattern");
        if(p)hr=action=="select"?p->Select():action=="add_to_selection"?p->AddToSelection():p->RemoveFromSelection();
    }else if(action=="scroll_document_end" || action=="scroll_text_into_view"){
        check(current.flat[index]["control_type_id"]==UIA_DocumentControlTypeId,"Expected UIA Document");
        bg::action.mark("uia_scroll");
        hr=scrollDocument(e.Get(),a,action=="scroll_text_into_view");
    }else if(action=="scroll_into_view"){
        auto p=pattern<IUIAutomationScrollItemPattern>(e.Get(),UIA_ScrollItemPatternId);
        if(p){bg::action.mark("uia_pattern");hr=p->ScrollIntoView();}
    }
    check(SUCCEEDED(hr),"Unsupported or failed UIA action; inspect before retrying");
    if(action=="set_value" && !privateNode(e.Get()))
        bg::action.verified=elementText(e.Get(),false)==a.at("value");
    return J{{"action",action},{"element_id",index},{"accepted",true}};
}
