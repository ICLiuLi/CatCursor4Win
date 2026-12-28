#pragma once
#include "update_release_pages.h"
#include <commctrl.h>
#include <thread>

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
    Version current{};
    std::vector<Release> found;
    std::wstring summary,exe,stage,installer;

    bool switchingEdition() const {return target!=installedEdition;}

    void setMessage(const wchar_t* message){
        std::wstring content=L"https://github.com/ICLiuLi/CatCursor4Win\r\n\r\n\r\n";
        content+=message;
        SetWindowTextW(text,content.c_str());
        SendMessageW(text,EM_SETSEL,0,0);
        SendMessageW(text,EM_SCROLLCARET,0,0);
    }

    void configure(State next,const wchar_t* message,const wchar_t* left=nullptr,const wchar_t* right=L"关闭"){
        state=next;
        setMessage(message);
        ShowWindow(primary,left?SW_SHOW:SW_HIDE);
        if(left)SetWindowTextW(primary,left);
        SetWindowTextW(secondary,right);
        ShowWindow(bar,next==State::downloading?SW_SHOW:SW_HIDE);
        SetFocus(left?primary:secondary);
    }

    void appendNotes(const Release& release){
        summary+=L"\r\n\r\n"+versionText(release.version)+L"\r\n";
        const auto notes=wide(release.notes);
        for(size_t i=0;i<notes.size();++i){
            if(notes[i]==L'\n' && (i==0 || notes[i-1]!=L'\r'))summary+=L'\r';
            summary+=notes[i];
        }
    }

    void startCheck(){
        configure(State::checking,L"正在检查更新…");
        worker=std::thread([this,dialog=window]{
            try{
                current=fileVersion(exe);
                found=releases(current,cancelled,target);
                if(switchingEdition()){
                    summary=found.empty()?L"暂无可用的完整包。":
                        L"将切换到完整包 "+versionText(found.front().version)+
                        L"，包含银渐层、三花德文和蓝灰英长。下载后会保留设置并自动重启。";
                    if(!found.empty())appendNotes(found.front());
                }else if(found.empty() || found.front().version==current){
                    summary=L"已经是最新版本";
                    if(!found.empty())appendNotes(found.front());
                }else{
                    summary=L"当前版本 "+versionText(current)+
                            L"\r\n最新版本 "+versionText(found.front().version);
                    for(const auto& release:found){
                        if(release.version<=current)break;
                        appendNotes(release);
                    }
                }
                success=true;
            }catch(...){success=false;}
            PostMessageW(dialog,readyMessage,0,0);
        });
    }
    void startDownload(){
        configure(State::downloading,L"正在下载并校验发布包，完成后将自动重启。",nullptr,L"取消");
        percent=0;
        SetTimer(window,1,100,nullptr);
        worker=std::thread([this,dialog=window]{
            try{
                const auto destination=exe+L".update-"+std::to_wstring(GetCurrentProcessId())+L"-"+
                    std::to_wstring(GetTickCount64())+L".exe";
                auto release=found.front();
                require(!release.path.empty());
                if(!validDigest(release.digest))release.digest=webPackageDigest(release);
                require(!cancelled);
                Download request(github,wide(release.path),false);
                if(!release.bytes)release.bytes=request.packageLength();
                unpack(request,release,destination,stage,cancelled,percent);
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
            if(!success)configure(State::networkError,L"网络异常");
            else if(switchingEdition()){
                if(found.empty())configure(State::latest,summary.c_str(),nullptr,L"确定");
                else configure(State::available,summary.c_str(),L"下载完整包");
            }
            else if(found.empty() || found.front().version==current){
                const bool canReinstall=!found.empty() && !found.front().path.empty();
                configure(State::latest,summary.c_str(),canReinstall?L"重新下载":nullptr,L"确定");
            }
            else configure(State::available,summary.c_str(),L"下载");
        }else if(state==State::downloading){
            if(!success)configure(State::downloadError,L"下载或校验失败，请稍后重试。");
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
            setMessage(L"正在取消…");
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
        case WM_SIZE:{
            const int width=LOWORD(lp),height=HIWORD(lp);
            MoveWindow(self->text,16,16,width-32,height-88,TRUE);
            MoveWindow(self->bar,16,height-62,width-32,12,TRUE);
            MoveWindow(self->primary,width-200,height-40,84,27,TRUE);
            MoveWindow(self->secondary,width-100,height-40,84,27,TRUE);
            return 0;
        }
        case WM_COMMAND:
            if(LOWORD(wp)==IDOK && (self->state==State::available ||
               (self->state==State::latest && !self->found.empty() && !self->found.front().path.empty()))){
                try{self->startDownload();}
                catch(...){
                    KillTimer(w,1);
                    self->configure(State::downloadError,L"无法开始下载，请稍后重试。");
                }
            }
            if(LOWORD(wp)==IDCANCEL)self->close();
            return 0;
        case WM_TIMER:
            SendMessageW(self->bar,PBM_SETPOS,self->percent.load(),0);
            return 0;
        case readyMessage:self->complete();return 0;
        case WM_CLOSE:self->close();return 0;
        case WM_NCDESTROY:self->window=nullptr;break;
        }
        return DefWindowProcW(w,msg,wp,lp);
    }
public:
    ~Dialog(){
        cancelled=true;
        if(worker.joinable())worker.join();
        if(window)DestroyWindow(window);
        if(!stage.empty())DeleteFileW(stage.c_str());
        if(!installer.empty())DeleteFileW(installer.c_str());
    }

    void show(HWND parent,Edition edition=installedEdition){
        if(window){SetForegroundWindow(window);return;}
        owner=parent;
        target=edition;
        exe=executablePath();
        cancelled=false;success=false;
        if(!stage.empty())DeleteFileW(stage.c_str());
        stage.clear();found.clear();summary.clear();
        INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_PROGRESS_CLASS};
        InitCommonControlsEx(&controls);
        HINSTANCE instance=GetModuleHandleW(nullptr);
        WNDCLASSW cls{};
        cls.lpfnWndProc=proc;cls.hInstance=instance;cls.lpszClassName=L"CatCursor.Update";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        cls.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
        RegisterClassW(&cls);
        MONITORINFO nearest{};nearest.cbSize=sizeof(nearest);
        POINT cursor{};GetCursorPos(&cursor);
        GetMonitorInfoW(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST),&nearest);
        auto work=nearest.rcWork;
        const int width=std::min(620,int(work.right-work.left)),height=std::min(420,int(work.bottom-work.top));
        window=CreateWindowExW(WS_EX_DLGMODALFRAME,cls.lpszClassName,
            switchingEdition()?L"更新为完整包":L"检查更新",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,
            (work.left+work.right-width)/2,(work.top+work.bottom-height)/2,width,height,parent,nullptr,instance,this);
        require(window!=nullptr);
        auto control=[&](DWORD ex,const wchar_t* type,DWORD style,UINT id){
            HWND item=CreateWindowExW(ex,type,L"",WS_CHILD|WS_VISIBLE|style,0,0,0,0,window,
                reinterpret_cast<HMENU>(UINT_PTR(id)),instance,nullptr);
            require(item!=nullptr);
            SendMessageW(item,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
            return item;
        };
        text=control(WS_EX_CLIENTEDGE,L"EDIT",WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,0);
        bar=control(0,PROGRESS_CLASSW,PBS_SMOOTH,0);
        primary=control(0,L"BUTTON",WS_TABSTOP|BS_PUSHBUTTON,IDOK);
        secondary=control(0,L"BUTTON",WS_TABSTOP|BS_DEFPUSHBUTTON,IDCANCEL);
        RECT client{};GetClientRect(window,&client);
        SendMessageW(window,WM_SIZE,0,MAKELPARAM(client.right,client.bottom));
        startCheck();
        ShowWindow(window,SW_SHOW);
    }

    bool translate(MSG& message){return window && IsDialogMessageW(window,&message);}

    bool install(HANDLE guard){
        try{
            require(state==State::installing && guard);
            const HRSRC resource=FindResourceW(nullptr,MAKEINTRESOURCEW(105),RT_RCDATA);
            require(resource!=nullptr);
            const DWORD bytes=SizeofResource(nullptr,resource);
            const void* data=LockResource(LoadResource(nullptr,resource));
            require(data && bytes);
            wchar_t temp[MAX_PATH]{};
            DWORD size=GetTempPathW(MAX_PATH,temp);
            require(size && size<MAX_PATH);
            const auto destination=std::wstring(temp)+L"CatCursor-update-"+std::to_wstring(GetCurrentProcessId())+
                L"-"+std::to_wstring(GetTickCount64())+L".exe";
            {
                Handle file(CreateFileW(destination.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
                require(bool(file));
                installer=destination;
                writeAll(file.get(),static_cast<const unsigned char*>(data),bytes);
            }
            auto duplicate=[](HANDLE handle,DWORD access){
                HANDLE inherited=nullptr;
                require(DuplicateHandle(GetCurrentProcess(),handle,GetCurrentProcess(),&inherited,access,TRUE,0)!=FALSE);
                return inherited;
            };
            Handle mainProcess(duplicate(GetCurrentProcess(),SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION)),
                   guardProcess(duplicate(guard,SYNCHRONIZE));
            HANDLE handles[]={mainProcess.get(),guardProcess.get()};
            PROCESS_INFORMATION child{};
            const auto args=L" "+quote(exe)+L" "+quote(stage)+L" "+handleText(handles[0])+L" "+handleText(handles[1]);
            require(launchWithHandles(installer,args,handles,2,child));
            CloseHandle(child.hThread);CloseHandle(child.hProcess);
            stage.clear();installer.clear();
            return true;
        }catch(...){
            configure(State::downloadError,L"无法启动更新程序，当前版本仍可继续使用。");
            return false;
        }
    }
};
}
