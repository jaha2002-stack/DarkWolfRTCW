// Exercise the embedded EXP/EXP2 path on software D3D11. Mock texture taps,
// not the fog, MRT validity, look, transfer or radiance functions.
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <fstream>
#include <cstring>
#include <string>
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d3dcompiler.lib")
static std::string slice(const std::string& s,const char* from,const char* to){
    auto a=s.find(from),b=s.find(to,a);assert(a!=s.npos && b!=s.npos);
    return s.substr(a,b-a);
}
static void warpFog(){
    using Microsoft::WRL::ComPtr;
    const char* chunks[]={
#include "p04f1_raster.inc"
    };
    std::string raster;
    for(auto c:chunks)raster+=c;
    std::ifstream f("src/opengl/gl_d3d12raylight.cpp");
    std::string ray((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    std::string shader=R"(
struct VSOut { float4 col,pos;float2 uv0,uv1;float fogCoord; };
static float4 gFogReservedARB[1],gMotionPad,gFogColor;
static float gFogDensity,gFogMode;
static const float gFogEnabled=1,gFogEnd=5,gFogStart=0,gUseTex0=1,gTexEnvMode0=0,gExposure=1;
static const uint gIndependentAlbedo=1;
static const float4 gTexComb0RGB=0,gTexComb0Alpha=0,gTexComb0Operand=0,gTexEnvColor0=0;
float TinyNoise(int2 p){return 0;}
float4 SampleBaseTexture(float2 a,float2 b){return float4(.61,.51,.31,1);}
float4 SampleLinearBase(float2 a,float2 b){return float4(.33,.22,.08,1);}
float4 ApplyTexCombine(float4 a,float4 b,float4 c,float m,float4 d,float4 e,float4 f,float4 g){return a*b;}
)";
    shader+=slice(raster,"float3 ApplySoftwareRendererLook(","void QD3D12_AlphaTest(");
    shader+=slice(raster,"float P02BakeEncode(","    if (gUseTex1 > 0.5)");
    shader+=slice(raster,"    // Negative diagnostic tags","float2 ClipToUv(");
    shader+=slice(raster,"float4 P02AtmosOutput(","// position.w carries");
    shader+=slice(ray,"float P02EncodeLinear(","\n)DXRHLSL");
    shader+=slice(ray,"float P02DecodeCode(","float4 ResolveLabPixel(");
    shader+=R"(
void ULA03Mask(uint row,out uint4 lo,out uint4 hi){
    uint page=(row-96u)/96u;
    lo=uint4(1,0,0,0);
    hi=uint4(0,0,0,0x80000000u);
    if(page==1u && row>=96u+96u+64u)lo=0;
}
float3 ApplyOutputPost(float3 x){return x;}
// Analytic test wall at x=2. Only the ray intersection primitive is substituted.
uint TraceShadowHit(float3 origin,float3 dir,float maxT,bool closest,uint mask){
    // Four equal ceiling panels. Only the fourth ray hits the blocker.
    if(origin.z>120)return (mask==158u && dir.x>0 && dir.y>0)?1u:0u;
    if(mask==158u)return origin.y<3?1u:0u;
    if(mask==32u)return origin.y>=1 && origin.y<2?1u:0u;
    if(mask==16u)return origin.y>=2?1u:0u;
    if(dir.x<=0 || closest)return 0u;
    if(mask!=255u && mask!=1u && mask!=142u)return 0u;
    float wall=mask==142u?(origin.y>2.5?7.0:4.5):2.0;
    float t=(wall-origin.x)/dir.x;
    return t>.001 && t<maxT?1u:0u;
}
)";
    shader+=slice(ray,"struct Light\n{","struct ShadowPayload");
    shader+=R"(
static const uint p04Pass=0;
static const float4 gCameraPos=float4(0,0,10,0);
static const float4 gSunColor=float4(0,0,0,7989150);
static const float4 gSunDirection=float4(1,0,0,2);
static const uint3 gIndependentAlbedoPad=uint3(0,1,0);
StructuredBuffer<Light> gLights : register(t0);
float TraceVisibility(float3 o,float3 d,float t){
    return TraceShadowHit(o,d,t,false,255u)==0u?1.0:0.0;
}
)";
    shader+=slice(ray,"uint ULA06Sky(","    // ULA05_END");
    shader+=slice(ray,"bool ULA06ProxySurface(","uint ULA06Index(");
    shader+=R"(
