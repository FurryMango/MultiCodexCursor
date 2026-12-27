// Verify the same cropped texture path used by WGC without touching a desktop.
#define NOMINMAX
#include <windows.h>
#include "../src/mirror_surface.hpp"
#include <cstdio>
int main(){
    using namespace mirror;
    Surfaces capture;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
       nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&ctx)))return 77;
    std::vector<DWORD> source(160*120);
    for(int y=0;y<120;++y)for(int x=0;x<160;++x)source[y*160+x]=0xff005200U|DWORD(y<<16)|DWORD(x);
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=160;desc.Height=120;desc.ArraySize=desc.SampleDesc.Count=desc.MipLevels=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{source.data(),160*4,0};
    ComPtr<ID3D11Texture2D> input;
    if(FAILED(device->CreateTexture2D(&desc,&init,&input)))return 1;
    capture.prepare(128,96,device.Get());
    D3D11_BOX crop{8,9,0,136,105,1};
    Frame a,b;
    capture.capture(a,nullptr,{},input.Get(),&crop,false);
    if(!a.gpu||!a.gpu->handle||!a.pixels.empty()||capture.downloads)return 2;
    capture.capture(b,nullptr,{{3,4,62,90}},input.Get(),&crop,true);
    if(!b.gpu||a.gpu==b.gpu||b.pixels.size()!=128*96||capture.downloads!=1)return 3;
    for(int y=0;y<96;++y)for(int x=0;x<128;++x){
        DWORD expected=x>=3&&x<62&&y>=4&&y<90?0xff000000U:source[(y+9)*160+x+8];
        if(b.pixels[y*128+x]!=expected)return 4;
    }
    std::puts("PASS D3D11 crop, frame ownership, keyed sharing, mask, optional readback");
    return 0;
}
