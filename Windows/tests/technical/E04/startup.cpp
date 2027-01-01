#include "main.cpp"
#include <iostream>

// Benchmark initialization creates only its own blank overlay windows. Stop
// after the first submitted frame and skip normal settings and cursor setup.
int main(int argc,char** argv){
    try{
        check(argc==2);
        const auto launched=std::stoll(argv[1]);
        const auto start=std::chrono::steady_clock::now();
        hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        {
            App app;
            app.benchmark=true;
            app.benchmarkHz=60;
            app.init(GetModuleHandleW(nullptr));
            const auto initialized=std::chrono::steady_clock::now();
            const auto afterInit=App::privateBytes();
            app.pet.cat.show(app.pet.atlas,black_run.first,.39,16,16,255,.32f,0,black_run.first);
            check(app.pet.cat.visibleYaw==.32f);
            const auto firstFrame=std::chrono::steady_clock::now();
            LARGE_INTEGER tick{},frequency{};
            check(QueryPerformanceCounter(&tick)&&QueryPerformanceFrequency(&frequency)&&tick.QuadPart>=launched);
            PROCESS_MEMORY_COUNTERS_EX mem{};
            check(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof mem));
            std::cout<<std::chrono::duration<double,std::milli>(initialized-start).count()<<','
                     <<std::chrono::duration<double,std::milli>(firstFrame-start).count()<<','
                     <<1000.*(tick.QuadPart-launched)/frequency.QuadPart<<','
                     <<afterInit<<','<<mem.PrivateUsage<<','<<mem.PeakPagefileUsage<<std::endl;
        }
        CoUninitialize();
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
