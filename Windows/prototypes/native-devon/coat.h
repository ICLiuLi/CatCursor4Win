#pragma once
#include "patterns.h"
#include "../full-render/devon-cpu.h"
namespace tabby {
struct Decal{
    const Body& body;const Pose& m;
    V center,u,v;
    struct Point{V p;float f;bool ok;};
    V grad(V p)const{V r=body.style().skull;return {p.x/(r.x*r.x),p.y/(r.y*r.y),p.z/(r.z*r.z)};}
    V onHead(V p)const{return p*(1/std::sqrt(dot(p,grad(p))));}
    Decal(const Body& b,const Pose& pose,float az,float el):body(b),m(pose){
        center=onHead({std::sin(az)*std::cos(el),std::sin(el),std::cos(az)*std::cos(el)});
        V n=norm(grad(center));u=norm({n.z,0,-n.x});v=cross(n,u);
    }
    Point operator()(float x,float y,float gap=.3f)const{
        V d=onHead(center+u*x+v*y),p=project(m.hp(d));
        float f=project(m.face.apply(norm(grad(d)))).z/body.style().headScale;
        return {p,f,f>.06f&&body.depth(p,64)<p.z+gap};
    }
};
struct Coat{
    Canvas g;
    devon::CpuMaterial material;
    bool separate=false;
    float scene[devon::sceneFloats+8]{};
    std::vector<Pixel> markings;
    void patches(const Body& b,const Pose& m){
        for(int side:{1,-1}){
            const float t=side>0?.26f:.65f;
            const V center=m.spineAt(t), spine=norm(m.spineAt(t+.05f)-m.spineAt(t-.05f));
            const V acrossHere=norm(cross(m.back,spine));
            const V up=norm(cross(spine,acrossHere));
            const V normal=norm(acrossHere*(side*.69f)+up*.72f);
            const V around=cross(spine,normal);
            const V projected=project(center);
            const float length=side>0?12.f:9.f, width=side>0?8.5f:7.5f;
            const int color=side>0?0x46404a:0xc28860;
            const V screenCenter=project(center+normal*10.f);
            g.box(g.pos(screenCenter),g.pos(screenCenter),22*g.z,[&](Pixel& pixel,int x,int y){
                const V ray=g.world(x,y);
                float depth=-1e9f;
                const auto& core=b.groups.front();
                for(int i=core.first;i<=core.last;++i)
                    depth=std::max(depth,b.solids[i].depth(ray.x,ray.y));
                if(depth<-1e8f)return;
                const float dy=ray.y-projected.y, dz=depth-projected.z;
                const V local{ray.x-projected.x,dz*se-dy*ce,dy*se+dz*ce};
                if(dot(local,normal)<=2.f)return;
                const float u=dot(local,spine)/length, v=dot(local,around)/width;
                const float ellipse=u*u+v*v+.12f*u*v+.10f*u*v*v;
                if(ellipse>=1.10f)return;
                const float mask=(1-smooth(.88f,1.10f,ellipse))*
                    (1-smooth(0.f,1.2f,b.depth(ray,1)-depth));
                over(pixel,color,mask);
            });
        }
        Path patches[2];
        for(int j=0;j<18;j++)for(int i=0;i<26;i++){
            float az=-2.7f+(i+.5f)*5.4f/26,el=-.38f+(j+.5f)*1.91f/18;
            float k=1+.06f*std::sin(el*13)+.04f*std::cos(az*11);
            auto inside=[&](float x,float y,float w,float h){V d{(az-x)/w,(el-y)/h};return xy(d,d)<k;};
            bool dark=inside(.61f,.25f,.43f,.48f)||inside(1.02f,.70f,.65f,.68f);
            if(!dark&&!inside(-.70f,.87f,.77f,.62f)&&!(el>.78f+.14f*std::cos(az*2)&&std::abs(az)>1.39f))continue;
            V pts[4];int n=0;
            for(int v:{0,1,3,2}){
                auto p=Decal(b,m,az+((v&1)?1:-1)*.56f*5.4f/26,el+((v&2)?1:-1)*.56f*1.91f/18)(0,0);
                if(!p.ok)break;
                pts[n++]=p.p;
            }
            if(n==4){
                Path& r=patches[dark];
                r.insert(r.end(),pts,pts+4);r.push_back(pts[0]);r.push_back(r[0]);
            }
        }
        g.fill(patches[0],0xba9578);g.fill(patches[1],0x52454b);
    }
    void shade(const Body& b,const Pose& m){
        float s[devon::sceneFloats]={float(g.w),float(g.h),float(b.solids.size()),0,g.l/g.z,g.t/g.z,1/g.z,1/g.z};
        V start=project(m.spine+m.back*21),d=project(m.spine-m.back*20)-start;
        d=d*(1/std::max(1.f,xy(d,d)));
        s[12]=start.x;s[13]=start.y;s[14]=d.x;s[15]=d.y;
        float x0=1e9f,x1=-1e9f,y0=x0,y1=x1;
        for(int i=0;i<4;i++){
            auto& leg=m.legs[i];V hip=project(leg.hip),foot=project(leg.foot),toe=project(leg.toe);
            V dir=foot-hip;dir=dir*(1/std::max(1.f,xy(dir,dir)));
            x0=std::min({x0,hip.x,foot.x,toe.x});x1=std::max({x1,hip.x,foot.x,toe.x});
            y0=std::min({y0,hip.y,foot.y});y1=std::max({y1,hip.y,foot.y});
            float* a=s+16+4*i;a[0]=hip.x;a[1]=hip.y;a[2]=dir.x;a[3]=dir.y;
            s[32+i]=(b.breed==Breed::silver?.31f:b.breed==Breed::longhair?.34f:.2f)*smooth(2,14,project(m.legs[i^1].foot).z-foot.z);
        }
        s[8]=std::floor(x0-16);s[9]=std::floor(y0-10);
        s[10]=2*(std::ceil(x1+16)-s[8]);s[11]=2*(std::ceil(y1+10)-s[9]);
        if(b.solids.size()>150)throw std::runtime_error("Solid count");
        float* a=s+36;
        for(auto& p:b.solids){
            for(float v:{p.p.x,p.p.y,p.p.z,float(p.part),p.ix,p.iy,2*p.ixy,p.rx,p.dx,p.dy,p.dz,p.ry})*a++=v;
        }
        if(separate){
            s[3]=float(b.breed);
            std::copy_n(s,devon::sceneFloats,scene);
            if(b.breed==Breed::devon){
                markings.swap(g.data);
                g.data.assign(markings.size(),{});
            }else{
                V cheek=project(m.hp({0,-10,14})),brow=project(m.hp({0,16,9}));
                V neck=project(neckPoint(m))+V{0,5},chest=project(m.chest)-V{0,3};
                float* p=scene+devon::sceneFloats;
                p[0]=cheek.x;p[1]=cheek.y;p[2]=std::max(7.f,len(cheek-brow));p[3]=0;
                p[4]=neck.x;p[5]=neck.y;p[6]=chest.x;p[7]=chest.y;
            }
            return;
        }
        constexpr float silver[]{125,128,137},longhair[]{38,43,52};
        material.render(s,reinterpret_cast<unsigned char*>(g.data.data()),g.data.size()*4,
            b.breed==Breed::silver?silver:b.breed==Breed::longhair?longhair:nullptr);
    }
    void lining(const Body& b,const Pose& m){
        for(int i=0;i<2;i++){
            int side=i?-1:1,mask=1<<(i+7);Ear e=m.ears[i];
            float facing=project(m.face.apply({0,-std::sin(e.pitch),std::cos(e.pitch)})).z;
            if(facing<=.12f)continue;
            auto point=[&](int j,float k){
                auto p=earPoint(e,side,j,b.breed);
                return project(m.hp(p.center+earRotate(e,side,{k*p.w,0,.66f*p.d})));
            };
            V tip=point(3,0),bowl=point(11,0),d=tip-bowl;
            Path path{tip};quad(path,point(8,-.75f),point(11,-.7f));quad(path,bowl+V{0,1},point(11,.7f));quad(path,point(8,.75f),tip);
            g.paint(path,[&](Pixel& px,V p,float a){
                float fade=smooth(0,2.5f,b.depth(p,511^mask)-b.depth(p,mask))*smooth(.12f,.58f,facing);
                float u=xy(p-bowl,d)/std::max(.01f,xy(d,d));
                int color=b.breed==Breed::silver?tint(0xa49494,0xc6b1ad,u):
                          b.breed==Breed::longhair?tint(0x706673,0x97838b,u):
                          tint(i?0xb8897c:0xaa7776,i?0xe3b7a6:0xdbada9,u);
                over(px,color,fade*a);
            });
        }
    }
    void draw(const Body& b,const Pose& m,float scale,Contour& contour){
        g.init(b.x0-5,b.y0-5,b.x1+5,b.y1+5,scale);
        if(classic(b.breed)){
            int c=b.style().fur;
            std::fill(g.data.begin(),g.data.end(),Pixel{static_cast<unsigned char>(c>>16),static_cast<unsigned char>(c>>8),static_cast<unsigned char>(c),255});
            if(b.breed==Breed::orange)orangeStripes(g,b,m);
            return;
        }
        if(b.breed!=Breed::devon){
            if(!separate)softCoat(g,b,m);
            shade(b,m);lining(b,m);
            if(b.breed==Breed::silver)silverTip(g,b,m,contour);
            else furLines(g,b,m);
            return;
        }
        V across=norm(cross(m.back,m.chest-m.pelvis));
        patches(b,m);shade(b,m);
        for(int i=0;i<3;i++)for(int j=0;j<9;j++){
            float u=(j+.35f+.27f*std::sin(float(i*5+j*3)))/9,a=.84f+(i-1)*.62f+.19f*std::sin(j*2.4f+i);
            for(int side:{-1,1}){
                V p=project(m.spineAt(u)+(m.back*std::cos(a)+across*(side*std::sin(a)))*13.1f);
                if(b.depth(p,1)>p.z+2.3f)continue;
                Path r{p+V{-1.4f,-.65f}};quad(r,p+V{-.65f,2.5f},p+V{1.4f,0},4);
                g.stroke(r,.65f,0x7f5a45,.24f);
            }
        }
        lining(b,m);
    }
};
inline void face(Canvas& g,const Body& b,const Pose& m){
    const auto& style=b.style();
    float c=sat(m.happy),h=sat(m.dizzy),a=std::clamp(m.open,0.f,1.25f),s=sat(a);
    for(int side:{1,-1}){
        Decal eye(b,m,side*.485f+std::clamp(m.lookX,-1.f,1.f)*.09f,.12f+std::clamp(m.lookY,-1.f,1.f)*.09f);
        float alpha=smooth(.08f,.26f,eye(0,0).f);if(alpha<=0)continue;
        bool dizzy=h>.5f,closed=std::max(c,1-smooth(.3f,.55f,a))>.5f;
        float up=s>.12f?lerp(.3f,1,(s-.12f)/.88f):lerp(-.5f,.3f,s/.12f),low=lerp(-.5f,-1,sat(s/.3f));
        float tilt=.16f*smooth(0,.3f,s)*(1-smooth(.45f,.95f,s))*(1-c)*side;
        if(a>1){up=a;low=-a;}up=lerp(up,.62f,c);low=lerp(low,.62f,c);
        float y=lerp(1.2f*(1-s),-2,c),radius=style.eyeRadius*lerp(1,.75f,h*2);
        int n=dizzy?(g.z>3?44:30):(g.z>3?40:26);
        Path path;std::vector<Decal::Point> pts;
        float weight=0;
        for(int i=0;i<=n;i++){
            float u=float(i)/n,r=(style.eyeRadius+.5f)*(.06f+.94f*u),t=dizzy?u*turn*2.15f+m.eyePhase*side:u*turn;
            float v=std::sin(t),x=std::cos(t);
            auto pt=dizzy?eye(x*r*side,v*r):eye(x*radius*lerp(1,1.04f,std::max(c,1-s)),y+radius*(v>0?up*v-tilt*x*v:-low*v));
            pts.push_back(pt);
            if(pt.ok){path.push_back(pt.p);weight+=pt.f;}
        }
        if(path.size()<2)continue;
        if(style.pupil>=0&&!dizzy&&(!closed||(b.breed==Breed::silver&&c<=.5f&&a>.14f))&&path.size()>5)g.fill(path,style.pupil,alpha);
        float width=std::max(.95f/g.z,style.eyeWidth*(dizzy?.92f:lerp(1,1.12f,c))*(.45f+.55f*sat(weight/path.size()*1.15f)));
        Path arc;
        for(int i=0;i<=n;i++){
            if(pts[i].ok)arc.push_back(pts[i].p);
            if(!pts[i].ok||i==n){g.stroke(arc,width,dizzy||closed?style.lid:style.eye,alpha);arc.clear();}
        }
    }
    Decal nose(b,m,0,-.19f);Path r;
    for(auto pt:{nose(-2.6f,.6f),nose(0,1.1f),nose(2.6f,.6f),nose(0,-1.9f)})if(pt.ok)r.push_back(pt.p);
    if(style.nose>=0&&r.size()==4&&nose(0,0).f>=.16f)g.fill(r,style.nose);
    float p=m.mouth;if(p<=.03f)return;
    Decal mouth(b,m,0,-.3f);float alpha=smooth(.06f,.24f,mouth(0,0).f),width=lerp(2.8f,8,std::sqrt(sat(p))),q=12.5f*p;
    auto paint=[&](Path path,int color){
        r.clear();for(auto v:path){auto pt=mouth(v.x,v.y,.6f);if(pt.ok)r.push_back(pt.p);}
        g.fill(r,color,alpha);
    };
    Path lips,tongue;
    for(int i=0;i<32;i++){
        float u=std::sin(i*turn/32),x=std::cos(i*turn/32)*width;
        lips.push_back({x*(u<0?1-.1f*u*u:1),3.2f-1.6f*p+u*(u>0?2.2f*p:q)});
        tongue.push_back({x*.62f,3.2f-1.6f*p-q*.72f+u*q*(u>0?.26f:.2f)});
    }
    paint(lips,style.mouth);paint(tongue,0xf2878c);
    if(p>.35f)for(int side:{-1,1})paint({{side*width*.74f,3.2f-.5f*p},{side*width*.34f,3.2f+.3f*p},{side*width*.52f,3.2f-4.2f*p}},0xffffff);
}
}
