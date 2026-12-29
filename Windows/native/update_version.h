#pragma once
#include "update_process.h"
#include <array>
#include <stdexcept>

namespace update {
enum class Edition : unsigned { Base=0, Full=1 };
using Version=std::array<unsigned,3>;

inline void require(bool ok){if(!ok)throw std::runtime_error("Update failed");}

struct Product {
    Version version{};
    Edition edition=Edition::Base;
    bool recognized=false;
    bool meowse=false;
};

inline Product readProduct(const std::wstring& exe){
    DWORD unused=0;
    const DWORD bytes=GetFileVersionInfoSizeW(exe.c_str(),&unused);
    require(bytes>0 && bytes<=1024*1024);
    std::vector<unsigned char> data(bytes);
    require(GetFileVersionInfoW(exe.c_str(),0,bytes,data.data())!=FALSE);
    void* value=nullptr;
    UINT size=0;
    require(VerQueryValueW(data.data(),L"\\",&value,&size) && size>=sizeof(VS_FIXEDFILEINFO));
    const auto& version=*static_cast<VS_FIXEDFILEINFO*>(value);
    const unsigned edition=LOWORD(version.dwProductVersionLS);
    require(version.dwSignature==VS_FFI_SIGNATURE && edition<=static_cast<unsigned>(Edition::Full));
    Product product{{HIWORD(version.dwProductVersionMS),LOWORD(version.dwProductVersionMS),
                     HIWORD(version.dwProductVersionLS)},static_cast<Edition>(edition)};
    if(VerQueryValueW(data.data(),L"\\StringFileInfo\\040904b0\\ProductName",&value,&size) && size){
        const std::wstring_view name(static_cast<const wchar_t*>(value),size-1);
        product.meowse=name==L"Meowse";
        product.recognized=product.meowse || name==L"CatCursor";
    }
    return product;
}

inline Product installedProduct(const std::wstring& exe){
    if(exe.empty())return {};
    try{return readProduct(exe);}catch(const std::runtime_error&){return {};}
}

inline Version fileVersion(const std::wstring& exe,Edition* edition=nullptr){
    const auto product=readProduct(exe);
    if(edition)*edition=product.edition;
    return product.version;
}
}
