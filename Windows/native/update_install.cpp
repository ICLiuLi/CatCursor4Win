#include "update_version.h"
#include <shellapi.h>

using namespace update;

int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
    int count=0;
    auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!args)return 1;
    if(count<5 || count>11){LocalFree(args);return 1;}
    InstallOptions options;
    for(int i=5;i<count;++i){
        const std::wstring_view arg=args[i];
        if(arg==renameFlag)options.rename=true;
        else if(arg==localFlag)options.local=true;
        else if(arg==createFlag)options.create=true;
        else if(arg==startupFlag)options.enableStartup=true;
        else if(arg==lowPowerFlag||arg==lowPower30Flag){
            if(options.lowFps){LocalFree(args);return 1;}
            options.lowFps=arg==lowPower30Flag?30:60;
        }
        else if(arg==rememberFlag)options.remember=true;
        else{LocalFree(args);return 1;}
    }
    if(options.lowFps&&(!options.local||!options.remember||options.enableStartup)){LocalFree(args);return 1;}
    if((options.create || options.enableStartup || options.remember) && !options.local){LocalFree(args);return 1;}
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
    const bool knowParent=QueryFullProcessImageNameW(parent.get(),0,parentPath,&pathLength)!=FALSE;
    if(!options.local && knowParent &&
       CompareStringOrdinal(target.c_str(),-1,parentPath,-1,TRUE)!=CSTR_EQUAL)return 1;

    const auto backup=stage+L".bak";
    auto report=[](const wchar_t* message){
        MessageBoxW(nullptr,message,L"猫猫光标更新",MB_OK|MB_ICONWARNING);
    };
    Handle self(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,GetCurrentProcessId()));
    auto restart=[&](const std::wstring& path){
        PROCESS_INFORMATION child{};
        HANDLE handle=self.get();
        if(path.empty() || !self ||
           !launchWithHandles(path,L" --update-cleanup "+handleText(handle),&handle,1,child))return false;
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
        restart(knowParent?parentPath:target);
        report(L"旧版未完全退出，请稍后重试。");
        return 1;
    }

    const auto resumePath=options.local && knowParent?std::wstring(parentPath):target;
    if(options.local && !options.create){
        const auto old=installedProduct(target),incoming=installedProduct(stage);
        if(!old.recognized || !incoming.recognized || incoming.version<old.version){
            DeleteFileW(stage.c_str());
            restart(resumePath);
            report(L"目标程序无法识别，或版本比待安装的版本更新。没有替换原文件。");
            return 1;
        }
    }
    const auto newPath=options.rename && !options.create?meowseInstallPath(target):std::wstring{};
    // Keep CatCursor.exe intact until Meowse.exe is ready. Do not overwrite a sibling executable.
    const bool renamed=!newPath.empty() && MoveFileExW(stage.c_str(),newPath.c_str(),MOVEFILE_WRITE_THROUGH);
    const bool placed=renamed || (options.create?
        MoveFileExW(stage.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH):
        ReplaceFileW(target.c_str(),stage.c_str(),backup.c_str(),0,nullptr,nullptr));
    if(!placed){
        if(GetFileAttributesW(backup.c_str())!=INVALID_FILE_ATTRIBUTES)restore();
        DeleteFileW(stage.c_str());
        restart(resumePath);
        report(L"无法替换程序，请检查所在目录的写入权限。");
        return 1;
    }

    SECURITY_ATTRIBUTES inheritance{sizeof(inheritance),nullptr,TRUE};
    Handle ready(CreateEventW(&inheritance,TRUE,FALSE,nullptr));
    PROCESS_INFORMATION child{};
    HANDLE handles[]={ready.get(),self.get()};
    bool started=false;
    const auto& installedPath=renamed?newPath:target;
    auto readyArgs=std::wstring(L" ")+(renamed?renamedReadyFlag:L"--update-ready")+
        L" "+handleText(handles[0])+L" "+handleText(handles[1]);
    if(!options.create)readyArgs+=L" --previous "+quote(target);
    if(options.enableStartup)readyArgs+=std::wstring(L" ")+startupFlag;
    if(options.lowFps)readyArgs+=std::wstring(L" ")+(options.lowFps==30?lowPower30Flag:lowPowerFlag);
    if(options.remember)readyArgs+=std::wstring(L" ")+rememberFlag;
    if(ready && self && launchWithHandles(installedPath,readyArgs,handles,2,child)){
        Handle thread(child.hThread),process(child.hProcess);
        HANDLE waits[]={handles[0],process.get()};
        started=WaitForMultipleObjects(2,waits,FALSE,15000)==WAIT_OBJECT_0 &&
            WaitForSingleObject(process.get(),0)==WAIT_TIMEOUT;
        if(!started && WaitForSingleObject(process.get(),0)==WAIT_TIMEOUT){
            TerminateProcess(process.get(),1);
            WaitForSingleObject(process.get(),5000);
        }
    }
    auto removeWithRetry=[](const std::wstring& path){
        for(int attempt=0;attempt<50;++attempt){
            if(DeleteFileW(path.c_str()) || GetLastError()==ERROR_FILE_NOT_FOUND)return true;
            Sleep(100);
        }
        return false;
    };
    if(started){
        if(!options.create && !removeWithRetry(renamed?target:backup))report(L"新版已启动，但旧版文件仍被占用。");
        return 0;
    }
    if(renamed || options.create){
        const bool removed=removeWithRetry(installedPath);
        const bool restarted=restart(renamed?target:resumePath);
        if(restarted && removed)report(L"新版未能启动，已恢复旧版。");
        else if(restarted)report(L"已恢复旧版，但无法清理未能启动的新版文件。");
        else report(L"新版未能启动，请重新打开原来的程序。");
        return 1;
    }
    if(restore()){
        restart(target);
        report(L"新版未能启动，已恢复旧版。");
    }else{
        report(L"新版未能启动。请从程序目录中的 .bak 文件恢复旧版。");
    }
    return 1;
}
