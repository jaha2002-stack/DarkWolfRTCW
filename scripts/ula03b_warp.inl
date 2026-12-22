// Exercise the embedded EXP/EXP2 path on software D3D11. Mock texture taps,
// not the fog, MRT validity, look, transfer or radiance functions.
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <fstream>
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
RWStructuredBuffer<float4> values : register(u0);
[numthreads(32,1,1)]
void main(uint3 id:SV_DispatchThreadID){
    uint n=id.x;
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
    puts("ULA.03B WARP 16 original fog rejections and 16 recovered EXP/EXP2 cases PASS");
}
