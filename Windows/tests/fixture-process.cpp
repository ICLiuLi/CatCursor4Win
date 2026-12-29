#include "update_process.h"
#include <fstream>

LRESULT CALLBACK closeOnRequest(HWND window,UINT message,WPARAM wp,LPARAM lp){
    if(message==WM_CLOSE){DestroyWindow(window);PostQuitMessage(0);return 0;}
    return DefWindowProcW(window,message,wp,lp);
}

int wmain(int argc,wchar_t** argv){
    if(argc<2)return 1;
    const std::wstring_view action=argv[1];
    const auto exe=update::executablePath();
    const auto directory=exe.substr(0,exe.find_last_of(L'\\')+1);
    if(action==L"--test-window" && argc==3){
        WNDCLASSW cls{};
        cls.lpfnWndProc=closeOnRequest;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"CatCursor.Native";
        if(!RegisterClassW(&cls))return 7;
        const HWND window=CreateWindowExW(0,cls.lpszClassName,L"CatCursor test fixture",WS_POPUP,
            0,0,1,1,nullptr,nullptr,cls.hInstance,nullptr);
        if(!window)return 8;
        {
            std::ofstream marker(argv[2]);
            marker<<reinterpret_cast<uintptr_t>(window);
        }
        MSG message{};
        while(GetMessageW(&message,nullptr,0,0)>0)DispatchMessageW(&message);
        return 0;
    }
    if(action==L"--test-parent"){
        constexpr DWORD parentLifetime=900;
        Sleep(parentLifetime);
        return 0;
    }
    if(action==L"--update-cleanup"){
        std::ofstream marker((directory+L"rollback.txt").c_str());
        marker<<"old restarted";
        return 0;
    }
    if(argc<4 || (action!=L"--update-ready" && action!=update::renamedReadyFlag))return 2;
    if(GetFileAttributesW((directory+L"fail-ready.txt").c_str())!=INVALID_FILE_ATTRIBUTES)return 3;
    const update::Handle ready(update::parseHandle(argv[2])),helper(update::parseHandle(argv[3]));
    if(!ready || !helper)return 4;
    {
        std::ofstream marker((directory+L"ready.txt").c_str());
        marker<<(action==update::renamedReadyFlag?"renamed":"in-place")<<'\n';
        marker<<(GetFileAttributesW((directory+L"CatCursor.exe").c_str())!=INVALID_FILE_ATTRIBUTES?"old exists":"no old");
        for(int i=4;i<argc;++i)marker<<"\n"<<(std::wstring_view(argv[i])==update::startupFlag?"startup":
            std::wstring_view(argv[i])==update::rememberFlag?"remember":"argument");
    }
    if(!SetEvent(ready.get()))return 5;
    return WaitForSingleObject(helper.get(),20000)==WAIT_OBJECT_0?0:6;
}
