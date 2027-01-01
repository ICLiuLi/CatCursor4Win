#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <wtsapi32.h>
#include <chrono>
#include <string>
#include <fstream>
#include <random>
#include <memory>
#include "graphics.h"
#include "laser.h"
#include "update_ui.h"
#include "resource.h"

constexpr double pi=3.141592653589793, tau=2*pi, restYaw=-pi/4;
constexpr int defaultRefreshHz=60, maxRefreshHz=120;
constexpr double restDelaySeconds=5;
constexpr double restingCursorProbeSeconds=.25;
constexpr double stopSwaySeconds=2.4;
constexpr double sitDownSeconds=.45, sitSeconds=15, standUpSeconds=.4;
constexpr double firstSitSway=2.5, secondSitSway=9.1, sitSwaySeconds=3.4;
constexpr double earReactionSeconds=.6;
constexpr double circleSeconds=2.1, lieDownSeconds=1.45;
constexpr double wakeSeconds=1.5, slowWakeSeconds=3.4;
constexpr double stretchHoldSeconds=.6;
// The baked clips contain a plateau at full extension. Time it in seconds.
constexpr double frontStretchPeak=.64, frontStretchRelease=.80;
constexpr double rearStretchPeak=.42, rearStretchRelease=.62, rearStretchClipSeconds=2.7;
constexpr double rearStretchReachScale=1.5, rearStretchRecoveryScale=1.5;
constexpr double rearStretchHoldAt=rearStretchPeak*rearStretchClipSeconds*rearStretchReachScale;
constexpr double rearStretchRecoveryClipSeconds=rearStretchClipSeconds*rearStretchRecoveryScale;
constexpr double rearStretchSeconds=rearStretchHoldAt+stretchHoldSeconds+(1-rearStretchRelease)*rearStretchRecoveryClipSeconds;
constexpr double fastWakeLaunchSeconds=1.;
constexpr double pursuitBlendSeconds=.4;
constexpr double pursuitAcceleration=6000.; // DPI-normalized pixels per second squared.
constexpr double followStepSeconds=.16;
constexpr double lyingSeconds=20, dozeSeconds=1.1, sleepLoopSeconds=1, sleepTurnSeconds=2.1;
constexpr double fastWakeCursorSpeed=200; // DPI-normalized pixels per second.
constexpr double fastWakeCursorDistance=360; // DPI-normalized pixels.
constexpr double slowWakeSpeed=150; // DPI-normalized pixels per second.
constexpr double stopSpeed=4, slowWalkSpeed=30, walkSpeed=90, runSpeed=265;
constexpr int minOpacityPercent=25,maxOpacityPercent=100;

enum class TightFollowAction { RestPosition, Sit, Prone, Wake, Dizzy, BoardExit, Count };
struct TightFollowOption {TightFollowAction action;const char* key;const wchar_t* label;bool checked;};
constexpr TightFollowOption tightFollowOptions[]={
    {TightFollowAction::RestPosition,"tightRestPosition",L"停步后就近休息",false},
    {TightFollowAction::Sit,"tightSit",L"坐姿后直接跟随",true},
    {TightFollowAction::Prone,"tightProne",L"趴姿后直接跟随",true},
    {TightFollowAction::Wake,"tightWake",L"睡醒后跳过伸展和慢追",true},
    {TightFollowAction::Dizzy,"tightDizzy",L"眩晕转圈时继续跟随",false},
    {TightFollowAction::BoardExit,"tightBoardExit",L"三花德文加快下板",false},
};
struct TightFollow {
    bool enabled=false;
    std::array<bool,static_cast<size_t>(TightFollowAction::Count)> selected{};
    TightFollow(){
        for(const auto& option:tightFollowOptions)selected[static_cast<size_t>(option.action)]=option.checked;
    }
    bool applies(TightFollowAction action) const {return enabled && selected[static_cast<size_t>(action)];}
};

enum class Coat {
    Black, Orange,
#ifdef CATCURSOR_FULL
    Silver, Devon, Longhair,
#endif
};
struct CoatOption {Coat coat;const char* key;const wchar_t* label;UINT menu;};
constexpr CoatOption coatOptions[]={
    {Coat::Black,"black",L"黑猫",1},
    {Coat::Orange,"orange",L"橘猫",2},
#ifdef CATCURSOR_FULL
    {Coat::Silver,"silver",L"银渐层",8},
    {Coat::Devon,"devon",L"三花德文",9},
    {Coat::Longhair,"longhair",L"蓝灰英长",10},
#endif
};

struct BreedSleepPose {
    Clip sleep, turn, wake, recover, rear, rearRecover;
    double turnSeconds, recoverSeconds, rearSeconds, rearRecoverSeconds;
};
#ifdef CATCURSOR_FULL
constexpr BreedSleepPose devonSleepPoses[]={
    {devon_sleep0,devon_turn0,devon_wake0,devon_recover0,devon_stretchRear0,devon_rearRecover0,
        devon_turn0Seconds,devon_recover0Seconds,devon_stretchRear0Seconds,devon_rearRecover0Seconds},
    {devon_sleep1,devon_turn1,devon_wake1,devon_recover1,devon_stretchRear1,devon_rearRecover1,
        devon_turn1Seconds,devon_recover1Seconds,devon_stretchRear1Seconds,devon_rearRecover1Seconds},
};
constexpr BreedSleepPose longhairSleepPoses[]={
    {longhair_sleep0,longhair_turn0,longhair_wake0,longhair_recover0,longhair_stretchRear0,longhair_rearRecover0,
        longhair_turn0Seconds,longhair_recover0Seconds,longhair_stretchRear0Seconds,longhair_rearRecover0Seconds},
    {longhair_sleep1,longhair_turn1,longhair_wake1,longhair_recover1,longhair_stretchRear1,longhair_rearRecover1,
        longhair_turn1Seconds,longhair_recover1Seconds,longhair_stretchRear1Seconds,longhair_rearRecover1Seconds},
    {longhair_sleep2,longhair_turn2,longhair_wake2,longhair_recover2,longhair_stretchRear2,longhair_rearRecover2,
        longhair_turn2Seconds,longhair_recover2Seconds,longhair_stretchRear2Seconds,longhair_rearRecover2Seconds},
};
#endif
struct BreedRest {
    Clip sitDown,sit,lieDown,prone,chinLower,chinDown,doze,lookLeft,lookRight,followSit,followProne,followChin,jump;
    double sitDownSeconds,lieSeconds,dozeSeconds,lookSeconds,followSitSeconds,followProneSeconds,followChinSeconds,jumpSeconds;
    const BreedSleepPose* sleep;
    int sleepCount;
    double chinLowerSeconds=0;
    double boardApproach=.25,boardExitX=0,boardExitY=0,boardTop=0,boardRight=0;
};
#ifdef CATCURSOR_FULL
constexpr BreedSleepPose silverSleepPoses[]={
    {silver_sleep,silver_curlUp,silver_wakeProne,silver_recoverProne,silver_stretchRearProne,silver_rearRecoverProne,
        silver_curlUpSeconds,silver_recoverProneSeconds,silver_stretchRearProneSeconds,silver_rearRecoverProneSeconds},
    {silver_curledSleep,silver_rollOnBack,silver_wakeCurl,silver_recoverCurl,silver_stretchRearCurl,silver_rearRecoverCurl,
        silver_rollOnBackSeconds,silver_recoverCurlSeconds,silver_stretchRearCurlSeconds,silver_rearRecoverCurlSeconds},
    {silver_sleepOnBack,silver_rollToProne,silver_wakeBack,silver_recoverBack,silver_stretchRearBack,silver_rearRecoverBack,
        silver_rollToProneSeconds,silver_recoverBackSeconds,silver_stretchRearBackSeconds,silver_rearRecoverBackSeconds},
};
constexpr BreedRest silverRest{
    silver_sitDown,silver_sit,silver_lieDown,silver_prone,silver_lowerChin,silver_chinDown,silver_doze,
    {},{},silver_followFromSit,silver_followFromProne,silver_followFromChinDown,{},
    silver_sitDownSeconds,silver_lieDownSeconds,silver_dozeSeconds,0,
    silver_followFromSitSeconds,silver_followFromProneSeconds,silver_followFromChinDownSeconds,0,silverSleepPoses,3,
    silver_lowerChinSeconds,
};
constexpr BreedRest devonRest{
    devon_sitDown,devon_sit,devon_lieDown,devon_prone,{},{},devon_doze,
    devon_lookLeft,devon_lookRight,devon_followFromSit,devon_followFromProne,{},devon_jumpAfterWake,
    devon_sitDownSeconds,devon_lieDownSeconds,devon_dozeSeconds,devon_lookLeftSeconds,
    devon_followFromSitSeconds,devon_followFromProneSeconds,0,devon_jumpAfterWakeSeconds,devonSleepPoses,2,
    0,devon_boardApproach,devon_boardExitX,devon_boardExitY,devon_boardTop,devon_boardRight,
};
constexpr double breedFastFrontSeconds=silver_wakeProneSeconds, breedSlowFrontSeconds=silver_slowFrontSeconds;
constexpr double breedStretchHoldSeconds=silver_frontHoldSeconds;
constexpr BreedRest longhairRest{
    longhair_sitDown,longhair_sit,longhair_lieDown,longhair_prone,{},{},longhair_doze,
    longhair_lookLeft,longhair_lookRight,longhair_followFromSit,longhair_followFromProne,{},{},
    longhair_sitDownSeconds,longhair_lieDownSeconds,longhair_dozeSeconds,longhair_lookLeftSeconds,
    longhair_followFromSitSeconds,longhair_followFromProneSeconds,0,0,longhairSleepPoses,3,
};
#endif

bool writeStartupShortcut(const std::wstring& shortcut,const std::wstring& exe,bool existingOnly){
    if(shortcut.empty() || exe.empty())return false;
    const auto workingDirectory=exe.substr(0,exe.find_last_of(L'\\'));
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if(!(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link))) &&
        SUCCEEDED(link->SetPath(exe.c_str())) &&
        SUCCEEDED(link->SetWorkingDirectory(workingDirectory.c_str())) &&
        SUCCEEDED(link.As(&file))))return false;

    const auto pending=shortcut+L"."+std::to_wstring(GetCurrentProcessId())+L"-"+
        std::to_wstring(GetTickCount64())+L".tmp";
    if(FAILED(file->Save(pending.c_str(),FALSE))){
        DeleteFileW(pending.c_str());
        return false;
    }
    file.Reset();
    link.Reset();
    const bool saved=existingOnly?ReplaceFileW(shortcut.c_str(),pending.c_str(),nullptr,0,nullptr,nullptr)!=FALSE:
        MoveFileExW(pending.c_str(),shortcut.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
    if(saved)return true;
    const DWORD error=GetLastError();
    DeleteFileW(pending.c_str());
    return existingOnly && error==ERROR_FILE_NOT_FOUND &&
        GetFileAttributesW(shortcut.c_str())==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND;
}

bool removeStartupShortcut(const std::wstring& shortcut){
    if(shortcut.empty())return false;
    if(DeleteFileW(shortcut.c_str()))return true;
    return GetLastError()==ERROR_FILE_NOT_FOUND;
}

