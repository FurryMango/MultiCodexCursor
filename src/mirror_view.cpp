#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include "mirror_surface.hpp"
using namespace std;
using Microsoft::WRL::ComPtr;
namespace mirror {
using namespace D2D1;
constexpr UINT refresh=WM_APP+108;
struct View {
    Channel& c;
    Page& page;
    HWND h=nullptr;
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> text;
    ComPtr<ID2D1RenderTarget> canvas;
    ComPtr<ID2D1HwndRenderTarget> fallback;
    ComPtr<ID3D11Device> renderer;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11Texture2D> localCopy;
    struct Reader {
        weak_ptr<Shared> from;
        ComPtr<ID3D11Texture2D> image;
        ComPtr<IDXGIKeyedMutex> key;
    } readers[3];
    DWORD lastPosition=0;
    uint64_t lastPaint=0;
    int sourceW=0,sourceH=0,zoom=100,prevZoom=-1;
    int zoomRight()const{return w>=u(525)?229:155;}
    float ratio()const{return fw?(dest.right-dest.left)/fw:1.f;}
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1Bitmap> surface;
    ComPtr<IDWriteTextFormat> font;
    UINT w=0,height=0;
    float dpi=1,bar=48;
    D2D1_RECT_F dest{};
    int prevMode=-1,prevSlot=-1,prevTop=-1,prevThrough=-1;
    int fw=0,fh=0;
    uint64_t sent=0;
    bool dragging=false;
    View(Channel& channel):c(channel),page(*c.link.p){}
    float u(float v)const{return floorf(v*dpi+.5f);}
    void reset(){
        brush.Reset();surface.Reset();localCopy.Reset();canvas.Reset();fallback.Reset();sent=0;
        for(auto& r:readers){r.from.reset();r.image.Reset();r.key.Reset();}
        if(context){context->ClearState();context->Flush();}
        swap.Reset();context.Reset();renderer.Reset();
    }
    bool gpuCanvas(){
        DXGI_SWAP_CHAIN_DESC d{};
        d.BufferDesc.Width=w;d.BufferDesc.Height=height;d.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        d.SampleDesc.Count=1;d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;d.BufferCount=2;
        d.OutputWindow=h;d.Windowed=TRUE;d.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        if(FAILED(D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,
             D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&d,&swap,&renderer,nullptr,&context)))return false;
        ComPtr<IDXGIFactory> parent;
        if(SUCCEEDED(swap->GetParent(IID_PPV_ARGS(&parent))))parent->MakeWindowAssociation(h,DXGI_MWA_NO_ALT_ENTER);
        ComPtr<IDXGISurface> buffer;
        auto props=RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE,
                    PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
        return SUCCEEDED(swap->GetBuffer(0,IID_PPV_ARGS(&buffer)))&&
               SUCCEEDED(factory->CreateDxgiSurfaceRenderTarget(buffer.Get(),props,&canvas))&&
               SUCCEEDED(canvas->CreateSolidColorBrush(ColorF(0xffffff),&brush));
    }
    bool import(const shared_ptr<Shared>& slot){
        if(!renderer||!slot)return false;
        Reader* entry=nullptr;
        for(auto& r:readers)if(r.from.lock()==slot){entry=&r;break;}
        if(!entry){
            for(auto& r:readers)if(r.from.expired()){entry=&r;break;}
            if(!entry)entry=&readers[0];
            entry->image.Reset();entry->key.Reset();entry->from.reset();
            if(FAILED(renderer->OpenSharedResource(slot->handle,IID_PPV_ARGS(&entry->image)))||
               FAILED(entry->image.As(&entry->key)))return false;
            entry->from=slot;
        }
        if(!localCopy){
            D3D11_TEXTURE2D_DESC d{};entry->image->GetDesc(&d);d.MiscFlags=0;
            ComPtr<IDXGISurface> dx;
            if(FAILED(renderer->CreateTexture2D(&d,nullptr,&localCopy))||FAILED(localCopy.As(&dx)))return false;
            auto props=BitmapProperties(PixelFormat(d.Format,D2D1_ALPHA_MODE_IGNORE),96,96);
            if(FAILED(canvas->CreateSharedBitmap(__uuidof(IDXGISurface),dx.Get(),&props,&surface)))return false;
        }
        if(entry->key->AcquireSync(0,12)!=S_OK)return false;
        context->CopyResource(localCopy.Get(),entry->image.Get());
        return entry->key->ReleaseSync(0)==S_OK;
    }
    void resize(){
        RECT r{};GetClientRect(h,&r);w=r.right;height=r.bottom;
        if(swap||(w&&height&&fallback&&FAILED(fallback->Resize(SizeU(w,height)))))reset();
        InvalidateRect(h,nullptr,FALSE);
    }
    void scale(){
        auto get=(UINT(WINAPI*)(HWND))GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");
        dpi=get?get(h)/96.f:1;bar=u(46);
        font.Reset();
        if(text){
            text->CreateTextFormat(L"Microsoft YaHei UI",nullptr,DWRITE_FONT_WEIGHT_MEDIUM,DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,u(13),L"zh-cn",&font);
            if(font){font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);}
        }
    }
    bool init(){
        if(canvas)return true;
        if(!factory||!w||height<=bar)return false;
        if(!c.cpuOnly&&!(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_LAYERED)){
            if(gpuCanvas()){page.renderer=3;return true;}
            reset();c.cpuOnly=true;
        }
        auto props=HwndRenderTargetProperties(h,SizeU(w,height),D2D1_PRESENT_OPTIONS_IMMEDIATELY);
        for(auto kind:{D2D1_RENDER_TARGET_TYPE_HARDWARE,D2D1_RENDER_TARGET_TYPE_SOFTWARE}){
            auto options=RenderTargetProperties(kind,PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
            if(SUCCEEDED(factory->CreateHwndRenderTarget(options,props,&fallback))){
                canvas=fallback.Get();
                page.renderer=kind==D2D1_RENDER_TARGET_TYPE_HARDWARE?1:2;
                if(SUCCEEDED(canvas->CreateSolidColorBrush(ColorF(0xffffff),&brush)))return true;
                reset();
            }
        }
        return false;
    }
    void roundBox(float l,float t,float r,float b,float radius,DWORD rgb,float alpha=1){
        brush->SetColor(ColorF(rgb,alpha));
        canvas->FillRoundedRectangle(RoundedRect(RectF(l,t,r,b),radius,radius),brush.Get());
    }
    void caption(const wstring& s,float x,float y,float end,float bottom,DWORD rgb,bool center=false){
        if(!font||end<=x)return;
        brush->SetColor(ColorF(rgb));
        font->SetTextAlignment(center?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_LEADING);
        canvas->DrawText(s.c_str(),UINT(s.size()),font.Get(),RectF(x,y,end,bottom),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void draw(){
        if(!init())return;
        auto f=atomic_load(&c.frame);
        bool fresh=f&&!c.unavailable && GetTickCount64()-c.fresh.load()<1700;
        auto xy=c.position?c.position->load():0;
        int cursorX=short(LOWORD(xy)),cursorY=short(HIWORD(xy));
        bool moved=lastPosition!=xy;
        lastPosition=xy;lastPaint=GetTickCount64();
        bool newVideo=fresh&&sent!=f->sequence;
        if(newVideo){
            if(surface&&(surface->GetPixelSize().width!=UINT(f->w)||surface->GetPixelSize().height!=UINT(f->h)||bool(localCopy)!=bool(f->gpu))){
                surface.Reset();localCopy.Reset();sent=0;
            }
            if(f->gpu){
                if(!import(f->gpu)){
                    c.cpuOnly=true;reset();return;
                }
                sent=f->sequence;
            }else{
                if(!surface){
                    auto props=BitmapProperties(PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
                    canvas->CreateBitmap(SizeU(f->w,f->h),nullptr,0,props,&surface);
                }
                if(surface&&!f->pixels.empty()&&SUCCEEDED(surface->CopyFromMemory(nullptr,f->pixels.data(),f->w*4)))sent=f->sequence;
            }
        }
        canvas->BeginDraw();canvas->Clear(ColorF(0x121416));
        DWORD color=c.tint?c.tint->load():0x2874e8;
        fw=fh=0;
        if(fresh){
            if(surface&&sent==f->sequence){
                fw=f->w;fh=f->h;
                float k=min(1.f,min(w/float(fw),(height-bar)/fh));
                float dw=roundf(fw*k),dh=roundf(fh*k);
                float left=floorf((w-dw)/2),top=bar+floorf((height-bar-dh)/2);
                dest=RectF(left,top,left+dw,top+dh);
                canvas->DrawBitmap(surface.Get(),dest,1.f,k==1.f?D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR:
                                   D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                if(!page.manual&&xy&&cursorX>=0&&cursorY>=0&&cursorX<fw&&cursorY<fh){
                    float x=left+cursorX*k,y=top+cursorY*k;
                    ComPtr<ID2D1PathGeometry> path;
                    ComPtr<ID2D1GeometrySink> sink;
                    if(SUCCEEDED(factory->CreatePathGeometry(&path))&&SUCCEEDED(path->Open(&sink))){
                        sink->BeginFigure(Point2F(x,y),D2D1_FIGURE_BEGIN_FILLED);
                        for(POINT p:{POINT{4,23},POINT{9,16},POINT{14,25},POINT{18,23},POINT{13,14},POINT{22,14}})
                            sink->AddLine(Point2F(x+u(p.x),y+u(p.y)));
                        sink->EndFigure(D2D1_FIGURE_END_CLOSED);sink->Close();
                        brush->SetColor(ColorF(0xffffff));canvas->DrawGeometry(path.Get(),brush.Get(),u(3));
                        brush->SetColor(ColorF(color));canvas->FillGeometry(path.Get(),brush.Get());
                    }
                }
            }
        }
        if(!fw)caption(c.unavailable?L"画面暂不可用 · 输入已阻止":L"正在连接独立桌面…",0,bar,w,height,0xb9bfcb,true);
        roundBox(0,0,w,bar,0,0x1c1e21);
        DWORD accent=page.manual?0xc87624:0x287ef0;
        for(int i=0;i<12;i++){
            float a=i==0?.98f:.24f*powf(1.f-i/12.f,2);
            brush->SetColor(ColorF(i==0?accent:0x74baff,a));
            canvas->DrawRectangle(RectF(i+.5f,bar+i+.5f,w-i-.5f,height-i-.5f),brush.Get(),1);
        }
        roundBox(u(12),u(10),u(85),bar-u(10),u(13),page.manual?0xb56113:c.paused?0x515969:0x1268db);
        caption(page.manual?L"你在操作":c.paused?L"已暂停":L"独立桌面",u(12),0,u(85),bar,0xffffff,true);
        int zr=zoomRight();
        bool zoomVisible=page.mode==Windowed&&!page.manual;
        float end=w-u(zr+(zoomVisible?63:2));
        if(end>u(175))caption(c.label,u(98),0,end,bar,0xebeced);
        if(zoomVisible){
            roundBox(w-u(zr+60),u(9),w-u(zr+2),bar-u(9),u(8),0x2c3035);
            caption(to_wstring(int(lroundf(100*ratio())))+L"%",w-u(zr+60),0,w-u(zr+2),bar,0xe5ebf4,true);
        }
        if(w>=u(525))caption(page.top?L"取消置顶":L"置顶",w-u(229),0,w-u(155),bar,0xd3d7da,true);
        caption(page.mode==Pip?L"还原":L"画中画",w-u(155),0,w-u(92),bar,0xd3d7da,true);
        roundBox(w-u(89),u(8),w-u(10),bar-u(8),u(9),page.manual?0x9b4e0a:0x34383e);
        caption(page.manual?L"交还 AI":page.request?L"等待中":L"接管",w-u(89),0,w-u(10),bar,0xffffff,true);
        if(FAILED(canvas->EndDraw())||(swap&&FAILED(swap->Present(0,0)))){reset();return;}
        ++c.presents;
        if(newVideo&&fw){++c.videoPresents;if(f->gpu)++c.gpuPresents;}
        if(moved&&fw&&!page.manual)++c.cursorDraws;
    }
    void release(bool automatic){
        if(page.manual||page.request){InterlockedExchange(&page.request,automatic?2:3);c.wake();}
        dragging=false;if(GetCapture()==h)ReleaseCapture();
    }
    void layout(){
        int mode=page.mode,slot=page.slot,through=page.through,top=page.top||mode==Pip;
        if(mode<Windowed){
            if(prevMode>=Windowed){release(true);ShowWindow(h,SW_HIDE);reset();}
            prevMode=mode;return;
        }
        auto current=atomic_load(&c.frame);
        if(!current&&!c.unavailable)return;
        int nativeW=current?current->w:640,nativeH=current?current->h:400;
        bool newSource=sourceW!=nativeW||sourceH!=nativeH;
        if(prevMode!=mode||prevSlot!=slot||prevZoom!=zoom||(newSource&&!IsIconic(h)&&!IsZoomed(h))){
            RECT r{};SystemParametersInfoW(SPI_GETWORKAREA,0,&r,0);
            int W=r.right-r.left,H=r.bottom-r.top;
            bool pip=mode==Pip;
            // Use physical source pixels. DPI affects only the toolbar and frame.
            // Measure actual nonclient insets to avoid double-counting the resize border.
            RECT win{},client{};
            GetWindowRect(h,&win);GetClientRect(h,&client);
            int edgeW=win.right-win.left-client.right,edgeH=win.bottom-win.top-client.bottom;
            if(IsIconic(h)||IsZoomed(h)||edgeW<0||edgeH<0){
                RECT a{};
                using Adjust=BOOL(WINAPI*)(LPRECT,DWORD,BOOL,DWORD,UINT);
                auto adjust=(Adjust)GetProcAddress(GetModuleHandleW(L"user32.dll"),"AdjustWindowRectExForDpi");
                if(!adjust||!adjust(&a,WS_OVERLAPPEDWINDOW,FALSE,0,UINT(96*dpi)))
                    AdjustWindowRectEx(&a,WS_OVERLAPPEDWINDOW,FALSE,0);
                edgeW=a.right-a.left;edgeH=a.bottom-a.top;
            }
            int maxW=max(1,(pip?min(int(u(435)),W/2-16):W/2-16)-edgeW);
            int maxH=max(1,(pip?min(int(u(315)),H/2-12):H-24)-edgeH-int(bar));
            float fit=min(maxW/float(nativeW),maxH/float(nativeH));
            float k=min(pip?1.f:zoom/100.f,fit);
            int width=max(int(u(338)),int(roundf(nativeW*k))+edgeW);
            int ht=max(int(u(220)),int(roundf(nativeH*k))+int(bar)+edgeH);
            sourceW=nativeW;sourceH=nativeH;prevZoom=zoom;
            int x=slot%2?r.right-9-width:r.left+9;
            int y=pip?r.bottom-ht-14:r.top+max(8,(H-ht)/2);
            if(slot>=2)y=clamp(y+int(u(34))*(slot/2),int(r.top),int(r.bottom)-ht);
            if(IsZoomed(h)||IsIconic(h))ShowWindow(h,SW_SHOWNOACTIVATE);
            SetWindowPos(h,top?HWND_TOPMOST:HWND_TOP,x,y,width,ht,SWP_NOACTIVATE|SWP_SHOWWINDOW);
            page.minimized=FALSE;prevMode=mode;prevSlot=slot;prevTop=-1;
        }
        if(prevTop!=top){
            SetWindowPos(h,top?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);prevTop=top;
        }
        if(prevThrough!=through){
            LONG_PTR ex=GetWindowLongPtrW(h,GWL_EXSTYLE);
            ex=through?ex|WS_EX_LAYERED|WS_EX_TRANSPARENT:ex&~(WS_EX_LAYERED|WS_EX_TRANSPARENT);
            SetWindowLongPtrW(h,GWL_EXSTYLE,ex);
            if(through)SetLayeredWindowAttributes(h,0,255,LWA_ALPHA);
            if(through)c.cpuOnly=true;else if(prevThrough==1)c.cpuOnly=false;
            prevThrough=through;reset();
        }
        if(!page.minimized&&GetTickCount64()-lastPaint>=250)InvalidateRect(h,nullptr,FALSE);
    }
    LRESULT message(UINT m,WPARAM wp,LPARAM lp){
        if(m==WM_CLOSE){release(true);page.mode=Hidden;layout();return 0;}
        if(m==WM_MOUSEACTIVATE&&!page.manual)return MA_NOACTIVATE;
        if(m==WM_ERASEBKGND)return 1;
        if(m==WM_GETMINMAXINFO){
            auto i=(MINMAXINFO*)lp;i->ptMinTrackSize={LONG(u(338)),LONG(u(220))};return 0;
        }
        if(m==WM_SIZE){page.minimized=wp==SIZE_MINIMIZED;if(page.minimized)release(true);else resize();return 0;}
        if(m==WM_DPICHANGED){scale();prevZoom=-1;auto r=(RECT*)lp;SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOACTIVATE|SWP_NOZORDER);return 0;}
        if(m==WM_TIMER){
            if(c.finish){DestroyWindow(h);return 0;}
            if(wp==2){
                if(page.mode>=Windowed&&!page.minimized&&c.position&&lastPosition!=c.position->load())InvalidateRect(h,nullptr,FALSE);
            }else layout();
            return 0;
        }
        if(m==refresh){if(prevMode!=page.mode)layout();InvalidateRect(h,nullptr,FALSE);return 0;}
        if(m==WM_PAINT){PAINTSTRUCT ps{};BeginPaint(h,&ps);if(!page.minimized)draw();EndPaint(h,&ps);return 0;}
        if(m==WM_KILLFOCUS&&page.manual){release(true);return 0;}
        if(m==WM_DESTROY){PostQuitMessage(0);return 0;}
        if(m>=WM_MOUSEFIRST&&m<=WM_MOUSELAST){
            POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            if(m==WM_MOUSEWHEEL||m==WM_MOUSEHWHEEL)ScreenToClient(h,&p);
            if(m==WM_LBUTTONDOWN&&p.y<bar){
                if(p.x>=int(w)-u(92)){
                    if(page.manual||page.request)release(false);
                    else if(fw&&!c.paused&&!page.through&&!c.blocked){InterlockedExchange(&page.request,1);c.wake();}
                }else if(!page.manual&&p.x>=int(w)-u(155))page.mode=page.mode==Pip?Windowed:Pip;
                else if(!page.manual&&w>=u(525)&&p.x>=int(w)-u(229))page.top=!page.top;
                else if(!page.manual&&page.mode==Windowed&&p.x>=int(w)-u(zoomRight()+60)&&p.x<int(w)-u(zoomRight())){
                    zoom=ratio()>.755f?75:ratio()>.505f?50:100;
                    if(zoom==prevZoom)zoom=100;
                    layout();
                }
                return 0;
            }
            if(!page.manual||!fw||c.unavailable||page.through)return 0;
            bool inside=p.x>=dest.left&&p.x<dest.right&&p.y>=dest.top&&p.y<dest.bottom;
            if(!inside&&!dragging)return 0;
            if(m==WM_LBUTTONDOWN||m==WM_RBUTTONDOWN){SetCapture(h);dragging=true;}
            if(m==WM_LBUTTONUP||m==WM_RBUTTONUP){dragging=false;if(GetCapture()==h)ReleaseCapture();}
            int x=clamp(int((p.x-dest.left)*fw/(dest.right-dest.left)),0,fw-1);
            int y=clamp(int((p.y-dest.top)*fh/(dest.bottom-dest.top)),0,fh-1);
            c.push({m,wp,x,y,fw,fh,GetTickCount64()});return 0;
        }
        if(m==WM_KEYDOWN||m==WM_KEYUP||m==WM_CHAR){
            if(m==WM_KEYDOWN&&wp==VK_ESCAPE&&GetFocus()==h){release(false);return 0;}
            if(page.manual&&fw&&GetFocus()==h&&!(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)){
                if((m==WM_CHAR&&wp>=32)||(m!=WM_CHAR&&(wp==VK_RETURN||wp==VK_TAB||wp==VK_BACK||wp==VK_DELETE||
                    (wp>=VK_END&&wp<=VK_DOWN))))c.push({m,wp,0,0,fw,fh,GetTickCount64()});
            }
            return 0;
        }
        return DefWindowProcW(h,m,wp,lp);
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
        View* self=(View*)GetWindowLongPtrW(h,GWLP_USERDATA);
        if(m==WM_NCCREATE){
            self=(View*)((CREATESTRUCTW*)lp)->lpCreateParams;self->h=h;
            SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)self);
        }
        return self?self->message(m,wp,lp):DefWindowProcW(h,m,wp,lp);
    }
    void run(){
        WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=L"MCCMirrorWindow";
        RegisterClassW(&wc);
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf());
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),(IUnknown**)text.GetAddressOf());
        if(!CreateWindowExW(0,wc.lpszClassName,(c.label+L" · MultiCodexCursor").c_str(),WS_OVERLAPPEDWINDOW,
            0,0,640,480,nullptr,nullptr,wc.hInstance,this))return;
        c.view=h;BOOL dark=TRUE;DwmSetWindowAttribute(h,20,&dark,sizeof(dark));
        scale();resize();SetTimer(h,1,120,nullptr);SetTimer(h,2,16,nullptr);layout();
        MSG m{};while(GetMessageW(&m,nullptr,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}
        c.view=nullptr;
    }
};
void display(Channel& c){
    if(!SetThreadDesktop(c.normal)){c.unavailable=true;return;}
    auto hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    {View v(c);v.run();}
    if(SUCCEEDED(hr))CoUninitialize();
}
}
