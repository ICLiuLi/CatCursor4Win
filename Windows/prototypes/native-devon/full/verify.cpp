#include "main.cpp"
#include <iostream>
#include <filesystem>
#include <set>

static void playback(Coat breed){
    // Drive the actual app state machine on a synthetic clock. No system input.
    Pet pet;pet.selectCoat(breed,0);pet.random.seed(123);pet.atlas.init();
    for(Layer* layer:{&pet.cat,&pet.yarn}){
        layer->hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
            L"STATIC",L"Cat playback",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        check(layer->hwnd);
    }
    POINT pos{700,500};
    std::set<int> seen;
    for(int i=0;i<30*139;i++){
        double t=i/30.;
        if(i==30*125)pos.x+=10;
        if(i==30*134)pet.play(black_pawBoth,.52,t);
        if(i==30*135)pet.play(black_roll,.64,t);
        if(i==30*136)pet.drag=true;
        if(i>=30*136&&i<30*137)pos.x+=5;
        if(i==30*137)pet.drop(t);
        pet.updateScreen(pos,t);
        pet.render(pos,t,1./30);
        int id=pet.cat.last;
        check(id>=0&&id<ball.first&&int(tabby::breedFor(id))==int(breed));
        for(auto m:tabby::motions)if(id>=m.first&&id<m.first+m.count*m.dirs)seen.insert(m.first);
        if(pet.yarn.last>=0)seen.insert(ball.first);
    }
    for(auto layer:{&pet.cat,&pet.yarn}){layer->hide();DestroyWindow(layer->hwnd);}
    check(seen.size()>=12&&seen.count(ball.first));
    if(breed==Coat::Devon)for(auto clip:{devon_sitDown,devon_sit,devon_lieDown,devon_prone,devon_doze,devon_sleep0,devon_turn0,
                   devon_sleep1,devon_jumpAfterWake,devon_pawBoth,devon_roll,ball}){
        if(!seen.count(clip.first)){std::cerr<<"Missing state "<<clip.first<<std::endl;check(false);}
    }
    std::cout<<"Playback passed, "<<seen.size()<<" states\n";
}

int main(int argc,char** argv){
    try{
        check(argc==2||argc==3);
        for(int id:{102,112,122,132,142,105}){
            auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
            check(resource&&SizeofResource(nullptr,resource)>1024);
            auto magic=static_cast<const char*>(LockResource(LoadResource(nullptr,resource)));
            check(magic&&memcmp(magic,id==105?"MZ":"DV01",id==105?2:4)==0);
        }
        live2d::Worker worker;worker.init();
        // An ordered fingerprint per rendered image for comparing two builds
        // with the same toolchain. Exclude timings and other volatile metadata.
        std::ofstream hashes(std::filesystem::path(argv[1])/"cpu-pixels.txt");
        check(bool(hashes));
        auto render=[&](int id,float yaw,int scale){
            auto image=worker.draw({id,scale,yaw,id});
            const auto r=image.rect;
            check(r.width>5&&r.height>5&&r.bytes==r.width*r.height*4);
            int opaque=0;
            for(int i=0;i<r.bytes;i+=4){
                auto p=image.pixels.data()+i;check(std::max({p[0],p[1],p[2]})<=p[3]);
                if(p[3]==255)opaque++;
            }
            uint64_t hash=14695981039346656037ull;
            for(auto c:image.pixels){hash^=c;hash*=1099511628211ull;}
            hashes<<id<<" "<<scale<<" "<<r.x<<" "<<r.y<<" "<<r.width<<" "<<r.height<<" "<<hash<<"\n";
            check(opaque>5);return image;
        };
        std::ofstream file;
        if(argc==3)file.open(std::filesystem::path(argv[1])/"preview.bin",std::ios::binary);
        auto dump=[&](int id,float yaw,int scale){
            auto image=render(id,yaw,scale);
            if(argc!=3)return;
            file.write(reinterpret_cast<const char*>(&image.request),sizeof(image.request));
            file.write(reinterpret_cast<const char*>(&image.rect),sizeof(image.rect));
            file.write(reinterpret_cast<const char*>(image.pixels.data()),image.pixels.size());
        };
        static_assert(std::size(tabby::motions)==178);
        static_assert(std::size(coatOptions)==5);
        int end=0;
        for(auto m:tabby::motions){
            check(m.first==end);end+=m.dirs*m.count;
            for(float yaw:{0.f,1.42f,-.85f,2.8f}){
                dump(m.first+m.count/2,yaw,10000);
                if(m.dirs==1)break;
            }
            dump(m.first,.21f,3900);
        }
        check(end==ball.first);
        for(int i=0;i<ball.count;i++)dump(ball.first+i,10,10000);
        if(argc==3){check(bool(file));file.close();}
        for(auto m:tabby::motions){
            if(m.dirs>1)check(render(m.first,.62f,3900).pixels!=render(m.first,.63f,3900).pixels);
            for(int scale:{2750,5800,11600,17400})render(m.first+m.count-1,-.75f,scale);
            for(int i=0;i<m.dirs*m.count;i++)render(m.first+i,10,3900);
        }
        hashes.close();check(bool(hashes));
        hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
        for(auto& option:coatOptions){
            std::cout<<"Testing "<<option.key<<std::endl;
            playback(option.coat);
        }
        {
            Atlas atlas;atlas.init();
            for(bool high:{false,true}){
                atlas.setHighPerformance(high);atlas.releaseFrames();
                for(auto clip:{devon_sit,orange_sit,longhair_sit,black_sit,silver_sit}){
                    auto first=atlas.getLive(clip.first,.39,10,0,clip.first)->retained;
                    for(int i=1;i<clip.count;i++)check(atlas.getLive(clip.first+i,.39,10,0,clip.first));
                    check(first==atlas.getLive(clip.first,.39,10,0,clip.first)->retained);
                    check(atlas.getLive(ball.first,.39,10,1,ball.first));
                    auto a=atlas.getLive(clip.first-1,.39,.42f,0,0)->retained;
                    check(a!=atlas.getLive(clip.first-1,.39,.43f,0,0)->retained);
                }
            }
        }
        CoUninitialize();
        std::cout<<"PASS 178 clips, "<<end<<" frame IDs, yarn, scale, switching and cache tests"<<std::endl;
        worker.report(std::cout);std::cout<<std::endl;
    }catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
