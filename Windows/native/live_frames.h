#pragma once

#include <psapi.h>

#include <array>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace live2d {

constexpr UINT frameReadyMessage=WM_APP+43;
constexpr float authoredYaw=10.f;

struct Request {
    int frame=0,scale=0;
    float yaw=authoredYaw;
    int clip=0;
    bool operator==(const Request&) const=default;
};
static_assert(sizeof(Request)==16);

struct Reply {int bytes,x,y,width,height,micros,material;}; // 0 Skia, 1 D3D11, 2 C++ CPU
static_assert(sizeof(Reply)==28);

struct Image {
    Request request{};
    Reply rect{};
    std::vector<unsigned char> pixels;
};

class Handle {
    HANDLE value=nullptr;
public:
    Handle()=default;
    explicit Handle(HANDLE h):value(h==INVALID_HANDLE_VALUE?nullptr:h){}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    ~Handle(){reset();}
    void reset(HANDLE h=nullptr){if(value)CloseHandle(value);value=h;}
    HANDLE get()const{return value;}
    HANDLE release(){auto h=value;value=nullptr;return h;}
    explicit operator bool()const{return value!=nullptr;}
};

inline void require(bool ok,const char* error){if(!ok)throw std::runtime_error(error);}

inline bool exchange(HANDLE handle,void* data,DWORD remaining,bool writing){
    auto bytes=static_cast<unsigned char*>(data);
    while(remaining){
        DWORD count=0;
        const BOOL ok=writing?WriteFile(handle,bytes,remaining,&count,nullptr):ReadFile(handle,bytes,remaining,&count,nullptr);
        if(!ok||!count)return false;
        bytes+=count;remaining-=count;
    }
    return true;
}

#if !defined(CATCURSOR_NATIVE_DEVON) && !defined(CATCURSOR_NATIVE_FULL)
class Worker {
    std::filesystem::path directory,temporaryRoot;
    Handle process,input,output;
    std::thread thread;
    std::mutex mutex;
    std::condition_variable wake;
    std::array<std::optional<Request>,2> waiting;
    std::array<std::optional<Image>,2> ready;
    std::optional<Request> active;
    HWND target=nullptr;
    bool stopping=false,failed=false;
    unsigned lane=0;
    uint64_t requests=0,completed=0,microseconds=0,gpuFrames=0,nativeFrames=0;

    void createDirectory(){
        temporaryRoot=std::filesystem::weakly_canonical(std::filesystem::temp_directory_path());
        GUID id{};
        require(SUCCEEDED(CoCreateGuid(&id)),"Unable to name the CatCursor render workspace");
        wchar_t text[40]{};
        require(StringFromGUID2(id,text,40)>0,"Unable to format the CatCursor render workspace path");
        directory=temporaryRoot/(std::wstring(L"CatCursor-Render-")+text);
        require(std::filesystem::create_directory(directory),"Unable to create CatCursor render workspace");
    }

