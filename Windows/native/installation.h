#pragma once
#include "update_download.h"
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <fstream>
#include <memory>

namespace installation {
using Microsoft::WRL::ComPtr;

inline std::wstring folderOf(const std::wstring& path){
    const auto slash=path.find_last_of(L"\\/");
    return slash==std::wstring::npos?std::wstring{}:path.substr(0,slash==2?3:slash);
}

inline std::wstring join(const std::wstring& folder,const std::wstring& name){
    if(folder.empty() || name.empty())return {};
    return folder+(folder.back()==L'\\'?L"":L"\\")+name;
}

inline std::wstring knownFolder(REFKNOWNFOLDERID id){
    PWSTR folder=nullptr;
    const auto result=SHGetKnownFolderPath(id,0,nullptr,&folder);
    const std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> path(folder,CoTaskMemFree);
    return SUCCEEDED(result) && folder?std::wstring(folder):std::wstring{};
}

inline std::wstring localAppData(){
    std::wstring path(32768,L'\0');
    const DWORD size=GetEnvironmentVariableW(L"LOCALAPPDATA",path.data(),DWORD(path.size()));
    if(!size || size>=path.size())return knownFolder(FOLDERID_LocalAppData);
    path.resize(size);
    return path;
}

struct Storage {
    std::wstring active,legacy;
};

inline Storage storageFor(const std::wstring& root,bool meowse){
    const auto legacy=join(root,L"CatCursor");
    return {meowse?join(root,L"Meowse"):legacy,legacy};
}

inline Storage storage(){
#if defined(CATCURSOR_RENDER_WORKER) && !defined(CATCURSOR_NATIVE_FULL)
#ifdef CATCURSOR_NATIVE_DEVON
    const auto trial=join(localAppData(),L"CatCursor-Devon-Native-Trial");
#elif defined(CATCURSOR_RENDER_LIVE)
    const auto trial=join(localAppData(),L"CatCursor-Live2D-Trial");
#else
    const auto trial=join(localAppData(),L"CatCursor-Hybrid2D-Trial");
#endif
    return {trial,trial};
#else
    return storageFor(localAppData(),&update::currentSource==&update::meowseSource);
#endif
}

inline bool exists(const std::wstring& path){
    return !path.empty() && GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES;
}

inline bool ensureDirectory(const std::wstring& path){
    if(path.empty())return false;
    if(CreateDirectoryW(path.c_str(),nullptr))return true;
    const auto attributes=GetFileAttributesW(path.c_str());
    return attributes!=INVALID_FILE_ATTRIBUTES && (attributes&FILE_ATTRIBUTE_DIRECTORY);
}

inline std::wstring preparePreferences(const Storage& dirs){
    const auto current=join(dirs.active,L"preferences.txt");
    const auto previous=join(dirs.legacy,L"preferences.txt");
    if(dirs.active!=dirs.legacy && !exists(current) && exists(previous)){
        if(!ensureDirectory(dirs.active) ||
           (!CopyFileW(previous.c_str(),current.c_str(),TRUE) && !exists(current))){
            throw std::runtime_error("Cannot migrate preferences");
        }
    }else if(!dirs.active.empty()){
        ensureDirectory(dirs.active);
    }
    return current;
}

inline std::wstring resolvedPath(const std::wstring& path){
    update::Handle file(CreateFileW(path.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr));
    if(!file)return path;
    const DWORD length=GetFinalPathNameByHandleW(file.get(),nullptr,0,FILE_NAME_NORMALIZED);
    if(!length)return path;
    std::wstring result(length,L'\0');
    const DWORD copied=GetFinalPathNameByHandleW(file.get(),result.data(),length,FILE_NAME_NORMALIZED);
    if(!copied || copied>=length)return path;
    result.resize(copied);
    return result;
}

inline bool samePath(const std::wstring& first,const std::wstring& second){
    if(first.empty() || second.empty())return false;
    const auto left=resolvedPath(first),right=resolvedPath(second);
    return CompareStringOrdinal(left.c_str(),-1,right.c_str(),-1,TRUE)==CSTR_EQUAL;
}

inline bool within(const std::wstring& path,std::wstring directory){
    if(path.empty() || directory.empty())return false;
    while(directory.size()>3 && (directory.back()==L'\\' || directory.back()==L'/'))directory.pop_back();
    directory=resolvedPath(directory);
    if(directory.back()!=L'\\')directory+=L'\\';
    return path.size()>directory.size() &&
        CompareStringOrdinal(path.c_str(),int(directory.size()),directory.c_str(),int(directory.size()),TRUE)==CSTR_EQUAL;
}

inline bool temporary(const std::wstring& path){
    const auto actual=resolvedPath(path);
    std::wstring temp(32768,L'\0');
    const DWORD size=GetTempPathW(DWORD(temp.size()),temp.data());
    if(size && size<temp.size()){
        temp.resize(size);
        if(within(actual,temp) || samePath(path,temp))return true;
    }
    const auto tempFolder=join(localAppData(),L"Temp");
    return within(actual,tempFolder) || samePath(path,tempFolder);
}

inline std::wstring shortcutPath(){
#if defined(CATCURSOR_RENDER_WORKER) && !defined(CATCURSOR_NATIVE_FULL)
#ifdef CATCURSOR_RENDER_LIVE
    return join(knownFolder(FOLDERID_Startup),L"CatCursor-Live2D-Trial.lnk");
#else
    return join(knownFolder(FOLDERID_Startup),L"CatCursor-Hybrid2D-Trial.lnk");
#endif
#else
    return join(knownFolder(FOLDERID_Startup),L"CatCursor.lnk");
#endif
}

inline std::wstring shortcutTarget(const std::wstring& shortcut){
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if(shortcut.empty() || FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link))) ||
       FAILED(link.As(&file)) || FAILED(file->Load(shortcut.c_str(),STGM_READ)))return {};
    wchar_t target[32768]{};
    return SUCCEEDED(link->GetPath(target,32768,nullptr,SLGP_RAWPATH))?std::wstring(target):std::wstring{};
}

