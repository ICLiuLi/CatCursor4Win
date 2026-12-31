#include "main.cpp"
#include <iostream>
#include <filesystem>
#include <set>

static void playback(){
    // Drive the actual app state machine on a synthetic clock. No system input.
    Pet pet;pet.random.seed(123);pet.atlas.init();
    for(Layer* layer:{&pet.cat,&pet.yarn}){
        layer->hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
            L"STATIC",L"Devon playback",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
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
        check(id>=devon_walk.first&&id<devon_rearRecover1.first+devon_rearRecover1.count);
        for(auto m:tabby::motions)if(id>=m.first&&id<m.first+m.count*m.dirs)seen.insert(m.first);
        if(pet.yarn.last>=0)seen.insert(ball.first);
    }
    for(auto layer:{&pet.cat,&pet.yarn}){layer->hide();DestroyWindow(layer->hwnd);}
    for(auto clip:{devon_sitDown,devon_sit,devon_lieDown,devon_prone,devon_doze,devon_sleep0,devon_turn0,
                   devon_sleep1,devon_jumpAfterWake,devon_pawBoth,devon_roll,ball}){
        if(!seen.count(clip.first)){std::cerr<<"Missing state "<<clip.first<<std::endl;check(false);}
    }
    std::cout<<"Playback passed, "<<seen.size()<<" states\n";
}

int main(int argc,char** argv){
    try{
        check(argc==2||argc==3);
        tabby::Rig rig;
        auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(102),RT_RCDATA);
        rig.load(static_cast<const unsigned char*>(LockResource(LoadResource(nullptr,resource))),SizeofResource(nullptr,resource));
        // Sampled from the original rig. The two single-paw reach curves and
        // the spin pivot cannot be reconstructed by rotating a forward pose.
        auto checkPoint=[](tabby::V p,tabby::V expected){check(tabby::dot(p-expected,p-expected)<.01f);};
        checkPoint(rig.sample(devon_pawLeft.first+3,1.12f).head,{2.732f,61.912f,9.574f});
        checkPoint(rig.sample(devon_pawRight.first+3,-1.12f).head,{-2.732f,61.912f,9.574f});
        checkPoint(rig.sample(devon_pawLeft.first+3,2).head,{14.821f,61.912f,-3.942f});
        auto spin=rig.sample(devon_spinFall.first+17,1.12f);
        checkPoint(spin.root,{2.102f,0,-2.799f});checkPoint(spin.head,{-12.263f,52.588f,-22.674f});
        checkPoint(rig.sample(devon_spinFall.first+15,1.12f).back,{-.098f,.994f,-.042f});
        live2d::Worker worker;worker.init();
        auto render=[&](int id,float yaw,int scale){
            auto image=worker.draw({id,scale,yaw,id});
            const auto r=image.rect;
            check(r.width>5&&r.height>5&&r.bytes==r.width*r.height*4);
            int opaque=0;
            for(int i=0;i<r.bytes;i+=4){
                auto p=image.pixels.data()+i;check(std::max({p[0],p[1],p[2]})<=p[3]);
                if(p[3]==255)opaque++;
            }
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
        static_assert(std::size(tabby::motions)==37);
        int end=devon_walk.first;
        for(auto m:tabby::motions){
            check(m.first==end);end+=m.dirs*m.count;
            for(float yaw:{0.f,1.42f,-.85f,2.8f}){
                dump(m.first+m.count/2,yaw,10000);
                if(m.dirs==1)break;
            }
            dump(m.first,.21f,3900);
        }
        check(end==devon_rearRecover1.first+devon_rearRecover1.count);
        for(int i=0;i<ball.count;i++)dump(ball.first+i,10,10000);
        for(auto m:tabby::motions)for(int i=0;i<m.count;i++)
            dump(m.first+i,m.dirs==1?10:1.12f,8000);
        if(argc==3){check(bool(file));file.close();}
        check(render(devon_run.first,.62f,3900).pixels!=render(devon_run.first,.63f,3900).pixels);
        for(auto m:tabby::motions){
            for(int scale:{2750,5800,11600,17500})render(m.first+m.count-1,-.75f,scale);
            for(int i=0;i<m.dirs*m.count;i++)render(m.first+i,10,3900);
        }
        hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
        playback();
        {
            Atlas atlas;atlas.init();
            for(bool high:{false,true}){
                atlas.setHighPerformance(high);atlas.releaseFrames();
                for(int i=0;i<devon_sit.count;i++)check(atlas.getLive(devon_sit.first+i,.39,10,0,devon_sit.first));
                auto first=atlas.getLive(devon_sit.first,.39,10,0,devon_sit.first)->retained;
                check(first==atlas.getLive(devon_sit.first,.39,10,0,devon_sit.first)->retained);
                check(atlas.getLive(ball.first,.39,10,1,ball.first));
            }
            atlas.report(std::cout);std::cout<<std::endl;
        }
        CoUninitialize();
        std::cout<<"PASS 37 clips, "<<end-devon_walk.first<<" directional frame IDs, yarn, exact yaw, scale and cache tests\n";
        worker.report(std::cout);std::cout<<std::endl;
        std::ofstream scaleFile(std::filesystem::path(argv[1])/"scale.csv");
        scaleFile<<"scale,pass,frame,microseconds\n";
        int scales[]{3900,5800,7800,11600,17400};
        for(int pass:{1,2}){
            for(int scale:scales)for(int i=0;i<120;i++){
                float yaw=-2.8f+5.6f*i/120;
                int id=devon_run.first+i%devon_run.count;
                auto image=worker.draw({id,scale,yaw,devon_run.first});
                scaleFile<<scale<<','<<pass<<','<<i<<','<<image.rect.micros<<'\n';
            }
            std::reverse(std::begin(scales),std::end(scales));
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
