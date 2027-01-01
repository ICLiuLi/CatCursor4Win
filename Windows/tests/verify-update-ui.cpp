#define CATCURSOR_UPDATE_UI_TEST
#include "main.cpp"
#include <iostream>
#include <filesystem>
namespace update {
struct DialogTest {
    static std::wstring read(HWND h){
        std::wstring s(GetWindowTextLengthW(h)+1,L'\0');
        s.resize(GetWindowTextW(h,s.data(),int(s.size())));return s;
    }
    static void snapshot(HWND w,const std::filesystem::path& file){
        RECT r{};GetClientRect(w,&r);
        HDC dc=CreateCompatibleDC(nullptr);
        BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),r.right,-r.bottom,1,32,BI_RGB};
        void* bits=nullptr;
        HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        require(bitmap&&bits);
        auto old=SelectObject(dc,bitmap);
        FillRect(dc,&r,GetSysColorBrush(COLOR_WINDOW));
        for(HWND child=GetWindow(w,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
            if(!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE))continue;
            RECT area{};GetWindowRect(child,&area);
            MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&area),2);
            int saved=SaveDC(dc);
            SetViewportOrgEx(dc,area.left,area.top,nullptr);
            IntersectClipRect(dc,0,0,area.right-area.left,area.bottom-area.top);
            SendMessageW(child,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_ERASEBKGND|PRF_CHILDREN|PRF_NONCLIENT);
            RestoreDC(dc,saved);
        }
        GdiFlush();
        BITMAPFILEHEADER header{};
        header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);
        DWORD size=r.right*r.bottom*4;header.bfSize=header.bfOffBits+size;
        std::ofstream bmp(file,std::ios::binary);
        bmp.write(reinterpret_cast<char*>(&header),sizeof(header));
        bmp.write(reinterpret_cast<char*>(&info.bmiHeader),sizeof(info.bmiHeader));
        bmp.write(static_cast<char*>(bits),size);require(bool(bmp));
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
    }
    static void run(const std::filesystem::path& dir){
        Dialog d;d.show(nullptr);
        require(d.window&&d.richText);
        d.savePortable=false;d.success=true;d.current={1,4,3};
        d.found={{{1,4,5},"v1.4.5","- 五只猫都支持**实时转向**，追鼠标时转身更顺了\n- 降低运行时的内存占用\n- 优化「检查更新」窗口，分版本查看[更新说明](https://example.com)","package","",3300000},
                 {{1,4,4},"v1.4.4","* 修复了从睡姿起身时的显示问题\r\n* 调整了毛线球的不透明度","package"},
                 {{1,4,3},"v1.4.3","旧版说明","package"}};
        d.checked();
        require(read(d.title).find(L"1.4.5")!=std::wstring::npos);
        auto body=read(d.text);
        require(body.find(L"1.4.4")!=body.npos&&body.find(L"**")==body.npos&&body.find(L"https")==body.npos&&body.find(L"旧版说明")==body.npos);
        require(read(d.primary)==L"下载并更新");
        auto checkNotice=[&]{
            RECT link{},notice{},button{};
            require(GetWindowRect(d.sourceLink,&link)&&GetWindowRect(d.cacheNotice,&notice)&&GetWindowRect(d.primary,&button));
            require(link.left==notice.left&&link.bottom<=notice.top&&notice.bottom<=button.top);
            require((GetWindowLongPtrW(d.sourceLink,GWL_STYLE)&WS_VISIBLE)!=0);
            require(read(d.cacheNotice)==L"更新或重新安装会清空低功耗模式的本地缓存。");
        };
        checkNotice();
        snapshot(d.window,dir/"update.bmp");
        d.savePortable=true;d.checked();require(read(d.primary)==L"选择保存位置");
#ifdef CATCURSOR_UNIFIED_PACKAGE
        require(read(d.meta).find(L"当前版本 v1.4.3")!=std::wstring::npos);
        require(read(d.meta).find(L"版   ·")==std::wstring::npos);
        require(!d.switchingEdition()&&d.target==Edition::Base);
#else
        if(installedEdition==Edition::Base){
            d.target=Edition::Full;
            d.checked();require(read(d.title)==L"切换到完整版");
            d.target=installedEdition;
        }else require(read(d.meta).find(L"完整版")!=std::wstring::npos);
#endif
        d.current=d.found.front().version;d.checked();
        require(read(d.primary)==L"重新下载"&&read(d.title)==L"已是最新版本");
        checkNotice();
        d.current={1,4,3};d.percent=56;d.configure(Dialog::State::downloading,L"正在下载 v1.4.5",L"下载完成后会校验安装包并自动重启。取消下载不会影响当前版本。",nullptr,L"取消");
        require(read(d.progressLabel)==L"56%");
        require(SendMessageW(d.bar,PBM_GETPOS,0,0)==56);
        // Let the themed progress control finish animating before WM_PRINT.
        auto until=GetTickCount64()+850;
        while(GetTickCount64()<until){
            MSG msg{};
            while(PeekMessageW(&msg,d.bar,0,0,PM_REMOVE))DispatchMessageW(&msg);
            Sleep(10);
        }
        snapshot(d.window,dir/"progress.bmp");
        d.percent=100;d.showProgress();require(read(d.progressLabel)==L"校验中");
        d.found.clear();d.checked();require(!(GetWindowLongPtrW(d.primary,GWL_STYLE)&WS_VISIBLE));
        d.success=false;d.checked();require(read(d.primary)==L"重试");
        RECT bounds{10,10,850,640};
        SendMessageW(d.window,WM_DPICHANGED,MAKELONG(144,144),reinterpret_cast<LPARAM>(&bounds));
        require(d.dpi==144);
        checkNotice();
        snapshot(d.window,dir/"error.bmp");
        d.close();require(!d.window);
        d.show(nullptr);d.close();require(!d.window);
        std::cout<<"PASS update dialog states, formatting, DPI and reopen\n";
    }
};
}
int main(int argc,char** argv){
    try{check(argc==2);hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));update::DialogTest::run(argv[1]);CoUninitialize();}
    catch(const std::exception& e){std::cerr<<e.what()<<" system error "<<GetLastError()<<std::endl;return 1;}
}
