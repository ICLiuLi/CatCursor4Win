// Visible Windows fixture. Stamp the *actual* DIB at import, then decode that
// stamp on the primary output. Never save a desktop surface or read other outputs.
#define CATCURSOR_DESKTOP_PROBE
static void markProbeFrame(void*,int,float);
#include "main.cpp"
#include <dwmapi.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <exception>
#include <iostream>
#include <map>
#include <sstream>
#include <iomanip>
#include <string_view>

using Tick=long long;
static Tick stamp(){LARGE_INTEGER n;QueryPerformanceCounter(&n);return n.QuadPart;}
static double rate(){LARGE_INTEGER f;QueryPerformanceFrequency(&f);return double(f.QuadPart);}
static double ms(Tick ticks){static const double factor=1000/rate();return ticks*factor;}
static void ensure(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static void dx(HRESULT r,const char* stage){
    if(FAILED(r)){std::cerr<<stage<<" HRESULT "<<std::hex<<unsigned(r)<<std::dec<<"\n";throw std::runtime_error(stage);}
}
static unsigned key(float yaw){return unsigned(std::lround((3.15+yaw)*1000));}
static unsigned code(unsigned id){return 0xd4000000u|((id^0x129b)<<13)|id;}
static void markProbeFrame(void* dst,int width,float yaw){
    ensure(width>=32,"DIB too small for stamp");
    const auto bits=code(key(yaw));
    auto row=static_cast<unsigned*>(dst);
    for(int i=0;i<32;i++)row[i]=(bits>>(31-i))&1?0xffffffffu:0xff000000u;
}

struct Observer {
    static constexpr int w=224,h=192;
    int x=0,y=0;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> desktop;
    ComPtr<ID3D11Texture2D> crop;
    std::map<unsigned,Tick> firstSeen;
    unsigned merged=0;
    std::exception_ptr failure;
    std::jthread thread;
    Observer(){
        ComPtr<IDXGIFactory1> factory;
        dx(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"DXGI factory");
        ComPtr<IDXGIAdapter1> adapter;
        ComPtr<IDXGIOutput1> output;
        for(UINT i=0;!output;i++){
            auto rc=factory->EnumAdapters1(i,adapter.ReleaseAndGetAddressOf());
            ensure(rc!=DXGI_ERROR_NOT_FOUND,"No primary desktop adapter");
            dx(rc,"Adapter");
            for(UINT j=0;;j++){
                ComPtr<IDXGIOutput> target;
                auto result=adapter->EnumOutputs(j,&target);
                if(result==DXGI_ERROR_NOT_FOUND)break;
                dx(result,"Output");
                DXGI_OUTPUT_DESC info{};
                dx(target->GetDesc(&info),"Output description");
                if(!info.AttachedToDesktop||info.DesktopCoordinates.left||info.DesktopCoordinates.top)continue;
                ensure(info.Rotation==DXGI_MODE_ROTATION_IDENTITY,"Desktop test needs an unrotated primary output");
                x=info.DesktopCoordinates.right-w-50;y=80;
                ensure(x>=0&&y+h<info.DesktopCoordinates.bottom,"Display too small");
                dx(target.As(&output),"Output interface");break;
            }
        }
        dx(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,
            D3D11_SDK_VERSION,&device,nullptr,&context),"Desktop device");
        dx(output->DuplicateOutput(device.Get(),&desktop),"Desktop duplication");
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=w;desc.Height=h;desc.SampleDesc.Count=desc.MipLevels=desc.ArraySize=1;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        dx(device->CreateTexture2D(&desc,nullptr,&crop),"Marker staging");
    }
    void start(){
        thread=std::jthread([this](std::stop_token stop){
            try{
                while(!stop.stop_requested()){
                    DXGI_OUTDUPL_FRAME_INFO frame{};
                    ComPtr<IDXGIResource> resource;
                    auto result=desktop->AcquireNextFrame(12,&frame,&resource);
                    if(result==DXGI_ERROR_WAIT_TIMEOUT)continue;
                    dx(result,"Acquire desktop");
                    if(frame.LastPresentTime.QuadPart){
                        if(frame.AccumulatedFrames>1)merged+=frame.AccumulatedFrames-1;
                        ComPtr<ID3D11Texture2D> texture;
                        dx(resource.As(&texture),"Desktop texture");
                        D3D11_BOX box{UINT(x),UINT(y),0,UINT(x+w),UINT(y+h),1};
                        context->CopySubresourceRegion(crop.Get(),0,0,0,0,texture.Get(),0,&box);
                        D3D11_MAPPED_SUBRESOURCE mapped{};
                        dx(context->Map(crop.Get(),0,D3D11_MAP_READ,0,&mapped),"Read marker");
                        for(int row=0;row<h;row++){
                            auto pixels=static_cast<const unsigned char*>(mapped.pData)+row*mapped.RowPitch;
                            unsigned bits=0;
                            for(int col=0;col<w;col++){
                                bits=(bits<<1)|(pixels[col*4+1]>100);
                                const unsigned id=bits&8191;
                                if(col>=31&&bits==code(id))firstSeen.try_emplace(id,frame.LastPresentTime.QuadPart);
                            }
                        }
                        context->Unmap(crop.Get(),0);
                    }
                    dx(desktop->ReleaseFrame(),"Release desktop");
                }
            }catch(...){failure=std::current_exception();}
        });
    }
    void stop(){
        thread.request_stop();thread.join();
        if(failure)std::rethrow_exception(failure);
    }
};

