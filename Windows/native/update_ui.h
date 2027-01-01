#pragma once
#include "update_release_pages.h"
#include "installation.h"
#include <commctrl.h>
#include <thread>
#include <richedit.h>
#include "update_notes.h"

namespace update {
constexpr UINT readyMessage=WM_APP+20;

class Dialog {
    HWND window=nullptr,owner=nullptr,text=nullptr,primary=nullptr,secondary=nullptr,bar=nullptr;
    std::thread worker;
    std::atomic<bool> cancelled{false};
    std::atomic<unsigned> percent{0};
    enum class State {checking,available,latest,networkError,downloading,downloadError,installing};
    State state=State::checking;
    bool success=false;
    Edition target=installedEdition;
    const ReleaseSource* displayedSource=&currentSource;
    Version current{};
    std::vector<Release> found;
    std::wstring exe,destination,stage;
    bool savePortable=false;
    InstallOptions options;

    bool switchingEdition() const {
#ifdef CATCURSOR_UNIFIED_PACKAGE
        return false;
#else
        return target!=installedEdition;
#endif
    }

    HWND title=nullptr,meta=nullptr,brand=nullptr,sourceLink=nullptr,cacheNotice=nullptr,caption=nullptr,progressLabel=nullptr;
    HMODULE rich=nullptr;
    HFONT titleFont=nullptr,bodyFont=nullptr,smallFont=nullptr;
    HICON icon=nullptr;
    UINT dpi=96;
    bool richText=false,compact=false;
    Notes content;
#ifdef CATCURSOR_UPDATE_UI_TEST
    friend struct DialogTest;
#endif
    int px(int n)const{return MulDiv(n,dpi,96);}
    void fonts(){
        auto font=[&](HFONT& handle,int size,int weight){
            auto old=handle;
            handle=CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
            if(old)DeleteObject(old);
        };
        font(titleFont,21,FW_BOLD);font(bodyFont,15,FW_NORMAL);font(smallFont,14,FW_NORMAL);
        for(HWND h:{title,meta,caption,text,primary,secondary,sourceLink,cacheNotice,progressLabel}){
            HFONT f=h==title?titleFont:h==meta||h==sourceLink||h==cacheNotice||h==progressLabel?smallFont:bodyFont;
            SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(f),TRUE);
        }
        HICON next=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101),IMAGE_ICON,px(48),px(48),LR_DEFAULTCOLOR));
        SendMessageW(brand,STM_SETICON,reinterpret_cast<WPARAM>(next),0);
        if(icon)DestroyIcon(icon);
        icon=next;
    }
    void layout(){
        if(!secondary)return;
        RECT rc{};GetClientRect(window,&rc);
        int w=rc.right,h=rc.bottom,margin=px(24),inner=w-2*margin;
        bool downloading=state==State::downloading;
        int bottom=h-px(56),footer=bottom-px(48),start=px(127);
        auto place=[](HWND c,int x,int y,int w,int h){MoveWindow(c,x,y,std::max(1,w),std::max(1,h),TRUE);};
        place(brand,margin,px(20),px(48),px(48));
        place(title,margin+px(64),px(16),inner-px(64),px(32));
        place(meta,margin+px(64),px(49),inner-px(64),px(25));
        place(caption,margin,px(87),inner,px(38));
        place(text,margin,start,inner,footer-start-px(downloading?56:18));
        place(bar,margin,footer-px(34),inner-px(68),px(10));
        place(progressLabel,w-margin-px(62),footer-px(41),px(62),px(24));
        place(secondary,w-margin-px(92),bottom,px(92),px(35));
        place(primary,w-margin-px(239),bottom,px(136),px(35));
        place(sourceLink,margin,footer,inner,px(24));
        place(cacheNotice,margin,footer+px(24),inner,px(24));
        InvalidateRect(window,nullptr,TRUE);
    }
    void writeNotes(){
        SendMessageW(text,WM_SETREDRAW,FALSE,0);
        if(!richText){
            std::wstring plain;
            for(auto c:content.text){if(c==L'\r')plain+=L"\r\n\r\n";else plain+=c;}
            SetWindowTextW(text,plain.c_str());
        }else{
            SetWindowTextW(text,content.text.c_str());
            // RichEdit counts each paragraph break as one UTF-16 code unit.
            for(auto span:content.spans){
                CHARRANGE range{span.from,span.to};
                SendMessageW(text,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&range));
                bool version=span.kind==Notes::Kind::version;
                bool strong=version||span.kind==Notes::Kind::heading;
                CHARFORMAT2W format{};format.cbSize=sizeof(format);
                format.dwMask=CFM_SIZE|CFM_FACE|CFM_BOLD|CFM_COLOR;
                format.dwEffects=strong?CFE_BOLD:0;
                format.yHeight=version?260:225;
                format.crTextColor=GetSysColor(COLOR_WINDOWTEXT);
                if(version&&GetSysColor(COLOR_WINDOW)==RGB(255,255,255))format.crTextColor=RGB(29,88,144);
                wcscpy_s(format.szFaceName,L"Microsoft YaHei UI");
                SendMessageW(text,EM_SETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&format));
                PARAFORMAT2 p{};p.cbSize=sizeof(p);
                p.dwMask=PFM_SPACEBEFORE|PFM_SPACEAFTER|PFM_LINESPACING|PFM_OFFSET;
                p.dySpaceBefore=version&&span.from?100:0;
                p.dySpaceAfter=strong?75:55;p.bLineSpacingRule=5;p.dyLineSpacing=23;
                p.dxOffset=span.kind==Notes::Kind::item?240:0;
                SendMessageW(text,EM_SETPARAFORMAT,0,reinterpret_cast<LPARAM>(&p));
            }
        }
        SendMessageW(text,EM_SETSEL,0,0);SendMessageW(text,WM_VSCROLL,SB_TOP,0);
        SendMessageW(text,WM_SETREDRAW,TRUE,0);InvalidateRect(text,nullptr,TRUE);
    }
    void showProgress(){
        unsigned value=std::min(100u,percent.load());
        SendMessageW(bar,PBM_SETPOS,value,0);
        SetWindowTextW(progressLabel,value==100?L"校验中":(std::to_wstring(value)+L"%").c_str());
    }
    void configure(State next,const wchar_t* heading,const wchar_t* details,
                   const wchar_t* left=nullptr,const wchar_t* right=L"关闭"){
        state=next;
        bool download=next==State::downloading;
        bool releasesShown=(next==State::available||next==State::latest)&&!found.empty();
        SetWindowTextW(title,heading);
#ifdef CATCURSOR_UNIFIED_PACKAGE
        auto info=current==Version{}?std::wstring():L"当前版本 "+versionText(current);
#else
        std::wstring info=installedEdition==Edition::Full?L"完整版":L"精简版";
        if(current!=Version{})info+=L"   ·   当前版本 "+versionText(current);
#endif
        if((next==State::available||download)&&!found.empty()&&found.front().bytes){
            auto tenths=found.front().bytes*10/1048576;
            info+=L"   ·   "+std::to_wstring(tenths/10)+L"."+std::to_wstring(tenths%10)+L" MiB";
        }
        SetWindowTextW(meta,info.c_str());
        SetWindowTextW(caption,releasesShown?(details&&*details?details:L"本版更新内容"):download?L"下载进度":L"状态说明");
        SetWindowTextW(sourceLink,displayedSource==&meowseSource?L"<a>Meowse · GitHub</a>":L"<a>CatCursor · GitHub</a>");
        content={};
        if(!releasesShown&&details&&*details)content.line(details);
        if(releasesShown){
            for(const auto& r:found){
                if(!switchingEdition()&&next==State::available&&r.version<=current)break;
                content.append(versionText(r.version),wide(r.notes));
                if(switchingEdition()||next==State::latest)break;
            }
        }
        writeNotes();
        if(left)SetWindowTextW(primary,left);
        ShowWindow(primary,left?SW_SHOW:SW_HIDE);
        SetWindowTextW(secondary,right);
        ShowWindow(bar,download?SW_SHOW:SW_HIDE);ShowWindow(progressLabel,download?SW_SHOW:SW_HIDE);
        if(download)showProgress();
        if(compact==releasesShown){
            RECT rect{};GetWindowRect(window,&rect);
            MONITORINFO monitor{sizeof(monitor)};
            if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)){
                const auto& work=monitor.rcWork;
                int height=std::min(px(releasesShown?492:300),int(work.bottom-work.top));
                int y=std::clamp(int((rect.top+rect.bottom-height)/2),int(work.top),int(work.bottom-height));
                SetWindowPos(window,nullptr,rect.left,y,rect.right-rect.left,height,SWP_NOZORDER|SWP_NOACTIVATE);
            }
            compact=!releasesShown;
        }
        layout();
        SetFocus(next==State::latest||!left?secondary:primary);
    }
    void checked(){
        if(!success){
            configure(State::networkError,L"暂时无法检查更新",L"无法从 GitHub 获取版本信息。请检查网络连接，稍后再试。",L"重试");
            return;
        }
        if(!found.empty())displayedSource=found.front().source;
        if(switchingEdition()){
            if(found.empty())configure(State::latest,L"暂时没有可用的完整包",L"当前版本可以继续使用，请稍后再试。");
            else configure(State::available,L"切换到完整版",L"新增银渐层、三花德文和蓝灰英长。下载后会保留设置并自动重启。",savePortable?L"选择保存位置":L"下载完整包",L"稍后");
        }else if(found.empty()||found.front().version<=current){
            bool canReinstall=!found.empty()&&found.front().version==current&&!found.front().path.empty();
            configure(State::latest,L"已是最新版本",found.empty()?L"目前没有更新的正式版，继续使用当前版本即可。":L"",canReinstall?L"重新下载":nullptr,L"关闭");
        }else{
            auto heading=L"发现新版本 "+versionText(found.front().version);
            std::wstring detail;
            if(displayedSource!=&currentSource)detail=L"更新来自 Meowse 新仓库。";
            detail+=savePortable?L"请选择新版的保存位置，下载后会保留设置并重启。":L"下载后将自动重启，保留你的设置。";
            configure(State::available,heading.c_str(),detail.c_str(),savePortable?L"选择保存位置":L"下载并更新",L"稍后");
        }
    }
    void startCheck(){
        found.clear();cancelled=false;success=false;
        current=installedProduct(exe).version;
        configure(State::checking,L"正在检查更新…",L"正在从 GitHub 获取最新的正式版。",nullptr,L"取消");
        worker=std::thread([this,dialog=window]{
            try{
                if(current==Version{})throw std::runtime_error("Unknown version");
                found=releases(current,cancelled,target);
                success=true;
            }catch(...){success=false;}
            PostMessageW(dialog,readyMessage,0,0);
        });
    }
    void startDownload(){
        const auto release=found.front();
        options={};
        destination=exe;
        if(savePortable){
            const auto folder=installation::chooseDirectory(window,L"选择新版的保存位置",
                installation::folderOf(installation::remembered(installation::storage())));
            if(folder.empty())return;
            destination=installation::join(folder,wide(std::string(release.source->executable)));
            options.local=true;
            options.create=!installation::exists(destination);
            if(!options.create){
                const auto existing=installedProduct(destination);
                if(!existing.recognized || existing.version>release.version){
                    MessageBoxW(window,L"这个文件夹已有同名文件，请选择其他位置。",L"猫猫光标",MB_OK|MB_ICONWARNING);
                    return;
                }
                auto message=std::wstring(L"要替换这个文件吗？\r\n")+destination;
#ifndef CATCURSOR_UNIFIED_PACKAGE
                if(existing.edition!=target)message+=L"\r\n这会切换精简版和完整版。";
#endif
                if(MessageBoxW(window,message.c_str(),L"保存新版",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
            }
        }else{
            options.rename=release.source==&meowseSource && !meowseInstallPath(exe).empty();
        }
        percent=0;success=false;
        auto label=L"正在下载 "+versionText(release.version);
        configure(State::downloading,label.c_str(),L"下载完成后会校验安装包并自动重启。取消下载不会影响当前版本。",nullptr,L"取消");
        SetTimer(window,1,100,nullptr);
        worker=std::thread([this,dialog=window]{
            try{
                const auto pending=stagePath(destination);
                auto release=found.front();
                require(!release.path.empty());
                if(!validDigest(release.digest))release.digest=webPackageDigest(release);
                require(!cancelled);
                Download request(github,wide(release.path),false);
                if(!release.bytes)release.bytes=request.packageLength();
                unpack(request,release,pending,stage,cancelled,percent);
                Edition downloaded{};
                require(fileVersion(stage,&downloaded)==release.version && downloaded==target);
                success=true;
            }catch(...){success=false;}
            PostMessageW(dialog,readyMessage,0,0);
        });
    }

    void complete(){
        worker.join();
        KillTimer(window,1);
        if((cancelled || !success) && !stage.empty() && DeleteFileW(stage.c_str()))stage.clear();
        if(cancelled){
            DestroyWindow(window);
            return;
        }
        if(state==State::checking){
            try{checked();}catch(...){success=false;checked();}
        }else if(state==State::downloading){
            if(!success)configure(State::downloadError,L"更新未完成",L"下载中断或安装包未通过校验。当前版本未被替换，请检查网络和可用磁盘空间。",L"重新检查");
            else{
                state=State::installing;
                SendMessageW(owner,readyMessage,0,0);
            }
        }
    }
    void close(){
        if(state==State::installing)return;
        if(worker.joinable()){
            cancelled=true;
            SetWindowTextW(title,L"正在取消…");
            EnableWindow(secondary,FALSE);
            return;
        }
        DestroyWindow(window);
    }

    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
        auto self=reinterpret_cast<Dialog*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            const auto* create=reinterpret_cast<const CREATESTRUCTW*>(lp);
            self=static_cast<Dialog*>(create->lpCreateParams);
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if(!self)return DefWindowProcW(w,msg,wp,lp);
        switch(msg){
        case WM_SIZE:self->layout();return 0;
        case WM_GETMINMAXINFO:{
            auto mm=reinterpret_cast<MINMAXINFO*>(lp);
            mm->ptMinTrackSize={self->px(390),self->px(340)};
            return 0;
        }
        case WM_DPICHANGED:{
            self->dpi=HIWORD(wp);
            auto r=reinterpret_cast<RECT*>(lp);
            if(self->secondary){self->fonts();self->writeNotes();}
            SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
            self->layout();return 0;
        }
        case WM_PAINT:{
            PAINTSTRUCT paint{};auto dc=BeginPaint(w,&paint);
            RECT r{};GetClientRect(w,&r);
            for(int y:{self->px(76),int(r.bottom)-self->px(117)}){
                RECT rule{self->px(24),y,r.right-self->px(24),y+1};
                FillRect(dc,&rule,GetSysColorBrush(COLOR_3DFACE));
            }
            EndPaint(w,&paint);return 0;
        }
        case WM_CTLCOLORSTATIC:{
            auto dc=reinterpret_cast<HDC>(wp);
            SetBkColor(dc,GetSysColor(COLOR_WINDOW));
            auto item=reinterpret_cast<HWND>(lp);
            bool muted=GetSysColor(COLOR_WINDOW)==RGB(255,255,255)&&(item==self->meta||item==self->cacheNotice);
            SetTextColor(dc,muted?RGB(74,86,102):GetSysColor(COLOR_WINDOWTEXT));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
        case WM_NOTIFY:{
            auto header=reinterpret_cast<NMHDR*>(lp);
            if(header->hwndFrom==self->sourceLink&&(header->code==NM_CLICK||header->code==NM_RETURN)){
                ShellExecuteW(w,L"open",self->displayedSource->projectUrl,nullptr,nullptr,SW_SHOWNORMAL);return 0;
            }
            break;
        }
        case WM_COMMAND:
            if(LOWORD(wp)==IDOK&&(self->state==State::networkError||self->state==State::downloadError)){
                try{self->startCheck();}catch(...){self->success=false;self->checked();}
                return 0;
            }
            if(LOWORD(wp)==IDOK && (self->state==State::available ||
               (self->state==State::latest && !self->found.empty() && !self->found.front().path.empty()))){
                try{self->startDownload();}
                catch(...){
                    KillTimer(w,1);
                    self->configure(State::downloadError,L"无法开始下载",L"当前版本仍可使用，请稍后重试。",L"重新检查");
                }
            }
            if(LOWORD(wp)==IDCANCEL)self->close();
            return 0;
        case WM_TIMER:
            if(self->state==State::downloading)self->showProgress();
            return 0;
        case readyMessage:self->complete();return 0;
        case WM_CLOSE:self->close();return 0;
        case WM_NCDESTROY:self->window=nullptr;self->secondary=nullptr;break;
        }
        return DefWindowProcW(w,msg,wp,lp);
    }
public:
    ~Dialog(){
        cancelled=true;
        if(worker.joinable())worker.join();
        if(window)DestroyWindow(window);
        if(rich)FreeLibrary(rich);
        for(auto f:{titleFont,bodyFont,smallFont})if(f)DeleteObject(f);
        if(icon)DestroyIcon(icon);
        if(!stage.empty())DeleteFileW(stage.c_str());
    }

    void show(HWND parent,Edition edition=installedEdition){
        if(window){SetForegroundWindow(window);return;}
        compact=false;
        owner=parent;
        target=edition;
        exe=executablePath();
        savePortable=installation::temporary(exe);
        cancelled=false;success=false;
        if(!stage.empty())DeleteFileW(stage.c_str());
        stage.clear();found.clear();content={};current={};
        displayedSource=&currentSource;
        INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_PROGRESS_CLASS|ICC_LINK_CLASS};
        InitCommonControlsEx(&controls);
        HINSTANCE instance=GetModuleHandleW(nullptr);
        WNDCLASSW cls{};
        cls.lpfnWndProc=proc;cls.hInstance=instance;cls.lpszClassName=L"CatCursor.Update";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        cls.hbrBackground=GetSysColorBrush(COLOR_WINDOW);
        RegisterClassW(&cls);
        MONITORINFO nearest{};nearest.cbSize=sizeof(nearest);
        POINT cursor{};GetCursorPos(&cursor);
        GetMonitorInfoW(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST),&nearest);
        auto work=nearest.rcWork;
        UINT dx=96,dy=96;
        GetDpiForMonitor(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST),MDT_EFFECTIVE_DPI,&dx,&dy);
        dpi=dx?dx:96;
        const int width=std::min(px(580),int(work.right-work.left)),height=std::min(px(540),int(work.bottom-work.top));
        window=CreateWindowExW(WS_EX_DLGMODALFRAME,cls.lpszClassName,
            switchingEdition()?L"更新为完整包":L"检查更新",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_CLIPCHILDREN,
            (work.left+work.right-width)/2,(work.top+work.bottom-height)/2,width,height,parent,nullptr,instance,this);
        require(window!=nullptr);
        auto control=[&](DWORD ex,const wchar_t* type,DWORD style,UINT id){
            HWND item=CreateWindowExW(ex,type,L"",WS_CHILD|WS_VISIBLE|style,0,0,0,0,window,
                reinterpret_cast<HMENU>(UINT_PTR(id)),instance,nullptr);
            require(item!=nullptr);
            SendMessageW(item,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
            return item;
        };
        if(!rich)rich=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        richText=rich!=nullptr;
        brand=control(0,L"STATIC",SS_ICON,0);
        title=control(0,L"STATIC",SS_NOPREFIX|SS_ENDELLIPSIS,0);
        meta=control(0,L"STATIC",SS_NOPREFIX|SS_ENDELLIPSIS,0);
        caption=control(0,L"STATIC",SS_NOPREFIX,0);
        text=control(0,richText?L"RICHEDIT50W":L"EDIT",WS_TABSTOP|WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,0);
        if(richText){
            SendMessageW(text,EM_SETBKGNDCOLOR,0,GetSysColor(COLOR_WINDOW));
            SendMessageW(text,EM_EXLIMITTEXT,0,4*1024*1024);
            SendMessageW(text,EM_AUTOURLDETECT,FALSE,0);
        }
        sourceLink=control(0,WC_LINK,WS_TABSTOP,110);
        cacheNotice=control(0,L"STATIC",SS_NOPREFIX,0);
        SetWindowTextW(cacheNotice,L"更新或重新安装会清空低功耗模式的本地缓存。");
        bar=control(0,PROGRESS_CLASSW,PBS_SMOOTH,0);
        progressLabel=control(0,L"STATIC",SS_RIGHT,0);
        primary=control(0,L"BUTTON",WS_TABSTOP|BS_PUSHBUTTON,IDOK);
        secondary=control(0,L"BUTTON",WS_TABSTOP|BS_DEFPUSHBUTTON,IDCANCEL);
        dpi=GetDpiForWindow(window);
        fonts();layout();
#ifndef CATCURSOR_UPDATE_UI_TEST
        try{startCheck();}catch(...){success=false;checked();}
        ShowWindow(window,SW_SHOW);
        SetFocus(secondary);
#endif
    }

    bool translate(MSG& message){return window && IsDialogMessageW(window,&message);}

    bool install(HANDLE guard){
        if(state==State::installing && guard && launchInstaller(destination,stage,guard,options)){
            stage.clear();
            return true;
        }
        configure(State::downloadError,L"无法启动更新程序",L"当前版本仍可继续使用。请确认安装目录有写入权限，稍后重试。",L"重新检查");
        return false;
    }
};
}
