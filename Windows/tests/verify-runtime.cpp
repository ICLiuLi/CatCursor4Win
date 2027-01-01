#include "main.cpp"
#include <iostream>

void requireTest(bool condition,const char* message){
    if(!condition)throw std::runtime_error(message);
}

struct TestPet {
    App app;
    Pet& pet=app.pet;
    const POINT origin{-4800,-4700}, moved{-4640,-4630};
    TestPet(){
        pet.area={-5200,-5100,-4100,-4000};
        pet.x=origin.x-30;pet.y=origin.y-25;pet.last=origin;pet.lastMove=10;
        pet.atlas.init();
        for(auto* layer:{&pet.cat,&pet.yarn}){
            layer->hwnd=CreateWindowExW(WS_EX_LAYERED|WS_EX_NOACTIVATE,L"STATIC",L"CatCursor test",
                WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            requireTest(layer->hwnd!=nullptr,"test window creation");
            layer->last=-2;
        }
    }
    bool step(double time){
        const double before=pet.x;
        pet.render(moved,time,1./60);
        return pet.x!=before;
    }
    void choose(TightFollowAction option,bool value){
        pet.tightFollow.selected[static_cast<size_t>(option)]=value;
    }
};

void testSittingStability(Coat coat,bool tight){
    TestPet test;
    auto& pet=test.pet;
    pet.coat=coat;
    pet.tightFollow.enabled=tight;
    pet.screen=MonitorFromPoint(test.origin,MONITOR_DEFAULTTONEAREST);
    pet.nextDisplayCheck=100;
    pet.screenDirty=false;
    auto step=[&](int x,int y,double t){
        POINT point{test.origin.x+x,test.origin.y+y};
        pet.updateScreen(point,t);
        pet.render(point,t,1./60);
    };
    step(0,0,16);
    double start=pet.restStart;
    requireTest(start==16,"start normal rest");
    auto breed=pet.breedRest();
    const double seatedAt=start+pet.approachSeconds+(breed?breed->sitDownSeconds:sitDownSeconds);
    step(0,0,seatedAt+.1);
    requireTest(pet.seated,"reach seated pose");
    auto x=pet.x,y=pet.y;
    for(int i=1;i<=28;i++){
        step(i%2?1:-1,i%3-1,seatedAt+.5*i);
        requireTest(pet.seated&&!pet.rejoining&&pet.restStart==start,"one-pixel drift caused a stand / sit loop");
        requireTest(pet.x==x&&pet.y==y,"jitter changed resting anchor");
    }
    step(2,0,seatedAt+14.1);
    requireTest(pet.seated,"two pixels remain within anchor tolerance");
    step(3,0,seatedAt+14.2);
    requireTest(pet.restStart<0,"slow movement must accumulate from the resting anchor");
    requireTest(!pet.seated,"real movement leaves sitting");
    // Small offsets at 200% DPI must not restart the rest timeline or
    // prevent the planned transition to a prone pose. Explicit input wins.
    TestPet stationary;
    auto& other=stationary.pet;
    other.coat=coat;other.dpi=2;other.tightFollow.enabled=tight;
    other.screen=pet.screen;other.nextDisplayCheck=100;other.screenDirty=false;
    other.render(stationary.origin,16,1./60);
    auto proneAt=16+(breed?other.approachSeconds+breed->sitDownSeconds+sitSeconds+breed->lieSeconds:
                       other.lieDownEndTime());
    auto anchor=stationary.origin;
    for(double t=16.05;t<proneAt+.5;t+=.125){
        anchor.x=stationary.origin.x+(t<20?0:4);
        other.updateScreen(anchor,t);other.render(anchor,t,1./60);
        requireTest(other.restStart==16&&!other.rejoining,"rest timeline restarted at scaled DPI");
    }
    requireTest(other.lyingDown,"rest still reaches the planned prone pose");
    other.play(black_pawLeft,.42,proneAt+1);
    requireTest(other.restStart<0,"explicit input interrupts the rest even without cursor motion");
}
void testDefaultsAndSettings(){
    App app;
    requireTest(!app.pet.tightFollow.enabled,"master defaults off");
    for(const auto& option:tightFollowOptions){
        const bool selected=option.action==TightFollowAction::Sit || option.action==TightFollowAction::Prone ||
            option.action==TightFollowAction::Wake;
        requireTest(app.pet.tightFollow.selected[static_cast<size_t>(option.action)]==selected,"checkbox defaults");
        requireTest(!app.pet.tightFollow.applies(option.action),"master disables each option");
    }
    app.prefs=L"verify-tight-follow-preferences.txt";
    {
        std::ofstream legacy(app.prefs.c_str());
        legacy<<"orange\n55\nopacity 75\n";
    }
    app.settings(false);
    requireTest(!app.pet.tightFollow.enabled && app.pet.coat==Coat::Orange &&
        app.pet.opacityPercent==75 && app.pet.size==55,"legacy settings");
    app.pet.tightFollow.enabled=true;
    app.pet.tightFollow.selected[static_cast<size_t>(TightFollowAction::Prone)]=false;
    app.pet.tightFollow.selected[static_cast<size_t>(TightFollowAction::Dizzy)]=true;
    app.settings(true);
    App loaded;
    loaded.prefs=app.prefs;
    loaded.settings(false);
    requireTest(loaded.pet.tightFollow.applies(TightFollowAction::Sit) &&
        !loaded.pet.tightFollow.applies(TightFollowAction::Prone) &&
        loaded.pet.tightFollow.applies(TightFollowAction::Dizzy),"settings round trip");
    DeleteFileW(app.prefs.c_str());
}

void testMigratedShortcut(){
    const auto here=update::executablePath();
    const auto directory=here.substr(0,here.find_last_of(L'\\')+1);
    const auto old=directory+L"CatCursor.exe",renamed=directory+L"Meowse.exe";
    const auto shortcut=directory+L"verify-migrated-startup.lnk";
    DeleteFileW(shortcut.c_str());
    const auto base=directory+L"verify-migrated-settings";
    requireTest(installation::ensureDirectory(base),"create isolated config root");
    const auto legacy=installation::storageFor(base,false),meowse=installation::storageFor(base,true);
    requireTest(!installation::exists(meowse.active),"legacy configuration leaves the Meowse folder alone");
    {
        std::ofstream settings(installation::preparePreferences(legacy).c_str());
        settings<<"orange\n78\nopacity 42\n";
    }
    requireTest(!installation::exists(meowse.active),"the small release keeps the old config folder");
    const auto migrated=installation::preparePreferences(meowse);
    {
        std::ifstream original(migrated.c_str());
        std::string coat;
        original>>coat;
        requireTest(coat=="orange","copy legacy preferences for the new brand");
    }
    {
        std::ofstream edited(migrated.c_str());
        edited<<"black\n78\nopacity 42\n";
    }
    installation::preparePreferences(meowse);
    {
        std::ifstream edited(migrated.c_str());
        std::string coat;
        edited>>coat;
        requireTest(coat=="black","migration never overwrites newer preferences");
    }
    {
        std::ifstream original(installation::join(legacy.active,L"preferences.txt").c_str());
        std::string coat;
        original>>coat;
        requireTest(coat=="orange","legacy settings remain available for rollback");
    }
    requireTest(update::installedProduct(old).recognized && update::installedProduct(renamed).meowse,
        "recognize legacy and Meowse builds");
    requireTest(installation::remember(legacy.active,old),"remember selected installation");
    requireTest(writeStartupShortcut(shortcut,old,false),"prepare an isolated startup shortcut");
    requireTest(completeInstallation(meowse,shortcut,renamed,{},false),"starting portable");
    requireTest(installation::samePath(installation::shortcutTarget(shortcut),old) &&
        installation::samePath(installation::remembered(meowse),old),"portable keeps existing install and startup target");
    requireTest(completeInstallation(meowse,shortcut,renamed,old,false),"refresh startup shortcut on rename");
    requireTest(installation::samePath(installation::readRecord(meowse.active),renamed) &&
        installation::samePath(installation::readRecord(legacy.active),old),"new config remembers the renamed exe");
    ComPtr<IShellLinkW> link;
    hr(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link)));
    ComPtr<IPersistFile> file;
    hr(link.As(&file));
    hr(file->Load(shortcut.c_str(),STGM_READ));
    wchar_t location[32768]{};
    hr(link->GetPath(location,32768,nullptr,SLGP_RAWPATH));
    requireTest(CompareStringOrdinal(location,-1,renamed.c_str(),-1,TRUE)==CSTR_EQUAL,
        "startup shortcut aims at Meowse.exe");
    file.Reset();
    link.Reset();
    requireTest(DeleteFileW(shortcut.c_str())!=FALSE,"clean isolated startup shortcut");
    for(const auto& dir:{legacy.active,meowse.active}){
        DeleteFileW(installation::join(dir,L"installation.json").c_str());
        DeleteFileW(installation::join(dir,L"preferences.txt").c_str());
        RemoveDirectoryW(dir.c_str());
    }
    RemoveDirectoryW(base.c_str());
}