using Stats=std::map<std::string,double>;
static Stats readStats(Atlas& atlas){
    std::ostringstream text;text.precision(16);atlas.report(text);
    std::istringstream input(text.str());
    Stats out;std::string name;double v;
    while(input>>name>>v)out[name]=v;
    return out;
}
static double p95(std::vector<double> samples){
    ensure(!samples.empty(),"No latency samples");
    std::sort(samples.begin(),samples.end());
    return samples[std::ceil(.95*samples.size())-1];
}
static void trial(int hz,std::string_view mode,int repeat,std::ofstream& frames,Clip run=devon_run){
#ifdef CATCURSOR_NATIVE_FULL
    const bool gpu=mode.starts_with("gpu-"),native=!gpu;
#else
    const bool gpu=mode=="gpu",native=mode=="native";
#endif
    ensure(SetEnvironmentVariableW(L"MEOWSE_DEVON_BACKEND",native?L"native":L"gpu"),"Set material");
    ensure(SetEnvironmentVariableW(L"MEOWSE_DEVON_CPU",mode=="cpu"?L"1":L"0"),"Set renderer");
    Atlas atlas;atlas.init();atlas.setHighPerformance(hz==120);
#ifdef CATCURSOR_NATIVE_FULL
#ifdef CATCURSOR_EXPERIMENTAL_GPU
    ensure(atlas.enableGpu(gpu),"D3D11 setup failed");
#else
    ensure(!gpu,"GPU experiment disabled");
#endif
    if(mode.starts_with("low-"))
        ensure(atlas.enableBake(L"desktop-cache"),"Cannot open test cache");
#endif
    Observer observe;
    Layer layer;
    layer.hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TRANSPARENT,
        L"STATIC",L"Meowse desktop trial",WS_POPUP,observe.x,observe.y,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(layer.hwnd!=nullptr);
    live2d::Handle timer(CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS));
    check(bool(timer));
    const int count=hz*3;
    auto yawAt=[&](int i){return float(-2.8+5.6*i/count);};
    auto show=[&](int i){
        MSG msg;
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        const double phase=i*2.4/hz;
        float yaw=yawAt(i);
        const int id=Pet::frame(run,yaw,phase-std::floor(phase));
        layer.show(atlas,id,.39,observe.x+112+35*std::sin(i*9./hz),observe.y+120+12*std::cos(i*6./hz),255,yaw,0,run.first);
    };
    const double deadline=now()+10;
    for(int i=-10;i<=0;i++){
        do{
            show(i);
            if(layer.visibleYaw==yawAt(i))break;
            ensure(now()<deadline,"Warmup timeout");Sleep(1);
        }while(true);
        if(i==-10&&gpu&&!readStats(atlas).at("render_gpu_frames")){
            // Use unique headings outside the measured arc. Repeating a short
            // warmup can hit every software frame without asking the device again.
            for(int n=0;!readStats(atlas).at("render_gpu_frames");++n){
                ensure(now()<deadline,"D3D11 startup failed");
                const float angle=-3.13f+n*.00009f;
                layer.show(atlas,run.first,.39,observe.x+112,observe.y+120,255,angle,0,run.first);
                Sleep(5);
            }
            layer.hide();atlas.releaseFrames();
        }
    }