bool completeInstallation(const installation::Storage& dirs,const std::wstring& shortcut,
                          const std::wstring& exe,const std::wstring& previous,bool enableStartup,bool remember=false){
    const auto oldStartup=installation::shortcutTarget(shortcut);
    const auto oldRecord=installation::remembered(dirs);
    const bool ownsStartup=installation::samePath(previous,oldStartup);
    const bool ownsRecord=installation::samePath(previous,oldRecord);
    const bool setStartup=enableStartup || (ownsStartup && !installation::samePath(exe,oldStartup));
    const bool saveRecord=remember || enableStartup || ownsRecord || ownsStartup;
    if(!saveRecord && !setStartup)return true;
    const auto priorRecord=installation::readRecord(dirs.active);
    const bool changeRecord=saveRecord && !installation::samePath(exe,priorRecord);
    if(changeRecord && !installation::remember(dirs.active,exe))return false;
    if(setStartup && !writeStartupShortcut(shortcut,exe,!enableStartup)){
        if(changeRecord)installation::remember(dirs.active,priorRecord);
        return false;
    }
    return true;
}

bool stageLocalCopy(const std::wstring& source,const std::wstring& target,HANDLE guard,
                    const update::InstallOptions& options){
    const auto pending=update::stagePath(target);
    if(!CopyFileW(source.c_str(),pending.c_str(),TRUE))return false;
    if(update::launchInstaller(target,pending,guard,options))return true;
    DeleteFileW(pending.c_str());
    return false;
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
struct FrameTiming {
    std::vector<double> activeGaps;
    void add(double gap,bool previousWasActive){
        if(previousWasActive && gap>0)activeGaps.push_back(gap);
    }
    double longest() const {
        return activeGaps.empty()?0:*std::max_element(activeGaps.begin(),activeGaps.end());
    }
    double p95(){
        if(activeGaps.empty())return 0;
        const size_t index=(activeGaps.size()*95+99)/100-1;
        auto sample=activeGaps.begin()+index;
        std::nth_element(activeGaps.begin(),sample,activeGaps.end());
        return *sample;
    }
};
struct Pet {
    Atlas atlas;
    Layer cat,yarn;
    TightFollow tightFollow;
    HMONITOR screen=nullptr;
    RECT area{};
    int refreshHz=defaultRefreshHz;
    bool screenDirty=true;
    double nextDisplayCheck=0;
    double cursorRadius=Laser::coreRadius;
    double dpi=1,x=0,y=0,angle=restYaw,phase=0,lastMove=0,actionTime=-10;
    double ballX=0,ballY=0,vx=0,vy=0,spin=0,released=-10;
    double travelSpeed=0,pushSpeed=0,pushPhase=0;
    double pursuitBlendStart=-1,pursuitBlendSpeed=0;
    double stoppedAt=-1;
    double followAfter=-10,wakeCursorSpeed=0,wakeSampleTime=-1,wakeProgress=0,wakeFrameTime=0;
    double wakeHoldUntil=0;
    bool rejoining=false,slowWakeFollow=false,fastWakeLaunch=false;
    double restStart=-1,restX=0,restY=0,restAngle=restYaw,approachYaw=restYaw,approachSeconds=0;
    bool walkHome=false,sleeping=false;
    bool seated=false,lyingDown=false;
    double restProgress=0,sleepRoll=0,sleepPoseStart=-1,restStillUntil=-1;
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
    int opacityPercent=maxOpacityPercent;
#ifdef CATCURSOR_NATIVE_DEVON
    Coat coat=Coat::Devon;
#else
    Coat coat=Coat::Black;
#endif
    bool drag=false;
    enum class BreedAction { None, RestLeadIn, Follow, SleepTurn, BoardRoll, FrontStretch, Recover, RearStretch, RearHold, RearRecover, Jump, BoardLanding };
    BreedAction breedAction=BreedAction::None;
    int breedSleepIndex=0;
    double breedLeadFrom=0,breedLeadTo=0;
    Clip breedFollowClip{};
    double breedFollowSeconds=0;
    bool jumpToSlow=false,stepIntoFollow=false;
    POINT last{},wakeCursor{};
    Clip action{};
    double duration=0;

    bool holdsPosition(double t) const {
        return rejoining && (t<followAfter || breedAction==BreedAction::BoardLanding);
    }
    bool tracksDuring(Clip clip) const {
        return clip.first==black_roll.first ||
            (clip.first==black_spinFall.first && tightFollow.applies(TightFollowAction::Dizzy));
    }
    bool skipsRestRecovery() const {
        if(sleeping)return tightFollow.applies(TightFollowAction::Wake);
        if(seated)return tightFollow.applies(TightFollowAction::Sit);
        return lyingDown && tightFollow.applies(TightFollowAction::Prone);
    }
    void finishRecovery(){
        rejoining=slowWakeFollow=fastWakeLaunch=stepIntoFollow=false;
        breedAction=BreedAction::None;
    }
    void blendIntoPursuit(double t){
        pursuitBlendStart=t;
        pursuitBlendSpeed=travelSpeed;
        lastMove=t;
    }
    void speedUpSlowPursuit(double t){
        rejoining=slowWakeFollow=false;
        blendIntoPursuit(t);
    }
    void resumeTracking(double t){
        finishRecovery();
        sleeping=seated=lyingDown=false;
        action=restClip={};duration=0;actionTime=-10;
        restStart=stoppedAt=-1;
        blendIntoPursuit(t);
    }
    void startSleepPose(double t){
        sleepPoseStart=t;
        sleepLoopsBeforeTurn=std::uniform_int_distribution<int>(30,54)(random);
    }
    const BreedRest* breedRest() const {
#ifdef CATCURSOR_FULL
        switch(coat){
        case Coat::Silver:return &silverRest;
        case Coat::Devon:return &devonRest;
        case Coat::Longhair:return &longhairRest;
        default:break;
        }
#endif
        return nullptr;
    }
#ifdef CATCURSOR_FULL
    bool breedTurning(Clip clip) const {
        return clip.first==breedRest()->sleep[breedSleepIndex].turn.first;
    }
    void startBreedAction(BreedAction kind,Clip clip,double t,double seconds){
        breedAction=kind;action=clip;actionTime=t;duration=seconds;
        followAfter=t+seconds;
    }
    void startBreedWake(double t){
        wakeProgress=0;wakeFrameTime=t;wakeHoldUntil=0;
        startBreedAction(BreedAction::FrontStretch,breedRest()->sleep[breedSleepIndex].wake,t,breedSlowFrontSeconds);
    }
    void startBoardExit(double t,bool slow){
        const auto& breed=*breedRest();
        const bool quick=tightFollow.applies(TightFollowAction::BoardExit);
        jumpToSlow=slow && !quick;
        startBreedAction(BreedAction::Jump,breed.jump,t,breed.jumpSeconds*(quick?.5:1.));
    }
    void startBoardRise(double t){
        const auto& breed=*breedRest();
        breedLeadFrom=1;breedLeadTo=0;
        breedFollowClip=breed.followProne;
        breedFollowSeconds=breed.followProneSeconds*(tightFollow.applies(TightFollowAction::BoardExit)?.5:1.);
        startBreedAction(BreedAction::RestLeadIn,breed.doze,t,.32);
    }
    void interruptBreedRest(double t){
        const auto& breed=*breedRest();
        const bool skipRecovery=skipsRestRecovery();
        const bool onBoard=breed.jump.count && !seated &&
            (restClip.first!=breed.lieDown.first || restProgress>=breed.boardApproach);
        if(skipRecovery && !onBoard){
            resumeTracking(t);
            return;
        }
        const bool quickBoard=onBoard && tightFollow.applies(TightFollowAction::BoardExit);
        rejoining=true;slowWakeFollow=fastWakeLaunch=false;
        lastMove=t;restStart=-1;stoppedAt=-1;travelSpeed=0;
        wakeCursorSpeed=0;wakeSampleTime=-1;
        if(sleeping){
            if(skipRecovery){
                const bool turning=breedTurning(restClip);
                if(!turning && breedSleepIndex==0)startBoardRise(t);
                else{
                    breedLeadFrom=turning?restProgress:0;
                    breedLeadTo=breedSleepIndex==0?0:1;
                    startBreedAction(BreedAction::BoardRoll,turning?restClip:breed.sleep[breedSleepIndex].turn,t,
                        .46*std::max(.08,std::abs(breedLeadTo-breedLeadFrom)));
                }
            }else if(breedTurning(restClip)){
                breedLeadFrom=restProgress;
                startBreedAction(BreedAction::SleepTurn,restClip,t,
                    (1-restProgress)*breed.sleep[breedSleepIndex].turnSeconds);
            }else startBreedWake(t);
        }else{
            bool fromSit=seated, fromChin=breed.chinDown.count && restClip.first==breed.chinDown.first;
            double lead=0;
            if(restClip.first==breed.sitDown.first){
                breedLeadFrom=restProgress;breedLeadTo=1;
                lead=(1-restProgress)*breed.sitDownSeconds;
            }else if(restClip.first==breed.sit.first){
                breedLeadFrom=restProgress;breedLeadTo=std::round(restProgress);
                lead=.48*std::abs(breedLeadTo-restProgress);
            }else if(restClip.first==breed.lieDown.first){
                breedLeadFrom=restProgress;
                fromSit=restProgress<breed.boardApproach;
                breedLeadTo=fromSit?0:1;
                lead=std::abs(breedLeadTo-restProgress)*(breed.jump.count?breed.lieSeconds:.65);
            }else if(breed.chinLower.count && restClip.first==breed.chinLower.first){
                breedLeadFrom=restProgress;
                fromChin=restProgress>=.5;
                breedLeadTo=fromChin?1:0;
                lead=std::abs(breedLeadTo-restProgress)*.55;
            }else if(restClip.first==breed.doze.first){
                fromChin=breed.chinDown.count!=0;
                breedLeadFrom=restProgress;breedLeadTo=0;
                lead=restProgress*.3;
            }else if(breed.lookLeft.count &&
                (restClip.first==breed.lookLeft.first||restClip.first==breed.lookRight.first)){
                breedLeadFrom=restProgress;breedLeadTo=std::round(restProgress);
                lead=std::abs(breedLeadTo-restProgress)*.52;
            }
            breedFollowClip=fromSit?breed.followSit:fromChin?breed.followChin:breed.followProne;
            breedFollowSeconds=fromSit?breed.followSitSeconds:fromChin?breed.followChinSeconds:breed.followProneSeconds;
            if(quickBoard){
                lead*=.5;
                breedFollowSeconds*=.5;
            }
            if(lead>0)startBreedAction(BreedAction::RestLeadIn,restClip,t,lead);
            else startBreedAction(BreedAction::Follow,breedFollowClip,t,breedFollowSeconds);
        }
        sleeping=seated=lyingDown=false;
    }
#endif
    void measureWakeCursor(POINT p,double t){
        if(wakeSampleTime>=0 && t>wakeSampleTime){
            const double dt=t-wakeSampleTime;
            const double speed=std::hypot(double(p.x)-wakeCursor.x,double(p.y)-wakeCursor.y)/(dpi*dt);
            wakeCursorSpeed+=(speed-wakeCursorSpeed)*(1-std::exp(-dt/.12));
        }
        wakeSampleTime=t;wakeCursor=p;
    }
#ifdef CATCURSOR_FULL
    void resumeBreedPursuit(double t,bool slow,bool connectStep){
        slowWakeFollow=slow;
        fastWakeLaunch=!slow;
        stepIntoFollow=connectStep;
        if(connectStep)phase=.25;
        breedAction=BreedAction::None;
        action={};duration=0;followAfter=t;
    }
    void sampleBreedWake(POINT p,double t){
        if(!rejoining)return;
        measureWakeCursor(p,t);
        const bool fast=std::hypot(double(p.x)-x,double(p.y)-y)>=fastWakeCursorDistance*dpi ||
            wakeCursorSpeed>1.25*slowWakeSpeed;
        const auto& breed=*breedRest();
        const auto& pose=breed.sleep[breedSleepIndex];
        switch(breedAction){
        case BreedAction::RestLeadIn:
            if(t>=followAfter)startBreedAction(BreedAction::Follow,breedFollowClip,t,breedFollowSeconds);
            break;
        case BreedAction::SleepTurn:
            if(t>=followAfter){
                breedSleepIndex=(breedSleepIndex+1)%breed.sleepCount;
                startBreedWake(t);
            }
            break;
        case BreedAction::BoardRoll:
            if(t>=followAfter)startBoardRise(t);
            break;
        case BreedAction::FrontStretch: {
            const double seconds=fast?breedFastFrontSeconds:breedSlowFrontSeconds;
            if(wakeProgress<1){
                const double reachedAt=wakeFrameTime+(1-wakeProgress)*seconds;
                if(t<reachedAt){
                    wakeProgress+=(t-wakeFrameTime)/seconds;
                    followAfter=reachedAt+breedStretchHoldSeconds;
                }else{
                    wakeProgress=1;
                    wakeHoldUntil=reachedAt+breedStretchHoldSeconds;
                    followAfter=wakeHoldUntil;
                }
                wakeFrameTime=t;
            }
            if(wakeProgress>=1 && t>=wakeHoldUntil){
                if(fast)startBreedAction(BreedAction::Recover,pose.recover,t,pose.recoverSeconds);
                else startBreedAction(BreedAction::RearStretch,pose.rear,t,pose.rearSeconds);
            }
            break;
        }
        case BreedAction::Follow:
        case BreedAction::Recover:
        case BreedAction::RearRecover:
            if(t>=followAfter){
                const bool fromFollow=breedAction==BreedAction::Follow;
                const bool slow=breedAction==BreedAction::RearRecover && !fast;
                if(!fromFollow && breed.jump.count){
                    startBoardExit(t,slow);
                    break;
                }
                if(fromFollow && breed.jump.count && action.first==breed.followProne.first){
                    jumpToSlow=false;
                    breedAction=BreedAction::BoardLanding;
                    break;
                }
                // Awake exits and fast wakes blend directly into normal tracking.
                // Waiting to catch the pointer with a capped speed can keep the cat behind it.
                resumeBreedPursuit(t,slow,fromFollow && !fast);
            }
            break;
        case BreedAction::RearStretch:
            if(t>=followAfter)startBreedAction(BreedAction::RearHold,pose.rear,t,breedStretchHoldSeconds);
            break;
        case BreedAction::RearHold:
            if(t>=followAfter)startBreedAction(BreedAction::RearRecover,pose.rearRecover,t,pose.rearRecoverSeconds);
            break;
        case BreedAction::Jump:
            if(fast)jumpToSlow=false;
            if(t>=followAfter)breedAction=BreedAction::BoardLanding;
            break;
        case BreedAction::BoardLanding:
            if(fast)jumpToSlow=false;
            break;
        case BreedAction::None:
            if(slowWakeFollow && fast)speedUpSlowPursuit(t);
            break;
        }
    }
    void landOffBoard(double t){
        // Anchor the handoff to the presented frame. Input samples can finish
        // the jump before the next render, especially at low refresh rates.
        const double scale=dpi*size/100.;
        const auto& breed=*breedRest();
        x+=breed.boardExitX*scale;
        y+=breed.boardExitY*scale;
        angle=restYaw;
        travelSpeed=0;
        lastMove=t;
        resumeBreedPursuit(t,jumpToSlow,true);
    }
#endif
    void play(Clip clip,double seconds,double t){
        if(holdsPosition(t))return;
#ifdef CATCURSOR_FULL
        if(breedRest() && restClip.count && (seated || lyingDown || sleeping)){
            interruptBreedRest(t);
            return;
        }
#endif
        if(skipsRestRecovery()){
            resumeTracking(t);
            return;
        }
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
            wakeProgress=0;wakeFrameTime=t;wakeHoldUntil=0;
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
        breedAction=BreedAction::None;
        stoppedAt=-1;
        if(tracksDuring(clip)){
            finishRecovery();
            if(clip.first==black_spinFall.first)blendIntoPursuit(t);
            return;
        }
        const bool resumeAfterAction=clip.first==black_spinFall.first ||
            clip.first==black_lieDown.first || clip.first==black_sitDown.first;
        if(resumeAfterAction || clip.first==black_wake.first || clip.first==black_wakeFromBack.first ||
           clip.first==black_sleepTurn.first){
            followAfter=t+seconds;
            rejoining=true;
            slowWakeFollow=false;
            fastWakeLaunch=resumeAfterAction;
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
    void advanceFrontStretch(double t,double clipSeconds){
        if(wakeProgress<frontStretchPeak){
            const double reachAt=wakeFrameTime+(frontStretchPeak-wakeProgress)*clipSeconds;
            if(t<reachAt){
                wakeProgress+=std::max(0.,t-wakeFrameTime)/clipSeconds;
                followAfter=reachAt+stretchHoldSeconds+(1-frontStretchRelease)*clipSeconds;
                wakeFrameTime=t;
                return;
            }
            wakeProgress=frontStretchPeak;
            wakeHoldUntil=reachAt+stretchHoldSeconds;
        }
        if(t>=wakeHoldUntil){
            const double resumeAt=std::max(wakeFrameTime,wakeHoldUntil);
            wakeProgress=std::min(1.,std::max(wakeProgress,frontStretchRelease)+(t-resumeAt)/clipSeconds);
        }
        followAfter=std::max(t,wakeHoldUntil)+(1-std::max(wakeProgress,frontStretchRelease))*clipSeconds;
        wakeFrameTime=t;
    }
    static double rearStretchProgress(double elapsed){
        if(elapsed<rearStretchHoldAt)return rearStretchPeak*elapsed/rearStretchHoldAt;
        const double afterHold=elapsed-rearStretchHoldAt-stretchHoldSeconds;
        if(afterHold<0)return rearStretchPeak;
        return std::min(1.,rearStretchRelease+afterHold/rearStretchRecoveryClipSeconds);
    }
    void sampleWakeCursor(POINT p,double t){
#ifdef CATCURSOR_FULL
        if(breedRest() && (breedAction!=BreedAction::None || slowWakeFollow)){
            sampleBreedWake(p,t);
            return;
        }
#endif
        const bool stretchingFront=action.first==black_wake.first || action.first==black_wakeFromBack.first;
        const bool finishingRoll=action.first==black_sleepTurn.first;
        if(!rejoining || (!stretchingFront && !finishingRoll && !slowWakeFollow))return;
        measureWakeCursor(p,t);
        const bool tooFar=std::hypot(double(p.x)-x,double(p.y)-y)>=fastWakeCursorDistance*dpi;
        if(finishingRoll){
            if(t>=followAfter){
                action=sleepRoll>.5?black_wakeFromBack:black_wake;
                actionTime=wakeFrameTime=t;
                duration=tooFar || wakeCursorSpeed>=fastWakeCursorSpeed?wakeSeconds:slowWakeSeconds;
                advanceFrontStretch(t,duration);
            }
            return;
        }
        const bool fastChase=tooFar || (stretchingFront?wakeCursorSpeed>=fastWakeCursorSpeed:
                                      wakeCursorSpeed>1.25*slowWakeSpeed);
        if(stretchingFront){
            duration=fastChase?wakeSeconds:slowWakeSeconds;
            advanceFrontStretch(t,duration);
            if(wakeProgress<1)return;
            if(!fastChase){
                action=black_wakeRearStretch;actionTime=t;duration=rearStretchSeconds;
                followAfter=t+duration;
                slowWakeFollow=true;
            }else{
                action={};duration=0;
                fastWakeLaunch=true;
            }
        }else if(t>=followAfter && fastChase)speedUpSlowPursuit(t);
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
    int scaledOpacity(int alpha=255) const {
        return (alpha*opacityPercent+50)/100;
    }
    void selectCoat(Coat selected,double t){
        if(coat==selected)return;
#ifdef CATCURSOR_NATIVE_FULL
        atlas.releaseFrames();
#endif
        coat=selected;
        action=restClip={};duration=0;restStart=-1;lastMove=t;stoppedAt=pursuitBlendStart=-1;
        sleeping=seated=lyingDown=rejoining=slowWakeFollow=fastWakeLaunch=stepIntoFollow=false;
        breedAction=BreedAction::None;
    }
    void bound(double& px,double& py,double s) const {
        px=std::clamp(px,area.left+std::min(32*s,(area.right-area.left)/2.),
                         area.right-std::min(32*s,(area.right-area.left)/2.));
        py=std::clamp(py,area.top+std::min(80*s,(area.bottom-area.top)/2.),
                         area.bottom-std::min(12*s,(area.bottom-area.top)/2.));
    }
    void restHome(POINT p,double s,double& homeX,double& homeY) const {
        const auto* breed=breedRest();
        const bool onBoard=breed && breed->jump.count;
        const double clearance=cursorRadius+4;
        const double above=p.y-22*s-clearance;
        const double right=p.x+55*s+clearance;
        const double left=p.x-90*s-clearance;
        const double top=area.top+std::min(80*s,(area.bottom-area.top)/2.);
        const double minX=area.left+std::min(32*s,(area.right-area.left)/2.);
        const double maxX=area.right-std::min(32*s,(area.right-area.left)/2.);
        if(tightFollow.applies(TightFollowAction::RestPosition) && !onBoard){
            // Keep the anchor near the last position, using the nearest clear side of the cursor.
            homeX=restStart>=0?restX:x;homeY=restStart>=0?restY:y;
            bound(homeX,homeY,s);
            if(homeY<=above || homeX>=right || homeX<=left)return;
            double bestDistance=HUGE_VAL;
            double clearX=homeX,clearY=homeY;
            auto consider=[&](double nextX,double nextY){
                const double distance=std::hypot(nextX-homeX,nextY-homeY);
                if(distance<bestDistance){bestDistance=distance;clearX=nextX;clearY=nextY;}
            };
            if(above>=top)consider(homeX,above);
            if(right<=maxX)consider(right,homeY);
            if(left>=minX)consider(left,homeY);
            if(std::isfinite(bestDistance)){homeX=clearX;homeY=clearY;return;}
        }
        homeX=p.x-36*s*std::sin(restYaw);
        homeY=p.y-36*s*.42*std::cos(restYaw);
        if(onBoard){
            bound(homeX,homeY,s);
            homeX=std::min(homeX,area.right-std::min(breed->boardRight*s,(area.right-area.left)/2.));
            homeY=std::max(homeY,area.top+std::min(breed->boardTop*s,(area.bottom-area.top)/2.));
            return;
        }
        homeX+=std::max(3.,4*s);
        homeY-=(coat==Coat::Black?std::max(7.,10*s):std::max(15.,18*s))+
            std::max(0.,cursorRadius-Laser::coreRadius);
        const double preferredX=homeX,preferredY=homeY;
        bound(homeX,homeY,s);
        if(homeX>=preferredX && homeY<=preferredY)return;

        // Bounds of the seated and sleeping sprites relative to their anchor.
        // If the preferred anchor is clipped, clear the cursor on a whole axis.
        if(above>=top){
            homeY=std::min(homeY,above);
        }else{
            homeX=right<=maxX?std::max(homeX,right):std::max(minX,left);
        }
    }
    // Preserve a fixed resting anchor. A noisy sensor may report adjacent
    // pixels, but slow intentional motion accumulates past this tolerance.
    POINT restPointer(POINT p) const {
        if(restStart<0||drag||rejoining)return p;
        const double dx=double(p.x)-last.x,dy=double(p.y)-last.y;
        if(dx==0&&dy==0)return p;
        if(dx*dx+dy*dy>4*dpi*dpi)return p;
        if(screen&&MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST)!=screen)return p;
        return last;
    }
    void updateScreen(POINT p,double t){
        p=restPointer(p);
        if(screen && (sleeping||seated||lyingDown) && (p.x!=last.x || p.y!=last.y))play(black_wake,wakeSeconds,t);
        if(rejoining && tracksDuring(action)){
            finishRecovery();
            if(action.first==black_spinFall.first)blendIntoPursuit(t);
        }
        sampleWakeCursor(p,t);
        if(screen && holdsPosition(t))p={LONG(std::round(x)),LONG(std::round(y))};
        auto monitor=MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST);
        if(monitor==screen && !screenDirty && t<nextDisplayCheck)return;
        MONITORINFOEX info{};info.cbSize=sizeof(info);
        if(!GetMonitorInfo(monitor,&info))return;
        UINT a=96,b=96;GetDpiForMonitor(monitor,MDT_EFFECTIVE_DPI,&a,&b);
        bool initial=screen==nullptr;
        const double previousDpi=dpi;
        bool moved=monitor!=screen || !EqualRect(&area,&info.rcMonitor) || dpi!=a/96.;
        screen=monitor;area=info.rcMonitor;dpi=a/96.;
        cursorRadius=Laser::cursorRadius();
        screenDirty=false;nextDisplayCheck=t+2;
        DEVMODE mode{};mode.dmSize=sizeof(mode);
        refreshHz=defaultRefreshHz;
        if(EnumDisplaySettings(info.szDevice,ENUM_CURRENT_SETTINGS,&mode) && mode.dmDisplayFrequency>1){
            refreshHz=int(std::min(mode.dmDisplayFrequency,DWORD(maxRefreshHz)));
        }
        if(initial){
            double s=dpi*size/100.;
            x=p.x+36*s;y=p.y-10*s;last=p;lastMove=t;
            bound(x,y,s);
            sleeping=seated=lyingDown=false;released=-10;stoppedAt=-1;vx=vy=travelSpeed=pushSpeed=0;
            finishRecovery();
            pursuitBlendStart=-1;
            action=restClip={};duration=0;
        }else if(moved){
            // Keep the screen-space position and physical speed across DPI changes.
            travelSpeed*=previousDpi/dpi;
            pushSpeed*=previousDpi/dpi;
            pursuitBlendSpeed*=previousDpi/dpi;
            if(!rejoining && pursuitBlendStart<0)blendIntoPursuit(t);
        }
        if(moved)restStart=-1;
    }
    double lieDownEndTime() const {
        return approachSeconds+sitDownSeconds+sitSeconds+standUpSeconds+circleSeconds+lieDownSeconds;
    }
    static double seatedSwayProgress(double seatedTime){
        const double start=seatedTime<secondSitSway?firstSitSway:secondSitSway;
        return std::clamp((seatedTime-start)/sitSwaySeconds,0.,1.);
    }
    void waitUntilRestEvent(double elapsed){
        restStillUntil=restStart+elapsed;
    }
    void scheduleSeatedRest(double elapsed,double seatedAt){
        const double seatedTime=elapsed-seatedAt;
        if(seatedTime<firstSitSway)waitUntilRestEvent(seatedAt+firstSitSway);
        else if(seatedTime>=firstSitSway+sitSwaySeconds && seatedTime<secondSitSway)
            waitUntilRestEvent(seatedAt+secondSitSway);
        else if(seatedTime>=secondSitSway+sitSwaySeconds)waitUntilRestEvent(seatedAt+sitSeconds);
    }
    void restBreed(const BreedRest& breed,double t,double elapsed,Clip& clip,double& progress,int& hz){
        const double seatedAt=approachSeconds+breed.sitDownSeconds;
        const double lieAt=seatedAt+sitSeconds;
        const double proneAt=lieAt+breed.lieSeconds;
        const double chinAt=proneAt+lyingSeconds/2;
        const double dozeAt=proneAt+lyingSeconds;
        if(elapsed<seatedAt){
            clip=breed.sitDown;progress=(elapsed-approachSeconds)/breed.sitDownSeconds;
        }else if(elapsed<lieAt){
            clip=breed.sit;progress=seatedSwayProgress(elapsed-seatedAt);
            scheduleSeatedRest(elapsed,seatedAt);
            if(progress==0 || progress==1)hz=10;
        }else if(elapsed<proneAt){
            clip=breed.lieDown;progress=(elapsed-lieAt)/breed.lieSeconds;
        }else if(elapsed<dozeAt){
            clip=breed.prone;progress=0;hz=10;
            waitUntilRestEvent(dozeAt);
            if(breed.chinLower.count){
                if(elapsed<chinAt)waitUntilRestEvent(chinAt);
                else if(elapsed<chinAt+breed.chinLowerSeconds){
                    clip=breed.chinLower;progress=(elapsed-chinAt)/breed.chinLowerSeconds;hz=30;
                    restStillUntil=-1;
                }else clip=breed.chinDown;
            }else if(breed.lookLeft.count){
                const double period=breed.lookSeconds+earReactionPause;
                const double sinceFirst=elapsed-proneAt-firstEarFlick;
                const int index=sinceFirst<0?0:int(sinceFirst/period);
                const double start=proneAt+firstEarFlick+index*period;
                const double local=elapsed-start;
                if(local>=0 && local<breed.lookSeconds && start+breed.lookSeconds<=dozeAt){
                    clip=(firstEarLeft==(index%2==0))?breed.lookLeft:breed.lookRight;
                    progress=local/breed.lookSeconds;hz=30;
                    restStillUntil=-1;
                }else{
                    const double next=local<0?start:start+period;
                    if(next+breed.lookSeconds<=dozeAt)waitUntilRestEvent(next);
                }
            }
        }else if(elapsed<dozeAt+breed.dozeSeconds){
            clip=breed.doze;progress=(elapsed-dozeAt)/breed.dozeSeconds;
        }else{
            if(sleepPoseStart<0)startSleepPose(t);
            double poseTime=t-sleepPoseStart;
            const double changeTime=sleepLoopsBeforeTurn*sleepLoopSeconds;
            if(poseTime>=changeTime+breed.sleep[breedSleepIndex].turnSeconds){
                breedSleepIndex=(breedSleepIndex+1)%breed.sleepCount;
                startSleepPose(t);poseTime=0;
            }
            const auto& pose=breed.sleep[breedSleepIndex];
            if(poseTime>=changeTime){
                clip=pose.turn;progress=(poseTime-changeTime)/pose.turnSeconds;
            }else{
                clip=pose.sleep;progress=std::fmod(poseTime/sleepLoopSeconds,1.);hz=10;
            }
            sleeping=true;
        }
    }
    void rest(double t,double s,double homeX,double homeY,Clip& clip,double& progress,int& hz){
        hz=30;
        if(restStart<0){
            restStart=t;restX=x;restY=y;restAngle=angle;
            sleepPoseStart=-1;sleepRoll=0;sleepingOnBack=false;breedSleepIndex=0;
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
        if(const auto* breed=breedRest()){
            restBreed(*breed,t,elapsed,clip,progress,hz);
            return;
        }
        double sitDownEnd=approachSeconds+sitDownSeconds;
        double sitEnd=sitDownEnd+sitSeconds;
        double standUpEnd=sitEnd+standUpSeconds;
        double circleEnd=standUpEnd+circleSeconds;
        double lieDownEnd=lieDownEndTime();
        if(elapsed<sitDownEnd){
            clip=black_sitDown;progress=(elapsed-approachSeconds)/sitDownSeconds;
        }else if(elapsed<sitEnd){
            clip=black_sit;
            progress=seatedSwayProgress(elapsed-sitDownEnd);
            scheduleSeatedRest(elapsed,sitDownEnd);
        }else if(elapsed<standUpEnd){
            clip=black_sitDown;progress=1-(elapsed-sitEnd)/standUpSeconds;
        }else if(elapsed<circleEnd){
            progress=(elapsed-standUpEnd)/circleSeconds;
            double yaw=restYaw+tau*ease(progress);
            if(!tightFollow.applies(TightFollowAction::RestPosition)){
                x+=13*s*(std::cos(restYaw)-std::cos(yaw));
                y+=13*s*.55*(std::sin(yaw)-std::sin(restYaw));
            }
            angle=std::remainder(yaw,tau);
            bound(x,y,s);
            clip=black_circle;
        }else if(elapsed<lieDownEnd){
            clip=black_lieDown;progress=(elapsed-circleEnd)/lieDownSeconds;hz=24;
        }else if(elapsed<lieDownEnd+lyingSeconds){
            clip=black_lieDown;progress=1;hz=10;
            const double lyingTime=elapsed-lieDownEnd;
            const double sinceFirst=lyingTime-firstEarFlick;
            waitUntilRestEvent(lieDownEnd+lyingSeconds);
            if(sinceFirst>=0){
                const double period=earReactionSeconds+earReactionPause;
                const int flick=int(sinceFirst/period);
                const double start=firstEarFlick+flick*period;
                const double age=lyingTime-start;
                if(age<earReactionSeconds && start+earReactionSeconds<=lyingSeconds){
                    clip=(firstEarLeft==(flick%2==0))?black_earFlickLeft:black_earFlickRight;
                    progress=age/earReactionSeconds;hz=30;
                    restStillUntil=-1;
                }else if(start+period+earReactionSeconds<=lyingSeconds){
                    waitUntilRestEvent(lieDownEnd+start+period);
                }
            }else if(firstEarFlick+earReactionSeconds<=lyingSeconds)waitUntilRestEvent(lieDownEnd+firstEarFlick);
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
        p=restPointer(p);
        restStillUntil=-1;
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
        const auto* breed=breedRest();
        if(breed)sleeping=false;
#ifdef CATCURSOR_FULL
        if(breedAction==BreedAction::BoardLanding)landOffBoard(t);
#endif
        if(holdsPosition(t)){
            clip=action;progress=(t-actionTime)/duration;
            if(breedAction==BreedAction::FrontStretch)progress=wakeProgress;
            if(breedAction==BreedAction::RearHold)progress=1;
            if(breedAction==BreedAction::RestLeadIn || breedAction==BreedAction::BoardRoll)
                progress=breedLeadFrom+(breedLeadTo-breedLeadFrom)*progress;
            if(breedAction==BreedAction::SleepTurn)progress=breedLeadFrom+(1-breedLeadFrom)*progress;
            if(clip.first==black_sitDown.first || clip.first==black_lieDown.first)riseFrame(t,clip,progress);
            if(clip.first==black_wake.first || clip.first==black_wakeFromBack.first)progress=wakeProgress;
            if(clip.first==black_wakeRearStretch.first)progress=rearStretchProgress(t-actionTime);
            if(clip.first==black_sleepTurn.first){
                progress=sleepRoll+((sleepRoll>.5?1.:0.)-sleepRoll)*progress;
                hz=24;
            }
        }else if(!drag && !rejoining && t-actionTime>=duration && quiet>=restDelaySeconds &&
                 (restStart>=0 || travelSpeed<stopSpeed)){
            double homeX=0,homeY=0;
            restHome(p,s,homeX,homeY);
            rest(t,s,homeX,homeY,clip,progress,hz);
        }else{
            restStart=-1;
            double ax=p.x-x,ay=p.y-y;
            if((dx||dy||drag||rejoining||pursuitBlendStart>=0) && std::hypot(ax,ay)>6*s &&
               (!stepIntoFollow || t-followAfter>=1./60)){
                double yaw=std::atan2(ax,ay/.55);
                angle+=std::clamp(std::remainder(yaw-angle,tau),-14*dt,14*dt);
                angle=std::remainder(angle,tau);
            }
            double gap=(drag?48:36)*s;
            double tx=p.x-gap*std::sin(angle),ty=p.y-gap*.42*std::cos(angle);
            bound(tx,ty,s);
            const double response=drag?28:(tightFollow.enabled?32:15);
            double follow=1-std::exp(-dt*response);
            const double distance=std::hypot(tx-x,ty-y);
            if(fastWakeLaunch){
                // Blend into ordinary tracking even when the pointer is still far away.
                const double launch=ease((t-followAfter)/fastWakeLaunchSeconds);
                follow*=launch;
                if(launch>=1){
                    rejoining=fastWakeLaunch=false;lastMove=t;
                }
            }else if(rejoining){
                double ramp=ease((t-followAfter)/.22);
                double limit=slowWakeFollow?slowWakeSpeed*dpi:1100*s;
                if(distance>0)follow=std::min(follow,limit*dt/distance)*ramp;
                const bool caught=slowWakeFollow?distance<=6*s && wakeCursorSpeed<=stopSpeed:distance<=60*s;
                if(ramp>=1 && caught){
                    rejoining=slowWakeFollow=false;lastMove=t;
                }
            }
            if(pursuitBlendStart>=0){
                // Bound the ramp by acceleration when the pointer is far away.
                const double elapsed=std::max(0.,t-pursuitBlendStart);
                const double blend=ease(elapsed/pursuitBlendSeconds);
                const double step=follow*distance,initial=pursuitBlendSpeed*s*dt;
                const double maxStep=initial+pursuitAcceleration*dpi*elapsed*dt;
                if(blend>=1 && step<=maxStep)pursuitBlendStart=-1;
                if(distance>0){
                    const double startStep=std::min(step,initial);
                    follow=std::min(startStep+(step-startStep)*blend,maxStep)/distance;
                }
            }
            double stepX=(tx-x)*follow,stepY=(ty-y)*follow;
            x+=stepX;y+=stepY;
            travelSpeed+=(std::hypot(stepX,stepY)/(s*dt)-travelSpeed)*(1-std::exp(-dt*18));
            if(stepIntoFollow && (t-followAfter>=followStepSeconds || travelSpeed>walkSpeed))stepIntoFollow=false;
            if(drag){
                pushSpeed+=(std::hypot(dx,dy)/(s*dt)-pushSpeed)*(1-std::exp(-dt*23));
                clip=gait(pushSpeed,true);
                if(pushSpeed>stopSpeed){
                    pushPhase=std::fmod(pushPhase+dt*std::clamp(pushSpeed/95,.6,2.27),1.);
                    progress=pushPhase;
                }
            }else if(duration>0 && t-actionTime<duration){
                clip=action;progress=(t-actionTime)/duration;
            }else if(stepIntoFollow){
                clip=black_slowWalk;
                progress=phase=std::fmod(.25+(t-followAfter),1.);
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
        if(breed){
            seated=restStart>=0 && (clip.first==breed->sit.first || clip.first==breed->sitDown.first);
            lyingDown=restStart>=0 && (clip.first==breed->lieDown.first || clip.first==breed->prone.first ||
                clip.first==breed->doze.first || (breed->chinLower.count &&
                (clip.first==breed->chinLower.first || clip.first==breed->chinDown.first)) ||
                (breed->lookLeft.count && (clip.first==breed->lookLeft.first || clip.first==breed->lookRight.first)));
        }else{
            sleeping=!rejoining && (clip.first==black_sleep.first || clip.first==black_sleepOnBack.first || clip.first==black_sleepTurn.first);
            seated=restStart>=0 && (clip.first==black_sit.first || clip.first==black_sitDown.first);
            lyingDown=restStart>=0 && (clip.first==black_lieDown.first || clip.first==black_doze.first ||
                                     clip.first==black_earFlickLeft.first || clip.first==black_earFlickRight.first);
        }
        if(seated || lyingDown || sleeping){restClip=clip;restProgress=progress;}
        int id=frame(clip,angle,progress);
#ifdef CATCURSOR_RENDER_WORKER
        const int withinClip=id-clip.first;
#endif
        if(id<coatOffset){
            if(coat==Coat::Orange)id+=coatOffset;
#ifdef CATCURSOR_FULL
            if(coat==Coat::Silver)id+=silverOffset;
            if(coat==Coat::Devon)id+=devonOffset;
            if(coat==Coat::Longhair)id+=longhairOffset;
#endif
        }
#ifdef CATCURSOR_EXPERIMENTAL_GPU
        // Submit both visuals atomically during dragging and the release fade.
        if(atlas.gpu)atlas.gpu->batching=drag||t-released<.9;
#endif
        cat.show(atlas,id,s/2,x,y,scaledOpacity()
#ifdef CATCURSOR_RENDER_WORKER
                 ,clip.dirs>1?float(std::remainder(angle,tau)):live2d::authoredYaw,0,id-withinClip
#endif
        );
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
            yarn.show(atlas,frame(ball,0,spin),s/2,ballX,ballY,scaledOpacity(alpha)
#ifdef CATCURSOR_RENDER_WORKER
                      ,live2d::authoredYaw,1,ball.first
#endif
            );
            hz=maxRefreshHz;
            restStillUntil=-1;
        }else{
#ifdef CATCURSOR_RENDER_WORKER
            atlas.stopPending(1);
#endif
            yarn.hide();
        }
#ifdef CATCURSOR_EXPERIMENTAL_GPU
        if(atlas.gpu&&atlas.gpu->batching){
            atlas.gpu->batching=false;
            PET_MARK(End);
            try{atlas.gpu->commit();}
            catch(...){cat.hide();yarn.hide();atlas.gpu.reset();atlas.gpuFailed=true;}
            PET_MARK(Position);
        }
#endif
        if(!highPerformance && restStillUntil>t)return restStillUntil-t;
        return 1./(highPerformance?maxRefreshHz:hz);
    }
};

struct App {
    Pet pet;
    Laser laser;
    update::Dialog updater;
    NOTIFYICONDATA tray{};
    HWND control=nullptr;
    HWND opacityDialog=nullptr;
    HANDLE timer=nullptr;
    UINT taskbar=RegisterWindowMessage(L"TaskbarCreated");
    bool paused=false,held=false,dirty=true,quit=false,benchmark=false,failed=false;
    bool sessionNotifications=false,restoreOverlay=false;
    bool highPerformance=false;
    bool opacityChanged=false;
    int benchmarkHz=0;
    POINT down{};
    double fps=0;
    installation::Storage installStorage;
    std::wstring prefs;
#ifdef CATCURSOR_NATIVE_FULL
    // Persisted values. Existing low-power preferences use 2 (60 FPS).
    enum class Mode { Normal=0, High=1, Low60=2, Low30=3 };
    struct ModeMenuItem {
        UINT id;
        Mode mode;
        const wchar_t* label;
    };
    static constexpr ModeMenuItem modeMenuItems[]={
        {230,Mode::Normal,L"普通模式（最高 60 帧）"},
        {5,Mode::High,L"高帧率模式（最高 120 帧）"},
        {231,Mode::Low60,L"低功耗模式（最高 60 帧）"},
        {232,Mode::Low30,L"低功耗模式（最高 30 帧）"},
    };
    void appendModeMenu(HMENU menu) const {
        for(const auto& item:modeMenuItems)
            AppendMenuW(menu,MF_STRING|(mode==item.mode?MF_CHECKED:0),item.id,item.label);
    }
    static bool isLow(Mode m){return m==Mode::Low30||m==Mode::Low60;}
    static Mode lowMode(int fps){return fps==30?Mode::Low30:Mode::Low60;}
    Mode mode=Mode::Normal;
    Mode benchmarkMode=Mode::Normal;
    SIZE_T beforeModeBytes=0,afterModeBytes=0;
    static SIZE_T privateBytes(){
        PROCESS_MEMORY_COUNTERS_EX info{};info.cb=sizeof(info);
        check(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info),sizeof(info)));
        return info.PrivateUsage;
    }
    bool installedHere()const{
        const auto exe=update::executablePath();
        return installation::samePath(exe,installation::remembered(installStorage))&&!installation::temporary(exe);
    }
    std::wstring bakeDirectory()const{
        if(benchmark)return (std::filesystem::current_path()/L"test-cache").wstring();
        return installation::join(installStorage.active,rendercache::folderName);
    }
    void warning(const wchar_t* message){
        if(benchmark)throw std::runtime_error("Requested benchmark mode unavailable");
        if(!tray.hWnd)return;
        wcscpy_s(tray.szInfoTitle,L"已切换至普通模式");
        wcscpy_s(tray.szInfo,message);
        tray.uFlags|=NIF_INFO;tray.dwInfoFlags=NIIF_WARNING;
        Shell_NotifyIconW(NIM_MODIFY,&tray);tray.uFlags&=~NIF_INFO;
    }
    void switchMode(Mode requested){
        if(isLow(requested)&&!benchmark&&!installedHere())requested=Mode::Normal;
        if(isLow(requested)&&isLow(mode)&&pet.atlas.bake&&pet.atlas.bake->healthy()){
            mode=requested;dirty=true;return;
        }
        pet.cat.hide();pet.yarn.hide();pet.atlas.releaseFrames();
        pet.atlas.enableBake({});
        mode=requested;
#ifdef CATCURSOR_EXPERIMENTAL_GPU
        if(!pet.atlas.enableGpu(mode==Mode::High)){
            mode=Mode::Normal;pet.atlas.gpuFailed=false;
            warning(L"无法启动 GPU 渲染，请检查显卡驱动。");
        }
#endif
        if(isLow(mode)&&!pet.atlas.enableBake(bakeDirectory())){
            mode=Mode::Normal;
            warning(L"无法创建动作缓存，请检查可用空间和目录权限。");
        }
        setHighPerformance(mode==Mode::High);
    }
    static std::wstring lowPrompt(bool installed,int size,double dpi){
        double z=size*dpi/78.;
        const wchar_t* range=z<=1.05?L"约 3～30 MB":z<=1.65?L"约 5～60 MB":L"约 10～128 MB";
        std::wstring message=installed?L"开启低功耗模式吗？":L"低功耗模式需要先安装猫猫光标。";
        message+=L"\r\n\r\n常用动作会保存在本机，当前大小预计占用";
        message+=range;
        message+=L"。所有猫咪共用缓存，最多占用 128 MiB。";
        if(!installed)message+=L"\r\n\r\n程序另需约 5 MB。选择安装目录后会自动开启低功耗模式，不会额外开启自启动。\r\n\r\n现在安装吗？";
        return message;
    }
    void requestLowPower(const std::wstring& shortcut,Mode requested){
        if(mode==requested)return;
        if(isLow(mode)&&installedHere()){switchMode(requested);return;}
        const int fps=requested==Mode::Low30?30:60;
        const bool installed=installedHere();
        auto prompt=lowPrompt(installed,pet.size,pet.dpi);
        std::wstring title=installed?L"低功耗模式":L"安装并开启低功耗模式";
        title+=L"（"+std::to_wstring(fps)+L" 帧）";
        if(MessageBoxW(control,prompt.c_str(),title.c_str(),
                       MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return;
        if(installed)switchMode(requested);
        else installForOption(shortcut,fps);
    }
#endif
    void setHighPerformance(bool enabled){
        highPerformance=enabled;
        pet.atlas.setHighPerformance(enabled);
        dirty=true;
    }
    int targetHz() const {
        if(benchmarkHz)return benchmarkHz;
#ifdef CATCURSOR_NATIVE_FULL
        if(mode==Mode::Low30)return std::min(30,pet.refreshHz);
#endif
        return std::min(pet.refreshHz,highPerformance?maxRefreshHz:defaultRefreshHz);
    }
    void settings(bool save){
        if(save){
            std::ofstream file(prefs.c_str());
            file<<coatOptions[static_cast<int>(pet.coat)].key<<"\n"<<pet.size<<"\n"
                <<"highPerformance "<<highPerformance<<"\n"
#ifdef CATCURSOR_NATIVE_FULL
                <<"renderMode "<<int(mode)<<"\n"
#endif
                <<"opacity "<<pet.opacityPercent<<"\n"
                <<"tightFollow "<<pet.tightFollow.enabled<<"\n";
            for(const auto& option:tightFollowOptions){
                file<<option.key<<" "<<pet.tightFollow.selected[static_cast<size_t>(option.action)]<<"\n";
            }
        }else{
            std::ifstream file(prefs.c_str());
            std::string coat;int s;
            if(file>>coat>>s){
#ifndef CATCURSOR_NATIVE_DEVON
                pet.coat=Coat::Black;
                for(const auto& option:coatOptions)if(coat==option.key)pet.coat=option.coat;
#endif
                if(s==55||s==78||s==116)pet.size=s;
                std::string setting;
                int value=0;
#ifdef CATCURSOR_NATIVE_FULL
                int requested=-1;
#endif
                while(file>>setting>>value){
#ifdef CATCURSOR_NATIVE_FULL
                    if(setting=="renderMode"&&value>=0&&value<=int(Mode::Low30))requested=value;
#endif
                    if(setting=="highPerformance")setHighPerformance(value==1);
                    if(setting=="tightFollow")pet.tightFollow.enabled=value==1;
                    for(const auto& option:tightFollowOptions){
                        if(setting==option.key && (value==0 || value==1)){
                            pet.tightFollow.selected[static_cast<size_t>(option.action)]=value==1;
                        }
                    }
                    if(setting=="opacity" && value>=minOpacityPercent && value<=maxOpacityPercent){
                        pet.opacityPercent=value;
                    }
                }
#ifdef CATCURSOR_NATIVE_FULL
                switchMode(requested>=0?Mode(requested):highPerformance?Mode::High:Mode::Normal);
#endif
            }
        }
    }
    void toggleEnabled(){
        paused=!paused;held=pet.drag=false;
        if(paused){
            wcscpy_s(tray.szTip,L"猫猫光标 · 已关闭");
            Shell_NotifyIcon(NIM_MODIFY,&tray);
            laser.set(0);pet.cat.hide();pet.yarn.hide();
            pet.atlas.releaseFrames();
            CancelWaitableTimer(timer);
        }else{
            wcscpy_s(tray.szTip,L"猫猫光标");
            Shell_NotifyIcon(NIM_MODIFY,&tray);
            pet.screen=nullptr;dirty=true;
        }
    }
    void updateOpacityLabel(){
        const auto label=std::to_wstring(pet.opacityPercent)+L"%";
        SetDlgItemTextW(opacityDialog,IDC_OPACITY_VALUE,label.c_str());
    }
    void saveOpacity(){
        if(!opacityChanged)return;
        settings(true);
        opacityChanged=false;
    }
    static INT_PTR CALLBACK opacityProc(HWND window,UINT message,WPARAM wp,LPARAM lp){
        auto self=reinterpret_cast<App*>(GetWindowLongPtrW(window,DWLP_USER));
        if(message==WM_INITDIALOG){
            self=reinterpret_cast<App*>(lp);
            SetWindowLongPtrW(window,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
            self->opacityDialog=window;
            const HWND slider=GetDlgItem(window,IDC_OPACITY_SLIDER);
            SendMessageW(slider,TBM_SETRANGE,TRUE,MAKELPARAM(minOpacityPercent,maxOpacityPercent));
            SendMessageW(slider,TBM_SETPAGESIZE,0,10);
            SendMessageW(slider,TBM_SETPOS,TRUE,self->pet.opacityPercent);
            self->updateOpacityLabel();
            return TRUE;
        }
        if(!self)return FALSE;
        if(message==WM_HSCROLL && reinterpret_cast<HWND>(lp)==GetDlgItem(window,IDC_OPACITY_SLIDER)){
            const int value=int(SendMessageW(reinterpret_cast<HWND>(lp),TBM_GETPOS,0,0));
            if(value!=self->pet.opacityPercent){
                self->pet.opacityPercent=value;
                self->opacityChanged=self->dirty=true;
                self->updateOpacityLabel();
            }
            if(LOWORD(wp)!=TB_THUMBTRACK && LOWORD(wp)!=TB_THUMBPOSITION)self->saveOpacity();
            return TRUE;
        }
        if(message==WM_CLOSE || (message==WM_COMMAND && (LOWORD(wp)==IDCANCEL || LOWORD(wp)==IDOK))){
            DestroyWindow(window);
            return TRUE;
        }
        if(message==WM_DESTROY){
            self->saveOpacity();
            self->opacityDialog=nullptr;
        }
        return FALSE;
    }
    void showOpacity(){
        if(!opacityDialog){
            INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_BAR_CLASSES};
            if(!InitCommonControlsEx(&controls) ||
               !CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_OPACITY),
                                   control,opacityProc,reinterpret_cast<LPARAM>(this))){
                MessageBoxW(control,L"无法打开不透明度设置。",L"猫猫光标",MB_OK|MB_ICONWARNING);
                return;
            }
            POINT cursor{};GetCursorPos(&cursor);
            MONITORINFO info{sizeof(info)};
            RECT rect{};
            if(GetMonitorInfoW(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST),&info) &&
               GetWindowRect(opacityDialog,&rect)){
                const auto& work=info.rcWork;
                SetWindowPos(opacityDialog,nullptr,(work.left+work.right-(rect.right-rect.left))/2,
                    (work.top+work.bottom-(rect.bottom-rect.top))/2,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            }
            ShowWindow(opacityDialog,SW_SHOWNORMAL);
        }
        SetForegroundWindow(opacityDialog);
    }
    void installForOption(const std::wstring& shortcut,int lowFps=0){
        const bool low=lowFps!=0;
        const auto exe=update::executablePath();
        const auto remembered=installation::remembered(installStorage);
        if(!low && installation::samePath(exe,remembered) && !installation::temporary(exe)){
            if(completeInstallation(installStorage,shortcut,exe,exe,true))return;
            MessageBoxW(control,L"无法开启开机自启动。",L"猫猫光标",MB_OK|MB_ICONWARNING);
            return;
        }
        auto suggested=installation::folderOf(remembered);
        if(suggested.empty())suggested=installation::knownFolder(FOLDERID_UserProgramFiles);
        const auto folder=installation::chooseDirectory(control,low?L"选择安装目录并开启低功耗模式":L"选择安装目录并开启自启动",suggested);
        if(folder.empty())return;
#if defined(CATCURSOR_RENDER_WORKER) && !defined(CATCURSOR_NATIVE_FULL)
#ifdef CATCURSOR_RENDER_LIVE
        auto target=installation::join(folder,L"CatCursor-Live2D-Trial.exe");
#else
        auto target=installation::join(folder,L"CatCursor-Hybrid2D-Trial.exe");
#endif
#else
        auto target=installation::installedIn(folder);
        if(target.empty())target=installation::join(folder,update::wide(std::string(update::currentSource.executable)));
#endif
        if(installation::samePath(exe,target)){
            if(!completeInstallation(installStorage,shortcut,exe,exe,!low,low)){
                MessageBoxW(control,L"无法保存安装位置或设置。",L"猫猫光标",MB_OK|MB_ICONWARNING);
                return;
            }
#ifdef CATCURSOR_NATIVE_FULL
            if(low)switchMode(lowMode(lowFps));
#endif
            return;
        }
        const bool create=!installation::exists(target);
        if(!create){
            const auto previous=update::installedProduct(target);
            const auto incoming=update::installedProduct(exe);
            if(!previous.recognized || !incoming.recognized || previous.version>incoming.version){
                MessageBoxW(control,L"此处已有同名文件或更高版本，请选择其他文件夹。",L"猫猫光标",MB_OK|MB_ICONINFORMATION);
                return;
            }
            auto message=std::wstring(low?L"要替换这个位置的程序并开启低功耗模式吗？\r\n":L"要替换这个位置的程序并开启自启动吗？\r\n")+target;
#ifndef CATCURSOR_UNIFIED_PACKAGE
            if(previous.edition!=incoming.edition)message+=L"\r\n这会切换精简版和完整版。";
#endif
            if(MessageBoxW(control,message.c_str(),L"安装猫猫光标",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
        }
        const bool rename=&update::currentSource==&update::meowseSource && !update::meowseInstallPath(target).empty();
        if(stageLocalCopy(exe,target,laser.guard,{true,create,rename,!low,low,lowFps}))quit=true;
        else MessageBoxW(control,L"安装无法开始，请检查文件夹的写入权限。",L"猫猫光标",MB_OK|MB_ICONWARNING);
    }
    bool usingOpacityDialog() const {
        if(!opacityDialog)return false;
        if(const HWND capture=GetCapture();capture==opacityDialog || IsChild(opacityDialog,capture))return true;
        POINT cursor{};
        return GetCursorPos(&cursor) && GetAncestor(WindowFromPoint(cursor),GA_ROOT)==opacityDialog;
    }
    void menu(){
        HMENU m=CreatePopupMenu();
        auto add=[&](UINT id,const wchar_t* name,bool on=false){
            AppendMenu(m,MF_STRING|(on?MF_CHECKED:0),id,name);
        };
#ifdef CATCURSOR_NATIVE_DEVON
        add(9,L"三花德文",true);
#else
        for(const auto& option:coatOptions)add(option.menu,option.label,pet.coat==option.coat);
#endif
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
        add(55,L"小",pet.size==55);add(78,L"中",pet.size==78);add(116,L"大",pet.size==116);
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
        constexpr UINT startupItem=6, updateItem=7, fullUpdateItem=11, opacityItem=200;
        constexpr UINT tightFollowItem=210,tightFollowOptionItem=211;
#ifdef CATCURSOR_NATIVE_FULL
        appendModeMenu(m);
        AppendMenuW(m,MF_SEPARATOR,0,nullptr);
#else
        constexpr UINT highPerformanceItem=5;
        add(highPerformanceItem,L"高性能模式（最高 120 帧）",highPerformance);
#endif
        const auto opacityLabel=L"不透明度…（"+std::to_wstring(pet.opacityPercent)+L"%）";
        add(opacityItem,opacityLabel.c_str());
        HMENU tightFollowMenu=CreatePopupMenu();
        AppendMenuW(tightFollowMenu,MF_STRING|(pet.tightFollow.enabled?MF_CHECKED:0),
                    tightFollowItem,L"启用紧密跟随");
        AppendMenuW(tightFollowMenu,MF_SEPARATOR,0,nullptr);
        for(const auto& option:tightFollowOptions){
#ifndef CATCURSOR_UNIFIED_PACKAGE
            if(option.action==TightFollowAction::BoardExit && update::installedEdition==update::Edition::Base)continue;
#endif
            const auto index=static_cast<unsigned>(option.action);
            const UINT flags=MF_STRING|(pet.tightFollow.enabled?0:MF_GRAYED)|
                (pet.tightFollow.selected[index]?MF_CHECKED:0);
            AppendMenuW(tightFollowMenu,flags,tightFollowOptionItem+index,option.label);
        }
        if(!AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(tightFollowMenu),L"紧密跟随")){
            DestroyMenu(tightFollowMenu);
        }
        const auto shortcut=installation::shortcutPath();
        const DWORD attributes=GetFileAttributesW(shortcut.c_str());
        const bool startsOnLogin=attributes!=INVALID_FILE_ATTRIBUTES && !(attributes&FILE_ATTRIBUTE_DIRECTORY);
#ifndef CATCURSOR_NATIVE_DEVON
        add(startupItem,L"开机自启动",startsOnLogin);
        add(updateItem,L"检查更新");
#ifndef CATCURSOR_UNIFIED_PACKAGE
        if(update::installedEdition==update::Edition::Base)add(fullUpdateItem,L"更新为完整包");
#endif
        AppendMenu(m,MF_SEPARATOR,0,nullptr);
#endif
        add(3,paused?L"启动猫猫光标":L"关闭猫猫光标");add(4,L"退出");
        POINT p{};GetCursorPos(&p);SetForegroundWindow(control);
        UINT id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,control,nullptr);
        DestroyMenu(m);PostMessage(control,WM_NULL,0,0);
        if(id==3)toggleEnabled();
        if(id==4)quit=true;
        for(const auto& option:coatOptions)if(id==option.menu)pet.selectCoat(option.coat,now());
        if(id==55||id==78||id==116)pet.size=id;
#ifdef CATCURSOR_NATIVE_FULL
        for(const auto& item:modeMenuItems)if(id==item.id&&mode!=item.mode){
            if(isLow(item.mode))requestLowPower(shortcut,item.mode);
            else switchMode(item.mode);
            break;
        }
#else
        if(id==highPerformanceItem)setHighPerformance(!highPerformance);
#endif
        if(id==tightFollowItem)pet.tightFollow.enabled=!pet.tightFollow.enabled;
        if(pet.tightFollow.enabled && id>=tightFollowOptionItem &&
           id<tightFollowOptionItem+pet.tightFollow.selected.size()){
            auto& selected=pet.tightFollow.selected[id-tightFollowOptionItem];
            selected=!selected;
        }
        if(id==opacityItem)showOpacity();
        if(id==startupItem){
            if(!startsOnLogin)installForOption(shortcut);
            else if(!removeStartupShortcut(shortcut)){
                MessageBoxW(control,L"无法关闭开机自启动。",L"猫猫光标",MB_OK|MB_ICONWARNING);
            }
        }
        if(id==updateItem || id==fullUpdateItem){
            updater.show(control,id==fullUpdateItem?update::Edition::Full:update::installedEdition);
        }
        if(!quit && id && id!=startupItem && id!=updateItem && id!=fullUpdateItem && id!=opacityItem)settings(true);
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
        if(!f || usingOpacityDialog())return;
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
    void onDesktopResume(){
        pet.screenDirty=true;
        dirty=true;
        if(paused || benchmark)return;
        held=pet.drag=false;
        pet.released=-10;
        restoreOverlay=true;
    }
    void repairOverlay(){
        // Force the next frame to upload fresh pixels, even if the frame ID is unchanged.
        for(auto* layer:{&pet.cat,&pet.yarn}){
            layer->hide();
            if(layer->hwnd && !(GetWindowLongPtrW(layer->hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)){
                SetWindowPos(layer->hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            }
        }
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
        auto self=reinterpret_cast<App*>(GetWindowLongPtr(w,GWLP_USERDATA));
        if(self)try{
#ifdef CATCURSOR_RENDER_WORKER
            if(msg==live2d::frameReadyMessage){if(!self->paused)self->dirty=true;return 0;}
#endif
            if(msg==update::readyMessage){
                if(self->updater.install(self->laser.guard))self->quit=true;
                return 0;
            }
            if(msg==WM_INPUT)self->input(reinterpret_cast<HRAWINPUT>(lp));
            if(w==self->control && ((msg==WM_WTSSESSION_CHANGE && wp==WTS_SESSION_UNLOCK) ||
               (msg==WM_POWERBROADCAST && wp==PBT_APMRESUMEAUTOMATIC))){
                self->onDesktopResume();
            }
            if(msg==WM_DISPLAYCHANGE || (msg==WM_DPICHANGED && w==self->control)){
                self->pet.screenDirty=true;
                self->dirty=true;
            }
            if(msg==WM_APP+1){
                if(lp==WM_RBUTTONUP)self->menu();
                if(lp==WM_LBUTTONDBLCLK)self->toggleEnabled();
            }
            if(msg==self->taskbar&&!self->benchmark)Shell_NotifyIcon(NIM_ADD,&self->tray);
            if(msg==WM_CLOSE||msg==WM_ENDSESSION){self->quit=true;return 0;}
        }catch(...){self->failed=self->quit=true;}
        return DefWindowProc(w,msg,wp,lp);
    }
    void init(HINSTANCE instance){
        pet.atlas.init();
        WNDCLASS cls{};
        cls.lpfnWndProc=proc;cls.hInstance=instance;
#if defined(CATCURSOR_RENDER_WORKER) && !defined(CATCURSOR_NATIVE_FULL)
        cls.lpszClassName=L"CatCursor.Native.RenderTrial";
#else
        cls.lpszClassName=L"CatCursor.Native";
#endif
        check(RegisterClass(&cls)!=0);
        auto window=[&](DWORD extra){
            HWND w=CreateWindowEx(WS_EX_TOOLWINDOW|extra,cls.lpszClassName,L"CatCursor",
                WS_POPUP,0,0,1,1,nullptr,nullptr,instance,nullptr);
            check(w!=nullptr);
            SetWindowLongPtr(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
            return w;
        };
        control=window(0);
#ifdef CATCURSOR_RENDER_WORKER
        pet.atlas.notify(control);
#endif
        DWORD overlay=WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_LAYERED|WS_EX_TOPMOST;
        pet.cat.hwnd=window(overlay);pet.yarn.hwnd=window(overlay);
        timer=CreateWaitableTimerEx(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
        if(!timer)timer=CreateWaitableTimer(nullptr,FALSE,nullptr);
        check(timer!=nullptr);
#ifdef CATCURSOR_NATIVE_FULL
        if(benchmark){
            beforeModeBytes=privateBytes();
            switchMode(benchmarkMode);
            afterModeBytes=privateBytes();
            return;
        }
#endif
        installStorage=installation::storage();
        prefs=installation::preparePreferences(installStorage);
        settings(false);
        if(benchmarkHz)setHighPerformance(benchmarkHz==maxRefreshHz);
        if(benchmark)return;
        sessionNotifications=WTSRegisterSessionNotification(control,NOTIFY_FOR_THIS_SESSION)!=FALSE;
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
        if(sessionNotifications)WTSUnRegisterSessionNotification(control);
        if(opacityDialog)DestroyWindow(opacityDialog);
        laser.set(0);
        if(tray.hWnd)Shell_NotifyIcon(NIM_DELETE,&tray);
        if(timer)CloseHandle(timer);
        for(auto w:{pet.cat.hwnd,pet.yarn.hwnd,control})if(w)DestroyWindow(w);
    }
    void run(HANDLE ready=nullptr,HANDLE helper=nullptr,const std::wstring& previous={},
             bool enableStartupOnReady=false,bool rememberOnReady=false,int lowOnReady=0){
        double last=-1,deadline=0,armed=-1,report=0,shortest=1,probeAt=-1;
        int frames=0,total=0,peakHz=0;
        bool previousWasActive=false;
        FrameTiming timing;
        HANDLE waits[]{timer,laser.guard};
        int count=benchmark?1:2;
        double start=now();
        while(!quit){
            MSG msg;
            for(int i=0;i<64 && PeekMessage(&msg,nullptr,0,0,PM_REMOVE);++i){
                if(updater.translate(msg))continue;
                if(opacityDialog && IsDialogMessageW(opacityDialog,&msg))continue;
                TranslateMessage(&msg);DispatchMessage(&msg);
            }
            if(quit)break;
            double t=now();
            if(!paused){
                if(probeAt>=0 && t>=probeAt){
                    // Programmatic and some remote pointer moves have no mouse raw-input message.
                    POINT p{};
                    if(GetCursorPos(&p)){
                        p=pet.restPointer(p);
                        if(p.x!=pet.last.x||p.y!=pet.last.y)dirty=true;
                    }
                    probeAt=t+restingCursorProbeSeconds;
                }
                if(dirty){deadline=std::min(deadline,last+1./targetHz());dirty=false;probeAt=-1;}
                if(t>=deadline){
                    POINT p=pet.last;GetCursorPos(&p);
                    if(benchmark){
                        double u=t-start;
                        if(u>=10){
                            std::ofstream out("benchmark.txt");
                            out<<"seconds "<<u<<" frames "<<total<<" fps "<<total/u
                               <<" minimum_interval_ms "<<shortest*1000<<" target_hz "<<peakHz
                               <<" active_p95_ms "<<timing.p95()*1000
                               <<" active_maximum_ms "<<timing.longest()*1000
                               <<" active_samples "<<timing.activeGaps.size();
#ifdef CATCURSOR_RENDER_WORKER
                            pet.atlas.report(out);
#ifdef CATCURSOR_NATIVE_FULL
                            out<<" before_mode_bytes "<<beforeModeBytes<<" after_mode_bytes "<<afterModeBytes;
#endif
#endif
                            out<<"\n";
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
#ifndef CATCURSOR_NATIVE_DEVON
#ifdef CATCURSOR_NATIVE_FULL
                            pet.coat=static_cast<Coat>(std::min(4,int(u/2)));
#else
                            pet.coat=u>=7?Coat::Orange:Coat::Black;
#endif
#endif
                            if(u>=8&&pet.actionTime<0)pet.play(black_roll,.64,t);
                        }else{
                            if(held && !(GetAsyncKeyState(VK_LBUTTON)&0x8000)){
                                held=false;pet.drop(t);
                            }
                            if(held && !pet.holdsPosition(t) && std::hypot(p.x-down.x,p.y-down.y)>=3)pet.drag=true;
                        }
                        double dt=std::clamp(t-last,.001,.1);
                        if(restoreOverlay){
                            repairOverlay();
                            previousWasActive=false;
                        }
#ifdef CATCURSOR_NATIVE_FULL
                        // Resting poses need no refresh between authored changes.
                        double period=pet.render(p,t,dt,false);
#ifdef CATCURSOR_EXPERIMENTAL_GPU
                        if(pet.atlas.gpuFailed){
                            switchMode(Mode::Normal);
                            warning(L"显卡连接中断，已恢复 CPU 渲染。");
                        }
#endif
                        if(pet.atlas.bake&&!pet.atlas.bake->healthy()){
                            switchMode(Mode::Normal);
                            warning(L"动作缓存无法写入，请检查磁盘空间。");
                        }
#else
                        double period=pet.render(p,t,dt,highPerformance);
#endif
                        if(!benchmark)laser.set(pet.drag?2:1,restoreOverlay);
                        restoreOverlay=false;
                        if(ready){
                            if(!completeInstallation(installStorage,installation::shortcutPath(),update::executablePath(),
                                                     previous,enableStartupOnReady,rememberOnReady)){failed=true;break;}
#ifdef CATCURSOR_NATIVE_FULL
                            if(lowOnReady&&rememberOnReady){switchMode(lowMode(lowOnReady));settings(true);}
#endif
                            SetEvent(ready);
                            ready=nullptr;
                        }
                        if(helper){
                            update::cleanHelper(helper);
                            helper=nullptr;
                        }
                        if(total){
                            shortest=std::min(shortest,t-last);
                            timing.add(t-last,previousWasActive);
                        }
                        previousWasActive=period<=interval+1e-6;
                        ++total;++frames;last=t;deadline=t+std::max(interval,period);
                        probeAt=!benchmark && period>restingCursorProbeSeconds?t+restingCursorProbeSeconds:-1;
                        if(!benchmark&&t-report>=2){
                            fps=frames/(t-report);frames=0;report=t;
                            if(probeAt>=0)wcscpy_s(tray.szTip,L"猫猫光标 · 休息中");
                            else if(!timing.activeGaps.empty())swprintf_s(tray.szTip,
                                L"猫猫光标 · %.1f FPS · 最长帧间隔 %.1f ms",fps,timing.longest()*1000);
                            else swprintf_s(tray.szTip,L"猫猫光标 · %.1f FPS",fps);
                            timing.activeGaps.clear();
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
            }else{
                armed=probeAt=-1;
                previousWasActive=false;
            }
            const DWORD timeout=probeAt>=0?DWORD(std::max(0.,std::ceil((probeAt-now())*1000))):INFINITE;
            DWORD result=MsgWaitForMultipleObjectsEx(count,waits,timeout,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            if(result==WAIT_OBJECT_0)armed=-1;
            check(result!=WAIT_FAILED && (benchmark || result!=WAIT_OBJECT_0+1));
        }
        check(!failed);
    }
};

struct RunningCopy {
    HWND window=nullptr;
    DWORD pid=0;
    std::wstring path;
};

BOOL CALLBACK findRunningCopy(HWND window,LPARAM value){
    wchar_t name[64]{};
    if(!GetClassNameW(window,name,64) || wcscmp(name,L"CatCursor.Native"))return TRUE;
    DWORD pid=0;
    GetWindowThreadProcessId(window,&pid);
    if(!pid || pid==GetCurrentProcessId())return TRUE;
    update::Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
    wchar_t path[32768]{};
    DWORD size=32768;
    if(!process || !QueryFullProcessImageNameW(process.get(),0,path,&size) ||
       !update::installedProduct(path).recognized)return TRUE;
    *reinterpret_cast<RunningCopy*>(value)={window,pid,path};
    return FALSE;
}

bool closeRunningCopy(const RunningCopy& running){
    if(!running.window)return true;
    update::Handle process(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,running.pid));
    if(!process)return !IsWindow(running.window);
    if(WaitForSingleObject(process.get(),0)==WAIT_OBJECT_0)return true;
    DWORD pid=0;
    GetWindowThreadProcessId(running.window,&pid);
    wchar_t path[32768]{};
    DWORD size=32768;
    if(pid!=running.pid || !QueryFullProcessImageNameW(process.get(),0,path,&size) ||
       !installation::samePath(path,running.path))return false;
    return PostMessageW(running.window,WM_CLOSE,0,0) && WaitForSingleObject(process.get(),5000)==WAIT_OBJECT_0;
}

std::wstring findUpgradeTarget(const std::wstring& exe,const installation::Storage& dirs,
                               const std::wstring& shortcut,const std::wstring& running){
    const auto incoming=update::installedProduct(exe);
    if(!incoming.recognized)return {};
    const std::wstring candidates[]={installation::remembered(dirs),installation::shortcutTarget(shortcut),
        installation::installedIn(installation::folderOf(exe)),running};
    for(const auto& candidate:candidates){
        if(candidate.empty())continue;
        if(installation::samePath(candidate,exe))return {};
        if(!installation::eligible(candidate))continue;
        const auto installed=update::installedProduct(candidate);
        if(incoming.version>installed.version ||
           (incoming.version==installed.version && incoming.edition!=installed.edition))return candidate;
        return {};
    }
    return {};
}

INT_PTR CALLBACK portableUpdateProc(HWND window,UINT message,WPARAM wp,LPARAM lp){
    if(message==WM_INITDIALOG){
        SetDlgItemTextW(window,IDC_PORTABLE_DETAILS,reinterpret_cast<const wchar_t*>(lp));
        return TRUE;
    }
    if(message==WM_CLOSE){EndDialog(window,IDCANCEL);return TRUE;}
    if(message==WM_COMMAND){
        const auto id=LOWORD(wp);
        if(id==IDYES || id==IDNO || id==IDCANCEL){EndDialog(window,id);return TRUE;}
    }
    return FALSE;
}

struct UpdateLaunch {
    HANDLE ready=nullptr,helper=nullptr;
    std::wstring previous;
    bool enableStartup=false,remember=false,internal=false;
    int lowFps=0;
#ifdef CATCURSOR_NATIVE_FULL
    bool clearCacheAfterInstallation()const{
        return !ready || !helper || rendercache::clearInstalled();
    }
#endif
};

UpdateLaunch updateLaunchArguments(){
    UpdateLaunch result;
    int count=0;
    auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!args)return result;
    if(count>=4 && (!wcscmp(args[1],L"--update-ready") || !wcscmp(args[1],update::renamedReadyFlag))){
        result.internal=true;
        result.ready=update::parseHandle(args[2]);result.helper=update::parseHandle(args[3]);
        if(!wcscmp(args[1],update::renamedReadyFlag)){
            result.previous=installation::join(installation::folderOf(update::executablePath()),L"CatCursor.exe");
        }
        for(int i=4;i<count;++i){
            if(!wcscmp(args[i],L"--previous") && i+1<count)result.previous=args[++i];
            else if(!wcscmp(args[i],update::startupFlag))result.enableStartup=true;
            else if(!wcscmp(args[i],update::lowPowerFlag))result.lowFps=60;
            else if(!wcscmp(args[i],update::lowPower30Flag))result.lowFps=30;
            else if(!wcscmp(args[i],update::rememberFlag))result.remember=true;
        }
    }else if(count==3 && !wcscmp(args[1],L"--update-cleanup")){
        result.internal=true;
        result.helper=update::parseHandle(args[2]);
    }
    LocalFree(args);
    return result;
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int){
    if(!wcsncmp(args,L"--guard ",8))return guardMain(args);
    if(!wcscmp(args,L"--restore"))return restoreScheme()?0:1;
    const auto launch=updateLaunchArguments();
    update::Handle ready(launch.ready),helper(launch.helper);
    if(ready)SetHandleInformation(ready.get(),HANDLE_FLAG_INHERIT,0);
    if(helper)SetHandleInformation(helper.get(),HANDLE_FLAG_INHERIT,0);
    int benchmarkHz=!wcscmp(args,L"--benchmark 120")?maxRefreshHz:
                    !wcscmp(args,L"--benchmark 60")?defaultRefreshHz:0;
#ifdef CATCURSOR_NATIVE_FULL
    bool low30=!wcscmp(args,L"--benchmark low30"),low60=!wcscmp(args,L"--benchmark low60");
    const bool cpu120=!wcscmp(args,L"--benchmark cpu120");
#ifdef CATCURSOR_EXPERIMENTAL_GPU
    const bool gpu60=!wcscmp(args,L"--benchmark gpu60");
#else
    constexpr bool gpu60=false;
#endif
    if(low30||low60)benchmarkHz=low30?30:60;
    if(gpu60||cpu120)benchmarkHz=gpu60?60:120;
#endif
    bool benchmark=benchmarkHz || !wcscmp(args,L"--benchmark");
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
    int code=0;
    try{
        code=[&]{
            std::wstring target;
            std::wstring pending,restartPath;
            bool replace=false;
            const auto exe=update::executablePath();
#if !defined(CATCURSOR_RENDER_WORKER) || defined(CATCURSOR_NATIVE_FULL)
            if(!benchmark && !launch.internal){
                RunningCopy running;
                EnumWindows(findRunningCopy,reinterpret_cast<LPARAM>(&running));
                target=findUpgradeTarget(exe,installation::storage(),installation::shortcutPath(),running.path);
                if(!target.empty()){
                    const auto before=update::installedProduct(target),after=update::installedProduct(exe);
                    auto details=L"已找到安装在以下位置的猫猫光标：\r\n"+target+L"\r\n"+
                        update::versionText(before.version)+L" → "+update::versionText(after.version);
#ifndef CATCURSOR_UNIFIED_PACKAGE
                    if(before.edition!=after.edition)details+=L"。这会切换精简版和完整版。";
#endif
                    const auto answer=DialogBoxParamW(instance,MAKEINTRESOURCEW(IDD_PORTABLE_UPDATE),nullptr,
                        portableUpdateProc,reinterpret_cast<LPARAM>(details.c_str()));
                    if(answer!=IDYES && answer!=IDNO)return 0;
                    replace=answer==IDYES;
                    if(replace){
                        pending=update::stagePath(target);
                        if(!CopyFileW(exe.c_str(),pending.c_str(),TRUE)){
                            MessageBoxW(nullptr,L"无法复制新版，请检查安装目录的写入权限。",L"猫猫光标",MB_OK|MB_ICONWARNING);
                            return 1;
                        }
                    }
                    if(!closeRunningCopy(running)){
                        if(!pending.empty())DeleteFileW(pending.c_str());
                        MessageBoxW(nullptr,L"无法关闭正在运行的旧版，请从托盘退出后重试。",L"猫猫光标",MB_OK|MB_ICONWARNING);
                        return 2;
                    }
                    restartPath=running.path;
                }
            }
#endif
            update::Handle single(CreateMutexW(nullptr,FALSE,benchmark?L"Local\\CatCursor.Windows.Benchmark":L"Local\\CatCursor.Windows"));
            if(!single || GetLastError()==ERROR_ALREADY_EXISTS){
                if(!pending.empty())DeleteFileW(pending.c_str());
                return 2;
            }
            if(replace){
                const bool rename=&update::currentSource==&update::meowseSource && !update::meowseInstallPath(target).empty();
                if(update::launchInstaller(target,pending,nullptr,{true,false,rename,false,true}))return 0;
                DeleteFileW(pending.c_str());
                single.reset();
                if(!restartPath.empty())ShellExecuteW(nullptr,L"open",restartPath.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                MessageBoxW(nullptr,L"无法开始更新，请检查安装目录的写入权限。",L"猫猫光标",MB_OK|MB_ICONWARNING);
                return 1;
            }
#ifdef CATCURSOR_NATIVE_FULL
            if(!launch.clearCacheAfterInstallation())return 1;
#endif
            App app;
            app.benchmark=benchmark;app.benchmarkHz=benchmarkHz;
#ifdef CATCURSOR_NATIVE_FULL
            if(low30||low60)app.benchmarkMode=App::lowMode(benchmarkHz);
            else if(gpu60||(benchmarkHz==120&&!cpu120))app.benchmarkMode=App::Mode::High;
#endif
            app.init(instance);
            app.run(ready && helper?ready.get():nullptr,helper.get(),launch.previous,launch.enableStartup,launch.remember,launch.lowFps);
            return 0;
        }();
    }catch(...){
        code=1;
        if(!*args)MessageBox(nullptr,L"猫猫光标运行失败，已尝试恢复系统指针。",L"猫猫光标",MB_ICONERROR);
    }
    CoUninitialize();return code;
}
