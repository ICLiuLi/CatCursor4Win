#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <chrono>
#include <string>
#include <fstream>
#include <random>
#include <memory>
#include "graphics.h"
#include "laser.h"
#include "update_ui.h"

constexpr double pi=3.141592653589793, tau=2*pi, restYaw=-pi/4;
constexpr int defaultRefreshHz=60, maxRefreshHz=120;
constexpr double restDelaySeconds=5;
constexpr double stopSwaySeconds=2.4;
constexpr double sitDownSeconds=.45, sitSeconds=15, standUpSeconds=.4;
constexpr double firstSitSway=2.5, secondSitSway=9.1, sitSwaySeconds=3.4;
constexpr double earReactionSeconds=.6;
constexpr double circleSeconds=2.1, lieDownSeconds=1.45;
constexpr double wakeSeconds=1.5, slowWakeSeconds=3.4, rearStretchSeconds=2.7;
constexpr double fastWakeLaunchSeconds=.24;
constexpr double lyingSeconds=20, dozeSeconds=1.1, sleepLoopSeconds=1, sleepTurnSeconds=2.1;
constexpr double fastWakeCursorSpeed=200; // DPI-normalized pixels per second.
constexpr double fastWakeCursorDistance=360; // DPI-normalized pixels.
constexpr double slowWakeSpeed=150; // DPI-normalized pixels per second.
constexpr double stopSpeed=4, slowWalkSpeed=30, walkSpeed=90, runSpeed=265;
constexpr std::array<int,4> opacityOptions{100,75,50,25};

std::wstring startupShortcut(){
    PWSTR folder=nullptr;
    const HRESULT result=SHGetKnownFolderPath(FOLDERID_Startup,0,nullptr,&folder);
    const std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> path(folder,CoTaskMemFree);
    if(FAILED(result))return {};
    return std::wstring(path.get())+L"\\CatCursor.lnk";
}

bool setStartupShortcut(const std::wstring& shortcut,bool enabled){
    if(shortcut.empty())return false;
    if(!enabled){
        if(DeleteFileW(shortcut.c_str()))return true;
        return GetLastError()==ERROR_FILE_NOT_FOUND;
    }
    std::wstring exe(32768,L'\0');
    const DWORD length=GetModuleFileNameW(nullptr,exe.data(),DWORD(exe.size()));
    if(!length || length>=exe.size())return false;
    exe.resize(length);
    const auto workingDirectory=exe.substr(0,exe.find_last_of(L'\\'));
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    return SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link))) &&
        SUCCEEDED(link->SetPath(exe.c_str())) &&
        SUCCEEDED(link->SetWorkingDirectory(workingDirectory.c_str())) &&
        SUCCEEDED(link.As(&file)) && SUCCEEDED(file->Save(shortcut.c_str(),TRUE));
}

double ease(double t){
    t=std::clamp(t,0.,1.);
    return t*t*(3-2*t);
}
double turn(double from,double to,double progress){
    return std::remainder(from+std::remainder(to-from,tau)*progress,tau);
}
double now(){
    using namespace std::chrono;
    static auto start=steady_clock::now();
    return duration<double>(steady_clock::now()-start).count();
}
struct Pet {
    Atlas atlas;
    Layer cat,yarn;
    HMONITOR screen=nullptr;
    RECT area{};
    int refreshHz=defaultRefreshHz;
    bool screenDirty=true;
    double nextDisplayCheck=0;
    double dpi=1,x=0,y=0,angle=restYaw,phase=0,lastMove=0,actionTime=-10;
    double ballX=0,ballY=0,vx=0,vy=0,spin=0,released=-10;
    double travelSpeed=0,pushSpeed=0,pushPhase=0;
    double stoppedAt=-1;
    double followAfter=-10,wakeCursorSpeed=0,wakeSampleTime=-1,wakeProgress=0,wakeFrameTime=0;
    bool rejoining=false,slowWakeFollow=false,fastWakeLaunch=false;
    double restStart=-1,restX=0,restY=0,restAngle=restYaw,approachYaw=restYaw,approachSeconds=0;
    bool walkHome=false,sleeping=false;
    bool seated=false,lyingDown=false;
    double restProgress=0,sleepRoll=0,sleepPoseStart=-1;
    Clip restClip{},riseLeadIn{};
    double riseProgress=0,riseLeadInSeconds=0,riseLeadInFrom=0,riseLeadInTo=0;
    int sleepLoopsBeforeTurn=0;
    bool sleepingOnBack=false;
    double firstEarFlick=0,earReactionPause=0;
    bool firstEarLeft=false;
    std::mt19937 random{std::random_device{}()};
    double lastTurn=-10;
    int direction=0,turns=0;
    int size=78;
    int opacityPercent=100;
    bool orange=false,drag=false;
    POINT last{},wakeCursor{};
    Clip action{};
    double duration=0;

