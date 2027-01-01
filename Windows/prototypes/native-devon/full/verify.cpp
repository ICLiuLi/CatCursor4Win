#define CATCURSOR_VERIFY_MOTION
#include "main.cpp"
#include <iostream>
#include <filesystem>
#include <set>

static void verifyTables(){
    // Compare the complete decoded tables, including rarely sampled strike variants.
    for(const auto& option:coatOptions){
        const auto breed=static_cast<tabby::Breed>(option.coat);
        auto source=std::filesystem::path(__FILE__).parent_path()/(std::string(option.key)+".motion");
        std::ifstream file(source,std::ios::binary);
        check(bool(file));
        std::vector<unsigned char> data(std::istreambuf_iterator<char>{file},{});
        tabby::Rig plain,packed;
        plain.load(data.data(),data.size(),breed);
        packed.loadResource(breed,live2d::motionSource);
        check(plain.sameKeys(packed));
        auto embedded=live2d::motionSource(breed);
        std::vector<unsigned char> broken(embedded.data,embedded.data+embedded.size);
        auto reject=[&](){
            try{
                packed.loadResource(breed,[&](tabby::Breed b){
                    return b==breed?tabby::Rig::Source{broken.data(),broken.size()}:live2d::motionSource(b);
                });
            }catch(const std::runtime_error&){return;}
            throw std::runtime_error("Corrupt motion accepted");
        };
        if(!std::memcmp(embedded.data,"DP02",4)){
            broken[16]^=1;reject();broken[16]^=1;
            broken[8]=255;reject();broken[8]=embedded.data[8];
        }
        broken.pop_back();reject();broken.push_back(embedded.data[embedded.size-1]);
        broken.back()^=1;reject();broken.back()^=1;
        broken.push_back(0);reject();
        broken.resize(7);reject();
    }
    std::cout<<"PASS all motion tables byte-for-byte, invalid base, truncation and invalid trailers\n";
}

static void verifyPerch(){
    tabby::Rig rig;
    rig.loadResource(tabby::Breed::devon,live2d::motionSource);
    const auto& board=tabby::boardSurface();
    check(tabby::len(board[0]+board[2]-board[1]-board[3])<.001f);
    tabby::Body rollBody;
    for(auto clip:{devon_turn0,devon_turn1}){
        for(int i=0;i<clip.count;++i){
            const int id=clip.first+i;
            const auto pose=rig.sample(id,0);
            for(const auto& leg:pose.legs)
                check(leg.foot.y+pose.height>=tabby::boardHeight+1.7f);
            rollBody.solve(pose,false,id);
            float torsoBottom=100.f;
            for(const auto& shape:rollBody.solids)if(shape.part==0)
                torsoBottom=std::min(torsoBottom,shape.center.y-std::sqrt(shape.yy));
            check(std::abs(torsoBottom+pose.height-tabby::boardHeight)<.01f);
        }
    }
    for(auto clip:{devon_wake0,devon_wake1}){
        for(int i=0;i<clip.count;++i){
            const auto pose=rig.sample(clip.first+i,0);
            for(const auto& leg:pose.legs)
                check(leg.foot.y+pose.height>=tabby::boardHeight+1.7f);
        }
    }
    for(auto clip:{devon_followFromProne,devon_jumpAfterWake}){
        int foreContact=-1,hindContact=-1;
        float steepest=0,reach=0;
        auto throughBoard=[](tabby::V point,float radius){
            using namespace tabby;
            const V local=point-boardCenter;
            const float x=dot(local,boardWidthAxis),z=dot(local,boardForward);
            return x>boardLeft-radius && x<boardRight+radius &&
                z>boardBack-radius && z<boardFront+radius && local.y<2+radius && local.y>-6-radius;
        };
        for(int i=0;i<clip.count;++i){
            const auto frame=rig.sample(clip.first+i,0);
            const float progress=float(i)/(clip.count-1);
            if(progress>=.47f && progress<.86f){
                const auto axis=frame.pelvis-frame.chest;
                steepest=std::max(steepest,std::atan2(axis.y,tabby::len({axis.x,axis.z})));
                for(int j=0;j<2;++j){
                    const auto leg=frame.legs[j].hip-frame.legs[j].foot;
                    reach=std::max(reach,std::sqrt(tabby::dot(leg,leg)));
                }
            }
            if(progress>=.48f)for(int j=0;j<13;++j){
                auto tip=frame.tail[j];tip.y+=frame.height;
                check(!throughBoard(tip,tabby::tailRadius(tabby::Breed::devon,float(j))*.70f));
            }
            if(progress>=.49f) for(const auto& leg:frame.legs)
                for(auto point:{leg.knee,leg.paw,leg.foot,leg.toe}){
                    point.y+=frame.height;
                    const auto local=point-tabby::boardCenter;
                    if(local.y < -.1f)check(!throughBoard(point,0));
                }
            const float fore=std::min(frame.legs[0].foot.y,frame.legs[1].foot.y)+frame.height;
            const float hind=std::min(frame.legs[2].foot.y,frame.legs[3].foot.y)+frame.height;
            if(foreContact<0&&fore<7.5f)foreContact=i;
            if(hindContact<0&&hind<7.5f)hindContact=i;
            if(hindContact<0)check(frame.board==1);
        }
        check(foreContact>=0 && foreContact+2<=hindContact && steepest>.60f && reach>32.f);
        const auto pose=rig.sample(clip.first+clip.count-1,0);
        const auto root=tabby::project(pose.root);
        check(pose.board==0 && pose.height==0);
        check(std::abs(root.x-devon_boardExitX)<.001 && std::abs(root.y-devon_boardExitY)<.001);
        const auto stride=rig.sample(Pet::frame(devon_slowWalk,restYaw,.25),restYaw);
        check(tabby::len((pose.head-pose.root)-(stride.head-stride.root))<.001f);
        for(int leg=0;leg<4;++leg)
            check(tabby::len((pose.legs[leg].foot-pose.root)-(stride.legs[leg].foot-stride.root))<.001f);
    }
    std::cout<<"PASS perch geometry, airborne clearance, forepaw-first landing, exit anchors and stride\n";
}