float3 ULA06Normal(int2 pixel,float4 samplePos,float3 n){return n;}
)";
    shader+=slice(ray,"uint4 ULA06Word(","// Only a new occlusion between");
    shader+=slice(ray,"bool ULA06SunBlocked(","    // ULA06_END");
    shader+=slice(ray,"uint ULA03EVisibility(","\n)DXRHLSL");
    shader+=slice(ray,"uint ULA03CNext(","\n)DXRHLSL");
    shader+=R"(

uint ULA06Index(float3 p,float3 L,float stop,uint mask){
    if(mask==14u)return p.x>.5 && p.x<1.5 && L.z>0?128u:64u;
    if(stop<=.1)return p.x==2?64u:0u;
    return p.x==3?128u:64u;
}
)";
    shader+=slice(ray,"uint ULA06Witness(","float ULA06Runtime(");
    shader+=R"(
// Fixed native receiver. Exercise the production diffuse selection,
// additive term and directional share without fabricating a DXR hit.
float3 fixture(float3 worldPos,float visibility,bool nativePoint,bool replaceDiffuse,bool solar){
    float3 specularAccum=0,lightingAccum=1,directDiffuse=0;
    float3 contribution=float3(.5,.25,.125)*visibility;
    float3 surfaceCode=float3(.5,.5,.5),calibratedBase=float3(.1,.1,.1),foggedCode=0;
    float3 N=float3(1,0,0),luminance=float3(.2126,.7152,.0722);
    float4 gSunColor=solar?float4(.1,.04,0,1):0;
    float cavity=1,microShadow=1,ao=1;float3 mapVisibility=1;
    uint geoFlag=0,GEOMETRY_FLAG_SKELETAL=1;
    bool expCandidate=false;
)";
    shader+=slice(ray,"                    if(nativePoint && replaceDiffuse)","                    // ULA05_BEGIN\n                    // Only tagged");
    shader+=R"(    if(replaceDiffuse)
)";
    shader+=slice(ray,"        specularAccum+=surfaceCode*directDiffuse","\n    }");
    shader+=R"(
    float cosine=1;
    if(solar && ULA06SunBlocked(worldPos,N,N)){
)";
    shader+=slice(ray,"                float3 predicted=surfaceCode","                if(any(share>0))");
    shader+=R"(
    }
    return P02EncodeLinearRGB(P02CalibratedRadiance(calibratedBase,lightingAccum,
        specularAccum,1,mapVisibility,.65));
}
bool checkGuard(float3 radiance,float3 reference){
)";
    shader+=slice(ray,"        float3 rounded=f16tof32(","        bool reconstructed=false;");
    shader+=R"(
    return compatible && delta<=1.5/255.0;
}
bool reconstruction(float3 foggedCode,float3 baseAlbedo){
    float3 lightingAccum=float3(3,3,3),specularAccum=0,reflection=0,gi=0;
    float cavity=1,microShadow=1,mapVisibility=1,gLegacyBlend=0;
    float3 reference=baseAlbedo*lightingAccum;
    float3 radiance=P02CalibratedRadiance(foggedCode,lightingAccum,specularAccum,1,1,0);
)";
    shader+=slice(ray,"        float3 rounded=f16tof32(","        if(all(isfinite(radiance)) && all(radiance<=65504.0) && delta<=");
    shader+=R"(
    return reconstructed && delta<=1.5/255.0;
}
RWStructuredBuffer<float4> values : register(u0);
[numthreads(32,1,1)]
void main(uint3 id:SV_DispatchThreadID){
    uint n=id.x;
    float3 p=float3(0,0,0),normal=float3(1,0,0);
    float u=float(n)/31;
    if(ULA06Gain(6)!=1 || ULA06Gain(12)!=1 || ULA06Gain(18)!=1 ||
       ULA06Weight(320*320+300*300,544*544,.5,.7,.7)<.04 ||
       ULA06Weight(544*544,544*544,.5,1,1)!=0 ||
       ULA06Weight(100,544*544,.5,1,-1)!=0){values[n]=0;return;}
    float3 face=normal;
    uint flagsLocal=0;
    float localShade=ULA06Local(float3(0,n&3u,0),normal,int2(0,0),0,face,1,flagsLocal);
    if(((n&3u)==0u && (abs(localShade-.78)>.0001 || !(flagsLocal&4u))) ||
       ((n&3u)==2u && (abs(localShade-.507)>.0001)) ||
       ((n&1u)!=0u && localShade!=0)){values[n]=0;return;}
    float3 up=float3(0,0,1);
    float tick=float(n)/32;
    if(ULA06Cone(-1,.8,false)!=0 || ULA06Cone(1,.8,false)!=1 ||
       abs(ULA06Cone(-1,.8,true)-.8)>.001 ||
       abs(ULA06Pulse(37,tick))>.151 ||
       abs(ULA06Pulse(37,0)-ULA06Pulse(37,1))>.0001 ||
       abs(ULA06Pulse(37,0)-ULA06Pulse(37,.01))<.01){values[n]=0;return;}
    float overlap=ULA06Local(float3(128,128,128),up,int2(0,0),0,up,1,flagsLocal);
    if(abs(overlap-.195)>.0001){values[n]=0;return;}
    float previous=(1-u)*(1-u);
    float broadened=ULA06Falloff(previous,u*u,1,.22);
    if(ULA06Mask(0)!=255u || ULA06Mask(9)!=251u || ULA06Mask(10)!=127u ||
       ULA06Mask(11)!=247u || ULA06Mask(12)!=255u || ULA06Mask(18)!=238u || broadened<previous ||
       broadened>1 || ULA06Falloff(0,160*160,160,.16)!=0 ||
       abs(ULA06Falloff(0,80*80,160,.16)-.09)>.00001 ||
       abs(ULA06Falloff(.04,80*80,160,.22)-.1588)>.00001){values[n]=0;return;}
    float4 clearLayer=float4(0,0,0,1);
    if(!ULA06ProxySurface(1,2,normal,clearLayer) ||
       ULA06ProxySurface(11,2,normal,clearLayer) ||
       ULA06ProxySurface(1,14,normal,clearLayer) ||
       ULA06ProxySurface(10,1,normal,clearLayer) ||
       ULA06ProxySurface(1,2,normal,float4(0,0,0,.9)) ||
       ULA06ProxySurface(1,2,normal,float4(.1,0,0,1)) ||
       ULA06ProxySurface(1,2,-normal,clearLayer)){values[n]=0;return;}
    if(ULA06Witness(p,p,normal,2,false)!=4096u ||
       ULA06Witness(p,p,normal,2,true)!=2048u ||
       ULA06Witness(normal,normal,normal,2,false)!=512u ||
       ULA06Witness(normal*2,normal*2,normal,2,false)!=1024u ||
       ULA06Witness(normal*3,normal*3,normal,2,false)!=8192u){values[n]=0;return;}
    // Wall x=2. Emitter x=6 and a smaller non-emitting sky x=5.
    if(ULA05Solar(float3(3,2,1),normal)!=(28u|(255u<<6)) ||
       ULA05Solar(float3(0,2,1),normal)!=20u ||
       ULA05Solar(float3(3,.25,.25),normal)!=44u ||
       ULA05Solar(float3(3,-2,0),normal)!=12u){values[n]=0;return;}
    // Live caster, static veto, auxiliary sky, no sky, beyond sky, behind receiver.
    if(!ULA06SunBlocked(float3(3,2,1),normal,normal) ||
       ULA06SunBlocked(float3(0,2,1),normal,normal) ||
       ULA06SunBlocked(float3(3,.25,.25),normal,normal) ||
       ULA06SunBlocked(float3(3,-2,0),normal,normal) ||
       ULA06SunBlocked(float3(3,3,.25),normal,normal) ||
       ULA06SunBlocked(float3(5,2,1),normal,normal)){values[n]=0;return;}
    // With .65 legacy and .35 RT, full occlusion leaves .1. The
    // material response replaces .1*.5*.35, it does not add to it.
    float3 lit=float3(3,2,1),shade=float3(0,2,1);
    if(abs(fixture(lit,1,true,true,false).r-.1875)>.0001 ||
       abs(fixture(lit,1,true,false,false).r-.1175)>.0001 ||
       abs(fixture(lit,0,true,true,false).r-.1)>.0001 ||
       any(abs(fixture(lit,0,true,true,true)-float3(.0675,.087,.1))>.0001) ||
       abs(fixture(shade,0,true,true,true).r-.1)>.0001){values[n]=0;return;}
    float3 lamp=float3((n&1u)?4.0:1.0,0,0);
    uint state=ULA03EVisibility(p,normal,lamp,true,.02,16);
    float factor=ULA03EFactor(state,.5,1,1);
    if(state!=((n&1u)?2u:1u) || abs(factor-((n&1u)?.992:1.0))>.00001 ||
       ULA03EVisibility(p,normal,lamp,false,.02,16)!=8u ||
       ULA03EVisibility(p,normal,p,true,.02,16)!=7u ||
       ULA03EVisibility(p,normal,float3(20,0,0),true,.02,16)!=6u ||
       ULA03EFactor(8u,1.0,1.0,.5)!=1.0){values[n]=0;return;}
    float3 baseCode=float3(.2,.1,.15);
    if(!reconstruction(baseCode+.004,baseCode) || reconstruction(baseCode+.02,baseCode)){
        values[n]=0;return;
    }
    uint applied=0;
    float3 rgb=float3(.3,.4,1.2);
    float3 target=ULA03DDisplay(rgb,true);
    float3 safe=ULA03DApply(rgb,2.0,true,target,applied);
    if(applied!=1u || safe.z>1.2 || safe.x<=rgb.x || any(abs(ULA03DDisplay(safe,true)-target)>1.5/255.0)){
        values[n]=0;return;
    }
    applied=0;
    float3 refused=ULA03DApply(rgb,.5,true,float3(0,0,0),applied);
    if(applied!=0u || any(refused!=rgb)){values[n]=0;return;}
    uint cursor=0u,bits=0u;
    uint count=(n&1u)?571u:2048u;
    uint seen=0u,last=0u;
    [loop] for(uint j=0;j<18u;++j){
        uint item=ULA03CNext(float3(0,0,0),count,cursor,bits);
        if(item==count)break;
        if(item==256u || (seen!=0u && item<=last)){values[n]=0;return;}
        ++seen;last=item;
    }
    float3 code=float3(1.3,.6,.2);
    if(seen!=((n&1u)?4u:15u) || last!=((n&1u)?512u:2047u) ||
       !checkGuard(P02DecodeRGB(code),code) || checkGuard(P02DecodeRGB(code),code*.5)){
        values[n]=0;return;
    }
    gMotionPad=float4(0,2,0,(n&2u)?8:1);
    gFogReservedARB[0]=float4(0,0,n&1u,0);
    gFogMode=(n&4u)?2:1;
    gFogDensity=(n&8u)?.0005:.000375;
    gFogColor=(n&8u)?float4(.096,.09,.09,1):float4(.15,.15,.155,1);
    VSOut i=(VSOut)0;i.col=float4(.75,.9,.8,1);i.fogCoord=(n&16u)?1600:256;
    float4 src,bake;
    float4 legacy=BuildTexturedColor(i,src,bake);
    float4 layer=round(P02AtmosOutput(legacy,i.fogCoord)*255)/255;
    float3 base=saturate(P02AcceptedLook(f16tof32(f32tof16(bake.rgb)))*layer.a+layer.rgb);
    float3 err=abs(base-round(legacy.rgb*255)/255);
    float3 hdr=P02CalibratedRadiance(base,float3(1,1,1),float3(0,0,0),1,1,.5);
    values[n]=float4(src.a,bake.a,max(err.x,max(err.y,err.z)),P02HDRToSDR(hdr).r);
})";
    ComPtr<ID3DBlob> code,err;
    HRESULT hr=D3DCompile(shader.data(),shader.size(),nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&err);
    if(FAILED(hr)&&err)fprintf(stderr,"%s",static_cast<const char*>(err->GetBufferPointer()));
    assert(SUCCEEDED(hr));
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx)));
    ComPtr<ID3D11ComputeShader> cs;
    assert(SUCCEEDED(dev->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&cs)));
    static float sky[3942][24]{};
    const unsigned one=1;
    for(unsigned row:{3169u,3425u,3681u}){
        std::memcpy(&sky[row][0],&one,4);
        std::memcpy(&sky[row][16],&one,4);
    }
    sky[3937][0]=50;sky[3937][3]=200;sky[3937][7]=.5f;
    const unsigned four=30; // indices 1..4, in slice 2
    for(unsigned row:{3171u,3427u,3683u}){
        std::memcpy(&sky[row][0],&four,4);
        std::memcpy(&sky[row][16],&one,4);
    }
    for(unsigned j=0;j<4;++j){
        auto& light=sky[3938+j];
        light[0]=(j&1)?192.f:64.f;light[1]=(j&2)?192.f:64.f;
        light[2]=319;light[3]=544;light[7]=.8f;light[10]=-1;
    }
    sky[1122][0]=6;sky[1122][3]=1;sky[1122][13]=sky[1122][18]=4;
    sky[1122][4]=-4.25f;sky[1122][5]=-.25f;
    sky[1122][8]=sky[1122][9]=.25f;
    sky[1123][0]=5;sky[1123][13]=sky[1123][18]=1;
    D3D11_BUFFER_DESC sd{sizeof(sky),D3D11_USAGE_IMMUTABLE,D3D11_BIND_SHADER_RESOURCE,0,D3D11_RESOURCE_MISC_BUFFER_STRUCTURED,96};
    D3D11_SUBRESOURCE_DATA init{sky,0,0};
    ComPtr<ID3D11Buffer> triangles;
    assert(SUCCEEDED(dev->CreateBuffer(&sd,&init,&triangles)));
    ComPtr<ID3D11ShaderResourceView> srv;
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;view.Buffer.NumElements=3942;
    assert(SUCCEEDED(dev->CreateShaderResourceView(triangles.Get(),&view,&srv)));
    ctx->CSSetShaderResources(0,1,srv.GetAddressOf());
    D3D11_BUFFER_DESC b{512,D3D11_USAGE_DEFAULT,D3D11_BIND_UNORDERED_ACCESS,0,D3D11_RESOURCE_MISC_BUFFER_STRUCTURED,16};
    ComPtr<ID3D11Buffer> out,read;
    assert(SUCCEEDED(dev->CreateBuffer(&b,nullptr,&out)));
    ComPtr<ID3D11UnorderedAccessView> u;
    D3D11_UNORDERED_ACCESS_VIEW_DESC desc{};desc.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;desc.Buffer.NumElements=32;
    assert(SUCCEEDED(dev->CreateUnorderedAccessView(out.Get(),&desc,&u)));
    b={512,D3D11_USAGE_STAGING,0,D3D11_CPU_ACCESS_READ,0,0};
    assert(SUCCEEDED(dev->CreateBuffer(&b,nullptr,&read)));
    ctx->CSSetShader(cs.Get(),nullptr,0);ctx->CSSetUnorderedAccessViews(0,1,u.GetAddressOf(),nullptr);
    ctx->Dispatch(1,1,1);ctx->ClearState();ctx->CopyResource(read.Get(),out.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    assert(SUCCEEDED(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m)));
    for(int n=0;n<32;n++){
        const auto* v=static_cast<const float*>(m.pData)+4*n;
        assert(v[0]==1 && v[1]==((n&1)?((n&2)?-2:-1):0));
        if(n&1)assert(v[2]<=2.f/255 && v[3]>0 && v[3]<=1);
    }
    ctx->Unmap(read.Get(),0);
    puts("ULA.05 WARP directional sky, wall, auxiliary occluder and gap PASS");
    puts("ULA.03E WARP finite segment, wall, endpoint, bypass and visibility bounds PASS");
    puts("ULA.03D WARP peak limit, FP16 accepted and rejected exchange PASS");
    puts("ULA.03B WARP 16 original fog rejections and 16 recovered EXP/EXP2 cases PASS");
}
