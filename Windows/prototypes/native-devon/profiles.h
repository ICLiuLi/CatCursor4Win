#pragma once
// Included inside namespace tabby after the vector operations.
enum class Breed { black,orange,silver,devon,longhair };
inline Breed breedFor(int id){
    return id<4582?Breed::black:id<9164?Breed::orange:id<14108?Breed::silver:id<19029?Breed::devon:Breed::longhair;
}
struct Range {
    float a,b;
    float at(float t)const{return lerp(a,b,t);}
};
struct Style {
    V skull;
    Range pelvis,mid,chest,neck,front,rearHip,rearKnee;
    float paw; V foot;
    float tailBase,tailEnd,limb,outline,headScale,eyeRadius,eyeWidth;
    int fur,rim,eye,lid,pupil,nose,mouth;
};
inline constexpr Style styles[]={
    {{26,20,21.5f},{14.8f,19},{14.4f,19},{14.6f,16.4f},{10.6f,12.6f},{7.4f,6.4f},{8.6f,12},{7.2f,9.5f},5.1f,{4.5f,7,5.2f},
        4.5f,1.7f,0,3.1f,.8f,5.6f,1.5f,0x050505,0x414141,0xeab73c,0xeab73c,-1,-1,0xa32a38},
    {{26,20,21.5f},{14.8f,19},{14.4f,19},{14.6f,16.4f},{10.6f,12.6f},{7.4f,6.4f},{8.6f,12},{7.2f,9.5f},5.1f,{4.5f,7,5.2f},
        4.5f,1.7f,0,3.1f,.8f,5.6f,1.5f,0xee8e35,0xb4520f,0xfff3d6,0x4a1f06,0x1d0d04,-1,0x6b1420},
    {{28,21.6f,21.2f},{18.2f,23},{16.7f,23.5f},{17.6f,21.6f},{13,14.8f},{7,5.6f},{9.5f,12.5f},{6.4f,9.2f},4.9f,{4,6.3f,4.65f},
        6.5f,4.1f,.9f,2,.83f,5.1f,1.45f,0xd2d4d3,0x676a70,0xa9b980,0x53594a,0x253125,0x8e6565,0x7a4d50},
    {{23.6f,18.3f,20},{12.8f,15.4f},{12,15.7f},{13,15},{9.5f,11.2f},{4.8f,3.65f},{6.1f,8.8f},{3.9f,6.1f},3.45f,{3.15f,4.7f,3.55f},
        3.45f,1.25f,.53f,2.2f,.76f,5.2f,1.55f,0xf4ead5,0x966a50,0x8fbbd3,0x624939,0x293443,0xbd7e7e,0x8b4c49},
    {{27,20.3f,19.8f},{16.1f,22.3f},{14.9f,22.4f},{16.8f,21.3f},{15,16},{6.8f,5.4f},{9.4f,12.5f},{6.4f,9.1f},4.7f,{4,6.1f,4.6f},
        6.7f,4.9f,.94f,2,.83f,4.9f,1.55f,0x717782,0x404651,0xdba352,0x4b3b32,0x30252a,0x464552,0x754a58}
};
inline bool classic(Breed b){return b==Breed::black||b==Breed::orange;}
inline float tailRadius(Breed b,float i){
    float t=i/12;
    if(b==Breed::longhair)return 6.7f+3.5f*std::sin(pi*t)-1.8f*t;
    const auto& s=styles[int(b)];return lerp(s.tailBase,s.tailEnd,std::pow(t,.9f));
}
inline float foldedLeg(int id){
    if(id>=4582)id-=4582;
    if(id>=4213&&id<4245)return smooth(.72f,1,(id-4213)/31.f);
    if(id>=4245&&id<4283)return 1;
    if(id>=4283&&id<4310)return 1-smooth(0,1,(id-4283)/26.f);
    return 0;
}
