// External PDH sampler: keep counter enumeration out of the measured process.
// Record the busiest GPU engine per PID, never sum utilization over engines.
#define NOMINMAX
#include "engine-counters.h"
int main(int argc,char** argv){
    try{
        require(argc==3);
        auto prefix=[](char* s){return L"pid_"+std::to_wstring(std::stoul(s))+L"_";};
        auto app=prefix(argv[1]),dwm=prefix(argv[2]);
        PDH_HQUERY q{};PDH_HCOUNTER engine{},mem{};
        require(!PdhOpenQueryW(nullptr,0,&q));
        require(!PdhAddEnglishCounterW(q,L"\\GPU Engine(*)\\Utilization Percentage",0,&engine));
        require(!PdhAddEnglishCounterW(q,L"\\GPU Process Memory(*)\\Dedicated Usage",0,&mem));
        Sleep(650);
        require(!PdhCollectQueryData(q));
        std::cout<<"sample,engineInstances,busiestPercent,dwmBusiestPercent,dedicatedMiB\n";
        for(int i=1;i<=8;i++){
            Sleep(1000);
            require(!PdhCollectQueryData(q));
            double own=0,comp=0,vram=0,ignored=0;
            auto count=read(engine,app,dwm,own,comp);
            read(mem,app,dwm,vram,ignored);
            std::cout<<i<<','<<count<<','<<own<<','<<comp<<','<<vram/1048576.<<std::endl;
        }
        PdhCloseQuery(q);
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