void testUpgradeDiscovery(){
    wchar_t environment[32768]{};
    const DWORD length=GetEnvironmentVariableW(L"MEOWSE_TEST_FIXTURES",environment,32768);
    requireTest(length>0 && length<32768,"fixture location");
    const auto here=update::executablePath();
    const auto folder=installation::folderOf(here)+L"\\verify-installation-测试";
    requireTest(installation::ensureDirectory(folder),"create Unicode installation directory");
    const auto legacy=installation::join(folder,L"CatCursor.exe");
    const auto download=installation::join(folder,L"Downloaded.exe");
    requireTest(CopyFileW(installation::join(environment,L"legacy-fixture.exe").c_str(),legacy.c_str(),FALSE)!=FALSE,
        "create legacy executable fixture");
    requireTest(CopyFileW(installation::join(environment,L"meowse-fixture.exe").c_str(),download.c_str(),FALSE)!=FALSE,
        "create downloaded executable fixture");
    const auto dirs=installation::storageFor(folder,true);
    const auto shortcut=installation::join(folder,L"startup.lnk");
    requireTest(writeStartupShortcut(shortcut,legacy,false),"record an older startup shortcut");
    requireTest(installation::samePath(findUpgradeTarget(download,dirs,shortcut,{}),legacy),
        "discover the legacy installation using its startup shortcut");
    DeleteFileW(shortcut.c_str());
    requireTest(installation::samePath(findUpgradeTarget(download,dirs,shortcut,{}),legacy),
        "discover the legacy installation beside a manual download");
    requireTest(findUpgradeTarget(legacy,dirs,shortcut,download).empty(),"no downgrade or update of current copy");
    requireTest(completeInstallation(dirs,shortcut,download,legacy,false,true),"remember manually adopted installation");
    requireTest(!installation::exists(shortcut) && installation::samePath(installation::remembered(dirs),download),
        "remembering an installation does not enable startup");
    requireTest(!completeInstallation(dirs,installation::join(folder,L"missing\\startup.lnk"),legacy,download,true),
        "startup link failure is reported");
    requireTest(installation::samePath(installation::remembered(dirs),download),"keep previous installation on startup failure");
    const auto windowFile=installation::join(folder,L"window.txt");
    DeleteFileW(windowFile.c_str());
    auto args=update::quote(legacy)+L" --test-window "+update::quote(windowFile);
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION child{};
    requireTest(CreateProcessW(legacy.c_str(),args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
        nullptr,nullptr,&startup,&child)!=FALSE,"start an isolated legacy tray process");
    update::Handle process(child.hProcess),thread(child.hThread);
    uintptr_t window=0;
    for(int attempt=0;attempt<100 && !window;++attempt){
        std::ifstream marker(windowFile.c_str());
        marker>>window;
        if(!window)Sleep(10);
    }
    const bool closed=window && closeRunningCopy({reinterpret_cast<HWND>(window),child.dwProcessId,legacy});
    if(!closed){
        TerminateProcess(process.get(),1);
        WaitForSingleObject(process.get(),5000);
    }
    requireTest(closed && WaitForSingleObject(process.get(),0)==WAIT_OBJECT_0,"close a running legacy tray before replacement");
    DeleteFileW(windowFile.c_str());
    DeleteFileW(legacy.c_str());
    DeleteFileW(download.c_str());
    DeleteFileW(installation::join(dirs.active,L"installation.json").c_str());
    RemoveDirectoryW(dirs.active.c_str());
    RemoveDirectoryW(folder.c_str());
}

