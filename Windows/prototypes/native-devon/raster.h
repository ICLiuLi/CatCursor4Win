#pragma once
#include "model.h"
namespace tabby {
using Path=std::vector<V>;
struct Pixel{unsigned char r,g,b,a;};
inline int tint(int a,int b,float t){
    int out=0;
    for(int shift:{0,8,16})out|=int(lerp((a>>shift)&255,(b>>shift)&255,sat(t))+.5f)<<shift;
    return out;
}
inline void over(Pixel& p,int c,float a){
    if(a<=0)return;
    if(a>=1){
        p={static_cast<unsigned char>(c>>16),static_cast<unsigned char>(c>>8),static_cast<unsigned char>(c),255};
        return;
    }
    p={static_cast<unsigned char>(lerp(p.r,c>>16,a)+.5f),
       static_cast<unsigned char>(lerp(p.g,(c>>8)&255,a)+.5f),
       static_cast<unsigned char>(lerp(p.b,c&255,a)+.5f),
       static_cast<unsigned char>(lerp(p.a,255,a)+.5f)};
}
inline Path oval(V p,float x,float y,int n=40){
    Path r;for(int i=0;i<n;i++){float t=i*turn/n;r.push_back(p+V{x*std::cos(t),y*std::sin(t)});}return r;
}
inline void quad(Path& r,V b,V c,int n=10){
    V a=r.back();for(int i=1;i<=n;i++)r.push_back(bez(a,b,c,float(i)/n));
}
inline void cubic(Path& r,V b,V c,V d,int n=12){
    V a=r.back();for(int i=1;i<=n;i++){float t=float(i)/n;r.push_back(mix(bez(a,b,c,t),bez(b,c,d,t),t));}
}
struct Canvas{
    int w,h;float z,l,t;
    std::vector<Pixel> data;
    void init(float x0,float y0,float x1,float y1,float scale){
        z=scale;l=std::floor(x0*z);t=std::floor(y0*z);
        w=int(std::ceil(x1*z)-l);h=int(std::ceil(y1*z)-t);
        if(w<=0||h<=0||w>2048||h>2048)throw std::runtime_error("Canvas dimensions");
        data.assign(w*h,{});
    }
    V pos(V p)const{return {p.x*z-l,p.y*z-t};}
    V world(int x,int y)const{return {(x+l+.5f)/z,(y+t+.5f)/z};}
    template<class Fn>void box(V a,V b,float ext,Fn fn){
        int x0=std::max(0,int(std::min(a.x,b.x)-ext)),x1=std::min(w,int(std::max(a.x,b.x)+ext+1));
        int y0=std::max(0,int(std::min(a.y,b.y)-ext)),y1=std::min(h,int(std::max(a.y,b.y)+ext+1));
        for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)fn(data[y*w+x],x,y);
    }
    void line(V a,V b,float width,int color,float alpha=1){
        a=pos(a);b=pos(b);V d=b-a;float inv=1/std::max(.0001f,xy(d,d)),r=width*z*.5f+.5f;
        box(a,b,r,[&](Pixel& p,int x,int y){
            V v=V{x+.5f,y+.5f}-a;float s=len(v-d*sat(xy(v,d)*inv));
            over(p,color,alpha*std::min(1.f,r-s));
        });
    }
    void stroke(const Path& path,float width,int color,float alpha=1,bool closed=false){
        if(path.size()<2||alpha<=0)return;
        // Union segment coverage before blending, including where a lid folds
        // back on itself or two faded strokes of a sleeping Z meet.
        float r=width*z*.5f+.5f;
        int x0=w,x1=0,y0=h,y1=0;
        for(auto pt:path){
            V a=pos(pt);
            x0=std::min(x0,int(a.x-r));y0=std::min(y0,int(a.y-r));
            x1=std::max(x1,int(a.x+r)+1);y1=std::max(y1,int(a.y+r)+1);
        }
        x0=std::max(0,x0);y0=std::max(0,y0);x1=std::min(w,x1);y1=std::min(h,y1);
        if(x1<=x0||y1<=y0)return;
        int stride=x1-x0;
        std::vector<float> mask(stride*(y1-y0));
        V a=pos(path.front());
        for(size_t i=1;i<path.size()+closed;i++){
            V b=pos(path[i%path.size()]),d=b-a;float inv=1/std::max(.0001f,xy(d,d));
            box(a,b,r,[&](Pixel&,int x,int y){
                V v=V{x+.5f,y+.5f}-a;float s=len(v-d*sat(xy(v,d)*inv));
                auto& coverage=mask[(y-y0)*stride+x-x0];coverage=std::max(coverage,r-s);
            });
            a=b;
        }
        for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)
            over(data[y*w+x],color,alpha*sat(mask[(y-y0)*stride+x-x0]));
    }
    // Non-zero winding, exact horizontal coverage, four subpixel scan lines.
    struct Edge{float y0,y1,x,k;int sign,next;};
    std::vector<Edge> edges;
    std::vector<int> rows,active;
    std::vector<std::pair<float,int>> hits;
    std::vector<float> coverage;
    template<class Paint>void paint(const Path& r,Paint fn){
        if(r.size()<3)return;
        edges.clear();active.clear();
        rows.assign(h,-1);
        int ymin=h,ymax=0;
        V a=pos(r.back());
        for(auto pt:r){
            V b=pos(pt);
            if(a.y!=b.y){
                V u=a,v=b;if(u.y>v.y)std::swap(u,v);
                int first=std::max(0,int(u.y));
                if(first<h&&v.y>0){
                    edges.push_back({u.y,v.y,u.x,(v.x-u.x)/(v.y-u.y),a.y<b.y?1:-1,rows[first]});
                    rows[first]=int(edges.size())-1;
                    ymin=std::min(ymin,first);ymax=std::max(ymax,int(v.y));
                }
            }a=b;
        }
        coverage.assign(w,0);
        for(int y=std::max(0,ymin);y<=std::min(h-1,ymax);y++){
            // Only intersect edges crossing this row. Keep exact subpixel tests
            // and sorting at shared vertices and self-intersections.
            for(int i=rows[y];i>=0;i=edges[i].next)active.push_back(i);
            int left=w,right=-1;
            for(int j=0;j<4;j++){
                float v=y+.125f+j*.25f;hits.clear();
                for(int i:active){
                    auto& e=edges[i];
                    if(v>=e.y0&&v<e.y1)hits.emplace_back(e.x+(v-e.y0)*e.k,e.sign);
                }
                std::sort(hits.begin(),hits.end());
                int winding=0;float start=0;
                for(auto [x,sign]:hits){
                    if(!winding)start=x;
                    winding+=sign;if(winding)continue;
                    int u=std::max(0,int(start)),end=std::min(w-1,int(x));
                    if(u>end)continue;
                    left=std::min(left,u);right=std::max(right,end);
                    for(;u<=end;u++)coverage[u]+=.25f*std::max(0.f,std::min(x,u+1.f)-std::max(start,float(u)));
                }
            }
            std::erase_if(active,[&](int i){return edges[i].y1<=y+1.f;});
            for(int x=left;x<=right;x++){
                if(coverage[x]>0)fn(data[y*w+x],world(x,y),coverage[x]);
                coverage[x]=0;
            }
        }
    }
    void fill(const Path& r,int color,float alpha=1){
        paint(r,[&](Pixel& p,V,float a){over(p,color,a*alpha);});
    }
};
}
