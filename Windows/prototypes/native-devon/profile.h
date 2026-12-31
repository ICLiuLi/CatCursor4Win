#pragma once
#ifdef PET_STAGE_PROFILE
#include <chrono>
#include <fstream>
namespace petprofile {
enum Phase{Rig,Shadow,Field,Coat,Fill,Features,Yarn,Upload,Dispatch,Draw,Present,Position,End};
struct Stats{
    using Clock=std::chrono::steady_clock;
    Clock::time_point last{};
    double ms[End]{};
    unsigned calls[End]{};
    unsigned long long uploaded=0;
    void mark(int step){
        auto t=Clock::now();
        if(step!=End){ms[step]+=std::chrono::duration<double,std::milli>(t-last).count();++calls[step];}
        last=t;
    }
    ~Stats(){
        const char* names[]={"pose","shadow","contour","coat","fill","features","yarn","upload","dispatch","composite","present","position"};
        std::ofstream out("profile.csv");
        out<<"phase,calls,ms,usPerCall,textureBytes\n";
        for(int i=0;i<End;i++)out<<names[i]<<','<<calls[i]<<','<<ms[i]<<','<<(ms[i]*1000/std::max(1u,calls[i]))<<','<<(i==Upload?uploaded:0)<<'\n';
    }
};
inline Stats stats;
}
#define PET_MARK(step) petprofile::stats.mark(petprofile::step)
#else
#define PET_MARK(step) ((void)0)
#endif
