#pragma once
#include <wincodec.h>
#include <wrl/client.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
#ifdef CATCURSOR_RENDER_WORKER
#include <memory>
#include "live_frames.h"
#endif
using Microsoft::WRL::ComPtr;
struct Clip {int first, dirs, count;};
#include "clips.h"
struct Frame {int x,y,w,h,offset,length;};
static_assert(sizeof(Frame)==24);
inline void check(bool ok) { if(!ok) throw std::runtime_error("Windows operation failed"); }
inline void hr(HRESULT result) { check(SUCCEEDED(result)); }

#ifdef CATCURSOR_NATIVE_FULL
#ifdef CATCURSOR_EXPERIMENTAL_GPU
#include "full/direct.h"
#endif
#include "full/local-cache.h"
#endif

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
    uint64_t lastUse=0;
    HBITMAP image=nullptr;
#ifdef CATCURSOR_RENDER_WORKER
    std::shared_ptr<void> retained;
    float yaw=live2d::authoredYaw;
#endif
#ifdef CATCURSOR_NATIVE_FULL
    void* dibPixels=nullptr;
    int dibWidth=0,dibHeight=0;
#endif
    void setImage(HBITMAP next){
#ifdef CATCURSOR_RENDER_WORKER
        if(next)retained=std::shared_ptr<void>(next,[](void* object){DeleteObject(object);});
        else retained.reset();
#else
        if(image)DeleteObject(image);
#endif
        image=next;
    }
    size_t bytes()const{
        if(!image)return 0;
#ifdef CATCURSOR_NATIVE_FULL
        if(dibPixels)return size_t(dibWidth)*dibHeight*4;
#endif
        return size_t(width)*height*4;
    }
    void clear(){
        setImage(nullptr);id=-1;lastUse=0;
#ifdef CATCURSOR_NATIVE_FULL
        dibPixels=nullptr;
        dibWidth=dibHeight=0;
#endif
    }
    ~Bitmap(){clear();}
};

// All frames are embedded compressed. Only a bounded set of scaled, premultiplied
// DIBs is resident in the cache. No full-screen surface or graphics device.
class Atlas {
    // The second seated sway revisits 85 poses in order. Keep both modes large
    // enough for the cycle, while still limiting ordinary-mode bytes separately.
    static constexpr unsigned capacity=96;
    static constexpr size_t standardBytes=16*1024*1024, highPerformanceBytes=32*1024*1024;
    ComPtr<IWICImagingFactory> factory;
    const BYTE* bytes=nullptr;
    std::array<Bitmap,capacity> cache;
    size_t maxBytes=standardBytes,cacheBytes=0;
    uint64_t useClock=0;

    Bitmap& oldest(){
        return *std::min_element(cache.begin(),cache.begin()+capacity,[](const Bitmap& a,const Bitmap& b){
            return a.image && (!b.image || a.lastUse<b.lastUse);
        });
    }
    void evict(Bitmap& item){
#if defined(CATCURSOR_NATIVE_DEVON) || defined(CATCURSOR_NATIVE_FULL)
        if(turning==&item)turning=nullptr;
#endif
        cacheBytes-=item.bytes();
        item.clear();
    }
    Bitmap& reserve(int width,int height){
        const auto size=size_t(width)*height*4;
        while(cacheBytes>0 && cacheBytes+size>maxBytes)evict(oldest());
        const auto end=cache.begin()+capacity;
        const auto empty=std::find_if(cache.begin(),end,[](const Bitmap& item){return !item.image;});
        auto& item=empty==end?oldest():*empty;
        evict(item);
        item.x=item.y=0;
        item.width=width;item.height=height;
        item.lastUse=++useClock;
        return item;
    }
#ifdef CATCURSOR_RENDER_WORKER
    live2d::Worker worker;
#if defined(CATCURSOR_NATIVE_DEVON) || defined(CATCURSOR_NATIVE_FULL)
    // Consecutive turns almost never revisit an exact float angle. Retain one
    // sample while turning, then cache a full cycle when heading stabilizes.
    Bitmap* turning=nullptr;
#endif
#ifdef CATCURSOR_NATIVE_FULL
    struct TurnBuffer {
        std::shared_ptr<void> image;
        void* pixels=nullptr;
        int width=0,height=0;
    };
    TurnBuffer spareTurn;
#endif
    std::array<std::optional<live2d::Request>,2> rejected;
    std::array<std::optional<live2d::Request>,2> latest;
    std::array<bool,2> requested{};
    uint64_t liveHits=0,liveMisses=0,painted=0,retainedMoves=0,sameVisual=0;

