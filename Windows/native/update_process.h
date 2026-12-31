#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <cstdint>
#include <cwchar>
#include <string_view>

namespace update {
class Handle {
    HANDLE handle=nullptr;
public:
    explicit Handle(HANDLE value=nullptr):handle(value){}
    ~Handle(){reset();}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    HANDLE get() const {return handle;}
    explicit operator bool() const {return handle && handle!=INVALID_HANDLE_VALUE;}
    void reset(){
        if(*this)CloseHandle(handle);
        handle=nullptr;
    }
};

inline std::wstring executablePath(){
    std::wstring path(32768,L'\0');
    DWORD size=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
    if(!size || size>=path.size())return {};
    path.resize(size);
    return path;
}

inline std::wstring quote(const std::wstring& path){return L"\""+path+L"\"";}
inline constexpr wchar_t renameFlag[]=L"--rename-meowse";
inline constexpr wchar_t renamedReadyFlag[]=L"--update-renamed";
inline constexpr wchar_t localFlag[]=L"--local-target";
inline constexpr wchar_t createFlag[]=L"--create-target";
inline constexpr wchar_t startupFlag[]=L"--enable-startup";
inline constexpr wchar_t lowPower30Flag[]=L"--enable-low-power-30";
inline constexpr wchar_t lowPowerFlag[]=L"--enable-low-power";
inline constexpr wchar_t rememberFlag[]=L"--remember-installation";

struct InstallOptions {
    bool local=false,create=false,rename=false,enableStartup=false,remember=false;
    int lowFps=0;
};

inline std::wstring stagePath(const std::wstring& target){
    return target+L".update-"+std::to_wstring(GetCurrentProcessId())+L"-"+
        std::to_wstring(GetTickCount64())+L".exe";
}

inline std::wstring meowseInstallPath(const std::wstring& exe){
    const auto slash=exe.find_last_of(L"\\/");
    if(slash==std::wstring::npos ||
       CompareStringOrdinal(exe.c_str()+slash+1,-1,L"CatCursor.exe",-1,TRUE)!=CSTR_EQUAL)return {};
    return exe.substr(0,slash+1)+L"Meowse.exe";
}

inline std::wstring handleText(HANDLE handle){return std::to_wstring(reinterpret_cast<uintptr_t>(handle));}
inline HANDLE parseHandle(const wchar_t* value){
    wchar_t* end=nullptr;
    const auto id=std::wcstoull(value,&end,10);
    return value!=end && !*end && id ? reinterpret_cast<HANDLE>(uintptr_t(id)) : nullptr;
}

inline bool helperName(std::wstring_view name){
    constexpr std::wstring_view prefix=L"CatCursor-update-",suffix=L".exe";
    if(name.size()<=prefix.size()+suffix.size() || name.substr(0,prefix.size())!=prefix ||
       name.substr(name.size()-suffix.size())!=suffix)return false;
    return name.substr(prefix.size(),name.size()-prefix.size()-suffix.size()).find_first_not_of(L"0123456789-")
        ==std::wstring_view::npos;
}

inline void cleanHelper(HANDLE process){
    wchar_t temp[MAX_PATH]{},path[MAX_PATH]{};
    DWORD tempSize=GetTempPathW(MAX_PATH,temp),size=MAX_PATH;
    if(!tempSize || tempSize>=MAX_PATH ||
       !QueryFullProcessImageNameW(process,0,path,&size))return;
    const std::wstring file(path,size);
    if(file.rfind(temp,0)!=0 || !helperName(std::wstring_view(file).substr(tempSize)))return;
    if(WaitForSingleObject(process,1500)==WAIT_OBJECT_0)DeleteFileW(path);
}

inline bool launchWithHandles(const std::wstring& exe,const std::wstring& args,
                              HANDLE* handles,SIZE_T count,PROCESS_INFORMATION& child){
    SIZE_T bytes=0;
    InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
    if(!bytes)return false;
    std::vector<unsigned char> storage(bytes);
    auto attributes=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if(!InitializeProcThreadAttributeList(attributes,1,0,&bytes))return false;
    STARTUPINFOEXW start{};
    start.StartupInfo.cb=sizeof(start);
    start.lpAttributeList=attributes;
    const bool configured=UpdateProcThreadAttribute(attributes,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
        handles,count*sizeof(*handles),nullptr,nullptr)!=FALSE;
    std::wstring command=quote(exe)+args;
    const bool started=configured && CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,
        EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&start.StartupInfo,&child)!=FALSE;
    DeleteProcThreadAttributeList(attributes);
    return started;
}
}