    bool holdsPosition(double t) const {
        return rejoining && t<followAfter;
    }
    void startSleepPose(double t){
        sleepPoseStart=t;
        sleepLoopsBeforeTurn=std::uniform_int_distribution<int>(30,54)(random);
    }
    void play(Clip clip,double seconds,double t){
        if(holdsPosition(t))return;
        if(sleeping){
            if(sleepRoll>0 && sleepRoll<1){
                clip=black_sleepTurn;
                seconds=.9*std::min(sleepRoll,1-sleepRoll);
            }else{
                clip=sleepRoll==1?black_wakeFromBack:black_wake;
                seconds=wakeSeconds;
            }
            sleeping=false;
            wakeCursorSpeed=0;wakeSampleTime=-1;
            wakeProgress=0;wakeFrameTime=t;
        }else if(seated || lyingDown){
            riseLeadIn=restClip;
            riseLeadInFrom=restProgress;
            riseLeadInTo=0;
            riseLeadInSeconds=0;
            riseProgress=1;
            if(seated){
                if(restClip.first==black_sitDown.first)riseProgress=restProgress;
                else{
                    riseLeadInTo=std::round(restProgress);
                    riseLeadInSeconds=.48*std::abs(riseLeadInTo-restProgress);
                }
                clip=black_sitDown;
            }else if(restClip.first==black_lieDown.first){
                riseProgress=restProgress;
            }else if(restClip.first==black_doze.first){
                riseLeadInSeconds=.25*restProgress;
            }else{
                // The ears and tail are both at rest halfway through the reaction.
                riseLeadInTo=std::round(restProgress*2)*.5;
                riseLeadInSeconds=earReactionSeconds*std::abs(riseLeadInTo-restProgress);
            }
            if(!seated)clip=black_lieDown;
            seconds=riseLeadInSeconds+(seated?standUpSeconds:.5)*std::max(riseProgress,.05);
            seated=lyingDown=false;
        }
        action=clip;duration=seconds;actionTime=t;lastMove=t;restStart=-1;
        stoppedAt=-1;
        if(clip.first==black_spinFall.first || clip.first==black_roll.first || clip.first==black_wake.first ||
           clip.first==black_wakeFromBack.first || clip.first==black_sleepTurn.first ||
           clip.first==black_lieDown.first || clip.first==black_sitDown.first){
            followAfter=clip.first==black_lieDown.first?t:t+seconds;
            rejoining=true;
            slowWakeFollow=fastWakeLaunch=false;
            travelSpeed=0;
            if(clip.dirs>1){
                double directionStep=tau/clip.dirs;
                angle=std::round(angle/directionStep)*directionStep;
            }
        }
    }
    void riseFrame(double t,Clip& clip,double& progress) const {
        const double elapsed=t-actionTime;
        if(elapsed<riseLeadInSeconds){
            clip=riseLeadIn;
            progress=riseLeadInFrom+(riseLeadInTo-riseLeadInFrom)*elapsed/riseLeadInSeconds;
        }else{
            progress=riseProgress*(1-(elapsed-riseLeadInSeconds)/(duration-riseLeadInSeconds));
        }
    }
    void sampleWakeCursor(POINT p,double t){
        const bool stretchingFront=action.first==black_wake.first || action.first==black_wakeFromBack.first;
        const bool finishingRoll=action.first==black_sleepTurn.first;
        if(!rejoining || (!stretchingFront && !finishingRoll && !slowWakeFollow))return;
        if(wakeSampleTime>=0 && t>wakeSampleTime){
            double dt=t-wakeSampleTime;
            double speed=std::hypot(double(p.x)-wakeCursor.x,double(p.y)-wakeCursor.y)/(dpi*dt);
            wakeCursorSpeed+=(speed-wakeCursorSpeed)*(1-std::exp(-dt/.12));
        }
        wakeSampleTime=t;wakeCursor=p;
        const bool tooFar=std::hypot(double(p.x)-x,double(p.y)-y)>=fastWakeCursorDistance*dpi;
        if(finishingRoll){
            if(t>=followAfter){
                action=sleepRoll>.5?black_wakeFromBack:black_wake;
                actionTime=wakeFrameTime=t;
                duration=tooFar || wakeCursorSpeed>=fastWakeCursorSpeed?wakeSeconds:slowWakeSeconds;
                followAfter=t+duration;
            }
            return;
        }
        const bool fastChase=tooFar || (stretchingFront?wakeCursorSpeed>=fastWakeCursorSpeed:
                                      wakeCursorSpeed>1.25*slowWakeSpeed);
        if(stretchingFront){
            duration=fastChase?wakeSeconds:slowWakeSeconds;
            wakeProgress=std::min(1.,wakeProgress+std::max(0.,t-wakeFrameTime)/duration);
            wakeFrameTime=t;
            followAfter=t+(1-wakeProgress)*duration;
            if(wakeProgress<1)return;
            if(!fastChase){
                action=black_wakeRearStretch;actionTime=t;duration=rearStretchSeconds;
                followAfter=t+duration;
                slowWakeFollow=true;
            }else{
                action={};duration=0;
                fastWakeLaunch=true;
            }
        }else if(t>=followAfter && fastChase){
            slowWakeFollow=false;
            fastWakeLaunch=true;
            followAfter=t-fastWakeLaunchSeconds;
        }
    }
    void drop(double t){
        if(!drag)return;
        drag=false; released=t; lastMove=t; pushSpeed=pushPhase=0;
    }
    static int frame(Clip c,double yaw,double progress){
        int d=(int(std::round(yaw*c.dirs/tau))%c.dirs+c.dirs)%c.dirs;
        return c.first+d*c.count+std::clamp(int(progress*c.count),0,c.count-1);
    }
    static Clip gait(double speed,bool pushing){
        if(speed>runSpeed)return pushing?black_pushRun:black_run;
        if(speed>walkSpeed)return pushing?black_pushWalk:black_walk;
        if(speed>slowWalkSpeed)return pushing?black_pushSlowWalk:black_slowWalk;
        if(speed>stopSpeed)return pushing?black_pushLastStep:black_lastStep;
        return pushing?black_stretch:black_idle;
    }
    void bound(double& px,double& py,double s) const {
        px=std::clamp(px,area.left+std::min(32*s,(area.right-area.left)/2.),
                         area.right-std::min(32*s,(area.right-area.left)/2.));
        py=std::clamp(py,area.top+std::min(80*s,(area.bottom-area.top)/2.),
                         area.bottom-std::min(12*s,(area.bottom-area.top)/2.));
    }
    void updateScreen(POINT p,double t){
        if(screen && (sleeping||seated||lyingDown) && (p.x!=last.x || p.y!=last.y))play(black_wake,wakeSeconds,t);
        sampleWakeCursor(p,t);
        if(screen && holdsPosition(t))p={LONG(std::round(x)),LONG(std::round(y))};
        auto monitor=MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST);
        if(monitor==screen && !screenDirty && t<nextDisplayCheck)return;
        MONITORINFOEX info{};info.cbSize=sizeof(info);
        if(!GetMonitorInfo(monitor,&info))return;
        UINT a=96,b=96;GetDpiForMonitor(monitor,MDT_EFFECTIVE_DPI,&a,&b);
        bool initial=screen==nullptr;
        bool moved=monitor!=screen || !EqualRect(&area,&info.rcMonitor) || dpi!=a/96.;
        screen=monitor;area=info.rcMonitor;dpi=a/96.;
        screenDirty=false;nextDisplayCheck=t+2;
        DEVMODE mode{};mode.dmSize=sizeof(mode);
        refreshHz=defaultRefreshHz;
        if(EnumDisplaySettings(info.szDevice,ENUM_CURRENT_SETTINGS,&mode) && mode.dmDisplayFrequency>1){
            refreshHz=int(std::min(mode.dmDisplayFrequency,DWORD(maxRefreshHz)));
        }
        if(initial || (moved && !rejoining)){
            double s=dpi*size/100.;
            x=p.x+36*s;y=p.y-10*s;last=p;lastMove=t;
            bound(x,y,s);
            sleeping=seated=lyingDown=false;released=-10;stoppedAt=-1;vx=vy=travelSpeed=pushSpeed=0;
            if(rejoining){rejoining=slowWakeFollow=fastWakeLaunch=false;duration=0;}
        }
        if(moved)restStart=-1;
    }
    double lieDownEndTime() const {
        return approachSeconds+sitDownSeconds+sitSeconds+standUpSeconds+circleSeconds+lieDownSeconds;
    }
    void rest(double t,double s,double homeX,double homeY,Clip& clip,double& progress,int& hz){
        hz=30;
        if(restStart<0){
            restStart=t;restX=x;restY=y;restAngle=angle;
            sleepPoseStart=-1;sleepRoll=0;sleepingOnBack=false;
            firstEarFlick=std::uniform_real_distribution<double>(2.5,3.5)(random);
            earReactionPause=std::uniform_real_distribution<double>(2.6,3.3)(random);
            firstEarLeft=std::bernoulli_distribution(.5)(random);
            double distance=std::hypot(homeX-x,homeY-y);
            walkHome=distance>2*s;
            approachYaw=walkHome?std::atan2(homeX-x,(homeY-y)/.55):restYaw;
            approachSeconds=.4+std::min(.45,distance/(90*s));
        }
        double elapsed=t-restStart;
        if(elapsed<approachSeconds){
            double u=elapsed/approachSeconds;
            double walk=ease((u-.15)/.7);
            progress=.5;
            x=restX+(homeX-restX)*walk;y=restY+(homeY-restY)*walk;
            angle=turn(restAngle,approachYaw,ease(u/.25));
            angle=turn(angle,restYaw,ease((u-.72)/.28));
            if(walkHome && walk>0 && walk<1){
                clip=(u<.28 || u>.72)?black_lastStep:black_slowWalk;
                progress=std::fmod(walk*1.5,1.);
            }
            return;
        }
        x=homeX;y=homeY;angle=restYaw;
        double sitDownEnd=approachSeconds+sitDownSeconds;
        double sitEnd=sitDownEnd+sitSeconds;
        double standUpEnd=sitEnd+standUpSeconds;
        double circleEnd=standUpEnd+circleSeconds;
        double lieDownEnd=lieDownEndTime();
        if(elapsed<sitDownEnd){
            clip=black_sitDown;progress=(elapsed-approachSeconds)/sitDownSeconds;
        }else if(elapsed<sitEnd){
            clip=black_sit;
            const double seatedTime=elapsed-sitDownEnd;
            const double swayStart=seatedTime<secondSitSway?firstSitSway:secondSitSway;
            progress=std::clamp((seatedTime-swayStart)/sitSwaySeconds,0.,1.);
        }else if(elapsed<standUpEnd){
            clip=black_sitDown;progress=1-(elapsed-sitEnd)/standUpSeconds;
        }else if(elapsed<circleEnd){
            progress=(elapsed-standUpEnd)/circleSeconds;
            double yaw=restYaw+tau*ease(progress);
            x+=13*s*(std::cos(restYaw)-std::cos(yaw));
            y+=13*s*.55*(std::sin(yaw)-std::sin(restYaw));
            angle=std::remainder(yaw,tau);
            bound(x,y,s);
            clip=black_circle;
        }else if(elapsed<lieDownEnd){
            clip=black_lieDown;progress=(elapsed-circleEnd)/lieDownSeconds;hz=24;
        }else if(elapsed<lieDownEnd+lyingSeconds){
            clip=black_lieDown;progress=1;hz=10;
            const double lyingTime=elapsed-lieDownEnd;
            const double sinceFirst=lyingTime-firstEarFlick;
            if(sinceFirst>=0){
                const double period=earReactionSeconds+earReactionPause;
                const int flick=int(sinceFirst/period);
                const double start=firstEarFlick+flick*period;
                const double age=lyingTime-start;
                if(age<earReactionSeconds && start+earReactionSeconds<=lyingSeconds){
                    clip=(firstEarLeft==(flick%2==0))?black_earFlickLeft:black_earFlickRight;
                    progress=age/earReactionSeconds;hz=30;
                }
            }
        }else if(elapsed<lieDownEnd+lyingSeconds+dozeSeconds){
            clip=black_doze;progress=(elapsed-lieDownEnd-lyingSeconds)/dozeSeconds;hz=24;
        }else{
            if(sleepPoseStart<0)startSleepPose(t);
            double poseTime=t-sleepPoseStart;
            const double changeTime=sleepLoopsBeforeTurn*sleepLoopSeconds;
            if(poseTime>=changeTime+sleepTurnSeconds){
                sleepingOnBack=!sleepingOnBack;
                startSleepPose(t);
                poseTime=0;
            }
            if(poseTime>=changeTime){
                double u=(poseTime-changeTime)/sleepTurnSeconds;
                progress=sleepRoll=sleepingOnBack?1-u:u;
                clip=black_sleepTurn;hz=24;
            }else{
                sleepRoll=sleepingOnBack?1:0;
                clip=sleepingOnBack?black_sleepOnBack:black_sleep;
                progress=std::fmod(poseTime/sleepLoopSeconds,1.);hz=10;
            }
        }
    }
    double render(POINT p,double t,double dt,bool highPerformance=false){
        double s=dpi*size/100.;
        double dx=p.x-last.x,dy=p.y-last.y;
        if(dx||dy){
            lastMove=t;
            if(!drag && !holdsPosition(t) && std::abs(dx)>360*dpi*dt){
                int sign=dx>0?1:-1;
                if(sign!=direction){
                    turns=t-lastTurn<.19?turns+1:1;
                    direction=sign;lastTurn=t;
                    if(turns>=6 && t-actionTime>2){
                        play(black_spinFall,2.2,t);turns=0;
                    }
                }
            }
        }
        last=p;
        double quiet=t-lastMove;
        Clip clip=black_idle;
        double progress=.5;
        int hz=maxRefreshHz;
        if(holdsPosition(t)){
            clip=action;progress=(t-actionTime)/duration;
            if(clip.first==black_sitDown.first)riseFrame(t,clip,progress);
            if(clip.first==black_wake.first || clip.first==black_wakeFromBack.first)progress=wakeProgress;
            if(clip.first==black_sleepTurn.first){
                progress=sleepRoll+((sleepRoll>.5?1.:0.)-sleepRoll)*progress;
                hz=24;
            }
        }else if(!drag && !rejoining && t-actionTime>=duration && quiet>=restDelaySeconds &&
                 (restStart>=0 || travelSpeed<stopSpeed)){
            double homeX=p.x-36*s*std::sin(restYaw),homeY=p.y-36*s*.42*std::cos(restYaw);
            bound(homeX,homeY,s);
            rest(t,s,homeX,homeY,clip,progress,hz);
        }else{
            restStart=-1;
            double ax=p.x-x,ay=p.y-y;
            if((dx||dy||drag||rejoining) && std::hypot(ax,ay)>6*s){
                double yaw=std::atan2(ax,ay/.55);
                angle+=std::clamp(std::remainder(yaw-angle,tau),-14*dt,14*dt);
                angle=std::remainder(angle,tau);
            }
            double gap=(drag?48:36)*s;
            double tx=p.x-gap*std::sin(angle),ty=p.y-gap*.42*std::cos(angle);
            bound(tx,ty,s);
            double follow=1-std::exp(-dt*(drag?28:15));
            if(fastWakeLaunch){
                // Blend into ordinary tracking even when the pointer is still far away.
                const double launch=ease((t-followAfter)/fastWakeLaunchSeconds);
                follow*=launch;
                if(launch>=1){
                    rejoining=fastWakeLaunch=false;lastMove=t;
                }
            }else if(rejoining){
                double distance=std::hypot(tx-x,ty-y);
                double ramp=ease((t-followAfter)/.22);
                double limit=slowWakeFollow?slowWakeSpeed*dpi:1100*s;
                if(distance>0)follow=std::min(follow,limit*dt/distance)*ramp;
                const bool caught=slowWakeFollow?distance<=6*s && wakeCursorSpeed<=stopSpeed:distance<=60*s;
                if(ramp>=1 && caught){
                    rejoining=slowWakeFollow=false;lastMove=t;
                }
            }
            double stepX=(tx-x)*follow,stepY=(ty-y)*follow;
            x+=stepX;y+=stepY;
            travelSpeed+=(std::hypot(stepX,stepY)/(s*dt)-travelSpeed)*(1-std::exp(-dt*18));
            if(drag){
                pushSpeed+=(std::hypot(dx,dy)/(s*dt)-pushSpeed)*(1-std::exp(-dt*23));
                clip=gait(pushSpeed,true);
                if(pushSpeed>stopSpeed){
                    pushPhase=std::fmod(pushPhase+dt*std::clamp(pushSpeed/95,.6,2.27),1.);
                    progress=pushPhase;
                }
            }else if(t-actionTime<duration){
                clip=action;progress=(t-actionTime)/duration;
                if(clip.first==black_lieDown.first)riseFrame(t,clip,progress);
            }else if(travelSpeed>stopSpeed){
                double gaitSpeed=slowWakeFollow?std::min(travelSpeed,walkSpeed):travelSpeed;
                clip=gait(gaitSpeed,false);
                phase=std::fmod(phase+dt*std::clamp(gaitSpeed/95,.6,2.27),1.);
                progress=phase;
            }else if(!rejoining && !(dx||dy)){
                if(stoppedAt<0)stoppedAt=t;
                const double elapsed=t-stoppedAt;
                const double cycle=std::fmod(elapsed/stopSwaySeconds+.25,1.);
                const double sway=.5-std::abs(2*cycle-1);
                const double weight=ease(elapsed/.24)*ease((restDelaySeconds-quiet)/.55);
                progress=.5+sway*weight;
                hz=30;
            }
        }
        if(clip.first!=black_idle.first || dx || dy)stoppedAt=-1;
        sleeping=!rejoining && (clip.first==black_sleep.first || clip.first==black_sleepOnBack.first || clip.first==black_sleepTurn.first);
        seated=restStart>=0 && (clip.first==black_sit.first || clip.first==black_sitDown.first);
        lyingDown=restStart>=0 && (clip.first==black_lieDown.first || clip.first==black_doze.first ||
                                 clip.first==black_earFlickLeft.first || clip.first==black_earFlickRight.first);
        if(seated || lyingDown){restClip=clip;restProgress=progress;}
        int id=frame(clip,angle,progress)+(orange?coatOffset:0);
        cat.show(atlas,id,s/2,x,y,(255*opacityPercent+50)/100);
        if(drag || t-released<.9){
            if(drag){
                double blend=1-std::exp(-26*dt);
                vx=std::clamp(vx+blend*(dx/dt-vx),-1100*s,1100*s);
                vy=std::clamp(vy+blend*(dy/dt-vy),-1100*s,1100*s);
                ballX=p.x;ballY=p.y+16*s;
            }else{
                vx*=std::exp(-5*dt);vy*=std::exp(-5*dt);
                ballX+=vx*dt;ballY+=vy*dt;
            }
            spin=std::fmod(spin+std::hypot(vx,vy)*dt/(tau*17*s),1.);
            int alpha=drag?255:int(255*std::min(1.,(.9-t+released)*2));
            yarn.show(atlas,frame(ball,0,spin),s/2,ballX,ballY,alpha);
            hz=maxRefreshHz;
        }else yarn.hide();
        return 1./(highPerformance?maxRefreshHz:hz);
    }
};

