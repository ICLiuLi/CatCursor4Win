cbuffer Frame : register(b0) {
    int2 extent, offset;
    int2 furSize;
    float opacity;
    int prop;
    uint2 limits;
    int2 origin;
    uint slices;
    float shadowAlpha;
    uint hasBackdrop,unused;
};
Texture2D<float4> baseLayer : register(t0);
Texture2D<float4> coverage : register(t1);
Texture2D<float4> body : register(t2);
Texture2D<float4> details : register(t3);
Texture2D<float4> front : register(t4);
Texture2D<uint> floorMask : register(t5);
float4 screen(uint index:SV_VertexID):SV_Position {
    return float4(index==1?3:-1,index==2?-3:1,0,1);
}
float4 over(float4 upper,float4 lower) {return upper+lower*(1-upper.a);}
float4 composite(float4 pos:SV_Position):SV_Target {
    int2 p=int2(pos.xy)-origin;
    if(any(p>=extent))return 0;
    if(prop)return front[p]*opacity;
    int2 q=clamp(p+offset,0,furSize-1);
    float4 coat=over(details[q],body[q]);
    float4 mask=coverage[p];
    float4 bg=hasBackdrop?baseLayer[p]:0;
    float shade=0;
    for(uint i=0;i<slices;i++){
        float coverageAt=floorMask[int2(p.x,p.y+i*extent.y)]/65535.;
        shade=floor(lerp(shade,255.,shadowAlpha*coverageAt)+.5);
    }
    bg.a+=shade/255.*(1-bg.a);
    if(limits.y)bg=over(float4(246,246,243,255)*(mask.r/255),bg);
    return over(front[p],over(coat*mask.a,bg))*opacity;
}

#ifdef PET_NATIVE
// Each group intersects a scanline against both contours once. Threads
// integrate the signed spans over their own pixel at four subpixel heights.
Texture2D<float4> edges : register(t6);
RWTexture2D<float4> raster : register(u0);
groupshared float2 hits[2048];
groupshared uint hitCount;
[numthreads(128,1,1)]
void fillPass(uint3 id:SV_DispatchThreadID,uint lane:SV_GroupIndex) {
    float2 total=0;
    [loop] for(int sampleIndex=0;sampleIndex<4;sampleIndex++){
        if(lane==0)hitCount=0;
        GroupMemoryBarrierWithGroupSync();
        float y=id.y+.125+.25*sampleIndex;
        for(uint i=lane;i<limits.y;i+=128){
            float4 e=edges[uint2(i,0)];
            float low=min(e.x,e.y);
            if(y>=low&&y<max(e.x,e.y)){
                uint index;
                InterlockedAdd(hitCount,1,index);
                hits[index]=float2(e.z+(y-low)*e.w,(e.x<e.y?1:-1)*(i<limits.x?1:2));
            }
        }
        GroupMemoryBarrierWithGroupSync();
        float2 winding=0;
        for(uint j=0;j<hitCount;j++){
            float2 hit=hits[j];
            float value=saturate(hit.x-id.x)*sign(hit.y);
            if(abs(hit.y)==1)winding.x+=value;else winding.y+=value;
        }
        total+=abs(winding)*.25;
        GroupMemoryBarrierWithGroupSync();
    }
    if(id.x<(uint)extent.x)raster[id.xy]=float4(total.x,0,0,total.y);
}
struct GroundSolid {float4 center;float4 form;};
cbuffer Ground : register(b1) {
    GroundSolid projected[150];
    uint4 pairs[150];
    float4 grid;
};
RWTexture2D<uint> floors : register(u1);
groupshared float2 hull[12];
float2 support(GroundSolid s,float2 dir,float shift){
    float2 v=s.form.xy*dir+s.form.z*dir.yx;
    v*=s.form.w*rsqrt(max(.0001,dot(dir,v)));
    return s.center.xy+v+dir*max(-.95*dot(v,dir),shift*s.center.z);
}
[numthreads(32,1,1)]
void groundPass(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    uint2 ids=pairs[group.x].xy;
    GroundSolid a=projected[ids.x],b=projected[ids.y];
    float shift=9.*group.y/(slices-1)-4.5;
    if(shift*a.center.z < -a.center.w && shift*b.center.z < -b.center.w)return;
    if(lane<12){
        float angle=6.28318530718*lane/12;
        float2 n=float2(cos(angle),sin(angle));
        float2 u=support(a,n,shift),v=support(b,n,shift);
        hull[lane]=(dot(u,n)>dot(v,n)?u:v)*float2(grid.z,grid.z*grid.w)-grid.xy;
    }
    GroupMemoryBarrierWithGroupSync();
    float lo=1e8,hi=-1e8;
    [unroll]for(int j=0;j<12;j++){
        lo=min(lo,hull[j].y);hi=max(hi,hull[j].y);
    }
    for(int y=max(0,(int)lo)+int(lane);y<min(extent.y,(int)(hi+1));y+=32){
        float from=max(lo,(float)y),to=min(hi,y+1.);
        float scan=(from+to)*.5,left=1e8,right=-1e8;
        float2 prev=hull[11];
        [unroll]for(int i=0;i<12;i++){
            float2 p=hull[i];
            if((p.y>scan)!=(prev.y>scan)){
                float x=lerp(prev.x,p.x,(scan-prev.y)/(p.y-prev.y));
                left=min(left,x);right=max(right,x);
            }
            prev=p;
        }
        for(int x=max(0,(int)left);x<min(extent.x,(int)(right+1));x++){
            float weight=(to-from)*(min(x+1.,right)-max((float)x,left));
            InterlockedMax(floors[uint2(x,y+group.y*extent.y)],(uint)round(65535*saturate(weight)));
        }
    }
}
#endif
