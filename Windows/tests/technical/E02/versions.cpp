#include "main.cpp"
#include <iostream>

namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
using Image=live2d::Image;
using Request=live2d::Request;
constexpr Clip clips[]{black_run,orange_run,silver_run,devon_run,longhair_run,ball};
constexpr int sampleFrames=16,changedBreed=3;

static uintmax_t disk(const fs::path& root){
    uintmax_t bytes=0;
    for(const auto& item:fs::recursive_directory_iterator(root))
        if(item.is_regular_file())bytes+=item.file_size();
    return bytes;
}

static bool same(const Image& a,const Image& b){
    return a.rect.x==b.rect.x&&a.rect.y==b.rect.y&&a.rect.width==b.rect.width&&a.rect.height==b.rect.height&&a.pixels==b.pixels;
}
static Image draw(live2d::Worker& worker,int group,int phase,int version){
    const auto clip=clips[group];
    auto image=worker.draw({clip.first+phase,3900,live2d::authoredYaw,clip.first});
    // Stand in for a changed resource while keeping the camera and ID fixed.
    if(group==changedBreed&&version==2)image.pixels.at(0)^=1;
    return image;
}

using Frames=std::array<std::array<Image,sampleFrames>,std::size(clips)>;
static void trial(const char* name,bool perBreed,int run,const Frames& base){
    const fs::path root=std::string(name)+"-"+std::to_string(run);
    check(!fs::exists(root));
    auto folder=[&](size_t group,int version){
        if(!perBreed)return root/("all-v"+std::to_string(version));
        return root/(std::to_string(group)+"-v"+std::to_string(group==changedBreed?version:1));
    };
    live2d::Worker worker;worker.init();
    // Write in the same bounded groups used for the upgrade, and use distinct
    // readiness markers outside the production test frame set.
    for(int i=0;i<int(std::size(clips));++i){
        localbake::Store store(folder(i,1));
        for(const auto& image:base[i])store.enqueue(image);
    }
    auto exercise=[&](int version,const char* stage){
        size_t rebuilt=0,hits=0;double firstUs=0;
        for(int i=0;i<int(std::size(clips));++i){
            // Visit the changed renderer first so firstUs compares a miss in
            // both layouts rather than a miss in one and a hit in the other.
            const int group=(i+changedBreed)%std::size(clips);
            localbake::Store store(folder(group,version));
            auto marker=base[group][0];
            marker.request.frame=100000+100*version+i;
            store.enqueue(marker);
            const auto limit=Clock::now()+std::chrono::seconds(5);
            Image ready;
            while(!store.load(marker.request,ready)){
                check(store.healthy()&&Clock::now()<limit);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            check(same(marker,ready));
            for(int phase=0;phase<sampleFrames;++phase){
                auto expected=base[group][phase];
                if(group==changedBreed&&version==2)expected.pixels.at(0)^=1;
                const auto start=Clock::now();
                Image got;
                if(store.load(expected.request,got)){
                    ++hits;
                }else{
                    ++rebuilt;
                    got=draw(worker,group,phase,version);
                    store.enqueue(got);
                }
                if(phase==0&&i==0)
                    firstUs=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
                check(same(got,expected));
            }
        }
        const size_t total=std::size(clips)*sampleFrames;
        const size_t expected=version==1?0:perBreed?sampleFrames:total;
        check(rebuilt==expected&&hits==total-expected);
        std::cout<<name<<','<<run<<','<<stage<<','<<rebuilt<<','<<hits<<','<<disk(root)<<','<<firstUs<<'\n';
    };
    const auto baseline=disk(root);
    std::cout<<name<<','<<run<<",baseline,0,0,"<<baseline<<",0\n";
    exercise(2,"upgrade");
    exercise(1,"rollback");
}

int main(){
    try{
        hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
        live2d::Worker worker;worker.init();
        Frames base;
        for(int group=0;group<int(std::size(clips));++group)
            for(int phase=0;phase<sampleFrames;++phase)base[group][phase]=draw(worker,group,phase,1);
        std::cout<<"strategy,round,phase,rebuilt,hits,diskBytes,firstFrameUs\n";
        for(int round=1;round<=3;++round){
            if(round==2){trial("per_breed",true,round,base);trial("whole",false,round,base);}
            else{trial("whole",false,round,base);trial("per_breed",true,round,base);}
        }
        CoUninitialize();
    }catch(const std::exception& e){std::cerr<<"cache version comparison: "<<e.what()<<'\n';return 1;}
}