inline std::string utf8(const std::wstring& text){
    if(text.empty())return {};
    const int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    update::require(size>0);
    std::string result(size,'\0');
    update::require(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),
        result.data(),size,nullptr,nullptr)==size);
    return result;
}

inline std::wstring readRecord(const std::wstring& directory){
    const auto path=join(directory,L"installation.json");
    if(path.empty())return {};
    std::ifstream file(path.c_str(),std::ios::binary);
    if(!file)return {};
    std::string data(128*1024,'\0');
    file.read(data.data(),std::streamsize(data.size()));
    if(!file.eof())return {};
    data.resize(size_t(file.gcount()));
    picojson::value value;
    if(!picojson::parse(value,data).empty())return {};
    try{return update::wide(update::field(value,"executable"));}catch(const std::runtime_error&){return {};}
}

inline bool remember(const std::wstring& directory,const std::wstring& target){
    if(!ensureDirectory(directory))return false;
    const auto path=join(directory,L"installation.json");
    if(target.empty())return DeleteFileW(path.c_str()) || GetLastError()==ERROR_FILE_NOT_FOUND;
    const auto pending=path+L".tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    try{
        {
            update::Handle file(CreateFileW(pending.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
            if(!file)return false;
            const std::string data=picojson::value(picojson::object{{"executable",picojson::value(utf8(target))}}).serialize();
            update::writeAll(file.get(),reinterpret_cast<const unsigned char*>(data.data()),DWORD(data.size()));
            update::require(FlushFileBuffers(file.get())!=FALSE);
        }
        if(MoveFileExW(pending.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    }catch(const std::runtime_error&){}
    DeleteFileW(pending.c_str());
    return false;
}

inline std::wstring remembered(const Storage& dirs){
    auto path=readRecord(dirs.active);
    if(!path.empty() || dirs.active==dirs.legacy)return path;
    return readRecord(dirs.legacy);
}

inline bool eligible(const std::wstring& exe){
    return exists(exe) && !temporary(exe) && update::installedProduct(exe).recognized;
}

inline std::wstring installedIn(const std::wstring& directory){
    const auto meowse=join(directory,L"Meowse.exe");
    if(eligible(meowse))return meowse;
    const auto legacy=join(directory,L"CatCursor.exe");
    return eligible(legacy)?legacy:std::wstring{};
}

inline std::wstring chooseDirectory(HWND owner,const wchar_t* title,const std::wstring& suggested){
    ComPtr<IFileOpenDialog> dialog;
    if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))){
        MessageBoxW(owner,L"无法打开文件夹选择窗口。",L"猫猫光标",MB_OK|MB_ICONWARNING);
        return {};
    }
    FILEOPENDIALOGOPTIONS options=0;
    if(FAILED(dialog->GetOptions(&options)) ||
       FAILED(dialog->SetOptions(options|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST)) ||
       FAILED(dialog->SetTitle(title)))return {};
    ComPtr<IShellItem> start;
    if(!suggested.empty() && SUCCEEDED(SHCreateItemFromParsingName(suggested.c_str(),nullptr,IID_PPV_ARGS(&start)))) {
        dialog->SetFolder(start.Get());
    }
    ComPtr<IShellItem> chosen;
    if(FAILED(dialog->Show(owner)) || FAILED(dialog->GetResult(&chosen)))return {};
    PWSTR folder=nullptr;
    const auto result=chosen->GetDisplayName(SIGDN_FILESYSPATH,&folder);
    const std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> path(folder,CoTaskMemFree);
    if(FAILED(result) || !folder)return {};
    if(temporary(folder)){
        MessageBoxW(owner,L"请选择一个长期使用的文件夹。",L"猫猫光标",MB_OK|MB_ICONINFORMATION);
        return {};
    }
    return path.get();
}
}
