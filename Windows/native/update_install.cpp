#include "update_process.h"
#include <shellapi.h>

using namespace update;

int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
    int count=0;
    auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!args)return 1;
    if(count!=5){LocalFree(args);return 1;}
    const std::wstring target=args[1],stage=args[2];
    Handle parent(parseHandle(args[3])),guard(parseHandle(args[4]));
    LocalFree(args);
    const auto prefix=target+L".update-";
    if(!parent || !guard || target.empty() || stage.rfind(prefix,0)!=0 || stage.size()<=prefix.size()+4 ||
       stage.compare(stage.size()-4,4,L".exe")!=0 ||
       std::wstring_view(stage).substr(prefix.size(),stage.size()-prefix.size()-4).find_first_not_of(L"0123456789-")
           !=std::wstring_view::npos)return 1;
    wchar_t parentPath[32768]{};
    DWORD pathLength=DWORD(sizeof(parentPath)/sizeof(*parentPath));
    if(WaitForSingleObject(parent.get(),0)==WAIT_TIMEOUT &&
       QueryFullProcessImageNameW(parent.get(),0,parentPath,&pathLength) &&
       CompareStringOrdinal(target.c_str(),-1,parentPath,-1,TRUE)!=CSTR_EQUAL)return 1;

    const auto backup=stage+L".bak";
    auto report=[](const wchar_t* message){
        MessageBoxW(nullptr,message,L"猫猫光标更新",MB_OK|MB_ICONWARNING);
    };
    Handle self(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,GetCurrentProcessId()));
    auto restart=[&]{
        PROCESS_INFORMATION child{};
        HANDLE handle=self.get();
        if(!self || !launchWithHandles(target,L" --update-cleanup "+handleText(handle),&handle,1,child))return false;
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        return true;
    };
    auto restore=[&]{
        for(int attempt=0;attempt<50;++attempt){
            if(MoveFileExW(backup.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
            Sleep(100);
        }
        return false;
    };
    if(WaitForSingleObject(parent.get(),30000)!=WAIT_OBJECT_0){
        DeleteFileW(stage.c_str());
        report(L"旧版未退出，更新已取消。");
        return 1;
    }
    if(WaitForSingleObject(guard.get(),10000)!=WAIT_OBJECT_0){
        DeleteFileW(stage.c_str());
        restart();
        report(L"旧版未完全退出，请稍后重试。");
        return 1;
    }

    if(!ReplaceFileW(target.c_str(),stage.c_str(),backup.c_str(),0,nullptr,nullptr)){
        if(GetFileAttributesW(backup.c_str())!=INVALID_FILE_ATTRIBUTES)restore();
        DeleteFileW(stage.c_str());
        restart();
        report(L"无法替换程序，请检查所在目录的写入权限。");
        return 1;
    }

    SECURITY_ATTRIBUTES inheritance{sizeof(inheritance),nullptr,TRUE};
    Handle ready(CreateEventW(&inheritance,TRUE,FALSE,nullptr));
    PROCESS_INFORMATION child{};
    HANDLE handles[]={ready.get(),self.get()};
    bool started=false;
    if(ready && self && launchWithHandles(target,L" --update-ready "+handleText(handles[0])+L" "+handleText(handles[1]),handles,2,child)){
        Handle thread(child.hThread),process(child.hProcess);
        HANDLE waits[]={handles[0],process.get()};
        started=WaitForMultipleObjects(2,waits,FALSE,15000)==WAIT_OBJECT_0 &&
            WaitForSingleObject(process.get(),0)==WAIT_TIMEOUT;
        if(!started && WaitForSingleObject(process.get(),0)==WAIT_TIMEOUT){
            TerminateProcess(process.get(),1);
            WaitForSingleObject(process.get(),5000);
        }
    }
    if(started){
        for(int attempt=0;attempt<50;++attempt){
            if(DeleteFileW(backup.c_str()) || GetLastError()==ERROR_FILE_NOT_FOUND)return 0;
            Sleep(100);
        }
        report(L"新版已启动，但旧版备份仍被占用。");
        return 0;
    }
    if(restore()){
        restart();
        report(L"新版未能启动，已恢复旧版。");
    }else{
        report(L"新版未能启动。请从程序目录中的 .bak 文件恢复旧版。");
    }
    return 1;
}