    Bitmap& import(live2d::Image& image
#ifdef CATCURSOR_NATIVE_FULL
                   ,bool reuseTurn=false
#endif
    ){
        const auto r=image.rect;
        auto& b=reserve(r.width,r.height);
        void* pixels=nullptr;
#ifdef CATCURSOR_NATIVE_FULL
        if(reuseTurn && spareTurn.width>=r.width && spareTurn.height>=r.height &&
           cacheBytes<=maxBytes &&
           size_t(spareTurn.width)*spareTurn.height*4<=maxBytes-cacheBytes &&
           spareTurn.image.use_count()==1){
            pixels=spareTurn.pixels;
            b.retained=std::move(spareTurn.image);
            b.image=static_cast<HBITMAP>(b.retained.get());
            b.dibWidth=spareTurn.width;b.dibHeight=spareTurn.height;
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            ++diagnostics.dibReused;
#endif
        }
#endif
        if(!pixels){
            BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),r.width,-r.height,1,32,BI_RGB};
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            const auto start=localbake::Timings::Clock::now();
#endif
            b.setImage(CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0));
            check(b.image!=nullptr);
#ifdef CATCURSOR_NATIVE_FULL
            b.dibWidth=r.width;b.dibHeight=r.height;
#endif
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            localbake::Timings::record(diagnostics.dib,start);
#endif
        }
#ifdef CATCURSOR_NATIVE_FULL
        b.dibPixels=pixels;
#endif
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        const auto copyStart=localbake::Timings::Clock::now();
#endif
        cacheBytes+=b.bytes();
#ifdef CATCURSOR_NATIVE_FULL
        if(b.dibWidth!=r.width){
            const auto stride=size_t(r.width)*4;
            auto* dst=static_cast<unsigned char*>(pixels);
            for(int row=0;row<r.height;++row)
                std::memcpy(dst+size_t(row)*b.dibWidth*4,image.pixels.data()+size_t(row)*stride,stride);
        }else
#endif
        std::memcpy(pixels,image.pixels.data(),image.pixels.size());
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        localbake::Timings::record(diagnostics.copy,copyStart);
        diagnostics.copyBytes+=image.pixels.size();
#endif
#ifdef CATCURSOR_DESKTOP_PROBE
        markProbeFrame(pixels,r.width,image.request.yaw);
#endif
        b.id=image.request.frame;b.scale=image.request.scale/10000.;b.yaw=image.request.yaw;
        b.x=r.x;b.y=r.y;b.width=r.width;b.height=r.height;
        return b;
    }
#endif
public:
#ifdef CATCURSOR_NATIVE_FULL
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
    struct Diagnostics {
        localbake::Timings disk;
        std::vector<double> memoryHit,draw,dib,copy,detach;
        size_t copyBytes=0,diskHits=0,dibReused=0;
    } diagnostics;
#endif
    std::unique_ptr<localbake::Store> bake;
    bool enableBake(const std::wstring& folder){
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        if(bake){
            const auto start=localbake::Timings::Clock::now();
            diagnostics.diskHits+=bake->hits;
            bake.reset();
            localbake::Timings::record(diagnostics.detach,start);
        }
#else
        bake.reset();
#endif
        if(folder.empty())return true;
        try{
            bake=std::make_unique<localbake::Store>(folder
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
                ,&diagnostics.disk
#endif
            );
            return true;
        }
        catch(...){return false;}
    }
#ifdef CATCURSOR_EXPERIMENTAL_GPU
    std::unique_ptr<direct2dpet::Device> gpu;
    bool gpuFailed=false;
    bool enableGpu(bool enabled){
        gpuFailed=false;
        if(!enabled)gpu.reset();
        else if(!gpu){
            try{gpu=std::make_unique<direct2dpet::Device>();}
            catch(...){gpuFailed=true;return false;}
        }
        return true;
    }
    void direct(live2d::Request request,unsigned channel,int opacity){
        auto start=std::chrono::steady_clock::now();
        auto& r=worker.prepareDirect(request);
        gpu->render(channel,r,opacity,request.yaw);
        worker.submittedDirect(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now()-start).count());
    }
