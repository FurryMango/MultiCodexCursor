#define UNICODE
#include <windows.h>
// A disposable, non-activating app with one owned popup and a password edit.
int main(){
    auto flags=WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW;
    HWND top=CreateWindowExW(flags,L"STATIC",L"MCC application fixture",WS_POPUP,
        15,15,410,180,nullptr,nullptr,nullptr,nullptr);
    if(!top)return 1;
    HWND edit=CreateWindowExW(0,L"EDIT",L"fixture-only",WS_CHILD|WS_VISIBLE|ES_PASSWORD,
        20,25,150,30,top,nullptr,nullptr,nullptr);
    HWND popup=CreateWindowExW(flags,L"STATIC",L"MCC owned popup",WS_POPUP,
        180,75,170,80,top,nullptr,nullptr,nullptr);
    if(!edit || !popup)return 2;
    ShowWindow(top,SW_SHOWNOACTIVATE);
    ShowWindow(popup,SW_SHOWNOACTIVATE);
    auto begin=GetTickCount64();
    while(IsWindow(top) && GetTickCount64()-begin<30000){
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(2);
    }
    if(IsWindow(top))DestroyWindow(top);
    return 0;
}
