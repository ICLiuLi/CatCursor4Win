#pragma once
#include "raster.h"
namespace tabby {
constexpr int white=0xf6f6f3;
inline constexpr float boardHeight=113.f;
inline constexpr V boardCenter{51,boardHeight,9};
inline constexpr float boardDiagonal=.7071067812f;
inline constexpr V boardWidthAxis{boardDiagonal,0,boardDiagonal}, boardForward{-boardDiagonal,0,boardDiagonal};
inline constexpr float boardLeft=-25.f,boardRight=43.f,boardBack=-57.f,boardFront=58.f;
inline const Path& boardSurface(){
    static const Path corners{
        project(boardCenter+boardWidthAxis*boardLeft+boardForward*boardBack),
        project(boardCenter+boardWidthAxis*boardRight+boardForward*boardBack),
        project(boardCenter+boardWidthAxis*boardRight+boardForward*boardFront),
        project(boardCenter+boardWidthAxis*boardLeft+boardForward*boardFront)
    };
    return corners;
}
inline void board(Canvas& g,float a){
    if(a<=0)return;
    const auto& top=boardSurface();
    const V thickness{0,5};
    const Path front{top[1],top[2],top[3],top[3]+thickness,top[2]+thickness,top[1]+thickness};
    g.stroke(top,2,white,a,true);g.fill(top,0xa68a76,a);
    g.fill(front,0x776052,a);g.stroke(front,1.2f,0xe5ded5,a,true);
}
inline void effects(Canvas& g,const Pose& m,const Body& b,bool front){
    float e=m.phase-std::floor(m.phase);
    if(m.stars>.01f)for(int j=0;j<5;j++){
        float t=(j/5.f+e)*turn,v=std::sin(t),r=24*(.7f+.3f*m.stars);
        if((v>=0)!=front)continue;
        V p=project(m.head+V{std::cos(t)*r,40+1.5f*std::sin(2*t),v*r});
        float size=4.1f*(.85f+.15f*v)*lerp(.4f,1,m.stars),a=sat(m.stars*1.5f);
        Path star;
        for(int i=0;i<10;i++){
            float angle=i*pi/5-pi/2;star.push_back(p+V{std::cos(angle),std::sin(angle)}*(size*(i%2?.52f:1)));
        }
        g.stroke(star,2.6f,white,a,true);g.fill(star,0xeab73c,a);
    }
    if((m.body.z.z>.1f)==front){
        bool both=m.hitL>.01f&&m.hitR>.01f;
        for(int i=0;i<(both?1:2);i++){
            float f=both?std::max(m.hitL,m.hitR):i?m.hitR:m.hitL;
            if(f<=.01f)continue;
            V p=both?mix(m.legs[0].foot,m.legs[1].foot,.5f):m.legs[i].foot;p.y=m.root.y;
            float u=std::atan2(m.body.z.x,m.body.z.z),r=(both?17:11)+7*(1-f);
            for(int k:{0,1})for(int j=-2;j<=2;j++){
                float t=u+j*.62f;V d{std::sin(t),0,std::cos(t)};
                g.line(project(p+d*r),project(p+d*(r+(3+5*f)*(both?1.15f:1)*(j%2?.6f:1))),k?2:4,k?0x2b2b2b:white,sat(f*1.8f));
            }
        }
    }
    if(!front)return;
    if(m.zzz>.01f)for(int i=0;i<3;i++){
        float u=std::fmod(e+i/3.f,1.f),a=smooth(0,.18f,u)*(1-smooth(.72f,1,u))*m.zzz;
        float t=-.14f+.1f*std::sin(u*6),r=lerp(2.4f,5.4f,u);
        V p=project(m.head)+V{17+u*17+std::sin(u*7)*2.2f,-20-u*30};
        V x=V{std::cos(t),std::sin(t)}*(r*.8f),y=V{-std::sin(t),std::cos(t)}*r;
        Path z{p-x-y,p+x-y,p-x+y,p+x+y};
        float width=lerp(1.5f,2.2f,u);g.stroke(z,width+2.6f,white,a);g.stroke(z,width,0x3a3a3a,a);
    }
    if(m.question>0){
        float u=smooth(.07f,.2f,m.question),a=u*(1-smooth(.73f,.91f,m.question));
        V p{(b.tips[0].x+b.tips[1].x)*.5f+6,std::min(b.tips[0].y,b.tips[1].y)-7-4*u};
        float z=.68f+.32f*u+.13f*std::sin(pi*u);
        Path path{{-3.8f,-8}};cubic(path,{-3.8f,-13},{4.8f,-13},{4.8f,-8.5f});cubic(path,{4.8f,-5.4f},{.3f,-5.6f},{.3f,-2.9f});
        for(auto& v:path)v=p+v*z;
        for(int i:{0,1}){
            int color=i?0x6e5137:0xf6f3e8;float r=z*(i?1.12f:2.05f);
            g.stroke(path,(i?2.25f:4.4f)*z,color,a);g.fill(oval(p+V{.3f,1.4f}*z,r,r),color,a);
        }
    }
}
inline void yarn(Canvas& g,int f){
    V c{0,-17*ce};
    for(int i=0;i<6;i++){float r=17*(1.22f-i*.12f);g.fill(oval({8.5f,1.7f},r,r*se),0,.03f);}
    Path thread{{0,-2}},tail=thread;
    for(int i=0;i<15;i++)thread.push_back({3.4f*i,7*std::sin(i*.62f+turn*f/32)*se-1.5f});
    for(int i=1;i<15;i++)quad(tail,thread[i],mix(thread[i],thread[i+1],.5f),4);
    tail.push_back(thread.back());
    for(int i:{0,1}){
        int color=i?0xe9b53a:white;float r=i?17:20.4f;
        g.stroke(tail,i?2.295f:7.295f,color);g.fill(oval(c,r,r,64),color);
    }
    float t=turn*(f+1)/32,cs=std::cos(t),sn=std::sin(t);
    for(int axis=0;axis<3;axis++)for(int side:{1,-1})for(int j=-2;j<=2;j++){
        float k=j*.27f,r=std::sqrt(1-k*k);
        bool last=false;V from;
        for(int i=-9;i<=9;i++){
            float u=i*.86f/9,a=side*r*std::cos(u),b=r*std::sin(u);
            if(std::abs(a)<std::max(std::abs(k),std::abs(b))-.03f)continue;
            V v=axis==0?V{a,k,b}:axis==1?V{b,a,k}:V{k,b,a};
            float x=dot(v,{.8f,.36f,.48f}),y=dot(v,{-.6f,.48f,.64f});
            V p=project({x*cs+y*sn,y*cs-x*sn,dot(v,{0,-.8f,.6f})});
            if(p.z<0){last=false;continue;}
            V to=c+p*17;
            if(last)g.line(from,to,1.445f,0xb98717);
            last=true;from=to;
        }
    }
}
}
