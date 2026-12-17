#define main mcp_main
#include "../src/main.cpp"
#undef main
#include <cassert>
int main(){
    GdiSession session;
    HDC dc=CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),520,-240,1,32,BI_RGB};
    void* bits=nullptr;
    HBITMAP bm=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    auto old=SelectObject(dc,bm);
    PatBlt(dc,0,0,520,240,WHITENESS);
    assert(session::drawFrame(nullptr,{0,0,520,240},96,dc));
    GdiFlush();
    Gdiplus::Bitmap image(520,240,520*4,PixelFormat32bppRGB,(BYTE*)bits);
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    image.Save(L"preview.png",&png,nullptr);
    int prev=-1;
    for(int i:{0,3,8,14,21,40}){
        int r=GetRValue(GetPixel(dc,i,100));
        printf("%d ",r);
        assert(r>prev);
        prev=r;
    }
    assert(prev==255);
    SelectObject(dc,old);
    DeleteObject(bm);
    DeleteDC(dc);
}
