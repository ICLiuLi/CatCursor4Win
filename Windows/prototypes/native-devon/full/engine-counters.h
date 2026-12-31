#pragma once
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>
#include <stdexcept>
static void require(bool value){if(!value)throw std::runtime_error("PDH query failed");}
static int read(PDH_HCOUNTER counter,const std::wstring& app,const std::wstring& dwm,double& own,double& compositor){
    DWORD size=0,n=0;
    constexpr DWORD format=PDH_FMT_DOUBLE|PDH_FMT_NOCAP100;
    std::vector<BYTE> buf;
    for(int attempt=0;attempt<4;++attempt){
        auto result=PdhGetFormattedCounterArrayW(counter,format,&size,&n,
            reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data()));
        if(result==PDH_MORE_DATA){buf.resize(size);continue;}
        require(!result);
        int instances=0;
        auto* rows=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
        for(unsigned i=0;i<n;++i){
            auto& v=rows[i].FmtValue;
            if(v.CStatus>1)continue;
            std::wstring_view instance=rows[i].szName;
            if(instance.starts_with(app)){
                ++instances;own=std::max(own,v.doubleValue);
            }else if(instance.starts_with(dwm))compositor=std::max(compositor,v.doubleValue);
        }
        return instances;
    }
    throw std::runtime_error("Changing counter list");
}
