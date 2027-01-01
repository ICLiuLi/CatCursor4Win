#pragma once
#include "raster.h"
#include <emmintrin.h>
#include <bit>
namespace tabby {
struct Contour {
    using Field=std::vector<float>;
    Field field[9],all,raw,tmp;
    std::vector<int> links;
    // Conservative half-open bounds of cells touched by each part.
    struct Bounds{int x0,y0,x1,y1;};
    Bounds bounds[9];
    int w,h;float l,t,step;
    static float join(float a,float b,float k){
        float d=std::max(0.f,k-std::abs(a-b));return std::min(a,b)-d*d/(4*k);
    }
    void blur(Field& f,int passes,int part=-1){
        tmp.resize(w*h);
        int first=w+1,last=w*(h-1)-1;
        if(part>=0){
            auto& box=bounds[part];
            if(box.y0>=box.y1)return;
            // Each separable pass reaches one row above/below. At a row
            // boundary the original flat horizontal filter can cross rows.
            const bool wrap=box.x0<=passes||box.x1>=w-passes;
            const int pad=wrap?2*passes:passes;
            box={wrap?0:box.x0-passes,std::max(0,box.y0-pad),
                 wrap?w:box.x1+passes,std::min(h,box.y1+pad)};
            first=std::max(first,box.y0*w);
            last=std::min(last,box.y1*w);
        }
        while(passes-->0){
            for(int i=first-w;i<last+w;i++)tmp[i]=(f[i-1]+2*f[i]+f[i+1])*.25f;
            for(int i=first;i<last;i++)f[i]=(tmp[i-w]+2*tmp[i]+tmp[i+w])*.25f;
        }
    }
    void solve(const Body& b,const Pose& m,float scale){
        bool high=scale>3;
        step=high?.55f:std::clamp(3.2f/scale,1.f,1.25f);
        l=std::floor((b.x0-9)/step)*step;t=std::floor((b.y0-9)/step)*step;
        w=int((b.x1+9-l)/step)+2;h=int((b.y1+9-t)/step)+2;
        for(auto& f:field)f.assign(w*h,8.f);
        for(auto& box:bounds)box={w,h,0,0};
        int n=high?48:24;
        V dir[48];for(int i=0;i<n;i++)dir[i]={std::cos(i*turn/n),std::sin(i*turn/n)};
        // The eight coarse support directions are identical for all solids.
        // Keep the same dot-product order and choose the first maximum on ties.
        const int stride=n/8;
        auto directions=[&](int first,bool x){
            auto axis=[&](int i){auto d=dir[(first+i)*stride];return x?d.x:d.y;};
            return _mm_setr_ps(axis(0),axis(1),axis(2),axis(3));
        };
        const auto dx0=directions(0,true),dx1=directions(4,true);
        const auto dy0=directions(0,false),dy1=directions(4,false);
        auto hull=[&](int part,const Shape& a,const Shape& c,float k,float inset){
                auto& f=field[part];
                float edge[48];
                for(int i=0;i<n;i++){
                    V d=dir[i];auto dist=[&](const Shape& s){return xy(s.p,d)+std::sqrt(s.a*d.x*d.x+2*s.b*d.x*d.y+s.c*d.y*d.y);};
                    edge[i]=std::max(dist(a),dist(c))-inset;
                }
                int x0=std::max(0,int((-edge[n/2]-l-8)/step)),x1=std::min(w,int((edge[0]-l+8)/step)+2);
                int y0=std::max(0,int((-edge[3*n/4]-t-8)/step)),y1=std::min(h,int((edge[n/4]-t+8)/step)+2);
                if(x0>=x1||y0>=y1)return;
                auto& box=bounds[part];
                box={std::min(x0,box.x0),std::min(y0,box.y0),std::max(x1,box.x1),std::max(y1,box.y1)};
                V mid=(a.p+c.p)*.5f;
                auto bound=[](const Shape& s){return std::sqrt(std::max(s.a,s.c)+std::abs(s.b));};
                float r=std::max(bound(a),bound(c))+.5f*len(a.p-c.p);
                auto limits=[&](int i){return _mm_setr_ps(edge[i*stride],edge[(i+1)*stride],edge[(i+2)*stride],edge[(i+3)*stride]);};
                const auto e0=limits(0),e1=limits(4);
                for(int y=y0;y<y1;y++){
                  const auto py=_mm_set1_ps(t+y*step);
                  const auto ay=_mm_mul_ps(py,dy0),by=_mm_mul_ps(py,dy1);
                  for(int x=x0;x<x1;x++){
                    float& v=f[y*w+x];V pt{l+x*step,t+y*step},d=pt-mid;
                    float radius=r+v+k;
                    if(v<-7||radius<0||xy(d,d)>radius*radius)continue;
                    auto test=[&](int i){return xy(pt,dir[i])-edge[i];};
                    auto px=_mm_set1_ps(pt.x);
                    auto u=_mm_sub_ps(_mm_add_ps(_mm_mul_ps(px,dx0),ay),e0);
                    auto v1=_mm_sub_ps(_mm_add_ps(_mm_mul_ps(px,dx1),by),e1);
                    auto peak=_mm_max_ps(u,v1);
                    peak=_mm_max_ps(peak,_mm_movehl_ps(peak,peak));
                    peak=_mm_max_ss(peak,_mm_shuffle_ps(peak,peak,1));
                    float s=_mm_cvtss_f32(peak);
                    if(s>v+k)continue;
                    peak=_mm_set1_ps(s);
                    unsigned mask=_mm_movemask_ps(_mm_cmpeq_ps(u,peak))|(_mm_movemask_ps(_mm_cmpeq_ps(v1,peak))<<4);
                    int best=std::countr_zero(mask)*stride;
                    float left=test(best?best-1:n-1),right=test(best+1);
                    while(right>s){left=s;s=right;if(++best==n)best=0;right=test(best+1==n?0:best+1);}
                    while(left>s){right=s;s=left;best=best?best-1:n-1;left=test(best?best-1:n-1);}
                    float curv=2*s-left-right;
                    if(curv>1e-6f)s+=(right-left)*(right-left)/(8*curv);
                    v=k?join(v,s,k):std::min(v,s);
                  }
                }
        };
        for(auto& g:b.groups){
            for(int j=g.first;j<std::max(g.first+1,g.last);j++)
                hull(g.part,b.solids[j],b.solids[std::min(j+1,g.last)],g.part>=1&&g.part<=4&&j+1==g.last?2.5f:0,0);
        }
        float down=(1-smooth(17,24,m.pelvis.y-m.root.y))*(1-smooth(.2f,.6f,std::abs(m.roll)));
        if(down>.02f&&(classic(b.breed)||b.breed==Breed::longhair)){
            float separation=b.breed==Breed::orange?.72f*b.fold:0;
            auto foot=[&](int i)->const Shape&{return b.solids[b.groups[i+1].last];};
            auto height=[&](int i){return std::max(0.f,foot(i).center.y-m.root.y-5);};
            for(int i=0;i<4;i++){
                for(int j=i+1;j<4;j++)
                    hull(0,foot(i),foot(j),0,14*(1-down)+1.2f*std::max(height(i),height(j))+(i==0&&j==1?separation*36:0));
                if(i<2&&m.up>.05f)hull(0,b.solids[high?10:5],foot(i),0,14*(1-down*m.up)+1.2f*height(i)+separation*11);
            }
        }
        const float k=.5f+4.5f*(1-down)*(1-b.style().limb*.72f);
        auto passes=[&](float r){return int(std::round(2*r*r/(step*step)));};
        for(int i=1;i<=4;i++)blur(field[i],passes(1.1f),i);
        all.resize(w*h);
        for(int i=0;i<w*h;i++){
            float torso=field[0][i],head=field[6][i],v=join(torso,head,4);
            for(int j=1;j<=4;j++)v=std::min(v,join(torso,field[j][i],k));
            all[i]=std::min(v,join(head,std::min(field[7][i],field[8][i]),b.breed==Breed::devon?2.6f:2.f));
        }
        raw=all;blur(all,passes(1.7f));
        for(int y=0,i=0;y<h;y++)for(int x=0;x<w;x++,i++){
            V p{l+x*step,t+y*step},a=p-b.tips[0],c=p-b.tips[1];float d=std::min(xy(a,a),xy(c,c));
            if(d<144)all[i]=lerp(raw[i],all[i],smooth(4,12,std::sqrt(d)));
            all[i]=join(all[i],field[5][i],5);
        }
        blur(all,1);
    }
    template<class Fn>void trace(const Field& f,float iso,int passes,Fn emit,int part=-1){
        Bounds box{0,0,w,h};
        if(part>=0){
            box=bounds[part];
            if(box.y0>=box.y1)return;
            // Include cells straddling the boundary and preserve scan order.
            box={std::max(0,box.x0-1),std::max(0,box.y0-1),
                 std::min(w,box.x1+1),std::min(h,box.y1+1)};
        }
        const int first=2*box.y0*w,last=2*box.y1*w;
        links.resize(w*h*2);
        std::fill(links.begin()+first,links.begin()+last,-1);
        const auto level=_mm_set1_ps(iso);
        for(int y=box.y0;y<box.y1-1;y++)for(int i=y*w+box.x0;i<y*w+box.x1-1;i++){
            // Seven cells need eight columns. Uniform blocks cannot cross iso.
            if(i+7<y*w+box.x1){
                auto bits=[&](int p){return _mm_movemask_ps(_mm_cmplt_ps(_mm_loadu_ps(&f[p]),level));};
                int signs=bits(i)|(bits(i+4)<<4)|(bits(i+w)<<8)|(bits(i+w+4)<<12);
                if(signs==0||signs==65535){i+=6;continue;}
            }
            int a=2*i,b=a+3,c=a+2*w,d=a+1;
            switch((f[i]<iso)+2*(f[i+1]<iso)+4*(f[i+w+1]<iso)+8*(f[i+w]<iso)){
                case 1:links[d]=a;break;case 2:links[a]=b;break;case 3:links[d]=b;break;
                case 4:links[b]=c;break;case 5:links[d]=a;links[b]=c;break;case 6:links[a]=c;break;
                case 7:links[d]=c;break;case 8:links[c]=d;break;case 9:links[c]=a;break;
                case 10:links[a]=b;links[c]=d;break;case 11:links[c]=b;break;case 12:links[b]=d;break;
                case 13:links[b]=a;break;case 14:links[a]=d;break;
            }
        }
        Path path,buf;
        for(int j=first;j<last;j++)if(links[j]>=0){
            path.clear();
            for(int k=j;links[k]>=0;){
                int i=k/2,vert=k&1;
                float u=sat((iso-f[i])/(f[i+(vert?w:1)]-f[i]));
                path.push_back({l+(i%w+(vert?0:u))*step,t+(i/w+(vert?u:0))*step});
                int next=links[k];links[k]=-1;k=next;
            }
            int n=int(path.size());if(n<6)continue;
            buf.resize(n);
            for(int k=0;k<passes;k++){
                buf[0]=(path.back()+path[0]*2+path[1])*.25f;
                for(int i=1;i<n-1;i++)buf[i]=(path[i-1]+path[i]*2+path[i+1])*.25f;
                buf[n-1]=(path[n-2]+path[n-1]*2+path[0])*.25f;
                buf.swap(path);
            }
            emit(path);
        }
    }
    void details(Canvas& g,const Body& b,float foldedPaws=0){
        for(auto group:b.groups)if(group.rim){
            int part=group.part,mask=1<<part;
            float limb=part<5?b.style().limb:0;
            const float reveal=limb>0?foldedPaws:0.f;
            bool ear=part>=7;
            if(ear)mask|=64;
            if(part==6)mask|=384;
            trace(field[part],0,3,[&](const Path& p){
                int n=int(p.size());
                std::vector<float> opacity(n),buf(n);Path normal(n);
                for(int i=0;i<n;i++){
                    V d=p[(i+2)%n]-p[(i+n-2)%n],v=p[i];
                    normal[i]=norm({d.y,-d.x});
                    int x=std::clamp(int((v.x-l)/step+.5f),0,w-1),y=std::clamp(int((v.y-t)/step+.5f),0,h-1);
                    float depth=-all[y*w+x];if(depth<=.8f-.6f*limb)continue;
                    float other=b.depth(v+normal[i]*.6f,mask);
                    if(other<-1e8f)continue;
                    float sum=0,weight=0;
                    for(int j=group.first;j<=group.last;j++){
                        auto& s=b.solids[j];V diff=v-s.p;float dist=len(diff)-s.r;
                        if(dist>12)continue;
                        float u=dist>0?std::exp(-dist/1.5f):1;
                        sum+=u*(s.p.z+diff.x*s.dx+diff.y*s.dy);weight+=u;
                    }
                    if(weight<=0)continue;
                    float diff=sum/weight-other;
                    if(diff>-.4f-limb)
                        opacity[i]=smooth(ear?5:part==6?.8f:.6f-1.55f*limb,ear?14:part==6?5:3.6f-1.45f*limb,diff)
                            *smooth(.8f-.6f*limb,2.6f-.6f*limb,depth)*(ear?1-smooth(7,15,len(v-b.tips[part-7])):1);
                    if(reveal>0){
                        // Follow the visible paw's edge, where it overlaps the
                        // coat. Leave the buried end of each leg unmarked.
                        const V inside=v-normal[i]*.9f;
                        float pawDepth=-1e9f;
                        for(int j=group.first;j<=group.last;++j)
                            pawDepth=std::max(pawDepth,b.solids[j].depth(inside.x,inside.y));
                        const float occlusion=b.depth(inside,mask);
                        const float paw=1-smooth(4,12,len(v-b.solids[group.last].p));
                        opacity[i]=std::max(opacity[i],reveal*paw*smooth(.25f,2.f,pawDepth-occlusion)*
                            smooth(.8f,2.1f,depth));
                    }
                }
                int k=std::max(1,int(lerp(2.6f,1.9f,reveal)/step+.5f));
                for(int op:{1,-1,-1,1,0,0}){
                    for(int i=0;i<n;i++){
                        float u=op?opacity[i]:0;
                        for(int j=-k;j<=k;j++){
                            float a=opacity[(i+j+n)%n];u=op>0?std::max(u,a):op<0?std::min(u,a):u+a;
                        }
                        buf[i]=op?u:u/(k*2+1);
                    }buf.swap(opacity);
                }
                int start=0;while(start<n&&opacity[start]>.04f)start++;
                for(int i=start;i<n+start;){
                    if(opacity[i%n]<=.04f){i++;continue;}
                    int j=i;float length=0,peak=0;
                    while(i<n+start&&opacity[i%n]>.04f){length+=len(p[i%n]-p[(i+1)%n]);peak=std::max(peak,opacity[i%n]);i++;}
                    if(length<=9-3*limb-2.5f*reveal||peak<=.45f-.10f*reveal)continue;
                    Path strip;
                    for(int q=j;q<i;q++)strip.push_back(p[q%n]);
                    for(int q=i-1;q>=j;q--){int a=q%n;strip.push_back(p[a]-normal[a]*(opacity[a]*(std::max(.85f,1/g.z)+limb*.38f)));}
                    g.fill(strip,b.style().rim,1-.24f*reveal);
                }
            },part);
        }
    }
};
}
