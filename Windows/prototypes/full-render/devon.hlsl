// The rig supplies the same projected quadratic forms as CatRig.depthAt.
struct Solid { float4 center; float4 inverse; float4 plane; };
cbuffer Scene : register(b0) {
    float4 size;       // decal width, height, solid count, unused
    float4 source;     // canvas origin in model coordinates and pixel spacing
    float4 field;      // leg shadow origin, dimensions in half-units
    float4 gradient;   // origin and normalized gradient vector
    float4 hip[4];     // hip position and foot direction / squared length
    float4 strength;
    Solid shapes[150];
#ifdef PET_NATIVE
    float4 cheek;
    float4 neckChest;
#endif
};
RWTexture2D<float> shadow : register(u0);
RWTexture2D<float4> outputImage : register(u1);
Texture2D<float4> markings : register(t0);

groupshared uint candidates[150];
groupshared uint count;

[numthreads(8,8,1)]
void depthPass(uint3 id:SV_DispatchThreadID,uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    if(lane==0)count=0;
    GroupMemoryBarrierWithGroupSync();
    float2 center=field.xy+group.xy*4+2;
    for(uint i=lane;i<(uint)size.z;i+=64){
        Solid s=shapes[i];
        if(all(abs(center-s.center.xy)<=float2(s.inverse.w,s.plane.w)+2.01)){
            uint slot;
            InterlockedAdd(count,1,slot);
            candidates[slot]=i;
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if(any(id.xy>=uint2(field.zw)))return;
    float2 p=field.xy+(float2(id.xy)+.5)*.5;
    float other=-1e9;
    float4 leg=-1e9;
    [loop] for(uint j=0;j<count;j++){
        Solid s=shapes[candidates[j]];
        float2 d=p-s.center.xy;
        float q=1-dot(d*d,s.inverse.xy)-s.inverse.z*d.x*d.y;
        if(q<=0)continue;
        float z=s.center.z+dot(s.plane.xy,d)+sqrt(q*s.plane.z);
        uint part=(uint)s.center.w;
        if(part==1)leg.x=max(leg.x,z);
        else if(part==2)leg.y=max(leg.y,z);
        else if(part==3)leg.z=max(leg.z,z);
        else if(part==4)leg.w=max(leg.w,z);
        else other=max(other,z);
    }
    float best=other,behind=-1e9,alpha=0;
    int k=-1;
    [unroll] for(int n=0;n<4;n++){
        if(leg[n]>best){behind=best;best=leg[n];k=n;}
        else behind=max(behind,leg[n]);
    }
    if(k>=0){
        float along=dot(p-hip[k].xy,hip[k].zw);
        alpha=smoothstep(.08,.85,along)*strength[k]*smoothstep(0,7,best-behind);
    }
    shadow[id.xy]=round(alpha*255)/255;
}

// Manual bilinear sample of the original five-tap filter. The shadow is
// evaluated in model space so DPI changes never alter which leg is in front.
float filtered(int2 p){
    if(any(p<1)||any(p>=int2(field.zw)-1))return 0;
    return (4*shadow[p]+shadow[p+int2(1,0)]+shadow[p-int2(1,0)]+
            shadow[p+int2(0,1)]+shadow[p-int2(0,1)])*.125;
}
[numthreads(8,8,1)]
void coatPass(uint3 id:SV_DispatchThreadID){
    if(any(id.xy>=uint2(size.xy)))return;
    float2 p=source.xy+(float2(id.xy)+.5)*source.zw;
    float t=saturate(dot(p-gradient.xy,gradient.zw));
    float3 tint=float3(242,233,215);
    float3 color=t<.56?lerp(float3(225,213,193),tint,t/.56):lerp(tint,float3(250,241,225),(t-.56)/.44);
#ifdef PET_NATIVE
    if(size.w==2||size.w==4){
        bool silver=size.w==2;
        if(silver){
            color=t<.46?lerp(float3(140,145,152),float3(193,196,199),t/.46):
                t<.82?lerp(float3(193,196,199),float3(230,229,224),(t-.46)/.36):
                lerp(float3(230,229,224),float3(241,239,233),(t-.82)/.18);
        }else{
            color=t<.5?lerp(float3(83,89,99),float3(105,113,122),2*t):
                lerp(float3(105,113,122),float3(131,138,147),2*t-1);
            float2 d=neckChest.zw-neckChest.xy,v=p-neckChest.xy;
            float k=529-dot(d,d),a=dot(v,d)+23;
            float u=saturate(k>.01?(sqrt(max(0,a*a+k*(dot(v,v)-1)))-a)/k:length(p-neckChest.zw)/24);
            float3 c=floor(lerp(float3(152,157,165),float3(139,145,155),u/.54)+.5);
            color=lerp(floor(color+.5),c,u<.54?lerp(1,.72,u/.54):.72*(1-u)/.46);
        }
        float r=saturate(length(p-cheek.xy)/cheek.z);
        float3 c=lerp(silver?float3(248,245,233):float3(155,161,169),float3(225,225,221),r);
        color=floor(lerp(floor(color+.5),floor(c+.5),(1-r)*(silver?.88:.6))+.5);
    }else
#endif
    {
        float4 mark=markings[id.xy];
        color=color*(1-mark.a)+mark.rgb*255;
    }
    float2 uv=(p-field.xy)*2-.5;
    int2 u=int2(floor(uv));
    float2 f=frac(uv);
    float a=lerp(lerp(filtered(u),filtered(u+int2(1,0)),f.x),
                 lerp(filtered(u+int2(0,1)),filtered(u+int2(1,1)),f.x),f.y);
    float3 legColor=size.w==2?float3(125,128,137):size.w==4?float3(38,43,52):float3(175,151,132);
    outputImage[id.xy]=float4(lerp(color,legColor,a)/255,1);
}
