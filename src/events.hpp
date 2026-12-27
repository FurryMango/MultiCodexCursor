#pragma once
// Never query UIA from callbacks. A notification is just a hint to recheck
// the original condition against the bound window on its owning lane.
struct UIListener final : IUIAutomationStructureChangedEventHandler,IUIAutomationPropertyChangedEventHandler {
    atomic<ULONG> refs{1};
    shared_ptr<session::Signals> signals=session::ctx->signals;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** result)override{
        if(!result)return E_POINTER;
        *result=nullptr;
        if(iid==IID_IUnknown||iid==__uuidof(IUIAutomationStructureChangedEventHandler))
            *result=static_cast<IUIAutomationStructureChangedEventHandler*>(this);
        else if(iid==__uuidof(IUIAutomationPropertyChangedEventHandler))
            *result=static_cast<IUIAutomationPropertyChangedEventHandler*>(this);
        else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release()override{ULONG n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE HandleStructureChangedEvent(IUIAutomationElement*,StructureChangeType,SAFEARRAY*)override{
        signals->changed();return S_OK;
    }
    HRESULT STDMETHODCALLTYPE HandlePropertyChangedEvent(IUIAutomationElement*,PROPERTYID,VARIANT)override{
        signals->changed();return S_OK;
    }
};
struct UIEvents {
    ComPtr<IUIAutomation> api;
    Element root;
    ComPtr<UIListener> listener;
    bool structure=false,properties=false;
    void subscribe(bool masksOnly=false){
        if(listener)return;
        listener.Attach(new UIListener);
        if(FAILED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))) ||
           FAILED(api->ElementFromHandle(target.h,&root)) || !root)return;
        PROPERTYID props[]={UIA_IsEnabledPropertyId,UIA_HasKeyboardFocusPropertyId,UIA_NamePropertyId,
            UIA_ValueValuePropertyId,UIA_BoundingRectanglePropertyId,UIA_IsOffscreenPropertyId,UIA_ToggleToggleStatePropertyId};
        structure=SUCCEEDED(api->AddStructureChangedEventHandler(root.Get(),TreeScope_SubTree,nullptr,listener.Get()));
        PROPERTYID privacy[]={UIA_IsPasswordPropertyId,UIA_BoundingRectanglePropertyId,
            UIA_IsOffscreenPropertyId,UIA_HasKeyboardFocusPropertyId};
        properties=SUCCEEDED(api->AddPropertyChangedEventHandlerNativeArray(root.Get(),TreeScope_SubTree,nullptr,
            listener.Get(),masksOnly?privacy:props,masksOnly?int(size(privacy)):int(size(props))));
    }
    ~UIEvents(){
        if(properties)api->RemovePropertyChangedEventHandler(root.Get(),listener.Get());
        if(structure)api->RemoveStructureChangedEventHandler(root.Get(),listener.Get());
    }
};
struct WindowEvents {
    HWINEVENTHOOK hook=nullptr;
    static void CALLBACK appeared(HWINEVENTHOOK,DWORD,HWND h,LONG obj,LONG,DWORD,DWORD){
        if(h && obj==OBJID_WINDOW && GetAncestor(h,GA_ROOT)==h)session::ctx->signals->changed();
    }
    explicit WindowEvents(bool watch,DWORD pid){
        if(watch)hook=SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_NAMECHANGE,nullptr,appeared,pid,0,
            WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    }
    ~WindowEvents(){if(hook)UnhookWinEvent(hook);}
    bool wait(DWORD ms,bool frames){
        auto& signals=*session::ctx->signals;
        HANDLE handles[]={session::emergency,signals.interrupt,signals.ui,signals.frame};
        DWORD n=frames?4:3;
        if(!hook)return WaitForMultipleObjects(n,handles,FALSE,ms)!=WAIT_TIMEOUT;
        auto r=MsgWaitForMultipleObjects(n,handles,FALSE,ms,QS_ALLINPUT);
        if(r==WAIT_OBJECT_0+n){
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
        }
        return r!=WAIT_TIMEOUT;
    }
};
