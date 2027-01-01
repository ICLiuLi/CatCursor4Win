#pragma once
#include <windows.h>
#include <shlobj.h>
#include <filesystem>

namespace rendercache {
inline constexpr wchar_t folderName[]=L"RenderCache";
inline constexpr const wchar_t* segmentNames[]{L"frames-a.bin",L"frames-b.bin"};

inline bool missing(){
    const auto error=GetLastError();
    return error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND;
}

inline bool clear(const std::filesystem::path& profile){
    const DWORD owner=GetFileAttributesW(profile.c_str());
    if(owner==INVALID_FILE_ATTRIBUTES)return missing();
    if(!(owner&FILE_ATTRIBUTE_DIRECTORY) || (owner&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    const auto folder=profile/folderName;
    const DWORD attributes=GetFileAttributesW(folder.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES)return missing();
    if(!(attributes&FILE_ATTRIBUTE_DIRECTORY) || (attributes&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    for(const auto* name:segmentNames){
        if(!DeleteFileW((folder/name).c_str()) && !missing())return false;
    }
    return true;
}

inline bool clearInstalled(){
    wchar_t local[32768]{};
    const DWORD size=GetEnvironmentVariableW(L"LOCALAPPDATA",local,DWORD(std::size(local)));
    if((!size || size>=std::size(local)) &&
       FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,local)))return false;
    const std::filesystem::path root(local);
    return root.is_absolute() && clear(root/L"CatCursor") && clear(root/L"Meowse");
}
}