static void verifyDevonTransitions(){
    tabby::Rig rig;
    rig.loadResource(tabby::Breed::devon,live2d::motionSource);
    auto shoulderSpan=[](const tabby::Pose& pose){
        const auto axis=pose.chest-pose.pelvis;
        return std::sqrt(tabby::dot(axis,axis));
    };
    auto verifySpan=[&](Clip clip,float limit,float yaw=0){
        auto previous=shoulderSpan(rig.sample(clip.first,yaw));
        for(int i=1;i<clip.count;++i){
            const auto span=shoulderSpan(rig.sample(clip.first+i,yaw));
            check(std::abs(span-previous)<limit);
            previous=span;
        }
    };
    for(auto clip:{devon_pawLeft,devon_pawRight,devon_pawBoth})
        for(float yaw:{-tabby::pi/2,0.f,tabby::pi/2,tabby::pi})verifySpan(clip,2.5f,yaw);
    for(auto clip:{devon_followFromProne,devon_jumpAfterWake})verifySpan(clip,5.5f);
    for(auto clip:{devon_recover0,devon_recover1,devon_rearRecover0,devon_rearRecover1})verifySpan(clip,3.5f);

    auto seam=[&](Clip from,Clip to){
        const auto a=std::bit_cast<tabby::Key>(rig.sample(from.first+from.count-1,0));
        const auto b=std::bit_cast<tabby::Key>(rig.sample(to.first,0));
        // The first 165 channels contain the body's world-space geometry.
        // Effect phases have their own loops, and can wrap at these seams.
        for(int i=0;i<165;++i)check(std::abs(a[i]-b[i])<.001f);
    };
    seam(devon_sitDown,devon_sit);
    seam(devon_sit,devon_lieDown);
    seam(devon_lieDown,devon_prone);
    seam(devon_prone,devon_doze);
    seam(devon_doze,devon_sleep0);
    seam(devon_sleep0,devon_turn0);
    seam(devon_turn0,devon_sleep1);
    seam(devon_sleep1,devon_turn1);
    seam(devon_turn1,devon_sleep0);
    const Clip wakePaths[][5]={
        {devon_sleep0,devon_wake0,devon_recover0,devon_stretchRear0,devon_rearRecover0},
        {devon_sleep1,devon_wake1,devon_recover1,devon_stretchRear1,devon_rearRecover1},
    };
    for(const auto& [sleep,wake,recover,rear,rearRecover]:wakePaths){
        seam(sleep,wake);
        seam(wake,recover);
        seam(wake,rear);
        seam(rear,rearRecover);
        seam(recover,devon_jumpAfterWake);
        seam(rearRecover,devon_jumpAfterWake);
    }
    std::cout<<"PASS Devon torso continuity and rest seams\n";
}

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
        verifyTables();
        verifyPerch();
        verifyDevonTransitions();
        for(int id:{102,112,122,132,142,105}){
            auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
            check(resource&&SizeofResource(nullptr,resource)>1024);
            auto magic=static_cast<const char*>(LockResource(LoadResource(nullptr,resource)));
            check(magic&&(id==105?!memcmp(magic,"MZ",2):
                !memcmp(magic,"DV02",4)||!memcmp(magic,"DP02",4)));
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