#endif
#endif
    void setHighPerformance(bool enabled){
        maxBytes=enabled?highPerformanceBytes:standardBytes;
        while(cacheBytes>maxBytes)evict(oldest());
    }
    void releaseFrames(){
#ifdef CATCURSOR_NATIVE_FULL
        spareTurn={};
#endif
#if defined(CATCURSOR_NATIVE_DEVON) || defined(CATCURSOR_NATIVE_FULL)
        turning=nullptr;
#endif
        for(auto& item:cache)evict(item);
#ifdef CATCURSOR_RENDER_WORKER
        for(unsigned channel=0;channel<requested.size();++channel)stopPending(channel);
        latest={};
#endif
    }
    void init(){
        hr(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
        auto res=FindResource(nullptr,MAKEINTRESOURCE(102),RT_RCDATA);
        check(res!=nullptr);
        bytes=static_cast<const BYTE*>(LockResource(LoadResource(nullptr,res)));
        check(bytes!=nullptr);
#ifdef CATCURSOR_RENDER_WORKER
        worker.init();
#endif
    }
    Bitmap& get(int id,double scale){
        for(unsigned i=0;i<capacity;++i){
            auto& b=cache[i];
            if(b.id==id && b.scale==scale){b.lastUse=++useClock;return b;}
        }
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
        const int x=scale==1?f.x:int(std::floor((f.x-1)*scale));
        const int y=scale==1?f.y:int(std::floor((f.y-1)*scale));
        const int width=scale==1?f.w:int(std::ceil((f.x+f.w+1)*scale))-x;
        const int height=scale==1?f.h:int(std::ceil((f.y+f.h+1)*scale))-y;
        auto& b=reserve(width,height);
        b.x=x;b.y=y;
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),b.width,-b.height,1,32,BI_RGB};
        void* pixels=nullptr;
        b.setImage(CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0));
        check(b.image!=nullptr);
        cacheBytes+=b.bytes();
        if(scale==1)hr(rgba->CopyPixels(nullptr,4*b.width,4*b.width*b.height,static_cast<BYTE*>(pixels)));
        else resizeOnGrid(*rgba.Get(),f,scale,b.x,b.y,b.width,b.height,static_cast<BYTE*>(pixels));
        b.id=id;b.scale=scale;
#ifdef CATCURSOR_RENDER_WORKER
        b.yaw=live2d::authoredYaw;
#endif
        return b;
    }