void testOpacityDialog(){
    App app;
    app.prefs=L"verify-opacity-preferences.txt";
    app.pet.opacityPercent=75;
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_BAR_CLASSES};
    requireTest(InitCommonControlsEx(&controls)!=FALSE,"initialize trackbar support");
    const HWND dialog=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_OPACITY),
        nullptr,App::opacityProc,reinterpret_cast<LPARAM>(&app));
    requireTest(dialog && dialog==app.opacityDialog,"create the opacity dialog");
    wchar_t title[24]{};
    GetWindowTextW(dialog,title,24);
    requireTest(std::wstring_view(title)==L"不透明度","opacity dialog title");
    const HWND slider=GetDlgItem(dialog,IDC_OPACITY_SLIDER);
    requireTest(SendMessageW(slider,TBM_GETRANGEMIN,0,0)==25 &&
        SendMessageW(slider,TBM_GETRANGEMAX,0,0)==100,"slider range");
    requireTest(SendMessageW(slider,TBM_GETPOS,0,0)==75,"existing opacity loads");
    app.dirty=false;
    SendMessageW(slider,TBM_SETPOS,TRUE,43);
    SendMessageW(dialog,WM_HSCROLL,MAKEWPARAM(TB_THUMBTRACK,43),reinterpret_cast<LPARAM>(slider));
    requireTest(app.pet.opacityPercent==43 && app.dirty,"slider applies changes during drag");
    GetDlgItemTextW(dialog,IDC_OPACITY_VALUE,title,24);
    requireTest(std::wstring_view(title)==L"43%","live percentage label");
    SendMessageW(dialog,WM_HSCROLL,TB_ENDTRACK,reinterpret_cast<LPARAM>(slider));
    App loaded;
    loaded.prefs=app.prefs;
    loaded.settings(false);
    requireTest(loaded.pet.opacityPercent==43,"slider saves arbitrary whole percentages");
    SendMessageW(slider,WM_KEYDOWN,VK_RIGHT,0);
    SendMessageW(slider,WM_KEYUP,VK_RIGHT,0);
    requireTest(app.pet.opacityPercent==44,"keyboard adjusts native slider");
    SendMessageW(dialog,WM_COMMAND,IDCANCEL,0);
    requireTest(!app.opacityDialog && !app.quit,"closing settings leaves app running");
    loaded.settings(false);
    requireTest(loaded.pet.opacityPercent==44,"slider changes persist after close");
    DeleteFileW(app.prefs.c_str());
}

