#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

// Same scene and material as devon.hlsl. Scan only the projected box of each
// solid. All non-leg solids share a depth plane; each leg needs its own plane
// so that overlapping shapes of the same paw never shadow one another.
namespace devon {
constexpr size_t sceneFloats=9*4+150*12;
struct CpuMaterial {
    std::vector<float> depths,shadow;
    static float smooth(float x){
        x=std::clamp(x,0.f,1.f);
        return x*x*(3-2*x);
    }
    void render(const float* scene,unsigned char* rgba,size_t bytes,const float* legTint=nullptr){
        for(int i:{0,1,2,10,11}){
            if(!(scene[i]>0&&scene[i]<=2048&&std::floor(scene[i])==scene[i]))throw std::runtime_error("Material size");
        }
        const int width=int(scene[0]),height=int(scene[1]),count=int(scene[2]);
        const int w=int(scene[10]),h=int(scene[11]),area=w*h;
        if(bytes!=size_t(width)*height*4||count>150||w>512||h>512)throw std::runtime_error("Material bounds");
        const float x0=scene[8]+.25f,y0=scene[9]+.25f;
        depths.assign(5*area,-1e9f);
        shadow.assign(area,0.f);
        for(int n=0;n<count;n++){
            const float* s=scene+36+n*12;
            int part=int(s[3]);
            float* plane=depths.data()+((part>=1&&part<=4)?part:0)*area;
            int l=std::max(0,int(std::floor((s[0]-s[7]-x0)*2)));
            int r=std::min(w,int(std::ceil((s[0]+s[7]-x0)*2))+1);
            int t=std::max(0,int(std::floor((s[1]-s[11]-y0)*2)));
            int b=std::min(h,int(std::ceil((s[1]+s[11]-y0)*2))+1);
            for(int y=t;y<b;y++){
                const float dy=y0+.5f*y-s[1],q0=1-s[5]*dy*dy,q1=s[6]*dy,z0=s[2]+s[9]*dy;
                float* row=plane+w*y;
                for(int x=l;x<r;x++){
                    const float dx=x0+.5f*x-s[0],q=q0-dx*(dx*s[4]+q1);
                    if(q>0)row[x]=std::max(row[x],z0+s[8]*dx+std::sqrt(q*s[10]));
                }
            }
        }
        for(int i=0;i<area;i++){
            float front=depths[i],behind=-1e9f;
            int k=-1;
            for(int j=0;j<4;j++){
                const float z=depths[(j+1)*area+i];
                if(z>front){behind=front;front=z;k=j;}
                else behind=std::max(behind,z);
            }
            if(k<0||!scene[32+k])continue;
            const float* hip=scene+16+k*4;
            float along=(x0+.5f*(i%w)-hip[0])*hip[2]+(y0+.5f*(i/w)-hip[1])*hip[3];
            shadow[i]=std::round(255*smooth((along-.08f)/.77f)*scene[32+k]*smooth((front-behind)/7.f))/255;
        }
        auto filtered=[&](int x,int y){
            if(x<1||x>=w-1||y<1||y>=h-1)return 0.f;
            auto p=shadow.data()+w*y+x;
            return (4*p[0]+p[1]+p[-1]+p[w]+p[-w])*.125f;
        };
        constexpr float base[3]={225,213,193},mid[3]={242,233,215},end[3]={250,241,225},tint[3]={175,151,132};
        for(int y=0;y<height;y++){
            float py=scene[5]+(y+.5f)*scene[7],v=(py-y0)*2;
            int iy=int(std::floor(v));float fy=v-iy;
            for(int x=0;x<width;x++){
                float px=scene[4]+(x+.5f)*scene[6],u=(px-x0)*2;
                int ix=int(std::floor(u));float fx=u-ix;
                float top=(1-fx)*filtered(ix,iy)+fx*filtered(ix+1,iy);
                float low=(1-fx)*filtered(ix,iy+1)+fx*filtered(ix+1,iy+1);
                float a=top+(low-top)*fy;
                float g=std::clamp((px-scene[12])*scene[14]+(py-scene[13])*scene[15],0.f,1.f);
                auto p=rgba+(y*width+x)*4;
                const float back=1-p[3]/255.f;
                for(int c=0;c<3;c++){
                    float fill=g<.56f?base[c]+(mid[c]-base[c])*(g/.56f):mid[c]+(end[c]-mid[c])*((g-.56f)/.44f);
                    float color=fill*back+p[c];
                    float shade=legTint?legTint[c]:tint[c];
                    p[c]=static_cast<unsigned char>(std::clamp(color+(shade-color)*a+.5f,0.f,255.f));
                }
                p[3]=255;
            }
        }
    }
};
}
