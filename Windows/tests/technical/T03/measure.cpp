#include "main.cpp"
#include <iostream>
#include <iomanip>
#include <string_view>
#define check(expr) do{if(!(expr))throw std::runtime_error("Failed: " #expr);}while(false)

using Clock=localbake::Timings::Clock;
using D=Atlas::Diagnostics;
namespace fs=std::filesystem;

class Findings{
    std::ofstream raw{"samples.csv"};
    std::ofstream summary{"summary.csv"};
public:
    Findings(){
        check(bool(raw)&&bool(summary));
        raw<<"case,metric,sample,us\n"<<std::setprecision(9);
        summary<<"case,metric,samples,p50Us,p95Us,maxUs\n"<<std::setprecision(9);
        std::cout<<"case,requests,memoryHits,diskHits,indexMisses,lockBusy,failedReads,redraws,enqueued,compressed,"
                   "queuedDuplicates,indexedDuplicates,written,queuePeak,queueBytesPeak,dibAllocations,dibReused,"
                   "copyBytes,gdiBefore,gdiPeak,gdiAfter\n";
    }
    void record(std::string_view label,const D& d,size_t requests,DWORD initial,DWORD peak,DWORD end,
                const std::vector<double>& foreground={}){
        const auto& s=d.disk;
        std::cout<<label<<','<<requests<<','<<d.memoryHit.size()<<','<<d.diskHits<<','<<s.indexMisses<<','<<s.busy<<','
                 <<s.failedReads<<','<<d.draw.size()<<','<<s.enqueued<<','<<s.compress.size()<<','
                 <<s.queuedDuplicates<<','<<s.indexedDuplicates<<','<<s.write.size()<<','<<s.queuePeak<<','
                 <<s.queueBytesPeak<<','<<d.dib.size()<<','<<d.dibReused<<','<<d.copyBytes<<','
                 <<initial<<','<<peak<<','<<end<<'\n';
        const std::pair<const char*,const std::vector<double>*> series[]{
            {"foreground",&foreground},{"memory_lookup",&d.memoryHit},{"disk_read",&s.read},
            {"checksum",&s.checksum},{"decompress",&s.decode},{"compress",&s.compress},{"write",&s.write},
            {"redraw",&d.draw},{"dib_allocate",&d.dib},{"dib_copy",&d.copy},{"detach",&d.detach}};
        for(auto [name,samples]:series){
            if(samples->empty())continue;
            for(size_t i=0;i<samples->size();++i)raw<<label<<','<<name<<','<<i+1<<','<<(*samples)[i]<<'\n';
            auto sorted=*samples;std::sort(sorted.begin(),sorted.end());
            const auto q=[&](double ratio){return sorted[size_t(std::ceil(sorted.size()*ratio))-1];};
            summary<<label<<','<<name<<','<<sorted.size()<<','<<q(.5)<<','<<q(.95)<<','<<sorted.back()<<'\n';
        }
    }
};

static DWORD gdi(){return GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);}

static constexpr Clip runs[]{black_run,orange_run,silver_run,devon_run,longhair_run};
static void replay(Findings& out,int hz,int repetition,bool warm,const fs::path& folder){
    const auto label="low"+std::to_string(hz)+"-"+(warm?"reopen":"new")+"-"+std::to_string(repetition);
    Atlas atlas;atlas.init();
    const DWORD before=gdi();
    DWORD peak=before;
    check(atlas.enableBake(folder.wstring()));
    // Give index construction a fixed warmup before both workloads.
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    std::vector<double> foreground;
    foreground.reserve(std::size(runs)*hz*3);
    const auto interval=std::chrono::microseconds(1000000/hz);
    live2d::Handle timer(CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS));
    check(bool(timer));
    for(auto run:runs){
        auto next=Clock::now();
        for(int i=1;i<=hz*3;++i){
            next+=interval;
            const auto delay=std::chrono::duration_cast<std::chrono::nanoseconds>(next-Clock::now()).count()/100;
            LARGE_INTEGER due{};due.QuadPart=-std::max<int64_t>(1,delay);
            check(SetWaitableTimer(timer.get(),&due,0,nullptr,nullptr,FALSE));
            check(WaitForSingleObject(timer.get(),2000)==WAIT_OBJECT_0);
            const float yaw=float(-2.8+5.6*i/(hz*3));
            const double phase=i*2.4/hz;
            const auto start=Clock::now();
            check(atlas.getLive(Pet::frame(run,yaw,phase-std::floor(phase)),.39,yaw,0,run.first));
            localbake::Timings::record(foreground,start);
            peak=std::max(peak,gdi());
        }
    }
    check(atlas.enableBake(L""));
    atlas.releaseFrames();
    check(gdi()==before);
    out.record(label,atlas.diagnostics,foreground.size(),before,peak,gdi(),foreground);
}