void testInteraction(Clip clip,bool enabled,bool selected,bool expectFollow){
    TestPet test;
    auto& pet=test.pet;
    pet.tightFollow.enabled=enabled;
    test.choose(TightFollowAction::Dizzy,selected);
    pet.play(clip,.64,10);
    requireTest(pet.holdsPosition(10.1)!=expectFollow,"interaction hold");
    requireTest(test.step(10.1)==expectFollow,"interaction movement");
    requireTest(pet.cat.last>=clip.first && pet.cat.last<clip.first+clip.count*clip.dirs,
        "interaction animation still plays");
}

void testRestPose(Coat coat,TightFollowAction option,bool selected){
    TestPet test;
    auto& pet=test.pet;
    pet.coat=coat;
    pet.tightFollow.enabled=true;
    test.choose(option,selected);
    pet.seated=option==TightFollowAction::Sit;
    pet.lyingDown=option==TightFollowAction::Prone;
    pet.sleeping=option==TightFollowAction::Wake;
    pet.restClip=pet.seated?black_sit:pet.lyingDown?black_lieDown:black_sleep;
    if(const auto* breed=pet.breedRest())
        pet.restClip=pet.seated?breed->sit:pet.lyingDown?breed->prone:breed->sleep[0].sleep;
    pet.restProgress=1;
    pet.play(black_wake,wakeSeconds,10);
    requireTest(pet.holdsPosition(10.1)!=selected,"rest hold matches the individual setting");
    requireTest(test.step(10.1)==selected,"rest follow matches the individual setting");
}