#ifdef CATCURSOR_RENDER_WORKER
    void notify(HWND target){worker.notify(target);}
    void stopPending(unsigned channel){
        if(requested[channel]){
            worker.discardPending(channel);
            requested[channel]=false;
        }
    }
    Bitmap* getLive(int id,double scale,float yaw,unsigned channel,int clip){
#if !defined(CATCURSOR_NATIVE_DEVON) && !defined(CATCURSOR_NATIVE_FULL)
        const auto& f=reinterpret_cast<const Frame*>(bytes)[id];
        if(f.length>0){stopPending(channel);return &get(id,scale);}
        auto results=worker.take();
        for(unsigned i=0;i<results.size();++i)if(results[i]){
            auto& image=*results[i];
            if(image.rect.bytes>0){import(image);latest[i]=image.request;rejected[i].reset();}
            else rejected[i]=image.request;
        }
#endif
        live2d::Request key{id,int(std::lround(scale*10000)),yaw,clip};
#ifdef CATCURSOR_NATIVE_FULL
        bool reusable=bake&&localbake::resolve(key);
        id=key.frame;
        yaw=key.yaw;
#endif
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        const auto lookupStart=localbake::Timings::Clock::now();
#endif
        for(unsigned i=0;i<capacity;++i){
            auto& b=cache[i];
            if(b.id==id&&b.scale==key.scale/10000.&&b.yaw==yaw){
                stopPending(channel);
                b.lastUse=++useClock;
#ifdef CATCURSOR_NATIVE_FULL
                if(yaw==live2d::authoredYaw&&channel==0)spareTurn={};
#endif
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
                localbake::Timings::record(diagnostics.memoryHit,lookupStart);
#endif
                ++liveHits;return &b;
            }
        }
        ++liveMisses;
#if defined(CATCURSOR_NATIVE_DEVON) || defined(CATCURSOR_NATIVE_FULL)
        const bool moving=yaw!=live2d::authoredYaw;
        const bool changed=moving&&(!turning||turning->yaw!=yaw)
#ifdef CATCURSOR_NATIVE_FULL
            &&!reusable
#endif
            ;
#ifdef CATCURSOR_NATIVE_FULL
        TurnBuffer displaced;
        if(changed&&turning)
            displaced={turning->retained,turning->dibPixels,turning->dibWidth,turning->dibHeight};
#endif
        if(changed&&turning)evict(*turning);
        if(!moving&&channel==0)turning=nullptr;
#ifdef CATCURSOR_NATIVE_FULL
        live2d::Image image;
        if(!reusable||!bake->load(key,image)){
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            const auto start=localbake::Timings::Clock::now();
#endif
            image=worker.draw(key);
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            localbake::Timings::record(diagnostics.draw,start);
#endif
            if(reusable)bake->enqueue(image);
        }
        auto& result=import(image,moving&&!reusable);
        if(moving&&!reusable){
            // Save only one retired surface. A Layer can still own it until
            // its next submission, so import requires exclusive ownership.
            spareTurn=std::move(displaced);
            turning=&result;
        }else if(!moving&&channel==0)spareTurn={};
#else
        auto image=worker.draw(key);
        auto& result=import(image);
        if(moving)turning=&result;
#endif
        return &result;
#else
        if(!rejected[channel]||*rejected[channel]!=key){worker.request(key,channel);requested[channel]=true;}
        // A cursor can change direction while a frame is being drawn. Present the latest
        // completed frame of this clip, even when a newer heading is already queued.
        if(latest[channel]&&latest[channel]->clip==clip&&latest[channel]->scale==key.scale){
            const auto& previous=*latest[channel];
            for(unsigned i=0;i<capacity;++i){
                auto& b=cache[i];
                if(b.id==previous.frame&&b.scale==previous.scale/10000.&&b.yaw==previous.yaw){
                    b.lastUse=++useClock;
                    return &b;
                }
            }
        }
        return nullptr;
#endif
    }
    void didPaint(){++painted;}
    void didRetain(){++retainedMoves;}
    void didReuseVisual(){++sameVisual;}
    void report(std::ostream& out){
        worker.report(out);
#ifdef CATCURSOR_NATIVE_FULL
        out<<" disk_cache_hits "<<(bake?bake->hits:0)<<" disk_cache_writes "<<(bake?bake->writes():0);
#endif
        out<<" render_cache_hits "<<liveHits<<" render_cache_misses "<<liveMisses
           <<" pixel_updates "<<painted<<" retained_frame_updates "<<retainedMoves
           <<" identical_visuals_reused "<<sameVisual<<" bitmap_cache_bytes "<<cacheBytes;
    }
