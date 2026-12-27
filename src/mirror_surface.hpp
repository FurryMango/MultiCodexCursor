#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include "mirror_link.hpp"

namespace mirror {
using Microsoft::WRL::ComPtr;

// A slot is never republished while a reader holds a reference to the old frame.
// The keyed mutex also orders outstanding GPU work across the two devices.
struct Shared {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<IDXGIKeyedMutex> key;
    HANDLE handle=nullptr; // legacy DXGI handle, owned by the texture
    int width=0,height=0;
};
struct Surfaces {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> gdi, staging, small;
    ComPtr<IDXGISurface1> dcSurface;
    ComPtr<ID3D11ShaderResourceView> levels;
    std::shared_ptr<Shared> slots[3];
    int w=0,h=0;
    unsigned mip=0;
    uint64_t downloads=0;
    void reset();
    void prepare(int width,int height,ID3D11Device* existing=nullptr);
    void capture(Frame& output,HWND source,const std::vector<RECT>& masks,
                 ID3D11Texture2D* wgc,const D3D11_BOX* box,bool preview);
};
// CPU fallback keeps a DIB across calls. No allocation/resize for a static frame.
struct CpuCapture {
    HDC dc=nullptr;
    HGDIOBJ previous=nullptr;
    HBITMAP bitmap=nullptr;
    int w=0,h=0;
    DWORD* pixels=nullptr;
    ~CpuCapture(){reset();}
    void reset();
    bool read(Frame& out,HWND source,const std::vector<RECT>& masks,const Frame* prior);
};
}