void testRestAnchorAndOpacity(){
    TestPet test;
    auto& pet=test.pet;
    double x=0,y=0;
    pet.x=test.origin.x+72;pet.y=test.origin.y-60;
    pet.tightFollow.enabled=true;
    test.choose(TightFollowAction::RestPosition,true);
    pet.restHome(test.origin,1,x,y);
    requireTest(x==pet.x && y==pet.y,"nearby safe resting anchor");
    pet.opacityPercent=25;
    pet.drag=true;
    test.step(10.1);
    requireTest(pet.cat.opacity==64 && pet.yarn.opacity==64,"cat and yarn have the same opacity while dragging");
    pet.opacityPercent=75;
    test.step(10.2);
    requireTest(pet.cat.opacity==191 && pet.yarn.opacity==191,"opacity updates during drag");
    pet.drop(10.2);
    test.step(10.9);
    requireTest(pet.yarn.opacity==pet.scaledOpacity(102) || pet.yarn.opacity==pet.scaledOpacity(101),
        "yarn fade multiplies configured opacity");
}

void testRestScheduling(Coat coat){
    TestPet test;
    auto& pet=test.pet;
    pet.coat=coat;
    pet.restStart=10;pet.lastMove=0;pet.approachSeconds=.5;
    pet.firstEarFlick=3;pet.earReactionPause=3;
    const auto* breed=pet.breedRest();
    const double seatedAt=10+.5+(breed?breed->sitDownSeconds:sitDownSeconds);
    const auto duration=[&](double t,bool high=false){return pet.render(test.origin,t,1./60,high);};
    requireTest(std::abs(duration(seatedAt+1)-1.5)<1e-6,"wait for the first seated reaction");
    requireTest(duration(seatedAt+firstSitSway+.2)<.1,"render the seated reaction");
    requireTest(duration(seatedAt+7)>2,"wait for the second seated reaction");
    requireTest(duration(seatedAt+7,true)<=1./maxRefreshHz,"keep high-performance cadence");
    const double proneAt=10+(breed?.5+breed->sitDownSeconds+sitSeconds+breed->lieSeconds:pet.lieDownEndTime());
    const double staticProne=duration(proneAt+.5);
    requireTest(staticProne>1,"wait between prone reactions");
    if(!breed)requireTest(duration(proneAt+3.2)<.1,"render ear flick after rest");
    const double doze=breed?breed->dozeSeconds:dozeSeconds;
    requireTest(std::abs(duration(proneAt+lyingSeconds+doze+1)-.1)<1e-6,"keep the sleeping animation");
    const double turnAt=pet.sleepPoseStart+pet.sleepLoopsBeforeTurn*sleepLoopSeconds;
    requireTest(duration(turnAt+.1)<.09 && pet.sleeping,"turn over on schedule");
    pet.tightFollow.enabled=true;
    pet.play(black_wake,wakeSeconds,turnAt+.2);
    if(!breed || !breed->jump.count)requireTest(!pet.holdsPosition(turnAt+.2),"wake without waiting for rest deadline");
}

void testDesktopResumeAndTiming(){
    App app;
    app.dirty=app.pet.screenDirty=false;
    app.held=app.pet.drag=true;
    app.onDesktopResume();
    requireTest(app.restoreOverlay && app.dirty && app.pet.screenDirty && !app.held && !app.pet.drag,
        "desktop resume schedules a fresh overlay");
    app.paused=true;app.restoreOverlay=false;
    app.onDesktopResume();
    requireTest(!app.restoreOverlay,"desktop resume respects pause");
    FrameTiming timing;
    for(int i=1;i<=20;++i)timing.add(i*.001,true);
    timing.add(3.,false);
    requireTest(timing.activeGaps.size()==20 && std::abs(timing.longest()-.02)<1e-6 &&
        std::abs(timing.p95()-.019)<1e-6,"frame timing excludes intentional gaps");
}