    void extract(){
        const auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(106),RT_RCDATA);
        require(resource!=nullptr,"Live renderer resource missing");
        const auto data=static_cast<const unsigned char*>(LockResource(LoadResource(nullptr,resource)));
        const auto size=SizeofResource(nullptr,resource);
        require(data&&size>4,"Invalid live renderer resource");
        size_t offset=0;
        auto integer=[&]{
            uint32_t value;
            require(offset+4<=size,"Invalid live renderer file table");
            std::memcpy(&value,data+offset,4);offset+=4;return value;
        };
        const auto count=integer();
        require(count<512,"Too many live renderer files");
        for(unsigned i=0;i<count;++i){
            const auto nameBytes=integer(),fileBytes=integer();
            require(nameBytes>0&&nameBytes<=256&&offset+size_t(nameBytes)+fileBytes<=size,"Invalid live renderer file");
            const std::string name(reinterpret_cast<const char*>(data+offset),nameBytes);
            require(name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.@/")==std::string::npos&&
                name.front()!='/'&&name.find("..") == std::string::npos,"Unsafe live renderer filename");
            offset+=nameBytes;
            const auto path=directory/std::filesystem::path(name);
            std::filesystem::create_directories(path.parent_path());
            std::ofstream file(path,std::ios::binary);
            file.write(reinterpret_cast<const char*>(data+offset),fileBytes);
            require(bool(file),"Unable to save the live renderer runtime");
            offset+=fileBytes;
        }
        require(offset==size,"Unexpected renderer resource content");
    }

    void launch(){
        SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
        HANDLE a=nullptr,b=nullptr;
        require(CreatePipe(&a,&b,&security,0)!=FALSE,"Unable to create live renderer input");
        Handle childInput(a);input.reset(b);
        require(CreatePipe(&a,&b,&security,0)!=FALSE,"Unable to create live renderer output");
        output.reset(a);Handle childOutput(b);
        require(SetHandleInformation(input.get(),HANDLE_FLAG_INHERIT,0)&&
                SetHandleInformation(output.get(),HANDLE_FLAG_INHERIT,0),"Unable to isolate renderer pipe handles");
        Handle log(CreateFileW((directory/L"worker.log").c_str(),GENERIC_WRITE,FILE_SHARE_READ,&security,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr));
        require(bool(log),"Unable to create live renderer diagnostics");
        const auto image=directory/L"node.exe";
        std::wstring command=L"\""+image.wstring()+L"\" worker.cjs";
        std::vector<wchar_t> environment;
        auto block=GetEnvironmentStringsW();
        require(block!=nullptr,"Unable to read the renderer environment");
        for(auto* item=block;*item;item+=std::wcslen(item)+1){
            if(_wcsnicmp(item,L"NODE_OPTIONS=",13)==0||_wcsnicmp(item,L"NODE_PATH=",10)==0||
               _wcsnicmp(item,L"NAPI_RS_NATIVE_LIBRARY_PATH=",28)==0||_wcsnicmp(item,L"NAPI_RS_FORCE_WASI=",19)==0)continue;
            environment.insert(environment.end(),item,item+std::wcslen(item)+1);
        }
        FreeEnvironmentStringsW(block);environment.push_back(0);
        STARTUPINFOW startup{};
        startup.cb=sizeof(startup);startup.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;
        startup.hStdInput=childInput.get();startup.hStdOutput=childOutput.get();startup.hStdError=log.get();
        PROCESS_INFORMATION child{};
        require(CreateProcessW(image.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_UNICODE_ENVIRONMENT,
            environment.data(),directory.c_str(),&startup,&child)!=FALSE,
            "Unable to launch the CatCursor render worker");
        process.reset(child.hProcess);CloseHandle(child.hThread);
    }

    bool render(Request request,Image& image){
        image.request=request;
        // The clip ID is local scheduling metadata, outside the worker wire format.
        if(!exchange(input.get(),&request,12,true)||!exchange(output.get(),&image.rect,sizeof(image.rect),false))return false;
        const auto f=image.rect;
        if(f.bytes==0)return true;
        if(f.width<=0||f.width>4096||f.height<=0||f.height>4096||f.bytes!=4*f.width*f.height)return false;
        image.pixels.resize(f.bytes);
        return exchange(output.get(),image.pixels.data(),DWORD(image.pixels.size()),false);
    }

    void loop(){
        for(;;){
            unsigned channel;
            Request job;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock,[&]{return stopping||waiting[0].has_value()||waiting[1].has_value();});
                if(stopping)return;
                channel=waiting[lane].has_value()?lane:1-lane;
                lane=1-channel;
                job=*waiting[channel];waiting[channel].reset();active=job;
            }
            Image image;
            const bool received=render(job,image);
            std::lock_guard lock(mutex);
            active.reset();
            if(!received){failed=true;if(target)PostMessageW(target,frameReadyMessage,0,0);return;}
            ready[channel]=std::move(image);
            if(ready[channel]->rect.bytes>0){
                ++completed;microseconds+=ready[channel]->rect.micros;
                if(ready[channel]->rect.material==1)++gpuFrames;
                if(ready[channel]->rect.material==2)++nativeFrames;
            }
            if(target)PostMessageW(target,frameReadyMessage,0,0);
        }
    }
public:
    ~Worker(){
        {std::lock_guard lock(mutex);stopping=true;target=nullptr;}
        wake.notify_one();
        if(process&&WaitForSingleObject(process.get(),0)==WAIT_TIMEOUT)TerminateProcess(process.get(),0);
        if(thread.joinable())thread.join();
        input.reset();output.reset();
        if(process)WaitForSingleObject(process.get(),2000);
        if(!directory.empty()&&directory.parent_path()==temporaryRoot&&directory.filename().wstring().starts_with(L"CatCursor-Render-")){
            std::error_code error;std::filesystem::remove_all(directory,error);
        }
    }
    void init(){createDirectory();extract();launch();thread=std::thread([this]{loop();});}
    void notify(HWND window){std::lock_guard lock(mutex);target=window;}
    void request(Request frame,unsigned channel){
        std::lock_guard lock(mutex);
        require(!failed,"The live 2D render worker terminated");
        if((active&&*active==frame)||(ready[channel]&&ready[channel]->request==frame)){
            waiting[channel].reset();
            return;
        }
        if(waiting[channel]&&*waiting[channel]==frame)return;
        waiting[channel]=frame;++requests;wake.notify_one();
    }
    void discardPending(unsigned channel){
        std::lock_guard lock(mutex);
        waiting[channel].reset();
    }
    std::array<std::optional<Image>,2> take(){
        std::lock_guard lock(mutex);
        return std::exchange(ready,{});
    }
    void report(std::ostream& out){
        std::lock_guard lock(mutex);
        FILETIME started{},exit{},kernel{},user{};
        uint64_t cpuMicros=0;
        if(process&&GetProcessTimes(process.get(),&started,&exit,&kernel,&user)){
            auto ticks=[](FILETIME t){return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
            cpuMicros=(ticks(kernel)+ticks(user))/10;
        }
        PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof(memory);
        if(process)GetProcessMemoryInfo(process.get(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory));
        out<<" render_requests "<<requests<<" render_completed "<<completed<<" render_total_ms "<<microseconds/1000.
            <<" render_gpu_frames "<<gpuFrames<<" render_native_frames "<<nativeFrames
            <<" render_worker_cpu_ms "<<cpuMicros/1000.
            <<" render_worker_peak_working_bytes "<<memory.PeakWorkingSetSize
            <<" render_worker_private_bytes "<<memory.PrivateUsage;
    }
};

#endif
} // namespace live2d
#if defined(CATCURSOR_NATIVE_DEVON) || defined(CATCURSOR_NATIVE_FULL)
#include "../prototypes/native-devon/renderer.h"
#endif
