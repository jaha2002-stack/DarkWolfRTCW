#pragma once
static const char dwP04Shader[]=R"P04CS(
Texture2D<float4> posTex : register(t0);
Texture2D<float4> normTex : register(t1);
Texture2D<float4> velTex : register(t2);
Texture2D<float4> colorTex : register(t3);
Texture2D<float4> baseTex : register(t4);
Texture2D<float4> bakedTex : register(t5);
Texture2D<float4> atmosTex : register(t6);
Texture2D<float> depthTex : register(t7);
RWByteAddressBuffer result : register(u0);
cbuffer Params : register(b0) {uint phase;};
[numthreads(8,6,1)]
void CSMain(uint3 tid:SV_DispatchThreadID){
    uint w,h;
    posTex.GetDimensions(w,h);
    uint2 size=uint2(w,h);
    uint2 offset=uint2(phase*37u,phase*59u)%256u;
    uint2 p=min(((tid.xy*256u+offset)*size)/uint2(8192u,4608u),size-1u);
    int3 q=int3(p,0);
    uint b=(tid.x+32u*tid.y)*128u;
    result.Store4(b,asuint(posTex.Load(q)));
    result.Store4(b+16,asuint(normTex.Load(q)));
    result.Store4(b+32,asuint(velTex.Load(q)));
    result.Store4(b+48,asuint(colorTex.Load(q)));
    result.Store4(b+64,asuint(baseTex.Load(q)));
    result.Store4(b+80,asuint(bakedTex.Load(q)));
    result.Store4(b+96,asuint(atmosTex.Load(q)));
    result.Store4(b+112,asuint(float4(float2(p)+.5,depthTex.Load(q),1.0)));
}
)P04CS";
