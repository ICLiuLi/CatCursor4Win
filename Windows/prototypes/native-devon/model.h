#pragma once
#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <stdexcept>
#include "third_party/miniz_tinfl.h"

namespace tabby {
constexpr float pi=3.14159265f,turn=2*pi,se=.3746065934f,ce=.9271838546f;
inline float sat(float x){return std::clamp(x,0.f,1.f);}
inline float smooth(float a,float b,float v){float x=sat((v-a)/(b-a));return x*x*(3-2*x);}
inline float lerp(float a,float b,float u){return a+(b-a)*u;}
struct V{
    float x=0,y=0,z=0;
    V operator+(V p)const{return {x+p.x,y+p.y,z+p.z};}
    V operator-(V p)const{return {x-p.x,y-p.y,z-p.z};}
    V operator*(float t)const{return {x*t,y*t,z*t};}
};
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float xy(V a,V b){return a.x*b.x+a.y*b.y;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float len(V v){return std::sqrt(xy(v,v));}
inline V norm(V p){return p*(1/std::sqrt(std::max(1e-16f,dot(p,p))));}
inline V mix(V p,V q,float t){return p+(q-p)*t;}
inline V bez(V p,V q,V r,float t){return mix(mix(p,q,t),mix(q,r,t),t);}
inline V project(V p){return {p.x,p.z*se-p.y*ce,p.y*se+p.z*ce};}
#include "profiles.h"
struct Axes{
    V x,y,z;
    V apply(V v)const{return x*v.x+y*v.y+z*v.z;}
};
struct Leg {V hip,knee,paw,foot,toe,direction,right;};
struct Ear {float pitch,splay;};
struct Pose{
    V root,pelvis,spine,chest,mid,neck,back,head;
    Axes face,body;
    Leg legs[4];V tail[13];
    float up,length,roll;
    Ear ears[2];
    float open,lookX,lookY,happy,dizzy,eyePhase,mouth;
    float shadow,shadowScale,stars,hitL,hitR,zzz,phase,board,height,question;
    V hp(V v)const{return head+face.apply(v);}
    V spineAt(float t)const{return bez(pelvis,mid,chest,t);}
};
static_assert(sizeof(Pose)==189*4);
struct Motion {int first,dirs,count,base,variants,side;};
inline constexpr Motion motions[]={
#ifdef CATCURSOR_NATIVE_FULL
#include "full/motion.inc"
#else
#include "motion.inc"
#endif
};
using Key=std::array<float,189>;
class Rig{
    std::vector<Key> frames;
    static uint32_t word(const unsigned char* p){
        uint32_t value;std::memcpy(&value,p,4);return value;
    }
    static void unpack(void* dst,size_t size,const unsigned char* data,size_t bytes){
        if(tinfl_decompress_mem_to_mem(dst,size,data,bytes,TINFL_FLAG_PARSE_ZLIB_HEADER)!=size)
            throw std::runtime_error("Invalid motion stream");
    }
    template<class Consume>
    static void unpackChunks(const unsigned char* data,size_t bytes,size_t expected,Consume consume){
        std::array<unsigned char,TINFL_LZ_DICT_SIZE> ring;
        tinfl_decompressor inflater;
        tinfl_init(&inflater);
        size_t total=0;
        for(;;){
            const size_t offset=total%ring.size();
            size_t input=bytes,output=ring.size()-offset;
            const auto result=tinfl_decompress(&inflater,data,&input,ring.data(),ring.data()+offset,&output,
                TINFL_FLAG_PARSE_ZLIB_HEADER);
            if(output>expected-total || (result!=TINFL_STATUS_DONE &&
               (result!=TINFL_STATUS_HAS_MORE_OUTPUT || !output)))break;
            consume(ring.data()+offset,output);
            total+=output;
            data+=input;bytes-=input;
            if(result==TINFL_STATUS_DONE){
                if(total==expected && !bytes)return;
                break;
            }
        }
        throw std::runtime_error("Invalid motion stream");
    }
    static unsigned expectedRows(Breed breed){
        unsigned rows=0;
        for(auto m:motions)if(breedFor(m.first)==breed)rows=unsigned(m.base+m.count*m.variants);
        return rows;
    }
public:
#ifdef CATCURSOR_VERIFY_MOTION
    bool sameKeys(const Rig& other)const{
        return frames.size()==other.frames.size()&&
            !std::memcmp(frames.data(),other.frames.data(),frames.size()*sizeof(Key));
    }
#endif
    void load(const unsigned char* data,size_t bytes,Breed breed=Breed::devon){
        if(bytes<=8)throw std::runtime_error("Truncated motion");
        const size_t count=word(data+4);
        if(!count||count!=expectedRows(breed))throw std::runtime_error("Motion count");
        frames.resize(count);
        if(!std::memcmp(data,"DV01",4))return unpack(frames.data(),count*sizeof(Key),data+8,bytes-8);
        if(std::memcmp(data,"DV02",4))throw std::runtime_error("Invalid cat motion");
        auto dst=reinterpret_cast<unsigned char*>(frames.data());
        size_t row=0,col=0;
        unsigned char value=0;
        unpackChunks(data+8,bytes-8,count*sizeof(Key),[&](const unsigned char* chunk,size_t length){
            // The inflater's dictionary holds deltas. Write restored bytes
            // directly to the final pose table as each column arrives.
            for(size_t i=0;i<length;++i){
                value+=chunk[i];
                dst[row*sizeof(Key)+col]=value;
                if(++row==count){row=0;++col;value=0;}
            }
        });
    }
    struct Source{const unsigned char* data;size_t size;};
    template<class Fetch> void loadResource(Breed breed,Fetch fetch){
        const auto [data,bytes]=fetch(breed);
        if(bytes<4||std::memcmp(data,"DP02",4))return load(data,bytes,breed);
        if(bytes<=20)throw std::runtime_error("Truncated motion patch");
        const unsigned count=word(data+4),base=word(data+8),changes=word(data+12);
        if(base>=unsigned(breed)||count!=expectedRows(breed)||changes>count)
            throw std::runtime_error("Invalid motion patch metadata");
        const auto parent=fetch(Breed(base));
        if(parent.size<=8||std::memcmp(parent.data,"DV02",4)||word(parent.data+4)!=count||
            std::memcmp(parent.data+parent.size-4,data+16,4))
            throw std::runtime_error("Mismatched motion base");
        load(parent.data,parent.size,Breed(base));
        if(!changes)return;
        constexpr size_t stride=sizeof(Key)+4;
        std::array<unsigned char,stride> record;
        size_t filled=0;
        unpackChunks(data+20,bytes-20,changes*stride,[&](const unsigned char* chunk,size_t length){
            // A record can straddle two inflater chunks.
            while(length){
                const size_t take=std::min(stride-filled,length);
                std::memcpy(record.data()+filled,chunk,take);
                chunk+=take;length-=take;filled+=take;
                if(filled==stride){
                    const unsigned row=word(record.data());
                    if(row>=count)throw std::runtime_error("Motion patch row");
                    std::memcpy(&frames[row],record.data()+4,sizeof(Key));
                    filled=0;
                }
            }
        });
    }
    Pose sample(int id,float yaw)const{
        for(const auto& m:motions)if(id>=m.first&&id<m.first+m.dirs*m.count){
            if(m.dirs==1)yaw=0;
            else if(std::abs(yaw)>pi+.01f)yaw=turn*((id-m.first)/m.count)/m.dirs;
            const int row=m.base+(id-m.first)%m.count*m.variants;
            if(row<0||size_t(row+m.variants)>frames.size())throw std::runtime_error("Pose index");
            Key v=frames[row];
            const float s=std::sin(yaw),c=std::cos(yaw);
            if(m.variants>1){
                // Only the strike shape is interpolated. The camera always uses exact yaw.
                // The two reach controls use smoothstep with different domains.
                // Convert both to the same parameter before interpolating.
                const float t=m.side?12*sat(std::max((.6f-s*m.side)/1.2f,(.1f-c)/.7f)):8*(1+s);
                const int k=std::clamp(int(t),0,m.variants-2);
                for(size_t i=0;i<v.size();i++)v[i]=lerp(frames[row+k][i],frames[row+k+1][i],sat(t-k));
            }
            // The spin's root drifts in world space. Only positions rotate
            // around that pivot. Directions and basis vectors rotate at zero.
            const float rx=v[0],rz=v[2];
            for(int i=0;i<165;i+=3){
                const int j=i/3;
                const bool point=j<6||j==7||j>=42||(j>=14&&(j-14)%7<5);
                float ox=point?rx:0,oz=point?rz:0;
                const float x=v[i]-ox,z=v[i+2]-oz;v[i]=ox+c*x+s*z;v[i+2]=oz+c*z-s*x;
            }
            return std::bit_cast<Pose>(v);
        }
        throw std::runtime_error("Unknown cat clip");
    }
};
struct Shape{
    V p,center;
    float xx,xy,xz,yy,yz,zz;
    float a,b,c,ix,iy,ixy,dx,dy,dz,rx,ry,r;
    int part;
    float depth(float x,float y)const{
        x-=p.x;y-=p.y;
        if(std::abs(x)>rx||std::abs(y)>ry)return -1e9f;
        float q=1-x*x*ix-y*y*iy-2*x*y*ixy;
        return q>0?p.z+dx*x+dy*y+std::sqrt(q*dz):-1e9f;
    }
};
struct Group{int part,first,last,rim;};
struct Profile{V center;float w,h,d;};
inline Profile earPoint(Ear ear,int side,int index,Breed breed=Breed::devon){
    if(breed==Breed::silver||breed==Breed::longhair){
        bool silver=breed==Breed::silver;
        float u=index/16.f,h=silver?18.f:20.f,l=h*(1-u),tip=silver?20.f:19.5f;
        return {{side*(lerp(tip,17,u)+l*std::sin(ear.splay)),12+l*std::cos(ear.splay)*std::cos(ear.pitch),
            -2+l*std::sin(ear.pitch)},(silver?2.2f:2.f)+(silver?7.6f:7.9f)*std::sin(pi*u*.72f),1.5f+.4f*u,1.4f+3.6f*u};
    }
    float u=index/16.f,wave=std::sin(pi*u),l=32*(1-u);
    return {{side*(29-11.6f*u-1.9f*wave+l*std::sin(ear.splay)),5.8f+l*std::cos(ear.splay)*std::cos(ear.pitch),
        -2+l*std::sin(ear.pitch)+2.5f*(1-u)+2.4f*wave},1.25f+10.4f*std::sin(pi*u*.72f),32.f/15+.4f*u,1.4f+3.6f*u};
}
inline V earRotate(Ear ear,int side,V v){
    const float c=std::cos(ear.pitch),s=std::sin(ear.pitch),b=std::cos(ear.splay),a=side*std::sin(ear.splay);
    float y=v.y*c-v.z*s;
    return {b*v.x-a*y,a*v.x+b*y,s*v.y+c*v.z};
}
inline Profile classicEar(Ear& e,int side,float u){
    float h=25*(.4f*u+.6f*u*u),fade=1-smooth(10,34,h);
    auto spread=[&](float w,float pow){return 1+w*std::pow(1-std::pow(1-h/34,pow),.86f);};
    float outer=spread(10.4f,1.9f),inner=spread(12.5f,1.6f);
    e={-e.pitch*fade,-e.splay*fade};
    V c=V{15.f*side,13,-2}+earRotate(e,side,{side*(.5f+(outer-inner)*.5f),28-h,-.5f+.06f*h});
    return {c,(outer+inner)*.5f,1+.03f*h,spread(9.5f,1.5f)};
}
struct Body{
    Breed breed=Breed::devon;
    float fold=0;
    const Style& style()const{return styles[int(breed)];}
    std::vector<Shape> solids;
    std::vector<Group> groups;
    V tips[2];
    float x0=0,y0=0,x1=0,y1=0;
    float depth(V p,int skip)const{
        float d=-1e9f;
        for(auto& s:solids)if(!(skip&(1<<s.part)))d=std::max(d,s.depth(p.x,p.y));
        return d;
    }
    void solve(const Pose& m,bool high,int id=14108){
        breed=breedFor(id);fold=classic(breed)?foldedLeg(id):0;
        const auto& styleData=style();
        solids.clear();groups.clear();
        x0=y0=1e8f;x1=y1=-1e8f;
        int first=0,part=0;
        auto group=[&](int rim){groups.push_back({part,first,int(solids.size())-1,rim});first=int(solids.size());};
        auto add=[&](V center,Axes axes,V radius,bool floor=false){
            V X=axes.x*radius.x,Y=axes.y*radius.y,Z=axes.z*radius.z;
            V u{X.x,Y.x,Z.x},v{X.y,Y.y,Z.y},w{X.z,Y.z,Z.z};
            if(floor){
                float factor=std::clamp((center.y-m.root.y)/std::sqrt(dot(v,v)),.3f,1.f);
                float k=std::pow(factor,-.22f);u=u*k;w=w*k;v=v*factor;
            }
            Shape s{};s.part=part;s.center=center;s.p=project(center);
            s.xx=dot(u,u);s.xy=dot(u,v);s.xz=dot(u,w);s.yy=dot(v,v);s.yz=dot(v,w);s.zz=dot(w,w);
            const V py=w*se-v*ce,pz=w*ce+v*se;
            s.a=s.xx;s.b=dot(u,py);s.c=dot(py,py);
            const float det=std::max(.000001f,s.a*s.c-s.b*s.b);
            s.ix=s.c/det;s.iy=s.a/det;s.ixy=-s.b/det;
            float tx=dot(u,pz),ty=dot(py,pz);
            s.dx=s.ix*tx+s.ixy*ty;s.dy=s.ixy*tx+s.iy*ty;
            s.dz=std::max(0.f,dot(pz,pz)-s.dx*tx-s.dy*ty);
            s.rx=std::sqrt(s.a);s.ry=std::sqrt(s.c);s.r=std::sqrt((s.a+s.c)*.5f);
            x0=std::min(x0,s.p.x-s.rx);x1=std::max(x1,s.p.x+s.rx);
            y0=std::min(y0,s.p.y-s.ry);y1=std::max(y1,s.p.y+s.ry);
            solids.push_back(s);
        };
        auto round=[&](V p,float r){add(p,m.body,{r,r,r},part!=5);};
        const float k=std::clamp(std::pow(28/std::max(m.length,8.f),.25f),.93f,1.13f);
        float a=styleData.pelvis.at(m.up)*k,b=styleData.mid.at(m.up)*k,c=styleData.chest.at(m.up)*k;
        for(int i=0,n=high?10:5;i<=n;i++){float t=float(i)/n;round(m.spineAt(t),lerp(lerp(a,b,t),lerp(b,c,t),t));}
        for(int i=1,n=high?8:3;i<=n;i++){float t=float(i)/n;round(bez(m.chest,m.neck,m.head,t),lerp(c,styleData.neck.at(m.up),std::sqrt(t)));}
        group(0);
        for(int i=0;i<4;i++){
            auto& leg=m.legs[i];part=1+i;
            V hip=mix(leg.hip,i<2?m.chest:m.pelvis,.22f),knee=leg.knee*1.7f-(leg.hip+leg.paw)*.35f;
            float r0=i<2?styleData.front.a:styleData.rearHip.at(m.up),r1=i<2?styleData.front.b:styleData.rearKnee.at(m.up);
            int steps=breed==Breed::devon?12:high?8:4;
            for(int j=0;j<=steps;j++){
                float t=float(j)/steps;round(bez(hip,knee,leg.paw,t),lerp(lerp(r0,r1,t),lerp(r1,styleData.paw,t),t));
            }
            // Add anisotropic toe axes to the deformed base sphere.
            V D=leg.direction,R=leg.right;
            // Cholesky factor of the foot tensor with the authored squash.
            const auto foot=styleData.foot;
            auto cov=[&](V x,V y,float d0,float d1,float r0,float r1){
                return dot(x,y)*(foot.x*foot.x)+d0*d1*(foot.y*foot.y-foot.x*foot.x)+r0*r1*(foot.z*foot.z-foot.x*foot.x);
            };
            auto& B=m.body;
            V X{B.x.x,B.y.x,B.z.x},Y{B.x.y,B.y.y,B.z.y},Z{B.x.z,B.y.z,B.z.z};
            float xx=std::sqrt(cov(X,X,D.x,D.x,R.x,R.x)),yx=cov(X,Y,D.x,D.y,R.x,R.y)/xx,zx=cov(X,Z,D.x,D.z,R.x,R.z)/xx;
            float yy=std::sqrt(cov(Y,Y,D.y,D.y,R.y,R.y)-yx*yx),zy=(cov(Y,Z,D.y,D.z,R.y,R.z)-yx*zx)/yy;
            float zz=std::sqrt(std::max(0.f,cov(Z,Z,D.z,D.z,R.z,R.z)-zx*zx-zy*zy));
            add(leg.foot,{{xx,yx,zx},{0,yy,zy},{0,0,zz}},{1,1,1},true);group(1);
        }
        part=5;
        auto radius=[&](float i){return tailRadius(breed,i);};
        for(int j=0;j<=12;j++){
            round(m.tail[j],radius(j));
            if(high&&j<12)round(((m.tail[j]+m.tail[j+1])*9-m.tail[std::max(0,j-1)]-m.tail[std::min(12,j+2)])*(1.f/16),radius(j+.5f));
        }
        group(1);part=6;
        V skull=styleData.skull;add(m.head,m.face,skull);group(2);
        if(breed==Breed::longhair){
            part=0;
            V axis=norm(m.chest-m.pelvis),across=norm(cross(m.back,axis)),neck=mix(m.chest,mix(m.neck,m.head,.45f),.26f);
            for(int side:{-1,1})for(int j=0;j<4;j++)
                round(neck+across*(side*(15.5f+j*.83f))+m.back*(4-j*3.6f)+axis*(4-j*3.5f),8.1f-.71f*j);
            group(0);
            for(int side:{-1,1})for(int j=0;j<4;j++)
                round(m.spineAt(.08f+j*.19f)+across*(side*(13.6f+j%2*1.5f))+m.back*(-7-j%2*1.8f),7.6f-j*.5f);
            group(0);
        }
        for(int i=0;i<2;i++){
            part=7+i;int side=i?-1:1;
            int n=classic(breed)?(high?11:5):16;
            for(int j=0;j<=n;j++){
                Ear e=m.ears[i];
                auto p=classic(breed)?classicEar(e,side,float(j)/n):earPoint(e,side,j,breed);
                auto dir=[&](V v){return m.face.apply(earRotate(e,side,v));};
                Axes axes{dir({1,0}),dir({0,1}),dir({0,0,1})};
                if(!j)tips[i]=project(m.hp(p.center));
                add(m.hp(p.center),axes,{p.w,p.h,p.d});
            }
            group(3);--first;
            part=6;add(m.head,m.face,skull*.995f);part=7+i;group(0);
        }
    }
};
} // namespace tabby