void testPursuitAcceleration(Coat coat,bool slowWake,bool dizzy,int hz){
    TestPet test;
    auto& pet=test.pet;
    pet.coat=coat;
    const POINT pointer{test.origin.x+560,test.origin.y-190};
    if(slowWake){
        pet.rejoining=pet.slowWakeFollow=true;
        pet.followAfter=9;
        pet.travelSpeed=slowWakeSpeed/pet.size*100.;
        pet.sampleWakeCursor(pointer,10);
        requireTest(!pet.slowWakeFollow,"a distant cursor leaves slow pursuit");
    }else{
        pet.tightFollow.enabled=true;
        if(dizzy)test.choose(TightFollowAction::Dizzy,true);
        else{
            pet.seated=true;
            const auto* breed=pet.breedRest();
            pet.restClip=breed?breed->sit:black_sit;
            pet.restProgress=1;
        }
        pet.play(dizzy?black_spinFall:black_wake,dizzy?2.2:wakeSeconds,10);
        requireTest(!pet.holdsPosition(10.01),"tight follow starts without waiting for a recovery clip");
    }
    const double start=pet.x;
    for(int i=1;i<=hz/2;++i){
        const double elapsed=double(i)/hz;
        const double x=pet.x,y=pet.y;
        pet.render(pointer,10+elapsed,1./hz);
        if(elapsed<=.075)requireTest(std::hypot(pet.x-x,pet.y-y)<850./hz,"pursuit jumps on acceleration");
    }
    requireTest(pet.x>start+120,"pursuit accelerates toward a distant cursor");
}

void testMonitorContinuity(){
    std::vector<RECT> screens;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR,HDC,LPRECT area,LPARAM context)->BOOL{
        reinterpret_cast<std::vector<RECT>*>(context)->push_back(*area);
        return TRUE;
    },reinterpret_cast<LPARAM>(&screens));
    for(const auto& from:screens)for(const auto& to:screens){
        if(EqualRect(&from,&to))continue;
        const POINT origin{from.left+(from.right-from.left)/2,from.top+(from.bottom-from.top)/2};
        const POINT destination{to.left+(to.right-to.left)/2,to.top+(to.bottom-to.top)/2};
        Pet pet;
        pet.updateScreen(origin,10);
        const double x=pet.x,y=pet.y;
        pet.travelSpeed=42;
        const double previousSpeed=pet.travelSpeed*pet.dpi;
        const auto previousMonitor=pet.screen;
        pet.updateScreen(destination,10.01);
        if(previousMonitor==pet.screen)continue;
        requireTest(pet.x==x && pet.y==y,"crossing a monitor preserves the pursuit anchor");
        requireTest(std::abs(pet.travelSpeed*pet.dpi-previousSpeed)<.001,"crossing a monitor preserves physical speed");
    }
}

#ifdef CATCURSOR_FULL
void verifyBoardHandoff(TestPet& test,int hz,bool startsSlow){
    auto& pet=test.pet;
    const double dt=1./hz;
    const double end=pet.followAfter;
    const double landingX=pet.x+devon_boardExitX*pet.dpi*pet.size/100.;
    const double landingY=pet.y+devon_boardExitY*pet.dpi*pet.size/100.;
    const POINT distantCursor{test.origin.x+400,test.origin.y-210};
    const POINT landingCursor{LONG(landingX)+12,LONG(landingY)+20};
    const POINT firstCursor=startsSlow?landingCursor:distantCursor;
    pet.sampleWakeCursor(firstCursor,end+.001);
    // Input can reach the end of the action before the desktop presents a frame.
    const double first=end+dt;
    pet.render(firstCursor,first,dt);
    requireTest(std::hypot(pet.x-landingX,pet.y-landingY)<.01,"Devon starts pursuit at the exact landing point");
    requireTest(std::abs(pet.angle-restYaw)<.001,"Devon starts pursuit facing the landing direction");
    requireTest(pet.cat.last==Pet::frame(devon_slowWalk,restYaw,.25),"Devon starts from the landing stride");
    if(startsSlow)requireTest(pet.slowWakeFollow,"slow wake lands into slow follow");
    double maxEarlyStep=0;
    for(int i=1;i<=hz/2;++i){
        const double x=pet.x,y=pet.y,t=first+i*dt;
        const POINT cursor=startsSlow && i*dt<=.04?landingCursor:distantCursor;
        pet.sampleWakeCursor(cursor,t);
        pet.render(cursor,t,dt);
        if(i*dt<=.10)maxEarlyStep=std::max(maxEarlyStep,std::hypot(pet.x-x,pet.y-y));
    }
    requireTest(maxEarlyStep<14*60./hz,"Devon eases into pursuit even with a distant cursor");
    requireTest(pet.x>landingX+15,"Devon continues after landing");
}