static void burst(Findings& out){
    Atlas atlas;atlas.init();
    auto& d=atlas.diagnostics;
    const DWORD before=gdi();
    check(atlas.enableBake(L"burst-cache"));
    live2d::Worker worker;worker.init();
    const auto item=worker.draw({devon_sit.first,3900,live2d::authoredYaw,devon_sit.first});
    for(int i=0;i<256;++i)atlas.bake->enqueue(item);
    check(atlas.enableBake(L""));
    check(d.disk.write.size()==1&&d.disk.compress.size()==1);
    check(d.disk.queuedDuplicates+d.disk.indexedDuplicates==255);
    out.record("same_key_queue_burst",d,256,before,before,gdi());
}
static void switchModes(Findings& out){
    App app;app.benchmark=true;
    app.pet.atlas.init();
    auto& atlas=app.pet.atlas;
    using Mode=App::Mode;
    const DWORD before=gdi();
    DWORD peak=before;
    std::vector<double> timings;
    auto switchTo=[&](Mode mode){
        const auto start=Clock::now();
        app.switchMode(mode);
        localbake::Timings::record(timings,start);
        check(app.mode==mode);
    };
    size_t requests=0;
    for(int round=0;round<6;++round){
        const auto first=round%2?Mode::Low30:Mode::Low60;
        switchTo(first);
        auto* store=atlas.bake.get();
        check(store);
        auto draw=[&]{
            ++requests;
            auto* bitmap=atlas.getLive(devon_sit.first+round,.39,live2d::authoredYaw,0,devon_sit.first);
            check(bitmap);
            peak=std::max(peak,gdi());
            return bitmap->retained;
        };
        {
            auto retained=draw();
            switchTo(first==Mode::Low30?Mode::Low60:Mode::Low30);
            check(atlas.bake.get()==store&&draw()==retained);
        }
        switchTo(round%2?Mode::Normal:Mode::High);
        check(!atlas.bake&&gdi()==before);
    }
    out.record("switch_modes",atlas.diagnostics,requests,before,peak,gdi(),timings);
}
static void bitmaps(Findings& out){
    Atlas atlas;atlas.init();
    live2d::Worker reference;reference.init();
    auto& d=atlas.diagnostics;
    Layer layer;
    layer.hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
        L"STATIC",L"Bitmap lifetime probe",WS_POPUP,-2000,-2000,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(layer.hwnd);
    const DWORD before=gdi();
    DWORD peak=before;
    const auto close=[&]{
        layer.hide();atlas.releaseFrames();
        peak=std::max(peak,gdi());
        check(gdi()==before);
    };
    size_t requests=0;
    for(int cycle=0;cycle<3;++cycle){
        atlas.setHighPerformance(cycle==1);
        for(int b=0;b<5;++b){
            const auto run=runs[b];
            for(int i=0;i<60;++i){
                const float yaw=-2.8f+i*.091f;
                const double scale=i<30?.39:.78;
                const int id=Pet::frame(run,yaw,(i%20)/20.);
                layer.show(atlas,id,scale,-2000+i,-2000,i%3?255:144,yaw,0,run.first);
                const auto expected=reference.draw({id,int(std::lround(scale*10000)),yaw,run.first});
                DIBSECTION actual{};
                check(GetObjectW(layer.visibleImage.get(),sizeof actual,&actual)==sizeof actual);
                check(layer.imageX==expected.rect.x&&layer.imageY==expected.rect.y&&
                      layer.imageWidth==expected.rect.width&&layer.imageHeight==expected.rect.height);
                const auto* bits=static_cast<const unsigned char*>(actual.dsBm.bmBits);
                const size_t rowBytes=size_t(expected.rect.width)*4;
                for(int row=0;row<expected.rect.height;++row)
                    check(std::memcmp(bits+size_t(row)*actual.dsBm.bmWidthBytes,
                        expected.pixels.data()+size_t(row)*rowBytes,rowBytes)==0);
                peak=std::max(peak,gdi());
                ++requests;
            }
            close();
            // The same fixed frame stays cached through opacity changes.
            const auto allocations=d.dib.size();
            for(int alpha:{255,144,84,255}){
                layer.show(atlas,run.first,.39,-2000,-2000,alpha,live2d::authoredYaw,0,run.first);
                ++requests;
            }
            check(d.dib.size()==allocations+1);
            close();
        }
    }
    check(d.dibReused>0&&d.dib.size()+d.dibReused==d.draw.size());
    out.record("dib_turn_scale_opacity_pause_switch",d,requests,before,peak,gdi());
    DestroyWindow(layer.hwnd);
}
int main(int argc,char** argv){
    try{
        hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
        Findings out;
        if(argc==2&&std::string_view(argv[1])=="--bitmaps"){
            bitmaps(out);
        }else if(argc==2&&std::string_view(argv[1])=="--modes"){
            switchModes(out);burst(out);
        }else{
            check(argc==1);
            for(int n=1;n<=3;++n){
                for(int hz:{n%2?30:60,n%2?60:30}){
                    const fs::path folder="trajectory-"+std::to_string(hz)+"-"+std::to_string(n);
                    check(!fs::exists(folder));
                    replay(out,hz,n,false,folder);
                    replay(out,hz,n,true,folder);
                }
            }
            switchModes(out);burst(out);bitmaps(out);
        }
        CoUninitialize();
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
