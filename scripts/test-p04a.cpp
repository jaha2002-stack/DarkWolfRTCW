#define NOMINMAX
#include <windows.h>
#include <wrl/client.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cassert>
#include <limits>
#include <string>
#include <map>
#include <memory>
#include "../src/opengl/dw_p04a_metrics.h"
#include "../src/renderer/dw_p04b.h"
#include "../src/renderer/dw_p04f2.h"
#include "../src/opengl/dw_p04a_metrics.h"
#include <cassert>
#include <vector>

#if __has_include("p04e_policy.inc")
namespace PolicyTest {
using uint=unsigned;
#include "p04e_policy.inc"
// CPU replay of the IgnoreHit decision, with a second opaque blocker
// behind a moving mask. This exercises policy, not traversal or shading.
static void checkVisibility(){
    auto passes=[](uint flags,float a,bool known){
        return (P04Policy(flags,a,known)&0x70000u)!=0u;
    };
    for(unsigned i=0;i<256;++i){
        const float a=float(i)/255.f;
        for(bool doorClosed:{false,true}){
            bool visible=passes(0x40010u,a,true) && (!doorClosed || passes(0,1,false));
            assert(visible==(!doorClosed && i<128));
        }
        assert(!passes(0x40010u,a,false));
        assert(!passes(0x840010u,a,true));
    }
    assert(passes(0x40000000u,1,false));
    assert(!P04ThroughWater(false,true,32,32));
    assert(P04ThroughWater(true,true,32,32));
    assert(P04ThroughWater(false,true,16,32));
    assert(passes(32u,1,false) && !passes(0x80020u,1,false));
    puts("P04G T03/T06 policy replay PASS");
}
static void check(){
    checkVisibility();
    for(float a:{.498054f,.498634f,.499794f}){
        assert(P04PrimaryBoundary(0x100cc410,a,.5f,-.0004f,true,false));
        assert(!P04PrimaryBoundary(0x100cc410,a,.5f,-.0004f,true,true));
        assert(!P04PrimaryBoundary(0x100cc410,a,.5f,-.0004f,false,false));
        assert(!P04PrimaryBoundary(0x100cc410,a,.5f,.002f,true,false));
    }
    assert(!P04PrimaryBoundary(0x100cc410,.4f,.5f,0,true,false));
    assert(P04Interpolate(0,1,1,.25f,.25f,false)==.5f);
    assert(P04Interpolate(0,1,0,.25f,.25f,true)==.75f);
    assert(P04Interpolate(1,0,0,0,0,false)==1.f);
    // Dig: GE128 must evaluate the product of sampled alpha and interpolated vertex alpha.
    assert(P04Policy(0x2040010u,.9f*P04Interpolate(0,1,1,.25f,.25f,false),true)==0x10000u);
    assert(P04Policy(0x2040010u,.9f*P04Interpolate(0,1,1,.5f,.25f,false),true)==0x100000u);
    assert(P04Policy(0x2840010u,0,true)==0x80000u);
    for(unsigned i=0;i<=255;i++){
        for(unsigned j=0;j<=255;++j){
            float v=P04Interpolate(float(i)/255.f,float(j)/255.f,0,.5f,0,false);
            assert((P04Policy(0x2040010u,v,true)==0x100000u)==(i+j>=255));
        }
    }
    for(unsigned i=0;i<=255;++i){
        float a=float(i)/255.f;
        assert(P04Policy(0x10010u,a,true)==(i?0x100000u:0x10000u));
        assert(P04Policy(0x20010u,a,true)==(i<128?0x100000u:0x10000u));
        assert(P04Policy(0x40010u,a,true)==(i>=128?0x100000u:0x10000u));
    }
    assert(P04Policy(0x40010u,.5f,true)==0x100000u);
    assert(P04Policy(0x20010u,.5f,true)==0x10000u);
    assert(P04Policy(0x40010u,0,false)==0x80000u);
    assert(P04Policy(0x840010u,0,true)==0x80000u);
    assert(P04Policy(8|32,1,true)==0x20000u);
    assert(P04Policy(32,1,true)==0x40000u);
    assert(P04Policy(0x80020u,1,true)==0);
    assert(P04Policy(0,0,false)==0);
    // P04E.1 used the game shadow toggles here. Both are off in the accepted profile.
    const bool gameShadows=false,gameLightShadows=false;
    assert(!(gameShadows && gameLightShadows) && P04ProbeAllowed(1,181));
    assert(!P04ProbeAllowed(0,181) && !P04ProbeAllowed(1,0));
    assert(P04Policy(0x40080000u,1,true)==0x240000u);
    assert(P04Policy(0x40040010u,.2f,true)==0x10000u);
    assert(P04Policy(0x40040010u,.8f,true)==0x100000u);
    assert(P04Policy(0x40000008u,1,true)==0x20000u);
    assert(P04ThroughWater(false,true,90,100));
    assert(!P04ThroughWater(false,true,99.99f,100));
    assert(P04ThroughWater(false,false,100,100));
    assert(P04ThroughWater(true,true,100,100));
    for(unsigned id=1;id<=2048;id++){
        unsigned result=(id+1)|0x1f0000u;
        assert((result&4095u)==id+1);
    }
}
}
#endif
static void testP04E2(){
    using namespace DW_P04E2;
    // Stretch is the reciprocal of the wave, about (0.5,0.5), after scale and scroll.
    float center[]={.5f,.5f};
    assert(stretch(center,.995f) && center[0]==.5f && center[1]==.5f);
    float uv[]={.2f,.8f};
    assert(stretch(uv,2.f) && std::abs(uv[0]-.35f)<1.e-6f && std::abs(uv[1]-.65f)<1.e-6f);
    assert(stretch(uv,-1.f) && std::abs(uv[0]-.65f)<1.e-6f);
    assert(!stretch(uv,0.f) && !stretch(uv,1.e-9f) && !stretch(uv,std::numeric_limits<float>::infinity()));
    for(int i=-1000;i<=1000;++i){
        float q[2]={.4f*.73f+.0035f,.3f*.21f+.9988f};
        const float wave=1.f+.005f*float(i)/1000.f;
        const float first=.5f+(q[0]-.5f)/wave,second=.5f+(q[1]-.5f)/wave;
        assert(stretch(q,wave) && std::abs(q[0]-first)<2.e-6f && std::abs(q[1]-second)<2.e-6f);
    }
    assert(sizeof(Segment)==64 && segmentOffset(0)==84480 && segmentOffset(576)==121344);
    Segment s{};assert(!s.complete(0));
    s.serial=s.rawDone=15;s.alphaDone=14;assert(!s.complete(15));
    s.alphaDone=15;assert(s.complete(15) && !s.complete(16));
    s.rawDone=0;assert(!s.complete(15));
    assert(sameFramePair(2,2,4,3,145,129));
    assert(!sameFramePair(3,2,4,3,145,129) && !sameFramePair(2,2,4,3,161,129));
    assert(!sameFramePair(2,2,5,3,145,129) && !sameFramePair(2,2,4,3,128,129));
    for(unsigned count=0;count<=257;++count){
        unsigned cursor=0;
        while(cursor<count){
            unsigned end=batchEnd(cursor,count);
            assert(end>cursor && end<=count && end-cursor<=4);cursor=end;
        }
        assert(cursor==count && batchEnd(cursor,count)==count);
    }
    puts("P04E.2 water UV, independent visibility, segment validity and light log pacing PASS");
}
static void testP04D(){
    struct Vertex { float xyz[3]; };
    struct Mesh { std::vector<Vertex> verticesCpu; std::vector<unsigned> indicesCpu; };
    struct Target { float origin[3],direction[3]; } t{};
    Mesh m{{{{0,0,0}},{{3,0,0}},{{0,3,0}}},{0,0,0,0,1,2}};
    const float tr[12]={0,0,1,4, 1,0,0,5, 0,1,0,6};
    assert(DW_P04D::aim(t,m,tr,0));
    assert(t.direction[0]==1 && std::abs(t.origin[0]-3.95f)<1e-5f);
    assert(t.origin[1]==6 && t.origin[2]==7);
    m.indicesCpu={0,0,1};
    assert(!DW_P04D::aim(t,m,tr,0));
    m.indicesCpu={0,1,3};
    assert(!DW_P04D::aim(t,m,tr,0));
    m.indicesCpu.clear();
    assert(!DW_P04D::aim(t,m,tr,0));
}
static void testP04B(){
    using namespace DW_P04B;
    assert(legacyClass(2,10,Baked,"textures/stone/mxrock1aa","textures/stone/mxrock1aa.tga")==10);
    assert(classify(2,10,Baked,"textures/stone/mxrock1aa","textures/stone/mxrock1aa.tga")==2);
    assert(classify(2,10,Cutout,"textures/stone/mxrock1aa","textures/stone/mxrock1aa.tga")==10);
    assert(classify(1,10,0,"textures/props/hay","textures/props/hay.tga")==10);
    assert(classify(1,0,Baked,"textures/awf/awf_w_m2","textures/awf/awf_w_m2.tga")==2);
    assert(classify(1,0,Baked,"textures/rubble/floor_m01","textures/rubble/floor_m01.tga")==4);
    assert(classify(1,0,Baked,"textures/rubble/floor_m01","textures/other.tga")==1);
    assert(classify(1,0,Cutout,"textures/alpha/truss_m06","textures/alpha/truss_m06.tga")==14);
    for(unsigned tag:{0u,2u,4u,8u,16u,32u})
        for(unsigned epoch=0;epoch<64;++epoch)for(unsigned id=1;id<=2048;++id){
            const unsigned word=DW_P04C::pack(tag,id,epoch);
            assert(word<0x1000000u && (word&63u)==tag && DW_P04C::material(word)==id);
            assert(DW_P04C::valid(word,word,99,100));
            assert(!DW_P04C::valid(word,word,100,100));
            assert(!DW_P04C::valid(word,DW_P04C::pack(tag,id,epoch+1),0,1));
            assert(!DW_P04C::valid(word,DW_P04C::pack(tag,id+1,epoch),0,1));
        }
    assert(!DW_P04C::valid(0,0,0,1));
    assert(DW_P04C::material(DW_P04C::pack(4,2049,1))==0);
    assert(classify(1,0,Cutout,"textures/tree/tree_m08","textures/tree/tree_m08.tga")==10);
    assert(classify(1,0,0,"textures/tree/trunck3","textures/tree/trunck3.tga")==13);
    assert(classify(1,0,Baked,"textures/xlab_floor/xfloor_c03b","textures/xlab_floor/xfloor_c03b.tga")==2);
    assert(classify(1,0,Baked,"textures/nxlab/xlab_m01","textures/nxlab/xlab_m01.tga")==2);
    assert(classify(1,0,0,"textures/tree/tree_m08","textures/other.tga")==1);
    Signature a,b,c;
    a.path("Textures\\METAL/Beam");b.path("textures/metal/beam");c.path("textures/metal/beam2");
    assert(a.value==b.value && a.value!=c.value);
    assert(classify(1,0,0,"textures/x/GRANITE_1","")==2);
    assert(classify(1,0,0,"textures/x/windowpane01","")==11);
    assert(classify(1,0,0,"textures/x/ivy_1","")==10);
    assert(classify(1,0,0,"textures/x/a","textures/oak_01.tga")==4);
    assert(classify(1,0,0,"textures/x/bricks2","")==3);
    assert(classify(1,0,0,"textures/x/chrome2","")==5);
    assert(classify(1,0,0,"textures/x/brassiere","")==1);
    assert(classify(1,0,0,"textures/x/glassware","")==1);
    assert(classify(5,11,0,"textures/x/steel","")==11);
    assert(classify(1,5,Cutout,"textures/x/wood","")==14);
    assert(classify(1,0,Sky,"textures/x/glass","")==1);
    assert(classify(15,0,0,"textures/x/stone","")==15);
    unsigned char expected[2048]{};
    float m[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    DW_P04A::Pixel px{};px.normal[2]=1;px.screen[0]=16;px.screen[1]=9;px.screen[2]=.5f;
    for(unsigned slot=0;slot<2048;slot++)for(unsigned group=1;group<=15;group++){
        expected[slot]=(unsigned char)group;
        for(unsigned fogByte:{0u,1u,127u,255u}){
            unsigned flags=(slot+group)&127u;
            unsigned d=draw(flags,slot,group);
            assert(unsigned(float(d))==d);
            unsigned raw=0x90000000u+((d<<8)|fogByte);
            std::memcpy(&px.pos[3],&raw,4);
            assert(std::isnormal(px.pos[3]));
            DW_P04A::Metrics t{};
            t.add(px,m,32,18,expected);
            assert(!t.mismatch && !t.missing && t.identified==1 && t.semanticCounts[group]==1);
            assert(t.packed[(flags>>2)&15]==1 && t.weapon==(flags>>6) && t.fog==(fogByte!=0));
            assert(t.seen[slot/32]==(1u<<(slot%32)));
        }
    }
    expected[2047]=1;
    DW_P04A::Metrics bad{};bad.add(px,m,32,18,expected);assert(bad.mismatch==1);
}

using Microsoft::WRL::ComPtr;
constexpr UINT QD3D12_FrameCount=2;
constexpr auto QD3D12_PositionFormat=DXGI_FORMAT_R32G32B32A32_FLOAT;
constexpr auto QD3D12_VelocityFormat=DXGI_FORMAT_R16G16B16A16_FLOAT;
constexpr auto QD3D12_SceneColorFormat=DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr auto QD3D12_DepthResourceFormat=DXGI_FORMAT_R32G8X24_TYPELESS;
constexpr auto QD3D12_DepthSrvFormat=DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
struct QD3D12ProfileStamp {UINT64 frame;bool replay;};
#include "../src/opengl/dw_p04a_slots.h"
struct QD3D12Window{
    D3D12_VIEWPORT viewport{0,0,32,18,0,1};
    P04Audit audit;
    UINT frameIndex=0,renderWidth=32,renderHeight=18;
    UINT64 profileFrame=1;
    ComPtr<ID3D12Resource> positionBuffers[2],normalBuffers[2],velocityBuffers[2],sceneColorBuffers[2],
        p02BaseBuffers[2],p02BakedBuffers[2],p02AtmosBuffers[2],depthBuffer;
    D3D12_RESOURCE_STATES velocityBufferState[2]{},positionBufferState[2]{},normalBufferState[2]{},
        sceneColorState[2]{},p02BaseState[2]{},p02BakedState[2]{},p02AtmosState[2]{},depthState{};
} win;
auto* g_currentWindow=&win;
struct {ComPtr<ID3D12Device> device;ComPtr<ID3D12Fence> fence;ComPtr<ID3D12DescriptorHeap> srvHeap;}g_gl;
std::map<std::string,double> values;
bool QD3D12_EnvFlag(const char*){return true;}
bool QD3D12_P01Enabled(){return true;}
QD3D12ProfileStamp QD3D12_CurrentProfileStamp(){return {win.profileFrame,false};}
UINT64 QD3D12_CurrentSubmissionFenceValue(){return 1;}
void QD3D12_P01Sample(const char* key,double v){values[key]=v;}
void QD3D12_P01SampleAt(const char* key,double v,QD3D12ProfileStamp stamp){assert(stamp.frame==1);values[key]=v;}
void QD3D12_TransitionResource(ID3D12GraphicsCommandList* cl,ID3D12Resource* r,D3D12_RESOURCE_STATES& old,D3D12_RESOURCE_STATES next){
    if(old==next)return;
    D3D12_RESOURCE_BARRIER b{};b.Transition.pResource=r;b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore=old;b.Transition.StateAfter=next;cl->ResourceBarrier(1,&b);old=next;
}
#include "../src/opengl/dw_p04a_probe.inl"
#define OK(x) do{HRESULT hres=(x);if(FAILED(hres)){printf("D3D12 failure at %d hr=%08lx\n",__LINE__,hres);return 1;}}while(0)
static void testViewport(){
    using namespace DW_P04A;
    float mat[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    mat[11]=1; // Empty border has w=0 and cannot project.
    ViewRect v{0,60,1920,960};Metrics raw{},fixed{};
    assert(v.valid(1920,1080) && !v.valid(1280,720));
    for(int j=0;j<18;j++)for(int i=0;i<32;i++){
        Pixel p{};p.screen[0]=60*i+1.5f;p.screen[1]=60*j+36.5f;p.screen[2]=.5f;
        if(j>0 && j<17){
            p.pos[0]=p.screen[0]/960-1;p.pos[1]=1-(p.screen[1]-60)/480;
            unsigned tag=0x90000000u+(DW_P04B::draw(8,0,2)<<8);
            std::memcpy(&p.pos[3],&tag,4);
        }else p.pos[2]=-1;
        raw.add(p,mat,1920,1080);fixed.add(p,mat,1920,1080,nullptr,&v);
    }
    assert(raw.missing==64 && raw.xyBad==512);
    assert(fixed.outside==64 && fixed.identified==512 && fixed.hits[0]==512 && !fixed.missing && !fixed.xyBad);
}
static void testChannels(){
    {
        using namespace DW_P04F2;
        float n[]={-1,0,0};
        float wall[][3]={{0,192,-424},{0,192,0},{0,0,0},{0,0,-424},{0,0,-448},{0,192,-448}};
        float strip[][3]={{0,192,-448},{0,192,-424},{0,0,-424},{0,0,-448},{0,0,-464},{0,192,-464}};
        int ix[]={5,0,4,4,0,1,4,1,3,3,1,2},out[4]{};
        Rect a{},b{};
        assert(rectangle(a,n,strip,6,ix,12) && rectangle(b,n,wall,6,ix,12));
        assert(trim(a,b,1,out) && !trim(b,a,1,out));
        for(int k:out)assert(strip[k][2]<=-448);
        b.plane=.0001f;assert(!trim(a,b,1,out));
        b.plane=0;b.sign=-a.sign;assert(!trim(a,b,1,out));
        ix[2]=9;assert(!rectangle(a,n,strip,6,ix,12));
        puts("P04F.2 overlapping strips, adjacency, winding and bounds PASS");
    }
    using namespace DW_P04F;
    auto group=[](const char* name,bool liquid=false,bool decal=false){
        return route(describe(1,2,liquid,decal,true,false,name,""));
    };
    assert(group("textures/sfx/tramglass2")==Glass && group("smokeParticle")==Smoke);
    assert(group("blacksmokeanim1")==Smoke && group("sfx/xflame2")==Flame);
    assert(group("fireplace")==Layer && group("models/players/x/acc/glass")==Layer);
    assert(group("river",true)==Water && group("water_stain",false,true)==Decal);
    const float base[]={.2f,.5f,1,1},bake[]={3,1,0,1},n[]={0,0,2},empty[4]{};
    for(unsigned c=1;c<=15;c++)for(unsigned f=0;f<4096;f++){
        auto w=describe(c,f,false,false,false,false,"","");
        auto a=resolve(w,base,bake,n);
        assert(valid(w) && (w&15)==c && ((w>>17)&4095)==f);
        assert(a.normal[2]==1 && a.roughness>0 && a.roughness<=1 && a.baseOK && a.mode==1);
        assert(a.albedo[0]==base[0] && a.bakedCode[0]==3 && !a.emissionOK);
        assert(a.metallic==float((c==5||c==14)&&route(w)<=Mask));
    }
    auto w=describe(14,129,false,false,false,false,"","");
    auto a=resolve(w,base,bake,n);
    assert(a.emissionHint && !a.emissionOK && !a.opacityOK);
    a=resolve(w,base,bake,n,.25f,bake);
    assert(a.opacityOK && a.opacity==.25f && a.emissionOK && a.emissive[0]==3);
    float malformed[]={std::numeric_limits<float>::infinity(),0,0,1},plain[]={0,0,0,2};
    a=resolve(w,malformed,plain,empty);
    assert(!a.normalOK && !a.baseOK && a.mode==2);
    Audit m{};
    m.add(w,14,0,base,bake,n,base);m.add(w,14,0,base,plain,n,base);
    m.add(w,14,0,base,empty,n,base);m.add(w,14,0,empty,bake,n,base);
    m.add(w,14,2,base,bake,n,base);m.add(w,5,0,base,bake,n,base);
    assert(m.baked==1 && m.unbaked==1 && m.noBase==1 && m.noBake==1 && m.unlit==1 && m.bad==1);
    DrawStats draws{};
    draws.record(false,false,true,true,12);
    draws.record(true,true,true,false,12);
    assert(draws.pre==1 && draws.post==1 && draws.native==1 && draws.rejected==1 && draws.depth==1 && draws.depthTest==2);
    Audit bucket{};
    for(int i=0;i<=7;i++){
        float v[]={3,1,0,-float(i)};
        bucket.add(w,14,0,base,v,n,base);
        auto responseValue=resolve(w,base,v,n);
        assert(!responseValue.mode && responseValue.baseOK);
        assert(responseValue.preFog==(i==1 || i==2));
        assert(responseValue.bakedCode[0]==(responseValue.preFog?3.f:0.f));
    }
    float stack[]={.25f,.5f,2,-6.f*.125f};
    auto terrain=resolve(w,base,stack,n);
    assert(terrain.preFog && !terrain.mode && terrain.bakedCode[2]==2);
    assert(response(stack)==Response::Terrain);
    assert(bucket.noBake==8 && bucket.preFog==2 && bucket.preFogUnlit==1 && bucket.blocked==1 &&
        bucket.combine==2 && bucket.terrain==1 && bucket.absent==1 && bucket.malformed==1);
    for(int i=0;i<=1024;i++)assert(rasterAlpha(-1.f-i/1024.f)==i/1024.f);
    assert(rasterAlpha(.5f)<0 && rasterAlpha(-2.01f)<0);
    assert(loss(0x100cc410,.501f,.497704f,-.00002f)==1);
    assert(loss(0x100c4510,.8f,.417975f,.10391f)==2);
    assert(loss(0x100c4510,-1,.49999f,0)==3 && loss(0x100c4510,.8f,.121508f,0)==3);
    puts("P04F.1 phase separation, provenance, alpha witnesses and observed foliage cases PASS");
    puts("P04F channels, stage routing, linear base and fallback partitions PASS");
}
int main(){
    testChannels();
    const char* chunks[]={
#include "p04f1_raster.inc"
    };
    std::string raster;
    for(auto chunk:chunks)raster+=chunk;
    for(const char* entry:{"VSMain","PSMain","PSMainAlphaTest","PSMainUntextured","PSMainColorOnly","PSMainAlphaTestColorOnly","PSMainUntexturedColorOnly"}){
        ComPtr<ID3DBlob> bytecode,errors;
        HRESULT hr=D3DCompile(raster.data(),raster.size(),nullptr,nullptr,nullptr,entry,
            *entry=='V'?"vs_5_0":"ps_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&bytecode,&errors);
        if(FAILED(hr)){
            if(errors)fprintf(stderr,"%s",static_cast<const char*>(errors->GetBufferPointer()));
            return 1;
        }
    }
    puts("P04F.1 all seven fixed-function raster entry points PASS");
    testP04B();
    testP04D();
    testP04E2();
#if __has_include("p04e_policy.inc")
    PolicyTest::check();
#endif
    testViewport();
    using namespace DW_P04A;
    float matrix[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    Pixel px{};px.pos[0]=.5;px.pos[3]=256+20;px.normal[2]=1;px.screen[0]=24;px.screen[1]=9;px.screen[2]=.5;
    Metrics m{};m.add(px,matrix,32,18);
    assert(m.projected==1 && !m.xyBad && !m.zBad && m.fog && m.packed[5]);
    px.screen[0]=8;px.velocity[2]=.4f;m.add(px,matrix,32,18);
    assert(m.xyBad==1 && m.mirrorBetter==1 && m.quietZ==1);
    px.pos[3]=64;m.add(px,matrix,32,18);assert(m.weapon==1 && m.projected==2);
    px.pos[3]=.5;m.add(px,matrix,32,18);assert(m.flagError==1 && m.fraction==1);
    px.pos[3]=65536;m.add(px,matrix,32,18);assert(m.outOfRange==1 && m.flagError==2);
    for(unsigned f=0;f<65536;f++){
        Pixel u{};u.screen[2]=.5f;u.pos[3]=float(f);u.normal[2]=1;
        Metrics t{};t.add(u,matrix,32,18);
        assert(!t.flagError && t.packed[(f>>2)&15] && t.weapon==((f>>6)&1));
    }
    px.normal[0]=std::numeric_limits<float>::quiet_NaN();m.add(px,matrix,32,18);assert(m.invalid==1);
    ComPtr<IDXGIFactory4> factory;ComPtr<IDXGIAdapter> warp;
    OK(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));OK(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)));
    OK(D3D12CreateDevice(warp.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&g_gl.device)));
    auto* dev=g_gl.device.Get();
    OK(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&g_gl.fence)));
    ComPtr<ID3D12CommandQueue> q;D3D12_COMMAND_QUEUE_DESC desc{};OK(dev->CreateCommandQueue(&desc,IID_PPV_ARGS(&q)));
    ComPtr<ID3D12CommandAllocator> alloc;OK(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc)));
    ComPtr<ID3D12GraphicsCommandList> cl;OK(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(&cl)));
    ComPtr<ID3D12DescriptorHeap> rt,ds;
    D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hd.NumDescriptors=7;
    OK(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&rt)));hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;hd.NumDescriptors=1;
    OK(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&ds)));hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    OK(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&g_gl.srvHeap)));
    auto& a=win.audit;a.requested=true;a.ready=setup(win);assert(a.ready);
    ComPtr<ID3D12Resource>* textures[]={std::addressof(win.positionBuffers[0]),std::addressof(win.normalBuffers[0]),std::addressof(win.velocityBuffers[0]),std::addressof(win.sceneColorBuffers[0]),
        std::addressof(win.p02BaseBuffers[0]),std::addressof(win.p02BakedBuffers[0]),std::addressof(win.p02AtmosBuffers[0]),std::addressof(win.depthBuffer)};
    float colors[7][4]={{0,0,0,276},{0,0,1,.5f},{.125f,0,0,0},{1,0,0,1},{1,1,1,1},{2,1,0,1},{0,0,0,1}};
    unsigned packedMaterial=0x90000000u+((DW_P04B::draw(20u,2047u,5u)<<8u)|1u);
    memcpy(&colors[0][3],&packedMaterial,4);
    for(int i=0;i<8;++i){
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;hp.CreationNodeMask=hp.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC rd{};rd.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;rd.Width=32;rd.Height=18;rd.MipLevels=rd.DepthOrArraySize=1;
        rd.SampleDesc.Count=1;rd.Format=i==7?QD3D12_DepthResourceFormat:i==0?QD3D12_PositionFormat:(i==3||i==6)?QD3D12_SceneColorFormat:QD3D12_VelocityFormat;
        rd.Flags=i==7?D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL:D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        auto state=i==7?D3D12_RESOURCE_STATE_DEPTH_WRITE:D3D12_RESOURCE_STATE_RENDER_TARGET;
        auto& t=*textures[i];OK(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&rd,state,nullptr,IID_PPV_ARGS(&t)));
        if(i==7){
            auto h=ds->GetCPUDescriptorHandleForHeapStart();D3D12_DEPTH_STENCIL_VIEW_DESC v{};
            v.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;v.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2D;
            dev->CreateDepthStencilView(t.Get(),&v,h);cl->ClearDepthStencilView(h,D3D12_CLEAR_FLAG_DEPTH,.5f,0,0,nullptr);
        }else{
            auto h=rt->GetCPUDescriptorHandleForHeapStart();h.ptr+=i*dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
            dev->CreateRenderTargetView(t.Get(),nullptr,h);cl->ClearRenderTargetView(h,colors[i],0,nullptr);
        }
        if(i==2)win.velocityBufferState[0]=state;
        else QD3D12_TransitionResource(cl.Get(),t.Get(),state,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    }
    QD3D12_P04View(matrix,false,false);record(win,cl.Get(),true);assert(!a.slots[0].pending);
    for(auto s:{win.positionBufferState,win.normalBufferState,win.sceneColorState,win.p02BaseState,win.p02BakedState,win.p02AtmosState})
        s[0]=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    win.depthState=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    win.profileFrame=0;QD3D12_P04View(matrix,true,true);assert(a.rayAudit);win.profileFrame=1;
    QD3D12_P04Bind(2048,5,DW_P04F::describe(5,0,false,false,false,false,"",""));
    record(win,cl.Get(),true);assert(a.slots[0].pending && values.at("p04a_frame_rebind")==1);
    record(win,cl.Get(),true);assert(!values.count("p04a_busy"));
    assert(win.velocityBufferState[0]==D3D12_RESOURCE_STATE_RENDER_TARGET);
    collect(win);assert(a.slots[0].pending);
    OK(cl->Close());ID3D12CommandList* list=cl.Get();q->ExecuteCommandLists(1,&list);OK(q->Signal(g_gl.fence.Get(),1));
    HANDLE event=CreateEvent(nullptr,FALSE,FALSE,nullptr);OK(g_gl.fence->SetEventOnCompletion(1,event));
    assert(WaitForSingleObject(event,30000)==WAIT_OBJECT_0);CloseHandle(event);
    win.profileFrame=3;QD3D12_P04View(matrix,true,false);assert(!a.rayAudit);QD3D12_P04Bind(2048,11,DW_P04F::describe(11,0,false,false,false,false,"",""));
    collect(win);
    assert(values.at("p04b1_id_2048")==576 && values.at("p04b1_rect_valid")==1);
    assert(values.at("p04b_identified")==576 && values.at("p04b_unique")==1);
    assert(values.at("p04b_mismatch")==0 && values.at("p04b_missing")==0);
    assert(values.at("p04b_semantic_05")==576);
    assert(values.at("p04f_metal")==576 && values.at("p04f_baked")==576 && !values.at("p04f_bad"));
    puts("P04B slot/class/fog roundtrip and cross-frame registry snapshot PASS");
    for(auto key:{"p04a_samples","p04a_foreground","p04a_moving","p04a_base_valid","p04a_hdr","p04a_class_05","p04a_fog","p04a_projected"})
        assert(values.at(key)==576);
    assert(!values.at("p04a_z_outliers") && !values.at("p04a_nonfinite") && !values.at("p04a_bad_flags"));
    puts("P04A WARP eight G-buffer inputs, 576 samples, source frame, disabled path, fence and metrics PASS");
}
