#pragma once
#include "clips.h"
#include "coat.h"
#include "effects.h"
#include "profile.h"
#include <chrono>

namespace tabby {
// Project the same solids onto the ground. Each slice covers the union once,
// so the shadow stays translucent where the paws meet the body.
inline void shadow(Canvas& g,const Body& b,const Pose& m){
    if(m.shadow<=.01f||m.shadowScale<=0)return;
    constexpr int count=12;
    struct Sample {V p;float height,radius;V support[count];};
    Sample samples[150];V dir[count];
    for(int i=0;i<count;i++)dir[i]={std::cos(turn*i/count),std::sin(turn*i/count)};
    int index=0;
    for(auto& s:b.solids){
        auto& q=samples[index++];
        float h=std::max(0.f,s.center.y),f=std::exp(-h/34),x=.34f*f,y=.13f*f;
        float a=s.xx+2*x*s.xy+x*x*s.yy,c=s.zz+2*y*s.yz+y*y*s.yy,d=s.xz+x*s.yz+y*s.xy+x*y*s.yy;
        q.p={m.root.x+(s.center.x+.34f*34*(1-f)-m.root.x)*m.shadowScale,m.root.z+(s.center.z+.13f*34*(1-f)-m.root.z)*m.shadowScale};
        q.height=.55f+h/38;
        float mean=.5f*(a+c),delta=std::hypot(.5f*(a-c),d);
        q.radius=m.shadowScale*std::sqrt(std::max(0.f,s.part>=7?mean+delta:mean-delta));
        for(int i=0;i<count;i++){
            V u=dir[i],v{a*u.x+d*u.y,d*u.x+c*u.y};
            q.support[i]=v*(m.shadowScale/std::sqrt(std::max(.0001f,xy(u,v))));
        }
    }
    int rows=g.z>3?11:8;
    float alpha=1-std::pow(1-.16f*sat(m.shadow),1.f/rows);
    std::vector<float> mask(g.data.size());
    for(int k=0;k<rows;k++){
        float shift=9.f*k/(rows-1)-4.5f;
        int first=g.h,last=0;
        for(auto& group:b.groups){
            int stride=group.part>=7?std::max(1,group.last-group.first):group.part==5?2:1;
            for(int j=group.first;j<std::max(group.last,group.first+1);j+=stride){
                auto& a=samples[j];auto& b1=samples[std::min(j+stride,group.last)];
                if(shift*a.height < -a.radius&&shift*b1.height < -b1.radius)continue;
                V poly[count];float lo=1e8f,hi=-lo;
                for(int i=0;i<count;i++){
                    V v=dir[i];
                    auto support=[&](Sample& s){return s.p+s.support[i]+v*std::max(-.95f*xy(s.support[i],v),shift*s.height);};
                    V u=support(a),w=support(b1),p=xy(u,v)>xy(w,v)?u:w;
                    poly[i]=g.pos({p.x,p.y*se});lo=std::min(lo,poly[i].y);hi=std::max(hi,poly[i].y);
                }
                for(int y=std::max(0,int(lo));y<std::min(g.h,int(hi+1));y++){
                    float from=std::max(lo,float(y)),to=std::min(hi,y+1.f);
                    float scan=(from+to)*.5f;
                    float left=1e8f,right=-left;V prev=poly[count-1];
                    for(V p:poly){
                        if((p.y>scan)!=(prev.y>scan)){
                            float x=lerp(prev.x,p.x,(scan-prev.y)/(p.y-prev.y));
                            left=std::min(left,x);right=std::max(right,x);
                        }prev=p;
                    }
                    first=std::min(first,y);last=std::max(last,y+1);
                    for(int x=std::max(0,int(left));x<std::min(g.w,int(right+1));x++){
                        float a=(to-from)*(std::min(x+1.f,right)-std::max(float(x),left));
                        auto& n=mask[y*g.w+x];n=std::max(n,a);
                    }
                }
            }
        }
        for(int i=first*g.w;i<last*g.w;i++)if(mask[i]>0){over(g.data[i],0,alpha*mask[i]);mask[i]=0;}
    }
}
// Projection coefficients are shared by all shadow slices. GPU evaluation
// builds their hulls and takes the maximum coverage at overlapping paws.
struct Ground {
    struct Solid {float x,y,height,radius,a,c,d,scale;};
    struct Pair {unsigned first,second,pad0,pad1;};
    struct Data {
        Solid solids[150]{};
        Pair pairs[150]{};
        float l,t,z,tilt;
    } data{};
    int count=0,rows=0;
    float alpha=0;
    void prepare(const Canvas& g,const Body& b,const Pose& m){
        count=0;rows=0;
        if(m.shadow<=.01f||m.shadowScale<=0)return;
        rows=g.z>3?11:8;
        alpha=1-std::pow(1-.16f*sat(m.shadow),1.f/rows);
        data.l=g.l;data.t=g.t;data.z=g.z;data.tilt=se;
        int n=0;
        for(auto& s:b.solids){
            if(n>=150)throw std::runtime_error("Ground shadow capacity");
            float h=std::max(0.f,s.center.y),f=std::exp(-h/34),x=.34f*f,y=.13f*f;
            float a=s.xx+2*x*s.xy+x*x*s.yy,c=s.zz+2*y*s.yz+y*y*s.yy,d=s.xz+x*s.yz+y*s.xy+x*y*s.yy;
            float mean=.5f*(a+c),delta=std::hypot(.5f*(a-c),d);
            data.solids[n++]={m.root.x+(s.center.x+.34f*34*(1-f)-m.root.x)*m.shadowScale,
                m.root.z+(s.center.z+.13f*34*(1-f)-m.root.z)*m.shadowScale,.55f+h/38,
                m.shadowScale*std::sqrt(std::max(0.f,s.part>=7?mean+delta:mean-delta)),a,c,d,m.shadowScale};
        }
        for(auto& group:b.groups){
            int stride=group.part>=7?std::max(1,group.last-group.first):group.part==5?2:1;
            for(int j=group.first;j<std::max(group.last,group.first+1);j+=stride){
                if(count>=150)throw std::runtime_error("Ground hull capacity");
                data.pairs[count++]={unsigned(j),unsigned(std::min(j+stride,group.last)),0,0};
            }
        }
    }
};
struct Renderer{
    Ground ground;
    Rig rig;Body body;Contour contour;Coat coat;Canvas g;
    // DirectComposition keeps the coat in GPU memory. Only vector paths
    // and coverage are rasterized on the CPU in this mode.
    std::vector<Pixel> background,coverage;
    int coatX=0,coatY=0;
    struct Edge {float from,to,x,slope;};
    std::vector<Edge> edges;
    int outlineEnd=0;
    bool hasBackdrop=true;
    void appendEdges(const Path& path){
        V a=g.pos(path.back());
        for(auto point:path){
            V b=g.pos(point);
            if(a.y!=b.y)edges.push_back({a.y,b.y,a.y<b.y?a.x:b.x,(b.x-a.x)/(b.y-a.y)});
            a=b;
        }
    }
    void draw(int id,float yaw,float z,bool separate=false){
        PET_MARK(End);
        coat.separate=separate;
        if(id>=23939&&id<23971){g.init(-25,-40,56,14,z);yarn(g,id-23939);PET_MARK(Yarn);return;}
        Pose m=rig.sample(id,yaw);
        body.solve(m,z>3,id);
        float offset=ce*m.height;
        V head=project(m.head);
        float left=body.x0-13,right=body.x1+25,top=body.y0-8-offset,bottom=body.y1+10-offset;
        if(m.shadow>.01f)bottom=std::max(bottom,body.y1+34-offset);
        if(m.board>0)for(V corner:boardSurface()){
            left=std::min(left,corner.x-2);right=std::max(right,corner.x+2);
            top=std::min(top,corner.y-2);bottom=std::max(bottom,corner.y+7);
        }
        if(m.zzz>0||m.stars>0||m.question>0){
            left=std::min(left,head.x-38);right=std::max(right,head.x+48);top=std::min(top-25,head.y-62-offset);
        }
        if(m.hitL>0||m.hitR>0){left-=30;right+=20;bottom+=20;}
        g.init(left,top,right,bottom,z);board(g,m.board);
        float origin=g.t;g.t+=offset*z;
        PET_MARK(Rig);
        ground.rows=0;
        if(separate&&m.board<=0&&g.h<=1350)ground.prepare(g,body,m);
        else shadow(g,body,m);
        effects(g,m,body,false);
        PET_MARK(Shadow);
        contour.solve(body,m,z);
        PET_MARK(Field);
        coat.draw(body,m,z,contour);
        PET_MARK(Coat);
        if(!separate)contour.trace(contour.all,body.style().outline,6,[&](const Path& path){g.fill(path,white);});
        if(separate){
            coatX=int(std::floor(g.l+.5f-coat.g.l));
            coatY=int(std::floor(g.t+.5f-coat.g.t));
            // The two winding integrals are independent. Multiple disjoint
            // loops use the CPU path to preserve overlapping outline fills.
            edges.clear();int paths=0;
            auto collect=[&](const Path& path){++paths;appendEdges(path);};
            contour.trace(contour.all,body.style().outline,6,collect);
            outlineEnd=int(edges.size());
            contour.trace(contour.all,0,1,collect);
            if(paths!=2||edges.size()>2048||!outlineEnd||int(edges.size())==outlineEnd){
                edges.clear();
                contour.trace(contour.all,body.style().outline,6,[&](const Path& path){g.fill(path,white);});
            }
            hasBackdrop=edges.empty()||m.board>0||g.h>1350||m.stars>.01f||m.hitL>.01f||m.hitR>.01f;
            background.swap(g.data);
            if(edges.empty()){
                g.data.assign(background.size(),{});
                contour.trace(contour.all,0,1,[&](const Path& path){g.fill(path,white);});
                coverage.swap(g.data);
            }
            g.data.assign(background.size(),{});
        }else contour.trace(contour.all,0,1,[&](const Path& path){
            g.paint(path,[&](Pixel& p,V at,float alpha){
                auto& src=coat.g;V uv=src.pos(at);
                int x=std::clamp(int(uv.x),0,src.w-1),y=std::clamp(int(uv.y),0,src.h-1);
                auto c=src.data[y*src.w+x];over(p,c.r*65536+c.g*256+c.b,alpha);
            });
        });
        PET_MARK(Fill);
        float foldedPaws=0;
        for(auto clip:{devon_turn0,devon_turn1})if(id>=clip.first&&id<clip.first+clip.count){
            const float phase=float(id-clip.first)/(clip.count-1);
            foldedPaws=smooth(0,.10f,phase)*smooth(0,.10f,1-phase);
        }
        face(g,body,m);contour.details(g,body,foldedPaws);effects(g,m,body,true);
        if(body.fold>0){
            V knee=project(m.legs[2].knee),toe=project(m.legs[2].toe);
            Path line{knee+V{1,-4}};
            cubic(line,knee+V{-6,-3},V{knee.x-7,toe.y-3.5f},toe+V{-2,-4.5f});
            for(size_t i=1;i<line.size();i++){
                float u=(i-.5f)/(line.size()-1);
                g.line(line[i-1],line[i],1.25f,body.breed==Breed::black?0x404040:0x994a18,body.fold*.86f*sat(std::min(u/.25f,(1-u)/.30f)));
            }
        }
        g.t=origin;
        PET_MARK(Features);
    }
};
}
namespace live2d {
inline tabby::Rig::Source motionSource(tabby::Breed breed){
#ifdef CATCURSOR_NATIVE_FULL
    const int resource=102+int(breed)*10;
#else
    const int resource=102;
#endif
    auto r=FindResourceW(nullptr,MAKEINTRESOURCEW(resource),RT_RCDATA);
    require(r!=nullptr,"Missing motion");
    auto data=LockResource(LoadResource(nullptr,r));require(data!=nullptr,"Motion");
    return {static_cast<const unsigned char*>(data),SizeofResource(nullptr,r)};
}
class Worker {
    tabby::Renderer renderer;
    uint64_t frames=0,micros=0;
    int active=-1;
    void load(tabby::Breed breed){
        if(active==int(breed))return;
        renderer.rig.loadResource(breed,motionSource);
        active=int(breed);
    }
public:
    void init(){
#ifndef CATCURSOR_NATIVE_FULL
        load(tabby::Breed::devon);
#endif
    }
    void notify(HWND){}
    void discardPending(unsigned){}
    Image draw(Request key){
        auto start=std::chrono::steady_clock::now();
#ifdef CATCURSOR_NATIVE_FULL
        if(key.frame<23939)load(tabby::breedFor(key.frame));
#endif
        renderer.draw(key.frame,key.yaw,key.scale/5000.f);
        auto& g=renderer.g;
        int left=g.w,top=g.h,right=0,bottom=0;
        for(int y=0;y<g.h;y++)for(int x=0;x<g.w;x++)if(g.data[y*g.w+x].a){
            left=std::min(x,left);right=std::max(x+1,right);
            top=std::min(y,top);bottom=std::max(y+1,bottom);
        }
        require(right>left&&bottom>top,"Empty frame");
        Image out;out.request=key;
        int w=right-left,h=bottom-top;
        out.pixels.resize(w*h*4);
        auto p=out.pixels.data();
        for(int y=top;y<bottom;y++)for(int x=left;x<right;x++){
            auto c=g.data[y*g.w+x];*p++=c.b;*p++=c.g;*p++=c.r;*p++=c.a;
        }
        int elapsed=int(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count());
        out.rect={w*h*4,int(g.l)+left,int(g.t)+top,w,h,elapsed,2};
        frames++;micros+=elapsed;return out;
    }
    uint64_t gpuFrames=0;
    tabby::Renderer& prepareDirect(Request key){
        if(key.frame<23939)load(tabby::breedFor(key.frame));
        renderer.draw(key.frame,key.yaw,key.scale/5000.f,true);
        return renderer;
    }
    void submittedDirect(long long us){frames++;gpuFrames++;micros+=us;}
    void report(std::ostream& out){
        FILETIME s{},e{},k{},u{};GetProcessTimes(GetCurrentProcess(),&s,&e,&k,&u);
        auto ticks=[](FILETIME t){return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
        PROCESS_MEMORY_COUNTERS_EX mem{};mem.cb=sizeof(mem);
        GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem));
        out<<" render_requests "<<frames<<" render_completed "<<frames<<" render_total_ms "<<micros/1000.
            <<" render_gpu_frames "<<gpuFrames<<" render_native_frames "<<(frames-gpuFrames)
            <<" render_worker_cpu_ms 0 render_worker_private_bytes 0"
            <<" process_cpu_ms "<<(ticks(k)+ticks(u))/10000.
            <<" process_peak_working_bytes "<<mem.PeakWorkingSetSize<<" process_private_bytes "<<mem.PrivateUsage;
    }
};
}