struct App {
    Pet pet;
    Laser laser;
    update::Dialog updater;
    NOTIFYICONDATA tray{};
    HWND control=nullptr;
    HANDLE timer=nullptr;
    UINT taskbar=RegisterWindowMessage(L"TaskbarCreated");
    bool paused=false,held=false,dirty=true,quit=false,benchmark=false,failed=false;
    bool highPerformance=false;
    int benchmarkHz=0;
    POINT down{};
    double fps=0;
    std::wstring prefs;
    void setHighPerformance(bool enabled){
        highPerformance=enabled;
        pet.atlas.setHighPerformance(enabled);
        dirty=true;
    }
    int targetHz() const {
        if(benchmarkHz)return benchmarkHz;
        return highPerformance?pet.refreshHz:std::min(pet.refreshHz,defaultRefreshHz);
    }
    void settings(bool save){
        if(save){
            std::ofstream file(prefs.c_str());
            file<<(pet.orange?"orange":"black")<<"\n"<<pet.size<<"\n"
                <<"highPerformance "<<highPerformance<<"\n"
                <<"opacity "<<pet.opacityPercent<<"\n";
        }else{
            std::ifstream file(prefs.c_str());
            std::string coat;int s;
            if(file>>coat>>s){
                pet.orange=coat=="orange";
                if(s==55||s==78||s==116)pet.size=s;
                std::string setting;
                int value=0;
                while(file>>setting>>value){
                    if(setting=="highPerformance")setHighPerformance(value==1);
                    if(setting=="opacity" &&
                       std::find(opacityOptions.begin(),opacityOptions.end(),value)!=opacityOptions.end()){
                        pet.opacityPercent=value;
                    }
                }
            }
        }
    }
    void pause(){
        paused=!paused;held=pet.drag=false;
        if(paused){
            wcscpy_s(tray.szTip,L"猫猫光标 · 已暂停");
            Shell_NotifyIcon(NIM_MODIFY,&tray);
            laser.set(0);pet.cat.hide();pet.yarn.hide();
            CancelWaitableTimer(timer);
        }else{
            pet.screen=nullptr;dirty=true;
        }
    }
    void menu(){
        HMENU m=CreatePopupMenu();
        auto add=[&](UINT id,const wchar_t* name,bool on=false){
            AppendMenu(m,MF_STRING|(on?MF_CHECKED:0),id,name);
        };
        add(1,L"黑猫",!pet.orange);add(2,L"橘猫",pet.orange);
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
        add(55,L"小",pet.size==55);add(78,L"中",pet.size==78);add(116,L"大",pet.size==116);
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
        constexpr UINT highPerformanceItem=5;
        constexpr UINT startupItem=6, updateItem=7, opacityItem=200;
        HMENU opacityMenu=CreatePopupMenu();
        for(unsigned i=0;i<opacityOptions.size();++i){
            const int value=opacityOptions[i];
            auto label=std::to_wstring(value)+L"%";
            AppendMenuW(opacityMenu,MF_STRING|(pet.opacityPercent==value?MF_CHECKED:0),
                        opacityItem+i,label.c_str());
        }
        if(!AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(opacityMenu),L"猫咪不透明度")){
            DestroyMenu(opacityMenu);
        }
        add(highPerformanceItem,L"高性能模式（最高 120 FPS）",highPerformance);
        const auto shortcut=startupShortcut();
        const DWORD attributes=GetFileAttributesW(shortcut.c_str());
        const bool startsOnLogin=attributes!=INVALID_FILE_ATTRIBUTES && !(attributes&FILE_ATTRIBUTE_DIRECTORY);
        add(startupItem,L"开机自启动",startsOnLogin);
        add(updateItem,L"检查更新");
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
        add(3,paused?L"恢复猫猫光标":L"暂停并恢复系统指针");add(4,L"退出");
        POINT p{};GetCursorPos(&p);SetForegroundWindow(control);
        UINT id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,control,nullptr);
        DestroyMenu(m);PostMessage(control,WM_NULL,0,0);
        if(id==3)pause();
        if(id==4)quit=true;
        if(id==1||id==2)pet.orange=id==2;
        if(id==55||id==78||id==116)pet.size=id;
        if(id==highPerformanceItem)setHighPerformance(!highPerformance);
        if(id>=opacityItem && id<opacityItem+opacityOptions.size())pet.opacityPercent=opacityOptions[id-opacityItem];
        if(id==startupItem && !setStartupShortcut(shortcut,!startsOnLogin)){
            MessageBoxW(control,L"无法更新开机自启动设置。",L"猫猫光标",MB_OK|MB_ICONWARNING);
        }
        if(id==updateItem)updater.show(control);
        if(id && id!=startupItem && id!=updateItem)settings(true);
        dirty=true;
    }
    void input(HRAWINPUT h){
        if(paused||benchmark)return;
        RAWINPUT ri{};UINT len=sizeof(ri);
        if(GetRawInputData(h,RID_INPUT,&ri,&len,sizeof(RAWINPUTHEADER))==UINT(-1))return;
        auto& m=ri.data.mouse;
        auto f=m.usButtonFlags;
        if(!f&&!m.lLastX&&!m.lLastY)return;
        dirty=true;
        if(!f)return;
        double t=now();
        if(f&RI_MOUSE_LEFT_BUTTON_DOWN){
            GetCursorPos(&down);held=true;pet.play(black_pawLeft,.42,t);
        }
        if(f&RI_MOUSE_LEFT_BUTTON_UP){held=false;pet.drop(t);laser.set(1);}
        if(f&RI_MOUSE_RIGHT_BUTTON_DOWN)pet.play(black_pawRight,.42,t);
        if(f&RI_MOUSE_MIDDLE_BUTTON_DOWN)pet.play(black_pawBoth,.52,t);
        if(!pet.drag && (f&(RI_MOUSE_WHEEL|RI_MOUSE_HWHEEL))){
            if(pet.action.first!=black_roll.first || t-pet.actionTime>=.64)
                pet.play(black_roll,.64,t);
        }
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
        auto self=reinterpret_cast<App*>(GetWindowLongPtr(w,GWLP_USERDATA));
        if(self)try{
            if(msg==update::readyMessage){
                if(self->updater.install(self->laser.guard))self->quit=true;
                return 0;
            }
            if(msg==WM_INPUT)self->input(reinterpret_cast<HRAWINPUT>(lp));
            if(msg==WM_DISPLAYCHANGE || (msg==WM_DPICHANGED && w==self->control)){
                self->pet.screenDirty=true;
                self->dirty=true;
            }
            if(msg==WM_APP+1){
                if(lp==WM_RBUTTONUP)self->menu();
                if(lp==WM_LBUTTONDBLCLK)self->pause();
            }
            if(msg==self->taskbar&&!self->benchmark)Shell_NotifyIcon(NIM_ADD,&self->tray);
            if(msg==WM_CLOSE||msg==WM_ENDSESSION){self->quit=true;return 0;}
        }catch(...){self->failed=self->quit=true;}
        return DefWindowProc(w,msg,wp,lp);
    }
    void init(HINSTANCE instance){
        pet.atlas.init();
        WNDCLASS cls{};
        cls.lpfnWndProc=proc;cls.hInstance=instance;cls.lpszClassName=L"CatCursor.Native";
        check(RegisterClass(&cls)!=0);
        auto window=[&](DWORD extra){
            HWND w=CreateWindowEx(WS_EX_TOOLWINDOW|extra,cls.lpszClassName,L"CatCursor",
                WS_POPUP,0,0,1,1,nullptr,nullptr,instance,nullptr);
            check(w!=nullptr);
            SetWindowLongPtr(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
            return w;
        };
        control=window(0);
        DWORD overlay=WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_LAYERED|WS_EX_TOPMOST;
        pet.cat.hwnd=window(overlay);pet.yarn.hwnd=window(overlay);
        timer=CreateWaitableTimerEx(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
        if(!timer)timer=CreateWaitableTimer(nullptr,FALSE,nullptr);
        check(timer!=nullptr);
        wchar_t folder[MAX_PATH]{};
        GetEnvironmentVariable(L"LOCALAPPDATA",folder,MAX_PATH);
        prefs=std::wstring(folder)+L"\\CatCursor";
        CreateDirectory(prefs.c_str(),nullptr);prefs+=L"\\preferences.txt";
        settings(false);
        if(benchmarkHz)setHighPerformance(benchmarkHz==maxRefreshHz);
        if(benchmark)return;
        laser.init();
        RAWINPUTDEVICE mouse{1,2,RIDEV_INPUTSINK,control};
        check(RegisterRawInputDevices(&mouse,1,sizeof(mouse))!=FALSE);
        tray.cbSize=sizeof(tray);tray.hWnd=control;tray.uID=1;
        tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;tray.uCallbackMessage=WM_APP+1;
        tray.hIcon=LoadIcon(instance,MAKEINTRESOURCE(101));
        wcscpy_s(tray.szTip,L"猫猫光标");
        check(Shell_NotifyIcon(NIM_ADD,&tray)!=FALSE);
    }
    ~App(){
        laser.set(0);
        if(tray.hWnd)Shell_NotifyIcon(NIM_DELETE,&tray);
        if(timer)CloseHandle(timer);
        for(auto w:{pet.cat.hwnd,pet.yarn.hwnd,control})if(w)DestroyWindow(w);
    }
    void run(HANDLE ready=nullptr,HANDLE helper=nullptr){
        double last=-1,deadline=0,armed=-1,report=0,shortest=1;
        int frames=0,total=0,peakHz=0;
        HANDLE waits[]{timer,laser.guard};
        int count=benchmark?1:2;
        double start=now();
        while(!quit){
            MSG msg;
            for(int i=0;i<64 && PeekMessage(&msg,nullptr,0,0,PM_REMOVE);++i){
                if(updater.translate(msg))continue;
                TranslateMessage(&msg);DispatchMessage(&msg);
            }
            if(quit)break;
            double t=now();
            if(!paused){
                if(dirty){deadline=std::min(deadline,last+1./targetHz());dirty=false;}
                if(t>=deadline){
                    POINT p=pet.last;GetCursorPos(&p);
                    if(benchmark){
                        double u=t-start;
                        if(u>=10){
                            std::ofstream out("benchmark.txt");
                            out<<"seconds "<<u<<" frames "<<total<<" fps "<<total/u
                               <<" minimum_interval_ms "<<shortest*1000<<" target_hz "<<peakHz<<"\n";
                            check(total>0 && shortest+1e-9>=1./peakHz);break;
                        }
                        p={LONG(700+350*sin(u*4)),LONG(600+210*sin(u*6))};
                    }
                    pet.updateScreen(p,t);
                    int hz=targetHz();
                    double interval=1./hz;
                    deadline=std::max(deadline,last+interval);
                    if(t>=deadline){
                        peakHz=std::max(peakHz,hz);
                        if(benchmark){
                            double u=t-start;
                            if(u>=6)pet.drop(t);
                            else pet.drag=u>=3;
                            pet.orange=u>=7;
                            if(u>=8&&pet.actionTime<0)pet.play(black_roll,.64,t);
                        }else{
                            if(held && !(GetAsyncKeyState(VK_LBUTTON)&0x8000)){
                                held=false;pet.drop(t);
                            }
                            if(held && !pet.holdsPosition(t) && std::hypot(p.x-down.x,p.y-down.y)>=3)pet.drag=true;
                        }
                        double dt=std::clamp(t-last,.001,.1);
                        double period=pet.render(p,t,dt,highPerformance);
                        if(!benchmark)laser.set(pet.drag?2:1);
                        if(ready){
                            SetEvent(ready);
                            ready=nullptr;
                        }
                        if(helper){
                            update::cleanHelper(helper);
                            helper=nullptr;
                        }
                        if(total)shortest=std::min(shortest,t-last);
                        ++total;++frames;last=t;deadline=t+std::max(interval,period);
                        if(!benchmark&&t-report>=2){
                            fps=frames/(t-report);frames=0;report=t;
                            swprintf_s(tray.szTip,L"猫猫光标 · %.1f FPS",fps);
                            Shell_NotifyIcon(NIM_MODIFY,&tray);
                        }
                    }
                }
                // Never catch up with a burst after a missed deadline.
                if(armed!=deadline){
                    LARGE_INTEGER due;
                    due.QuadPart=-std::max(1LL,(long long)std::ceil((deadline-now())*1e7));
                    check(SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)!=FALSE);
                    armed=deadline;
                }
            }else armed=-1;
            DWORD result=MsgWaitForMultipleObjectsEx(count,waits,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            if(result==WAIT_OBJECT_0)armed=-1;
            check(result!=WAIT_FAILED && (benchmark || result!=WAIT_OBJECT_0+1));
        }
        check(!failed);
    }
};

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int){
    if(!wcsncmp(args,L"--guard ",8))return guardMain(args);
    if(!wcscmp(args,L"--restore"))return restoreScheme()?0:1;
    wchar_t readyText[32]{},helperText[32]{};
    const bool updated=swscanf_s(args,L"--update-ready %31ls %31ls",readyText,32u,helperText,32u)==2;
    const bool cleanup=!updated && swscanf_s(args,L"--update-cleanup %31ls",helperText,32u)==1;
    update::Handle ready(updated?update::parseHandle(readyText):nullptr);
    update::Handle helper(updated||cleanup?update::parseHandle(helperText):nullptr);
    if(ready)SetHandleInformation(ready.get(),HANDLE_FLAG_INHERIT,0);
    if(helper)SetHandleInformation(helper.get(),HANDLE_FLAG_INHERIT,0);
    int benchmarkHz=!wcscmp(args,L"--benchmark 120")?maxRefreshHz:
                    !wcscmp(args,L"--benchmark 60")?defaultRefreshHz:0;
    bool benchmark=benchmarkHz || !wcscmp(args,L"--benchmark");
    HANDLE single=CreateMutex(nullptr,FALSE,benchmark?L"Local\\CatCursor.Windows.Benchmark":L"Local\\CatCursor.Windows");
    if(!single)return 2;
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(single);return 2;}
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))){CloseHandle(single);return 1;}
    int code=0;
    try{
        App app;
        app.benchmark=benchmark;app.benchmarkHz=benchmarkHz;
        app.init(instance);
        app.run(ready && helper?ready.get():nullptr,helper.get());
    }catch(...){
        code=1;
        if(!*args)MessageBox(nullptr,L"猫猫光标运行失败，已尝试恢复系统指针。",L"猫猫光标",MB_ICONERROR);
    }
    CoUninitialize();CloseHandle(single);return code;
}
