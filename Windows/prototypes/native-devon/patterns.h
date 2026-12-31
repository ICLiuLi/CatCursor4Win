#pragma once
#include "contour.h"

namespace tabby {
inline V neckPoint(const Pose& m){return mix(m.neck,m.head,.45f);}
inline void softCoat(Canvas& g,const Body& b,const Pose& m){
    bool silver=b.breed==Breed::silver;
    V upper=project(m.spine+m.back*21),d=project(m.spine-m.back*20)-upper;
    d=d*(1/std::max(1.f,xy(d,d)));
    V cheek=project(m.hp({0,-10,14})),brow=project(m.hp({0,16,9}));
    float radius=std::max(7.f,len(cheek-brow));
    V neck=project(neckPoint(m))+V{0,5},chest=project(m.chest)-V{0,3};
    for(int y=0;y<g.h;y++)for(int x=0;x<g.w;x++){
        V p=g.world(x,y);float f=sat(xy(p-upper,d));
        Pixel& px=g.data[y*g.w+x];
        int color=silver?(f<.46f?tint(0x8c9198,0xc1c4c7,f/.46f):f<.82f?tint(0xc1c4c7,0xe6e5e0,(f-.46f)/.36f):tint(0xe6e5e0,0xf1efe9,(f-.82f)/.18f)):
            (f<.5f?tint(0x535963,0x69717a,2*f):tint(0x69717a,0x838a93,2*f-1));
        over(px,color,1);
        if(!silver){
            V delta=chest-neck,v=p-neck;
            float k=529-xy(delta,delta),a=xy(v,delta)+23;
            float t=k>.01f?sat((std::sqrt(std::max(0.f,a*a+k*(xy(v,v)-1)))-a)/k):sat(len(p-chest)/24);
            over(px,tint(0x989da5,0x8b919b,t/.54f),t<.54f?lerp(1,.72f,t/.54f):.72f*(1-t)/.46f);
        }
        float u=len(p-cheek)/radius;
        if(u<1)over(px,tint(silver?0xf8f5e9:0x9ba1a9,0xe1e1dd,u),(1-u)*(silver?.88f:.60f));
    }
}
inline void furLines(Canvas& g,const Body& b,const Pose& m){
    V neck=project(mix(m.chest,neckPoint(m),.4f)),side=project(m.chest-m.back*6);
    for(int i=0;i<4;i++){
        V p=neck+V{(i-1.5f)*5.2f,8+i*1.2f};
        Path line{p+V{-3,-4}};quad(line,p+V{0,2},{side.x+(i-1.5f)*5.2f,p.y+7+std::sin(float(i))*2});
        g.stroke(line,1.1f,i%2?0x333841:0xc0c6cc,i%2?.27f:.31f);
    }
    for(int i=3;i<12;i+=2){
        V p=project(m.tail[i]),diff=project(m.tail[i+1])-project(m.tail[i-1]);
        if(len(diff)<3||b.depth(p,32)>p.z+5)continue;
        V d=diff*(1/len(diff));
        for(float sign:{-1.f,1.f}){
            V n=V{-d.y,d.x}*sign;Path path{p+n*3};
            quad(path,p+d*2+n*5,p+d*5+n*5.8f);g.stroke(path,1.05f,0xa8afb8,.27f);
        }
    }
}
inline void silverTip(Canvas& g,const Body& b,const Pose& m,Contour& contour){
    V points[13];float radii[13];
    for(int i=0;i<=12;i++){points[i]=project(m.tail[i]);radii[i]=tailRadius(b.breed,float(i));}
    contour.trace(contour.field[5],0,1,[&](const Path& path){
        g.paint(path,[&](Pixel& px,V p,float coverage){
            float nearest=1e8f,along=0,depth=-1e9f;
            for(int i=0;i<12;i++){
                V d=points[i+1]-points[i],v=p-points[i];
                float t=sat(xy(v,d)/std::max(.001f,xy(d,d))),r=lerp(radii[i],radii[i+1],t);
                v=v-d*t;float dist=xy(v,v);
                if(dist>(r+1)*(r+1))continue;
                float relative=dist/(r*r),z=lerp(points[i].z,points[i+1].z,t)+std::sqrt(std::max(0.f,r*r-dist));
                if(relative+.18f<nearest||(relative<=nearest+.18f&&z>depth)){
                    nearest=relative;along=(i+t)/12;depth=z;
                }
            }
            if(depth>-1e8f&&b.depth(p,32)<=depth+1.25f)
                over(px,tint(0xc0c3c6,0,std::pow(sat(along/.93f),1.65f)),coverage*smooth(0,.2f,along));
        });
    });
}
struct StripePoint{V p,n,t;};
template<class Fn>void stripe(Canvas& g,const Body& b,Fn fn,float width,int steps,float gap,bool taper=true){
    struct Point{float u;StripePoint s;V p;int hidden;};
    auto at=[&](float u){
        StripePoint s=fn(u);V p=project(s.p);
        return Point{u,s,p,project(s.n).z<-.12f?1:b.depth(p,0)>p.z+gap?2:0};
    };
    std::vector<Point> visible;
    auto edge=[&](Point a,Point z){
        for(int k=0;k<4;k++){auto mid=at((a.u+z.u)*.5f);if(mid.hidden)z=mid;else a=mid;}
        visible.push_back(a);return z.hidden==2;
    };
    bool cut=false;
    auto end=[&](bool clipped){
        if(visible.size()>=2){
            float total=0;
            for(size_t i=1;i<visible.size();i++)total+=len(visible[i].p-visible[i-1].p);
            float strength=smooth(1.4f*width,4*width,total);
            if(strength>.05f){
                Path path,other;float pos=0;V last=visible.front().p;
                for(auto& q:visible){
                    pos+=len(q.p-last);last=q.p;
                    float w=width*strength;
                    if(taper){
                        w*=std::pow(std::max(0.f,1-q.u*q.u),.6f);
                        if(cut)w*=std::sqrt(sat(pos/(4*width)));
                        if(clipped)w*=std::sqrt(sat((total-pos)/(4*width)));
                    }
                    path.push_back(project(q.s.p+q.s.t*w));other.push_back(project(q.s.p-q.s.t*w));
                }
                path.insert(path.end(),other.rbegin(),other.rend());g.fill(path,0xc55f14);
            }
        }
        visible.clear();
    };
    Point prev=at(-1);
    for(int i=0;i<=steps;i++){
        Point p=at(i*2.f/steps-1);
        if(p.hidden){if(!prev.hidden)end(edge(prev,p));}
        else {if(prev.hidden)cut=edge(p,prev);visible.push_back(p);}
        prev=p;
    }
    end(false);
}
inline void orangeStripes(Canvas& g,const Body& b,const Pose& m){
    auto band=[&](V p,V axis,V top,float radius,float arc,float width,int n,float gap,bool taper=true){
        V v=norm(top-axis*dot(top,axis)),w=cross(axis,v);
        stripe(g,b,[&](float t){V normal=v*std::cos(t*arc)+w*std::sin(t*arc);return StripePoint{p+normal*radius,normal,axis};},width,n,gap,taper);
    };
    auto tangent=[](V a,V mid,V c,float t){return norm(bez(a,mid,c,sat(t+.05f))-bez(a,mid,c,sat(t-.05f)));};
    auto& s=b.style();float k=std::clamp(std::pow(28/std::max(m.length,8.f),.25f),.93f,1.13f);
    for(V mark:{V{-.02f,1.5f,1.9f},V{.24f,1.95f,2.1f},V{.49f,1.5f,2.1f},V{.74f,1.95f,2.1f},V{.98f,1.45f,1.9f}}){
        float t=mark.x,a=s.pelvis.at(m.up),c=s.chest.at(m.up),mid=s.mid.at(m.up);
        float r=lerp(lerp(a,mid,t),lerp(mid,c,t),t)*k;
        band(m.spineAt(t),tangent(m.pelvis,m.mid,m.chest,sat(t)),m.back,r,mark.y,mark.z,g.z>3?28:16,4);
    }
    for(int i=0;i<4;i++){
        auto& leg=m.legs[i];V hip=mix(leg.hip,i<2?m.chest:m.pelvis,.22f),knee=leg.knee*1.7f-(leg.hip+leg.paw)*.35f;
        float a=i<2?s.front.a:s.rearHip.at(m.up),c=i<2?s.front.b:s.rearKnee.at(m.up);
        for(float t:{.56f,.86f})band(bez(hip,knee,leg.paw,t),tangent(hip,knee,leg.paw,t),m.body.apply({i%2?-1.f:1.f,0,.35f}),
            lerp(lerp(a,c,t),lerp(c,s.paw,t),t),1.35f,1.35f,10,2.5f);
    }
    for(float u:{2.5f,4.7f,6.9f,9.1f}){
        int j=int(u);band(mix(m.tail[j],m.tail[j+1],u-j),norm(m.tail[j+1]-m.tail[j]),{0,se,ce},tailRadius(b.breed,u),1.75f,1.25f,10,2,false);
    }
    V tip=project(m.tail[12]);
    if(b.depth(tip,32)<tip.z+1)for(float u:{10.9f,11.4f,12.f}){
        int j=std::min(11,int(u));float r=tailRadius(b.breed,u)+.9f;
        g.fill(oval(project(mix(m.tail[j],m.tail[j+1],u-j)),r,r),0xc55f14);
    }
    auto head=[&](float a,float c,float d,float e,float width,int n){
        auto at=[&](float u){
            float x=lerp(a,d,u),y=lerp(c,e,u);
            V v{std::sin(x),std::cos(x)*std::sin(y),std::cos(x)*std::cos(y)},r=s.skull;
            return StripePoint{m.hp({v.x*r.x,v.y*r.y,v.z*r.z}),norm(m.face.apply({v.x/r.x,v.y/r.y,v.z/r.z})),{}};
        };
        stripe(g,b,[&](float t){
            float u=(t+1)*.5f;auto p=at(u);
            p.t=norm(cross(at(u+.03f).p-p.p,p.n));return p;
        },width,n,1.2f);
    };
    for(float side:{1.f,-1.f}){
        head(side*.98f,.02f,side*1.5f,-.25f,1.25f,8);head(side*.94f,-.42f,side*1.42f,-.95f,1.2f,8);
        head(side*.36f,1.85f,side*.42f,2.75f,1.5f,10);head(side*.27f,.68f,side*.3f,1.5f,1.5f,12);
    }
    head(0,1.75f,0,2.95f,1.7f,12);head(0,.62f,0,1.6f,1.7f,12);
}
}