void testBoardExit(bool quick,bool onBack,int hz){
    TestPet test;
    auto& pet=test.pet;
    pet.coat=Coat::Devon;
    pet.tightFollow.enabled=true;
    test.choose(TightFollowAction::BoardExit,quick);
    pet.sleeping=true;
    pet.breedSleepIndex=onBack?1:0;
    pet.restClip=onBack?devon_sleep1:devon_sleep0;
    pet.play(black_wake,wakeSeconds,10);
    if(onBack){
        requireTest(pet.breedAction==Pet::BreedAction::BoardRoll&&pet.action.first==devon_turn1.first,
            "Devon rolls onto its side before rising");
        pet.sampleWakeCursor(test.moved,pet.followAfter+.01);
    }
    requireTest(pet.breedAction==Pet::BreedAction::RestLeadIn&&pet.action.first==devon_doze.first,
        "Devon passes through the prone pose before descending");
    pet.sampleWakeCursor(test.moved,pet.followAfter+.01);
    requireTest(pet.breedAction==Pet::BreedAction::Follow&&pet.action.first==devon_followFromProne.first,
        "Devon descends from the prone pose");
    const double seconds=devon_followFromProneSeconds*(quick?.5:1.);
    requireTest(std::abs(pet.duration-seconds)<.0001,"Devon jump speed follows the sub-option");
    verifyBoardHandoff(test,hz,false);
}

void testBoardExitAfterStretch(bool slow,int hz){
    TestPet test;
    auto& pet=test.pet;
    pet.coat=Coat::Devon;
    pet.rejoining=true;
    const auto& sleep=devonSleepPoses[0];
    pet.startBreedAction(slow?Pet::BreedAction::RearRecover:Pet::BreedAction::Recover,
                         slow?sleep.rearRecover:sleep.recover,10,.4);
    pet.sampleWakeCursor(test.origin,10.41);
    requireTest(pet.action.first==devon_jumpAfterWake.first,"Devon jumps down after stretching");
    verifyBoardHandoff(test,hz,slow);
}
#endif

int main(){
    try{
        hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
        testDefaultsAndSettings();
        testMigratedShortcut();
        testUpgradeDiscovery();
        testOpacityDialog();
        testInteraction(black_roll,false,false,true);
        testInteraction(black_roll,true,false,true);
        testInteraction(black_spinFall,false,true,false);
        testInteraction(black_spinFall,true,false,false);
        testInteraction(black_spinFall,true,true,true);
        for(const auto& coat:coatOptions){
            testRestScheduling(coat.coat);
            testSittingStability(coat.coat,false);
            testSittingStability(coat.coat,true);
#ifdef CATCURSOR_FULL
            if(coat.coat==Coat::Devon)continue;
#endif
            for(auto pose:{TightFollowAction::Sit,TightFollowAction::Prone,TightFollowAction::Wake}){
                testRestPose(coat.coat,pose,true);
                testRestPose(coat.coat,pose,false);
            }
        }
        testRestAnchorAndOpacity();
        testDesktopResumeAndTiming();
        for(const auto& coat:coatOptions)for(int hz:{30,60,120}){
            testPursuitAcceleration(coat.coat,false,false,hz);
            testPursuitAcceleration(coat.coat,false,true,hz);
            testPursuitAcceleration(coat.coat,true,false,hz);
        }
        testMonitorContinuity();
#ifdef CATCURSOR_FULL
        for(int hz:{30,60,120}){
            for(bool quick:{false,true})for(bool onBack:{false,true})testBoardExit(quick,onBack,hz);
            for(bool slow:{false,true})testBoardExitAfterStretch(slow,hz);
        }
#endif
        CoUninitialize();
        std::cout<<"Slider, persistence, rolling, dizziness, rest states and live/fading yarn opacity passed.\n";
        return 0;
    }catch(const std::exception& error){
        std::cerr<<error.what()<<"\n";
        return 1;
    }
}
