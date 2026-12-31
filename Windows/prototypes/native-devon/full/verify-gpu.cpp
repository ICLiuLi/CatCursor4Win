#define PET_VERIFY_PIXELS
#include "main.cpp"
#include <iostream>
int main(){
    try{
        hr(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
        live2d::Worker cpu,gpu;
        cpu.init();gpu.init();
        direct2dpet::Device device;
        int frames=0,worst=0;double error=0,worstFrame=0;
        auto compare=[&](int id,float yaw,int alpha,int scale){
            live2d::Request key{id,scale,yaw,id};
            auto src=cpu.draw(key);
            auto& r=gpu.prepareDirect(key);
            device.render(id>=ball.first,r,alpha,yaw);
            const auto& rect=src.rect;
            int l=rect.x-int(r.g.l),t=rect.y-int(r.g.t);
            double sum=0;
            for(int y=0;y<r.g.h;y++)for(int x=0;x<r.g.w;x++)for(int c=0;c<4;c++){
                int wanted=0;
                if(x>=l&&x<l+rect.width&&y>=t&&y<t+rect.height)
                    wanted=(src.pixels[((y-t)*rect.width+(x-l))*4+c]*alpha+127)/255;
                int actual=device.verified[(y*r.g.w+x)*4+c];
                int delta=std::abs(actual-wanted);worst=std::max(worst,delta);sum+=delta;
            }
            sum/=rect.bytes;
            if(sum>.5)std::cerr<<"Frame "<<id<<" mean channel error "<<sum<<'\n';
            worstFrame=std::max(sum,worstFrame);error+=sum;++frames;
        };
        for(auto m:tabby::motions){
            compare(m.first+m.count/2,m.dirs==1?10.f:-.6f,255,3900);
            compare(m.first+m.count-1,m.dirs==1?10.f:1.45f,128,7800);
        }
        for(int i=0;i<32;i++)compare(ball.first+i,10,i%2?128:255,3900);
        std::cout<<"frames "<<frames<<" peak "<<worst<<" mean "<<error/frames<<" worst_frame_mean "<<worstFrame<<'\n';
        check(worstFrame<.5);
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
