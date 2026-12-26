#pragma once
#include <wincodec.h>
#include <wrl/client.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>
using Microsoft::WRL::ComPtr;
struct Clip {int first, dirs, count;};
#include "clips.h"
struct Frame {int x,y,w,h,offset,length;};
static_assert(sizeof(Frame)==24);
inline void check(bool ok) { if(!ok) throw std::runtime_error("Windows operation failed"); }
inline void hr(HRESULT result) { check(SUCCEEDED(result)); }

struct ResizeSample {
    int index;
    unsigned fraction;
};

inline ResizeSample sampleOnGrid(int pixel,int origin,int size,double scale){
    const double source=std::clamp((pixel+.5)/scale-.5-origin,-1.,double(size));
    const int index=std::min(int(std::floor(source)),size-1);
    return {index+1,unsigned(std::round((source-index)*256))};
}

// Scale relative to the animation origin. Changes to the crop must not
// change the position of a feature that was stationary in the source.
inline void resizeOnGrid(IWICBitmapSource& source,const Frame& f,double scale,
                         int x,int y,int width,int height,BYTE* output){
    const UINT stride=4*(f.w+2);
    std::vector<BYTE> padded(size_t(stride)*(f.h+2));
    hr(source.CopyPixels(nullptr,stride,UINT(padded.size()-stride-4),padded.data()+stride+4));
    std::vector<ResizeSample> columns;
    columns.reserve(width);
    for(int col=0;col<width;++col)columns.push_back(sampleOnGrid(x+col,f.x,f.w,scale));
    for(int row=0;row<height;++row){
        const auto dy=sampleOnGrid(y+row,f.y,f.h,scale);
        const BYTE* top=padded.data()+size_t(dy.index)*stride;
        const BYTE* bottom=top+stride;
        for(const auto& dx:columns){
            const int i=4*dx.index;
            for(int channel=0;channel<4;++channel){
                const unsigned a=top[i+channel]*(256-dx.fraction)+top[i+4+channel]*dx.fraction;
                const unsigned b=bottom[i+channel]*(256-dx.fraction)+bottom[i+4+channel]*dx.fraction;
                *output++=BYTE((a*(256-dy.fraction)+b*dy.fraction+32768)>>16);
            }
        }
    }
}

struct Bitmap {
    int id=-1, width=0,height=0,x=0,y=0;
    double scale=0;
    HBITMAP image=nullptr;
    void clear(){
        if(image)DeleteObject(image);
        image=nullptr;id=-1;
    }
    ~Bitmap(){clear();}
};

// All frames are embedded compressed. Only a bounded set of scaled, premultiplied
// DIBs is resident in the cache. No full-screen surface or graphics device.
class Atlas {
    static constexpr unsigned standardCapacity=40, highPerformanceCapacity=96;
    ComPtr<IWICImagingFactory> factory;
    const BYTE* bytes=nullptr;
    std::array<Bitmap,highPerformanceCapacity> cache;
    unsigned capacity=standardCapacity,next=0;
public:
    void setHighPerformance(bool enabled){
        unsigned limit=enabled?highPerformanceCapacity:standardCapacity;
        for(unsigned i=limit;i<capacity;++i)cache[i].clear();
        capacity=limit;
        next%=capacity;
    }
    void init(){
        hr(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
        auto res=FindResource(nullptr,MAKEINTRESOURCE(102),RT_RCDATA);
        check(res!=nullptr);
        bytes=static_cast<const BYTE*>(LockResource(LoadResource(nullptr,res)));
        check(bytes!=nullptr);
    }
    Bitmap& get(int id,double scale){
        for(unsigned i=0;i<capacity;++i){
            auto& b=cache[i];
            if(b.id==id && b.scale==scale)return b;
        }
        auto& b=cache[next];
        next=(next+1)%capacity;
        const Frame& f=reinterpret_cast<const Frame*>(bytes)[id];
        ComPtr<IWICStream> stream;
        hr(factory->CreateStream(&stream));
        hr(stream->InitializeFromMemory(const_cast<BYTE*>(bytes+f.offset),f.length));
        ComPtr<IWICBitmapDecoder> decoder;
        hr(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder));
        ComPtr<IWICBitmapFrameDecode> png;
        hr(decoder->GetFrame(0,&png));
        ComPtr<IWICFormatConverter> rgba;
        hr(factory->CreateFormatConverter(&rgba));
        hr(rgba->Initialize(png.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
        if(scale==1){
            b.x=f.x;b.y=f.y;b.width=f.w;b.height=f.h;
        }else{
            b.x=int(std::floor((f.x-1)*scale));b.y=int(std::floor((f.y-1)*scale));
            b.width=int(std::ceil((f.x+f.w+1)*scale))-b.x;
            b.height=int(std::ceil((f.y+f.h+1)*scale))-b.y;
        }
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),b.width,-b.height,1,32,BI_RGB};
        void* pixels=nullptr;
        if(b.image) DeleteObject(b.image);
        b.image=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        check(b.image!=nullptr);
        if(scale==1)hr(rgba->CopyPixels(nullptr,4*b.width,4*b.width*b.height,static_cast<BYTE*>(pixels)));
        else resizeOnGrid(*rgba.Get(),f,scale,b.x,b.y,b.width,b.height,static_cast<BYTE*>(pixels));
        b.id=id;b.scale=scale;
        return b;
    }
};
struct Layer {
    HWND hwnd=nullptr;
    HDC dc=CreateCompatibleDC(nullptr);
    int last=-1,opacity=0;
    double zoom=0;
    POINT pos{};
    ~Layer(){DeleteDC(dc);}
    void hide(){if(last!=-1)ShowWindow(hwnd,SW_HIDE);last=-1;}
    void show(Atlas& atlas,int id,double scale,double x,double y,int alpha=255){
        auto& b=atlas.get(id,scale);
        POINT p{LONG(std::round(x))+b.x,LONG(std::round(y))+b.y};
        if(last==id && zoom==scale && alpha==opacity){
            if(p.x!=pos.x||p.y!=pos.y)
                SetWindowPos(hwnd,nullptr,p.x,p.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        }else{
            auto old=SelectObject(dc,b.image);
            SIZE sz{b.width,b.height}; POINT src{};
            BLENDFUNCTION blend{AC_SRC_OVER,0,BYTE(alpha),AC_SRC_ALPHA};
            auto ok=UpdateLayeredWindow(hwnd,nullptr,&p,&sz,dc,&src,0,&blend,ULW_ALPHA);
            SelectObject(dc,old);
            check(ok!=FALSE);
            if(last==-1) ShowWindow(hwnd,SW_SHOWNOACTIVATE);
        }
        pos=p;last=id;zoom=scale;opacity=alpha;
    }
};
