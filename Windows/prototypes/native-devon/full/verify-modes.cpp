// Installation fixture, isolated from the user's settings and startup folder.
// The real embedded helper copies this binary into a fresh chosen directory.
#include "main.cpp"
#include <iostream>
namespace fs=std::filesystem;
#define check(expr) do{if(!(expr))throw std::runtime_error("failed " #expr);}while(false)

static void seedUpdateCache(const fs::path& folder){
    live2d::Image stale{{devon_sit.first,3900,live2d::authoredYaw,devon_sit.first},
        {16,-2,-3,2,2,0,2},std::vector<unsigned char>(16,0x20)};
    {
        localbake::Store store(folder);
        store.enqueue(stale);
    }
    fs::copy_file(folder/rendercache::segmentNames[0],folder/rendercache::segmentNames[1]);
    std::ofstream(folder/L"keep.txt")<<"unrelated";
}

static void verifyDisk(const fs::path& dest){
    live2d::Worker worker;worker.init();
    live2d::Request fixed{devon_sit.first,3900,live2d::authoredYaw,devon_sit.first};
    auto expected=worker.draw(fixed);
    {
        localbake::Store cold(dest);
        live2d::Image image;
        check(!cold.load(fixed,image));cold.enqueue(expected);
    }
    auto read=[&](bool hit){
        localbake::Store warm(dest);
        live2d::Image restored;
        for(int i=0;i<50;i++){
            Sleep(3);
            if(warm.load(fixed,restored)){
                check(hit&&restored.pixels==expected.pixels&&restored.rect.x==expected.rect.x);
                auto alternate=fixed;alternate.scale=7800;
                check(!warm.load(alternate,restored));
                return;
            }
        }
        check(!hit);
    };
    read(true);
    {std::ofstream append(dest/L"frames-a.bin",std::ios::binary|std::ios::app);append<<"broken tail";}
    read(true);
    {std::fstream file(dest/L"frames-a.bin",std::ios::binary|std::ios::in|std::ios::out);
     file.seekg(-1,std::ios::end);char b=0;file.get(b);file.seekp(-1,std::ios::end);file.put(b^1);}
    read(false);
    live2d::Request yaw{black_run.first,3900,.01f,black_run.first};
    check(localbake::resolve(yaw)&&yaw.yaw==0);
    yaw.yaw=.09f;check(!localbake::resolve(yaw));
    // Both sides of each legacy boundary must agree after snapping.
    for(auto m:tabby::motions)if(m.dirs>1){
        Clip clip{m.first,m.dirs,m.count};
        for(int d=0;d<m.dirs;d++){
            const double edge=std::remainder((d+.5)*tau/m.dirs,tau);
            for(int phase:{0,m.count-1}){
                auto key=[&](double a){
                    return live2d::Request{Pet::frame(clip,a,(phase+.5)/m.count),3900,float(a),m.first};
                };
                auto a=key(edge-.01),b=key(edge+.01);
                check(a.frame!=b.frame);
                check(localbake::resolve(a)&&localbake::resolve(b)&&a==b);
                check((a.frame-m.first)%m.count==phase);
                auto again=a;
                check(localbake::resolve(again)&&again==a);
            }
        }
    }
    Atlas atlas;atlas.init();
    const auto folder=(dest/L"boundary").wstring();
    check(atlas.enableBake(folder));
    auto lookup=[&](double angle){
        return atlas.getLive(Pet::frame(black_run,angle,.5),.39,float(angle),0,black_run.first)->retained;
    };
    const auto left=lookup(pi/16-.01);
    check(left==lookup(pi/16+.01));
    check(atlas.enableBake(L""));
    localbake::Store reopened(folder);
    live2d::Request other{Pet::frame(black_run,pi/16+.01,.5),3900,float(pi/16+.01),black_run.first};
    check(localbake::resolve(other));
    live2d::Image hit;
    for(int i=0;i<100&&!reopened.load(other,hit);++i)Sleep(3);
    check(reopened.hits==1&&hit.pixels==worker.draw(other).pixels);
    check(lookup(pi/16-.01)!=lookup(pi/16+.01));
}
static void verifyModeMenu(App& app){
    const auto original=app.mode;
    const wchar_t* labels[]={L"普通模式（最高 60 帧）",L"高帧率模式（最高 120 帧）",
        L"低功耗模式（最高 60 帧）",L"低功耗模式（最高 30 帧）"};
    for(const auto& selected:App::modeMenuItems){
        auto menu=CreatePopupMenu();
        check(menu);
        app.mode=selected.mode;
        app.appendModeMenu(menu);
        check(GetMenuItemCount(menu)==4);
        int pos=0;
        for(const auto& item:App::modeMenuItems){
            wchar_t label[64]{};
            check(GetMenuItemID(menu,pos)==item.id&&GetSubMenu(menu,pos)==nullptr);
            check(GetMenuStringW(menu,pos,label,64,MF_BYPOSITION)>0);
            check(std::wstring_view(label)==labels[pos]);
            check(((GetMenuState(menu,pos,MF_BYPOSITION)&MF_CHECKED)!=0)==(item.mode==selected.mode));
            ++pos;
        }
        DestroyMenu(menu);
    }
    app.mode=original;
}
int main(int argc,char** argv){
    try{
        hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
        auto exe=update::executablePath();
        auto launch=updateLaunchArguments();
        fs::path root=fs::path(exe).parent_path();
        if(launch.internal)root=root.parent_path();
        fs::create_directories(root/L"local");
        auto local=installation::storageFor((root/L"local").wstring(),false);
        auto shortcut=(root/L"Startup-test.lnk").wstring();
        auto target=(root/L"chosen"/L"CatCursor.exe").wstring();
        App app;app.installStorage=local;app.prefs=installation::preparePreferences(local);
        app.pet.atlas.init();
        verifyModeMenu(app);
        const fs::path cacheFolder=app.bakeDirectory();
        const auto renamedCache=root/L"local"/L"Meowse"/rendercache::folderName;
        if(launch.internal){
            int expected=0;std::ifstream(root/L"selected.txt")>>expected;
            check((expected==30||expected==60)&&launch.lowFps==expected&&launch.remember&&!launch.enableStartup&&launch.ready&&launch.helper);
            check(installation::samePath(exe,target));
            for(const auto& folder:{cacheFolder,renamedCache})
                for(const auto* name:rendercache::segmentNames)check(fs::exists(folder/name));
            check(launch.clearCacheAfterInstallation());
            for(const auto& folder:{cacheFolder,renamedCache}){
                for(const auto* name:rendercache::segmentNames)check(!fs::exists(folder/name));
                check(fs::exists(folder/L"keep.txt"));
            }
            if(!launch.previous.empty()){
                app.settings(false);
                check(app.mode==App::lowMode(expected)&&app.pet.atlas.bake);
                check(app.pet.coat==Coat::Devon&&app.pet.opacityPercent==47);
                live2d::Request previouslyCached{devon_sit.first,3900,live2d::authoredYaw,devon_sit.first};
                live2d::Image restored;
                check(!app.pet.atlas.bake->load(previouslyCached,restored));
                auto* rendered=app.pet.atlas.getLive(devon_sit.first,.39,live2d::authoredYaw,0,devon_sit.first);
                check(rendered&&rendered->width>2&&rendered->height>2);
            }
            check(completeInstallation(local,shortcut,exe,launch.previous,launch.enableStartup,launch.remember));
            check(app.installedHere());app.switchMode(App::lowMode(launch.lowFps));app.settings(true);
            check(app.mode==App::lowMode(expected)&&app.pet.atlas.bake&&app.targetHz()==expected);
            check(!installation::exists(shortcut));
            check(SetEvent(launch.ready));
            check(WaitForSingleObject(launch.helper,5000)==WAIT_OBJECT_0);
            update::cleanHelper(launch.helper);
            app.switchMode(App::Mode::Normal);app.settings(false);
            check(app.mode==App::lowMode(expected)&&app.pet.atlas.bake&&app.targetHz()==expected);
            auto& atlas=app.pet.atlas;
            auto bitmap=atlas.getLive(devon_sit.first,.39,live2d::authoredYaw,0,devon_sit.first)->retained;
            auto cache=atlas.bake.get();
            int other=expected==30?60:30;
            app.requestLowPower(shortcut,App::lowMode(other));
            check(app.targetHz()==other&&app.pet.atlas.bake.get()==cache);
            check(atlas.getLive(devon_sit.first,.39,live2d::authoredYaw,0,devon_sit.first)->retained==bitmap);
            app.pet.refreshHz=24;check(app.targetHz()==24);app.pet.refreshHz=144;
            app.settings(true);app.switchMode(App::Mode::Normal);app.settings(false);
            check(app.mode==App::lowMode(other)&&app.targetHz()==other);
            {std::ofstream old(app.prefs.c_str());old<<"devon\n78\nrenderMode 2\n";}
            app.settings(false);check(app.mode==App::Mode::Low60&&app.targetHz()==60);
            app.switchMode(App::Mode::Normal);check(!app.pet.atlas.bake);
            std::ofstream(root/L"installed.pass")<<"ready";
            return 0;
        }
        check(argc==3);
        const bool replacing=std::string_view(argv[1])=="--replace";
        check(replacing||std::string_view(argv[1])=="--fixture");
        check(!installation::exists(target));
        int fps=std::stoi(argv[2]);check(fps==30||fps==60);
        std::ofstream(root/L"selected.txt")<<fps;
        check(SetEnvironmentVariableW(L"LOCALAPPDATA",(root/L"local").c_str()));
        seedUpdateCache(cacheFolder);
        seedUpdateCache(renamedCache);
        check(launch.clearCacheAfterInstallation());
        // Restarting the original executable after rollback only carries
        // the cleanup helper handle, without a ready event.
        update::Handle signal(CreateEventW(nullptr,TRUE,FALSE,nullptr));
        check(bool(signal));
        UpdateLaunch rollback;rollback.helper=signal.get();
        check(rollback.clearCacheAfterInstallation());
        for(const auto& folder:{cacheFolder,renamedCache})
            for(const auto* name:rendercache::segmentNames)check(fs::exists(folder/name));
        if(replacing){
            fs::create_directories(root/L"chosen");
            fs::copy_file(exe,target);
            check(installation::remember(local.active,target));
            {std::ofstream file(app.prefs.c_str());file<<"devon\n78\nopacity 47\nrenderMode "<<int(App::lowMode(fps))<<"\n";}
            app.settings(false);
            check(fs::exists(cacheFolder/rendercache::segmentNames[0])&&fs::exists(cacheFolder/rendercache::segmentNames[1]));
            check(stageLocalCopy(exe,target,nullptr,{true,false,false,false,true,fps}));
            return 0;
        }
        verifyDisk(root/L"disk");
        check(!app.installedHere());
        app.switchMode(App::lowMode(fps));
        check(app.mode==App::Mode::Normal&&!app.pet.atlas.bake);
        auto portable=app.lowPrompt(false,78,1),installed=app.lowPrompt(true,78,1);
        check(portable.find(L"安装")!=portable.npos&&installed.find(L"安装")==installed.npos);
        check(portable.find(L"128 MiB")!=portable.npos&&installed.find(L"128 MiB")!=installed.npos);
        app.pet.refreshHz=165;
        check(app.targetHz()==60);
        {std::ofstream old(app.prefs.c_str());old<<"devon\n78\nhighPerformance 1\n";}
        app.settings(false);
        check(app.mode==App::Mode::High&&!app.pet.atlas.bake&&app.targetHz()==120);
        for(int resource:{161,162})check(!FindResourceW(nullptr,MAKEINTRESOURCEW(resource),RT_RCDATA));
        auto first=app.pet.atlas.getLive(devon_run.first,.39,.31f,0,devon_run.first)->retained;
        check(first&&app.pet.atlas.getLive(devon_run.first,.39,.32f,0,devon_run.first)->retained!=first);
        app.pet.refreshHz=75;check(app.targetHz()==75);
        app.switchMode(App::Mode::Normal);
        check(!app.pet.atlas.bake&&app.targetHz()==60);
        app.settings(true);
        fs::create_directories(root/L"chosen");
        check(stageLocalCopy(exe,target,nullptr,{true,true,false,false,true,fps}));
        std::cout<<"PASS cache reload, corruption fallback, prompt variants, mode and FPS limits\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<" system "<<GetLastError()<<'\n';return 1;}
}
