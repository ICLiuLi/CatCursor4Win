// Poll package power and NVIDIA board power outside the app process. Both
// counters cover all workloads on the system, including the desktop compositor.
#define NOMINMAX
#include "engine-counters.h"
#include <windows.h>
#include <pdh.h>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string>
using Clock=std::chrono::steady_clock;
static void expect(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
static unsigned long long cpuTicks(HANDLE process){
    FILETIME created{},exited{},kernel{},user{};
    expect(GetProcessTimes(process,&created,&exited,&kernel,&user),"DWM CPU times");
    auto ticks=[](FILETIME t){return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
    return ticks(kernel)+ticks(user);
}
int main(int argc,char** argv){
    try{
        expect(argc==3,"Expected mode and desktop compositor PID");
        DWORD pid=std::stoul(argv[2]);
        HANDLE dwm=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        expect(dwm,"DWM process");
        auto prefix=[](DWORD id){return L"pid_"+std::to_wstring(id)+L"_";};
        const std::string mode=argv[1];
        expect(mode=="idle"||mode=="60"||mode=="120"||mode=="low30"||mode=="low60","Invalid mode");
        auto lib=LoadLibraryExW(L"nvml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        expect(lib,"Missing NVML");
        auto init=reinterpret_cast<int(*)()>(GetProcAddress(lib,"nvmlInit_v2"));
        auto get=reinterpret_cast<int(*)(unsigned,void**)>(GetProcAddress(lib,"nvmlDeviceGetHandleByIndex_v2"));
        auto watts=reinterpret_cast<int(*)(void*,unsigned*)>(GetProcAddress(lib,"nvmlDeviceGetPowerUsage"));
        auto done=reinterpret_cast<int(*)()>(GetProcAddress(lib,"nvmlShutdown"));
        void* card=nullptr;
        expect(init&&get&&watts&&done&&!init()&&!get(0,&card),"NVML device");
        PDH_HQUERY query{};PDH_HCOUNTER pkg{};
        expect(!PdhOpenQueryW(nullptr,0,&query),"PDH query");
        expect(!PdhAddEnglishCounterW(query,L"\\Energy Meter(RAPL_Package0_PKG)\\Power",0,&pkg),"RAPL counter");
        PDH_HCOUNTER engines{};
        expect(!PdhAddEnglishCounterW(query,L"\\GPU Engine(*)\\Utilization Percentage",0,&engines),"GPU engine counter");
        expect(!PdhCollectQueryData(query),"RAPL warmup");
        PROCESS_INFORMATION child{};STARTUPINFOW startup{};startup.cb=sizeof startup;
        startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;
        auto previous=cpuTicks(dwm);
        auto t=Clock::now(),last=t;
        if(mode!="idle"){
            std::wstring cmd=L"CatCursor.exe --benchmark "+std::wstring(mode.begin(),mode.end());
            expect(CreateProcessW(L".\\CatCursor.exe",cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&child),"Launch benchmark");
            CloseHandle(child.hThread);
        }
        puts("seconds,packageW,boardW,dwmCorePercent,dwmEnginePercent,appEnginePercent,appEngineInstances");
        for(int sample=1;sample<=10;sample++){
            auto target=t+std::chrono::seconds(sample);
            auto wait=std::chrono::duration_cast<std::chrono::milliseconds>(target-Clock::now()).count();
            if(wait>0)Sleep(DWORD(wait));
            PDH_FMT_COUNTERVALUE value{};unsigned gpu=0;
            expect(!PdhCollectQueryData(query)&&!PdhGetFormattedCounterValue(pkg,PDH_FMT_DOUBLE|PDH_FMT_NOCAP100,nullptr,&value)
                &&value.CStatus<=1&&value.doubleValue>0,"RAPL power sample");
            expect(!watts(card,&gpu),"GPU sample");
            auto now=Clock::now();
            auto current=cpuTicks(dwm);
            double cpu=(current-previous)*.00001/std::chrono::duration<double>(now-last).count();
            last=now;previous=current;
            double app=0,compositor=0;
            int count=read(engines,child.dwProcessId?prefix(child.dwProcessId):L"none",prefix(pid),app,compositor);
            printf("%.4f,%.5f,%.3f,%.5f,%.5f,%.5f,%d\n",std::chrono::duration<double>(now-t).count(),value.doubleValue/1000.,gpu/1000.,cpu,compositor,app,count);
            fflush(stdout);
        }
        if(child.hProcess){
            DWORD exit=1;
            expect(WaitForSingleObject(child.hProcess,25000)==WAIT_OBJECT_0&&GetExitCodeProcess(child.hProcess,&exit)&&!exit,"Benchmark failed");
            CloseHandle(child.hProcess);
        }
        CloseHandle(dwm);PdhCloseQuery(query);done();FreeLibrary(lib);return 0;
    }catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}
}
