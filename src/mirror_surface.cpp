#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include "mirror_surface.hpp"
namespace mirror {
using namespace std;
namespace {
void ensure(bool ok){if(!ok)throw runtime_error("Mirror capture device unavailable");}
void ok(HRESULT result){ensure(SUCCEEDED(result));}
D3D11_TEXTURE2D_DESC desc(int w,int h){
    D3D11_TEXTURE2D_DESC d{};
    d.Width=w;d.Height=h;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    d.ArraySize=d.SampleDesc.Count=d.MipLevels=1;
    d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    return d;
}
struct Sync {
    IDXGIKeyedMutex* key;
    explicit Sync(IDXGIKeyedMutex* k):key(k){ensure(key->AcquireSync(0,12)==S_OK);}
    ~Sync(){key->ReleaseSync(0);}
};
}
void Surfaces::reset(){
    for(auto& s:slots)s.reset();
    staging.Reset();small.Reset();levels.Reset();dcSurface.Reset();gdi.Reset();
    context.Reset();device.Reset();w=h=mip=0;
}
void Surfaces::prepare(int width,int height,ID3D11Device* existing){
    if(device&&w==width&&h==height&&(!existing||existing==device.Get()))return;
    reset();
    if(existing){
        device=existing;device->GetImmediateContext(&context);
    }else ok(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    w=width;h=height;
    // The low-res mip only informs pacing. It is never used to suppress a frame.
    auto d=desc(w,h);d.MipLevels=0;d.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> chain;
    ok(device->CreateTexture2D(&d,nullptr,&chain));
    ok(device->CreateShaderResourceView(chain.Get(),nullptr,&levels));
    while(max(w,h)>>mip>96)++mip;
    d=desc(max(1,w>>mip),max(1,h>>mip));
    d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.Usage=D3D11_USAGE_STAGING;
    ok(device->CreateTexture2D(&d,nullptr,&small));
}
void Surfaces::capture(Frame& out,HWND source,const vector<RECT>& masks,ID3D11Texture2D* wgc,const D3D11_BOX* box,bool preview){
    shared_ptr<Shared> slot;
    for(auto& s:slots){
        if(s&&s.use_count()>1)continue;
        if(!s){
            auto next=make_shared<Shared>();
            auto d=desc(w,h);d.MiscFlags=D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
            ok(device->CreateTexture2D(&d,nullptr,&next->texture));
            ComPtr<IDXGIResource> res;ok(next->texture.As(&res));
            ok(res->GetSharedHandle(&next->handle));ok(next->texture.As(&next->key));
            next->width=w;next->height=h;s=move(next);
        }
        slot=s;break;
    }
    ensure(bool(slot));
    Sync sync(slot->key.Get());
    auto dst=slot->texture.Get();
    if(wgc){
        context->CopySubresourceRegion(dst,0,0,0,0,wgc,0,box);
        for(auto r:masks){
            D3D11_BOX region{UINT(r.left),UINT(r.top),0,UINT(r.right),UINT(r.bottom),1};
            // Bound scratch space independently of the size of the redaction.
            vector<DWORD> black((r.right-r.left)*min<LONG>(64,r.bottom-r.top),0xff000000);
            for(int top=r.top;top<r.bottom;top+=64){
                region.top=top;region.bottom=min<LONG>(top+64,r.bottom);
                context->UpdateSubresource(dst,0,&region,black.data(),(r.right-r.left)*4,0);
            }
        }
    }else{
        // WGC is not available on all non-input desktops. Paint directly into
        // a GDI-compatible DXGI surface, without a full DIB-to-vector transfer.
        if(!gdi){
            auto d=desc(w,h);d.MiscFlags=D3D11_RESOURCE_MISC_GDI_COMPATIBLE;
            ok(device->CreateTexture2D(&d,nullptr,&gdi));ok(gdi.As(&dcSurface));
        }
        HDC dc=nullptr;ok(dcSurface->GetDC(TRUE,&dc));
        bool valid=!!PrintWindow(source,dc,PW_CLIENTONLY|2);
        for(auto& r:masks)valid=!!FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH))&&valid;
        GdiFlush();ok(dcSurface->ReleaseDC(nullptr));ensure(valid);
        context->CopyResource(dst,gdi.Get());
    }
    ComPtr<ID3D11Resource> chain;levels->GetResource(&chain);
    context->CopySubresourceRegion(chain.Get(),0,0,0,0,dst,0,nullptr);
    context->GenerateMips(levels.Get());
    context->CopySubresourceRegion(small.Get(),0,0,0,0,chain.Get(),mip,nullptr);
    D3D11_MAPPED_SUBRESOURCE map{};
    ok(context->Map(small.Get(),0,D3D11_MAP_READ,0,&map));
    uint64_t hash=1469598103934665603ULL;
    bool nonBlack=false;
    for(int y=0;y<max(1,h>>mip);y++){
        auto p=(DWORD*)((BYTE*)map.pData+y*map.RowPitch);
        for(int x=0;x<max(1,w>>mip);x++){
            auto rgb=p[x]&0xffffff;nonBlack|=rgb!=0;
            hash=(hash^rgb)*1099511628211ULL;
        }
    }
    context->Unmap(small.Get(),0);
    if(!nonBlack&&masks.empty())throw runtime_error("Blank GPU capture");
    out.fingerprint=hash;
    if(preview){
        if(!staging){
            auto d=desc(w,h);d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.Usage=D3D11_USAGE_STAGING;
            ok(device->CreateTexture2D(&d,nullptr,&staging));
        }
        out.pixels.resize(size_t(w)*h);
        context->CopyResource(staging.Get(),dst);
        ok(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map));
        for(int y=0;y<h;y++)memcpy(out.pixels.data()+y*w,(BYTE*)map.pData+y*map.RowPitch,w*4);
        context->Unmap(staging.Get(),0);++downloads;
    }
    out.gpu=move(slot);
}
void CpuCapture::reset(){
    if(dc&&previous)SelectObject(dc,previous);
    if(dc)DeleteDC(dc);
    if(bitmap)DeleteObject(bitmap);
    dc=nullptr;bitmap=nullptr;previous=nullptr;pixels=nullptr;w=h=0;
}
bool CpuCapture::read(Frame& out,HWND source,const vector<RECT>& masks,const Frame* prior){
    if(!dc||w!=out.w||h!=out.h){
        reset();dc=CreateCompatibleDC(nullptr);ensure(dc);
        BITMAPINFO b{};auto& d=b.bmiHeader;
        d.biSize=sizeof(d);d.biWidth=out.w;d.biHeight=-out.h;d.biPlanes=1;d.biBitCount=32;d.biCompression=BI_RGB;
        bitmap=CreateDIBSection(dc,&b,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
        ensure(bitmap&&pixels);previous=SelectObject(dc,bitmap);ensure(previous);
        w=out.w;h=out.h;
    }
    ensure(PrintWindow(source,dc,PW_CLIENTONLY|2));
    for(auto& r:masks)ensure(FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH)));
    GdiFlush();
    if(prior&&!prior->gpu&&prior->w==w&&prior->h==h&&prior->pixels.size()==size_t(w)*h&&
       !memcmp(prior->pixels.data(),pixels,size_t(w)*h*4))return false;
    out.pixels.assign(pixels,pixels+size_t(w)*h);return true;
}
}