#ifdef CATCURSOR_EXPERIMENTAL_GPU
    if(gpu){
        ensure(layer.directWindow&&IsWindowVisible(layer.directWindow),"No direct surface");
        POINT middle{observe.x+112,observe.y+120};
        ensure(WindowFromPoint(middle)!=layer.directWindow,"Direct surface blocks mouse input");
    }
#endif
    observe.start();
    DWM_TIMING_INFO dwm{};dwm.cbSize=sizeof(dwm);
    dx(DwmFlush(),"Warmup DWM flush");
    dx(DwmGetCompositionTimingInfo(nullptr,&dwm),"Desktop timing");
    const auto before=readStats(atlas);
    const Tick interval=Tick(std::ceil(rate()/hz));
    std::map<unsigned,Tick> request,submit;
    const auto start=stamp();
    Tick previous=start;
    for(int i=1;i<=count;i++){
        LARGE_INTEGER due;
        due.QuadPart=-std::max(1LL,Tick(std::ceil(ms(previous+interval-stamp())*10000)));
        check(SetWaitableTimer(timer.get(),&due,0,nullptr,nullptr,FALSE));
        check(WaitForSingleObject(timer.get(),2000)==WAIT_OBJECT_0);
        previous=stamp();
        request.emplace(key(yawAt(i)),previous);
        const auto old=layer.visibleYaw;
        show(i);
        if(layer.visibleYaw!=old)submit.emplace(key(layer.visibleYaw),stamp());
    }
    const auto end=stamp();
    const auto after=readStats(atlas);
    dx(DwmFlush(),"Final DWM flush");Sleep(80);
    observe.stop();layer.hide();DestroyWindow(layer.hwnd);
    auto diff=[&](const char* k){return after.at(k)-before.at(k);};
    ensure(diff("pixel_updates")==double(submit.size()),"Submission accounting mismatch");
    ensure(diff("render_gpu_frames")== (gpu?diff("render_completed"):0),"GPU selection mismatch");
    ensure(diff("render_native_frames")== (native?diff("render_completed"):0),"Native selection mismatch");
    std::vector<double> total,submissions,gaps;
    Tick last=0;
    for(auto [id,tick]:request){
        auto sent=submit.find(id);auto seen=observe.firstSeen.find(id);
        frames<<mode<<','<<hz<<','<<repeat<<','<<id<<','<<ms(tick-start)<<',';
        if(sent!=submit.end()){
            submissions.push_back(ms(sent->second-tick));
            frames<<ms(sent->second-start);
        }
        frames<<',';
        if(seen!=observe.firstSeen.end()&&sent!=submit.end()){
            const auto desktop=seen->second;
            ensure(desktop>=tick&&desktop>last,"Invalid desktop time");
            total.push_back(ms(desktop-tick));
            if(last)gaps.push_back(ms(desktop-last));
            last=desktop;frames<<ms(desktop-start);
        }
        frames<<'\n';
    }
    ensure(total.size()>10,"Too few markers on composed desktop");
    const double seconds=ms(end-start)/1000.;
    std::cout<<mode<<','<<hz<<','<<repeat<<','<<seconds<<','<<count<<','<<submit.size()<<','
        <<total.size()<<','<<p95(submissions)<<','<<p95(total)<<','<<p95(gaps)<<','
        <<(diff("render_completed")?diff("render_total_ms")/diff("render_completed"):0)<<','<<diff("render_worker_cpu_ms")<<','
        <<after.at("render_worker_private_bytes")<<','<<diff("render_completed")<<','<<diff("render_gpu_frames")<<','
        <<observe.merged<<','<<double(dwm.rateRefresh.uiNumerator)/dwm.rateRefresh.uiDenominator<<','
        <<diff("render_native_frames")<<std::endl;
}
int main(int argc,char** argv){
    try{
        ensure(argc==2||argc==3,"Provide raw frame CSV filename and optional --native");
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
        std::ofstream frames(argv[1]);ensure(bool(frames),"Open raw frame file");
        frames<<"mode,hz,repeat,marker,requestedMs,submittedMs,desktopMs\n"<<std::setprecision(10);
        std::cout<<"mode,hz,repeat,seconds,ticks,submissions,desktop,submitP95Ms,desktopP95Ms,gapP95Ms,renderMeanMs,workerCpuMs,workerPrivateBytes,completed,gpuFrames,merged,refreshHz,nativeFrames\n"<<std::setprecision(10);
#ifdef CATCURSOR_NATIVE_FULL
#ifdef CATCURSOR_EXPERIMENTAL_GPU
        if(argc==3&&std::string_view(argv[2])=="--compare120"){
            constexpr Clip runs[]={black_run,orange_run,silver_run,devon_run,longhair_run};
            for(int repeat:{1,2})for(int i=0;i<5;i++){
                int index=repeat==1?i:4-i;
                for(int j=0;j<2;j++){
                    bool hardware=(repeat+i+j)%2==0;
                    auto label=std::string(hardware?"gpu-":"cpu-")+coatOptions[index].key;
                    trial(120,label,repeat,frames,runs[index]);
                }
            }
            CoUninitialize();return 0;
        }
#endif
        if(argc==3&&std::string_view(argv[2])=="--modes"){
            constexpr Clip runs[]={black_run,orange_run,silver_run,devon_run,longhair_run};
            // Warm the exact bearing/phase set for each low-power trajectory.
            {
                Atlas warm;warm.init();ensure(warm.enableBake(L"desktop-cache"),"Cache warmup");
                for(auto run:runs)for(int hz:{30,60}){
                    for(int i=1;i<=3*hz;i++){
                        float a=float(-2.8+5.6*i/(3*hz));
                        double p=i*2.4/hz;
                        auto frame=Pet::frame(run,a,p-std::floor(p));
                        live2d::Request r{frame,3900,a,run.first};
                        if(localbake::resolve(r))warm.getLive(frame,.39,a,0,run.first);
                    }
                }
            }
            for(int repeat:{1,2})for(int j=0;j<4;j++){
                int k=repeat==1?j:3-j;
                const int rates[]={30,60,60,120};
                for(int i=0;i<5;i++){
                    int index=repeat==1?i:4-i;
                    auto label=std::string(k<2?"low-":k==2?"normal-":"high-")+coatOptions[index].key;
                    trial(rates[k],label,repeat,frames,runs[index]);
                }
            }
            CoUninitialize();return 0;
        }
        if(argc==3&&std::string_view(argv[2])=="--quick"){
            trial(120,"devon",1,frames);CoUninitialize();return 0;
        }
#endif
        for(int repeat:{1,2})for(int hz:{120,60}){
#ifdef CATCURSOR_NATIVE_FULL
            constexpr Clip runs[]={black_run,orange_run,silver_run,devon_run,longhair_run};
            for(int i=0;i<5;i++){
                int index=repeat==1?i:4-i;
                trial(hz,coatOptions[index].key,repeat,frames,runs[index]);
            }
#elif defined(CATCURSOR_NATIVE_DEVON)
            trial(hz,"native",repeat,frames);
#else
            trial(hz,repeat==1?"cpu":"gpu",repeat,frames);
            if(argc==3&&std::string_view(argv[2])=="--native")trial(hz,"native",repeat,frames);
            trial(hz,repeat==1?"gpu":"cpu",repeat,frames);
#endif
        }
        CoUninitialize();return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