#endif
};
struct Layer {
    HWND hwnd=nullptr;
    HDC dc=CreateCompatibleDC(nullptr);
    int last=-1,opacity=0;
    double zoom=0;
    POINT pos{};
#ifdef CATCURSOR_RENDER_WORKER
    std::shared_ptr<void> visibleImage;
    int imageX=0,imageY=0,imageWidth=0,imageHeight=0;
    float visibleYaw=live2d::authoredYaw;
#endif
#ifdef CATCURSOR_EXPERIMENTAL_GPU
    HWND directWindow=nullptr;
    UINT surfaceWidth=0,surfaceHeight=0;
#endif
    ~Layer(){DeleteDC(dc);}
    void hide(){
#ifdef CATCURSOR_EXPERIMENTAL_GPU
        if(directWindow){ShowWindow(directWindow,SW_HIDE);directWindow=nullptr;}
#endif
        if(last!=-1)ShowWindow(hwnd,SW_HIDE);
        last=-1;
#ifdef CATCURSOR_RENDER_WORKER
        visibleImage.reset();
#endif
    }
    void show(Atlas& atlas,int id,double scale,double x,double y,int alpha=255
#ifdef CATCURSOR_RENDER_WORKER
              ,float yaw=live2d::authoredYaw,unsigned channel=0,int clip=0
#endif
    ){
#ifdef CATCURSOR_RENDER_WORKER
#ifdef CATCURSOR_EXPERIMENTAL_GPU
        if(atlas.gpu){
            try{
                auto& surface=atlas.gpu->views[channel];
                const bool changed=!directWindow||last!=id||visibleYaw!=yaw||alpha!=opacity||scale!=zoom;
                if(changed){
                    atlas.direct({id,int(std::lround(scale*10000)),yaw,clip},channel,alpha);
                    atlas.didPaint();
                }else atlas.didReuseVisual();
                POINT p{LONG(std::round(x))+surface.x,LONG(std::round(y))+surface.y};
                const bool resize=!directWindow||surfaceWidth!=surface.w||surfaceHeight!=surface.h;
                if(changed||resize||p.x!=pos.x||p.y!=pos.y){
                    PET_MARK(End);
                    atlas.gpu->place(surface,p,!directWindow);
                    surfaceWidth=surface.w;surfaceHeight=surface.h;
                    PET_MARK(Position);
                    if(!changed)atlas.didRetain();
                }
                directWindow=surface.hwnd;
                last=id;zoom=scale;visibleYaw=yaw;opacity=alpha;pos=p;
                return;
            }catch(...){atlas.gpu.reset();atlas.gpuFailed=true;}
        }
        if(directWindow){directWindow=nullptr;last=-1;visibleImage.reset();}
#endif
        const bool same=last==id && visibleImage && visibleYaw==yaw &&
            std::lround(zoom*10000)==std::lround(scale*10000);
        Bitmap* ready=nullptr;
        if(same){atlas.stopPending(channel);atlas.didReuseVisual();}
        else ready=atlas.getLive(id,scale,yaw,channel,clip);
#if defined(CATCURSOR_DESKTOP_PROBE) && defined(CATCURSOR_NATIVE_FULL)
        if(ready&&atlas.bake){
            // The probe encodes the requested time, even on a cached heading.
            DIBSECTION section{};
            check(GetObjectW(ready->image,sizeof section,&section)==sizeof section);
            markProbeFrame(section.dsBm.bmBits,ready->width,yaw);
        }
#endif
        const bool newImage=ready&&(
#if defined(CATCURSOR_DESKTOP_PROBE) && defined(CATCURSOR_NATIVE_FULL)
            atlas.bake||
#endif
            last==-1||visibleImage!=ready->retained||visibleYaw!=ready->yaw);
        if(newImage){
            visibleImage=ready->retained;visibleYaw=ready->yaw;
#if defined(CATCURSOR_DESKTOP_PROBE) && defined(CATCURSOR_NATIVE_FULL)
            visibleYaw=yaw;
#endif
            imageX=ready->x;imageY=ready->y;imageWidth=ready->width;imageHeight=ready->height;
        }
        if(!visibleImage||(last==-1&&!ready))return;
        POINT p{LONG(std::round(x))+imageX,LONG(std::round(y))+imageY};
        if(newImage||alpha!=opacity){
            auto old=SelectObject(dc,visibleImage.get());
            SIZE sz{imageWidth,imageHeight};POINT src{};
            BLENDFUNCTION blend{AC_SRC_OVER,0,BYTE(alpha),AC_SRC_ALPHA};
            const auto ok=UpdateLayeredWindow(hwnd,nullptr,&p,&sz,dc,&src,0,&blend,ULW_ALPHA);
            SelectObject(dc,old);check(ok!=FALSE);atlas.didPaint();
            if(last==-1)ShowWindow(hwnd,SW_SHOWNOACTIVATE);
        }else if(p.x!=pos.x||p.y!=pos.y){
            SetWindowPos(hwnd,nullptr,p.x,p.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            atlas.didRetain();
        }
        if(ready){last=ready->id;zoom=ready->scale;}
        pos=p;opacity=alpha;
#else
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
#endif
    }
};
