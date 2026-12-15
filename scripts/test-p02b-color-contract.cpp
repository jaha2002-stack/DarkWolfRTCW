#include "../src/renderer/dw_p02_coplanar_contract.h"
#include "../src/opengl/dw_p02b_color_contract.h"
#include "../src/opengl/dw_p02_fog_contract.h"
#include "../src/renderer/dw_p02_visual_defect_contract.h"
#include "../src/cgame/dw_p02_aim_viewport.h"
#include "../src/opengl/dw_def005_blas_arena.h"
#include "../src/opengl/dw_p02_gloss_mips.h"
#include "../src/game/dw_p02_static_light.h"
#include <cstdlib>
#include <cstdio>
static void ck(bool x,const char* msg){if(!x){std::fprintf(stderr,"FAIL %s\n",msg);std::exit(1);}}
int main(){
 {
 using namespace DW_BLAS;
 for(unsigned mode=0;mode<=5;++mode){
   ck(deferUnusedAS(mode,true,true,false,false,0)==(mode==1||mode==3),"9B AS mode isolation");
   ck(queueRaster(mode,true,true,false)==(mode==2||mode==3),"9B queue mode isolation");
 }
 for(unsigned mask=0;mask<16;++mask){
    bool qualified=(mask&1)!=0,valid=(mask&2)!=0,consumer=(mask&4)!=0,capture=(mask&8)!=0;
    ck(deferUnusedAS(3,qualified,valid,consumer,capture,0)==(qualified&&valid&&!consumer&&!capture),"AS fail closed gate");
 }
 ck(deferUnusedAS(3,true,true,false,false,63)&&!deferUnusedAS(3,true,true,false,false,64),"bounded retirement maintenance");
 ck(!queueRaster(3,false,true,false)&&!queueRaster(3,true,false,false)&&!queueRaster(3,true,true,true),"queue ownership and capture fallback");
 std::puts("P02B9B GPU QUEUE / AS CONSUMER CONTRACT PASS");
 }
 {
 using namespace DW_BLAS;
 for(unsigned mode=0;mode<=5;++mode){
   ck(combatReuse(mode)==(mode==1||mode==3),"dynamic reuse mode isolation");
   ck(combatPool(mode,true)==(mode==2||mode==3)&&!combatPool(mode,false),"pooled dynamic mode isolation");
 }
 ck(canRefit(true,false,true,true,4096,4096),"same topology fits source");
 ck(!canRefit(true,true,true,true,4096,4096),"topology mutation always full rebuild");
 ck(!canRefit(true,false,true,true,4096,4097)&&!canRefit(false,false,true,true,4096,4096),"insufficient or unbuilt cannot refit");
 ck(!canRefit(true,false,true,false,4096,4096)&&!canRefit(true,false,false,true,4096,4096),"no source or update flag cannot refit");
 ck(destinationSlot(0,true,true)==1&&destinationSlot(1,true,true)==0,"published source never overwritten");
 ck(destinationSlot(0,false,true)==0&&destinationSlot(1,true,false)==1,"initial and static build slots");
 ck(cacheMatches(20,30,1,2,20,30,1,2)&&!cacheMatches(20,30,1,2,20,31,1,2)&&!cacheMatches(20,30,1,2,20,30,0,2)&&!cacheMatches(20,30,1,2,20,30,1,0),"prebuild key exact");
 ck(retainDynamicUpload(true,0,16ull*1024*1024)&&!retainDynamicUpload(true,1,4096)&&!retainDynamicUpload(true,0,16ull*1024*1024+1)&&!retainDynamicUpload(false,0,4096),"bounded dynamic staging retention");
 std::vector<Size> pages;
 size_t p0,p1;Size o0,o1;
 ck(resultSlice(pages,4097,p0,o0)&&resultSlice(pages,4097,p1,o1)&&p0==p1&&o1>=o0+4097&&o1%Alignment==0,"dynamic double slots never overlap");
 std::puts("P02B9A DYNAMIC AS REUSE / POOL CONTRACT PASS");
 }
 {
 using namespace DW_StaticLight;
 for(int i=0;i<4096;++i)ck(tagged(encode(i))&&id(encode(i))==i,"stationary identity roundtrip");
 ck(!tagged(0)&&!tagged(10)&&!tagged(11)&&!tagged(-1)&&!tagged(0x800000),"ordinary overdraw untouched");
 ck(!canUse(-1)&&!canUse(0)&&canUse(1)&&canUse(256)&&!canUse(257),"bounded complete reference or legacy fallback");
 std::puts("P02B7J3 STATIONARY LIGHT ROUTING CONTRACT PASS");
 }

 {
 using namespace DW_GlossMip;
 std::vector<uint8_t> src={20,40,60,0, 100,120,140,64, 200,220,240,128, 80,100,120,255}, out;
 const auto original=src;
 ck(next(src,2,2,out)&&out==std::vector<uint8_t>({100,120,140,112}),"straight gloss alpha and RGB separate mean");
 ck(src==original,"gloss level zero unchanged");
 ck(!next(src,3,2,out)&&!next(src,1,1,out),"reject incomplete and NPOT");
 for(unsigned w=1;w<=64;w*=2)for(unsigned h=1;h<=64;h*=2) {
   std::vector<uint8_t> v(size_t(w)*h*4);
   for(size_t p=0;p<v.size();p+=4){v[p]=17;v[p+1]=89;v[p+2]=211;v[p+3]=123;}
   unsigned x=w,y=h;
   while(x>1||y>1){ck(next(v,x,y,out),"complete POT chain");x=x>1?x/2:1;y=y>1?y/2:1;
     ck(out.size()==size_t(x)*y*4,"mip dimensions");for(size_t p=0;p<out.size();p+=4)ck(out[p]==17&&out[p+1]==89&&out[p+2]==211&&out[p+3]==123,"constant color and gloss preserved");v=out;}
 }
 for(unsigned mode=0;mode<12;++mode)for(unsigned role=0;role<16;++role)
   ck(enabled(mode,role)==((role==13&&(mode==5||mode==6||(mode>=8&&mode<=10)))||(role==14&&(mode==5||mode==7))),"role isolation");
 for(unsigned mode=0;mode<16;++mode) {
   ck(opaqueLegacy(mode)==(mode==8||mode==9),"opaque legacy mode isolation");
   ck(opaqueLinear(mode)==(mode==8||mode==10),"opaque linear mode isolation");
 }
 for(unsigned role=0;role<16;++role) {
   ck(baseSemantic(role)==role && baseSemantic(role|16u)==role,"HDR semantic unchanged");
   ck(!opaqueTag(role)&&opaqueTag(role|16u)==(role==1||role==2||role==8),"opaque sampling tag isolation");
 }
 std::vector<uint8_t> linearInput={255,0,0,0, 0,255,0,64, 0,0,255,128, 0,0,0,255}, linearOutput, legacyOutput;
 ck(next(linearInput,2,2,legacyOutput)&&DW_P02LinearMip(linearInput,2,2,linearOutput),"straight independent chains");
 ck(legacyOutput==std::vector<uint8_t>({64,64,64,112}),"legacy RGBA average");
 ck(linearOutput==std::vector<uint8_t>({137,137,137,112}),"linear RGB average without premultiplication or alpha threshold");
 ck(linearInput[0]==255&&linearInput[3]==0,"retain RGB even where opaque texture stored alpha is zero");
 std::puts("P02B7J1 OPAQUE ALPHA DUAL MIP CONTRACT PASS");
 std::puts("P02B7J GLOSS MIP CONTRACT PASS");
 }

 {
 using namespace DW_BLAS;
 Size used=0,a=0,b=0,off=0;
 ck(append(used,36,InputAlignment,a)&&a==0&&append(used,12,InputAlignment,b)&&b==48&&used==60,"static input nonoverlap and alignment");
 Size overflow=UINT64_MAX-3;
 ck(!append(overflow,16,InputAlignment,off)&&overflow==UINT64_MAX-3,"input overflow rejected");
 ck(!DW_BLAS::align(UINT64_MAX,Alignment,off),"AS alignment overflow rejected");
 std::vector<Size> pages; size_t p=0;
 ck(resultSlice(pages,1,p,a)&&p==0&&a==0&&pages[0]==256,"first BLAS aligned");
 ck(resultSlice(pages,257,p,b)&&p==0&&b==256&&pages[0]==768,"distinct aligned BLAS range");
 ck(resultSlice(pages,PageLimit,p,off)&&p==1&&off==0&&pages[1]==PageLimit,"exact full page");
 ck(resultSlice(pages,PageLimit+256,p,off)&&p==2&&off==0&&pages[2]==PageLimit+256,"oversized result not dropped");
 ck(resultSlice(pages,256,p,off)&&p==3&&off==0,"oversized page not reused");
 Size cursor=0; bool wrap=false;
 ck(scratchSlice(1024,256,cursor,off,wrap)&&off==0&&!wrap,"scratch first range");
 ck(scratchSlice(1024,768,cursor,off,wrap)&&off==256&&!wrap&&cursor==1024,"scratch exact fit");
 ck(scratchSlice(1024,512,cursor,off,wrap)&&off==0&&wrap,"scratch reuse requires barrier");
 ck(!scratchSlice(1024,1280,cursor,off,wrap),"scratch rejects overrun");
 ck(!scratchSlice(1024,1,cursor,off,wrap),"scratch rejects unaligned size");
 ck(addScratchBudget(PageLimit-256,512)==PageLimit,"bounded scratch budget");
 for(unsigned i=0;i<10000;++i) {
    const Size bytes=256*(1+(i%17)); const Size old=pages.back();
    ck(resultSlice(pages,bytes,p,off)&&off%Alignment==0&&off+bytes==pages[p],"many nonoverlapping result slices");
    if(off) ck(off==old,"page cursor monotone");
 }
 std::puts("DEF005 BLAS ARENA CONTRACT PASS");
 }

 {
 const DW_Aim::Rect views[]={{0,0,640,480},{0,0,1280,720},{0,0,1920,1080},{0,0,3440,1440},{0,0,1280,1024},{192,108,1536,864},{0,81,1920,918}};
 for(const auto& v:views){
    const DW_Aim::View a(v);
    const auto center=a.centered(0,0,24,24);
    ck(std::fabs(center.x+center.w/2-(v.x+v.w/2))<0.001f,"crosshair centered horizontally");
    ck(std::fabs(center.y+center.h/2-(v.y+v.h/2))<0.001f,"crosshair centered vertically");
    const auto moved=a.centered(10,-5,24,24);
    ck(std::fabs(moved.x-center.x-10*a.scale)<0.001f && std::fabs(moved.y-center.y+5*a.scale)<0.001f,"user offsets applied once");
    const auto scope=a.rect(80,0,480,480);
    ck(std::fabs(scope.w-scope.h)<0.001f && std::fabs(scope.x+scope.w/2-(v.x+v.w/2))<0.001f && std::fabs(scope.y+scope.h/2-(v.y+v.h/2))<0.001f,"circular scope centered");
    const auto q0=a.rect(80,0,240,240), q3=a.rect(320,240,240,240);
    ck(std::fabs(q0.x+q0.w-q3.x)<0.001f && std::fabs(q0.y+q0.h-q3.y)<0.001f,"scope quadrants meet");
    const auto full=a.rect(0,0,640,480);
    ck(full.x>=v.x-0.001f && full.y>=v.y-0.001f && full.x+full.w<=v.x+v.w+0.001f && full.y+full.h<=v.y+v.h+0.001f,"reticles inside viewport");
 }
 }

 {
 using namespace DW_VisualDefects;
 for(unsigned g=0;g<4;++g)for(unsigned m=0;m<16;++m)for(unsigned f=0;f<256;++f)for(unsigned v=0;v<2;++v){
   const unsigned p=DW_Fog::pack(pack(g,m,v!=0),1.0f-float(f)/255.0f);
   ck((p&3u)==g && material(p)==m && viewModel(p)==(v!=0) && (p>>8u)==f,"viewmodel, material, geometry and fog independent");
 }
 ck(cameraSpecular(true,true),"retain metallic viewmodel specular");
 ck(cameraSpecular(true,false),"opaque world metal restores exact accepted point specular");
 ck(!cameraSpecular(true,false,true),"no camera point highlight on cutout world metal");
 ck(cameraSpecular(true,true,true),"weapon response retained even on cutout");
 ck(cutoutAngularSpecular(true,false,true)&&!cutoutAngularSpecular(true,true,true)&&!cutoutAngularSpecular(true,false,false),"cutout angular ownership");
 ck(refine(5,true,false,false,true)==CutoutMetal,"alpha test distinguishes metal from opaque");
 ck(refine(5,false,false,false,true)==5,"opaque iron retains old material");
 ck(refine(1,false,true,true,true)==PolishedDielectric,"authored polished dielectric");
 ck(refine(2,false,true,true,true)==PolishedDielectric,"authored polished stone");
 ck(refine(1,false,false,true,true)==1,"ceramic flag alone does not prove gloss");
 ck(refine(1,true,true,true,true)==1 && refine(1,false,true,true,false)==1,"no promotion of alpha or transparent dielectric");
 for(unsigned m=3;m<=13;++m)if(m!=5)ck(refine(m,true,true,true,true)==m,"other accepted materials unchanged");
 ck(!cameraSpecular(false,true)&&!cameraSpecular(false,false),"nonmetal accepted camera rejection");
 }

 {
 DW_Fog::State f; f.enabled=true;f.start=100;f.end=1000;
 ck(DW_Fog::useFinalComposition(true,true,true),"world linear clear fog uses final HDR");
 for(int mask=0;mask<7;++mask)ck(!DW_Fog::useFinalComposition((mask&1)!=0,(mask&2)!=0,(mask&4)!=0),"other fog retains accepted 7G path");
 auto differentScope=f; differentScope.finalComposition=true;
 ck(!DW_Fog::equal(f,differentScope),"different fog composition scopes cannot batch");
 const float m[16]={0,0,-1,0,0,1,0,0,1,0,0,0,0,0,100,1};
 DW_Fog::captureEyeZ(f,m);
 ck(DW_Fog::eyeDepth(f,200,9,7)==100,"eye depth uses modelview row");
 ck(DW_Fog::eyeDepth(f,650,9,7)==550,"eye depth independent of lateral coordinates");
 ck(DW_Fog::factor(f,100)==1 && DW_Fog::factor(f,550)==0.5f && DW_Fog::factor(f,1000)==0,"linear map fog endpoints and midpoint");
 ck(DW_Fog::factor(f,-550)==0.5f,"signed eye depth after interpolation");
 for(unsigned flags=0;flags<64;++flags)for(unsigned i=0;i<256;++i){
   const float t=1.0f-float(i)/255.0f;
   const unsigned p=DW_Fog::pack(flags,t);
   ck((p&255u)==flags && (p>>8)==i,"fog metadata preserves material flags");
   const float out=DW_Fog::compose(0.8f,0.3f,t);
   ck(out>=0.29999f && out<=0.80001f,"fog composition bounded");
 }
 ck(DW_Fog::compose(0.95f,0.25f,0)==0.25f && DW_Fog::compose(0.95f,0.25f,1)==0.95f,"fog boundary matches authored clear color");
 auto next=f;next.end=2000;ck(!DW_Fog::equal(f,next),"different fog range cannot merge");
 next=f;next.color[0]=0.5f;ck(!DW_Fog::equal(f,next),"different fog color cannot merge");
 next=f;next.eyeZ[3]+=1;ck(!DW_Fog::equal(f,next),"different eye row cannot merge");
 next=f;next.enabled=false;ck(!DW_Fog::equal(f,next)&&DW_Fog::factor(next,1000)==1,"no-fog batch and factor");
 f.mode=1;f.density=0.001f;ck(std::fabs(DW_Fog::factor(f,1000)-std::exp(-1.0f))<1e-6f,"EXP world units");
 f.mode=2;ck(std::fabs(DW_Fog::factor(f,2000)-std::exp(-4.0f))<1e-6f,"EXP2 world units");
 }

 {
 using namespace DW_Coplanar;
 const std::vector<Point> square={{0,0,0},{2,0,0},{2,2,0},{0,2,0}};
 const Point normal={0,0,1},back={0,0,-1};
 Boundary a,b,c;
 ck(build(square,{0,1,2,0,2,3},normal,a),"coplanar boundary A");
 ck(build(square,{0,3,1,1,3,2},back,b)&&a==b&&opposite(normal,back),"opposite identical boundary different diagonal");
 auto shifted=square;for(auto& p:shifted)p[2]=0.001f;
 ck(build(shifted,{0,1,2,0,2,3},normal,c)&&a!=c,"nearby but separate plane");
 auto partial=square;partial[2][0]=1.5f;
 ck(build(partial,{0,1,2,0,2,3},normal,c)&&a!=c,"partial overlap excluded");
 ck(!build(square,{0,1,2,0,2,1},normal,c),"duplicate/reversed overlapping triangles");
 ck(!build(square,{0,1,2,0,2,4},normal,c),"bad index rejected");
 ck(!opposite(normal,normal),"same-facing surfaces not paired");
 auto mid=square;mid.push_back({1,1,0});
 ck(build(mid,{0,1,4,1,2,4,2,3,4,3,0,4},normal,c)&&a==c,"interior triangulation independent");
 }

 ck(std::abs(DW_P02SRGBToLinear(0.5)-0.21404114048223255)<1e-10,"midgray");
 ck(std::abs(DW_P02SRGBToLinear(0.04045)-0.00313080495356)<1e-10,"threshold");
 double prev=-1;
 for(int i=0;i<256;++i){double x=i/255.0;double y=DW_P02SRGBToLinear(x);ck(y>=prev,"monotonic");prev=y;ck(std::abs(DW_P02LinearToSRGB(y)-x)<1e-6,"8bit roundtrip");}
 ck(DW_P02LinearPreview(0)==0&&DW_P02LinearPreview(255)==255&&DW_P02LinearPreview(128)==55,"preview values");
 ck(DW_P02SourceEligible(DW_P02ColorCandidate,0),"raw color");
 ck(DW_P02SourceEligible(DW_P02ColorCandidate,DW_P02LegacyMips),"legacy mip metadata");
 for(unsigned r=0;r<5;++r) if(r!=DW_P02ColorCandidate)ck(!DW_P02SourceEligible(r,0),"noncolor");
 ck(!DW_P02SourceEligible(DW_P02ColorCandidate,DW_P02GammaChanged),"gamma fallback");
 ck(!DW_P02SourceEligible(DW_P02ColorCandidate,DW_P02Resized),"resize fallback");
 ck(DW_P02PathPrefix("Models\\mapobjects\\armor.tga","models/"),"windows separator");
 ck(DW_P02PathPrefix("TEXTURES\\Terrain\\test","textures/terrain/"),"mixed case");
 ck(!DW_P02PathPrefix("models2/armor.tga","models/"),"prefix boundary");
 ck(!DW_P02PathPrefix("model","models/"),"short prefix");
 std::vector<uint8_t> input={0,0,0,64,255,128,0,192,255,128,0,192,0,0,0,64},mip;
 ck(DW_P02LinearMip(input,2,2,mip)&&mip.size()==4&&mip[0]==188&&mip[1]==92&&mip[2]==0&&mip[3]==128,"linear mip average");
 ck(DW_P02LinearMip(input,1,4,mip)&&mip.size()==8,"one-dimensional chain");
 ck(!DW_P02LinearMip(input,3,1,mip),"reject NPOT");
 ck(DW_P02Half(0x3c00)==1.0f&&DW_P02Half(0x3800)==0.5f&&DW_P02Half(0)==0.0f&&DW_P02Half(1)>0,"half decode");
 std::vector<uint8_t> cutout={255,0,0,255,0,0,255,0,255,0,0,255,0,255,0,0};
 DW_P02PremultiplyCoverage(cutout);
 ck(cutout[0]==255&&cutout[3]==255&&cutout[6]==0&&cutout[7]==0&&cutout[13]==0,"transparent RGB excluded, alpha unchanged");
 ck(DW_P02LinearMip(cutout,2,2,mip)&&mip[0]==188&&mip[1]==0&&mip[2]==0&&mip[3]==128,"weighted cutout mip");
 ck(std::abs(DW_P02SRGBToLinear(mip[0]/255.0)/(mip[3]/255.0)-1.0)<0.01,"no dark halo after unpremultiply");
 std::vector<uint8_t> partial={128,64,32,128};DW_P02PremultiplyCoverage(partial);
 ck(partial[3]==128 && std::abs(DW_P02SRGBToLinear(partial[0]/255.0)/(128.0/255.0)-DW_P02SRGBToLinear(128.0/255.0))<0.003,"partial alpha");
 double radiance[3]={4.0,2.0,0.25},out[3];DW_P02HDRToSDR(radiance,1.0,out);
 ck(out[0]<1.0&&out[0]>out[1]&&out[1]>out[2],"HDR above one compressed without clipping");
 ck(std::abs(DW_P02SRGBToLinear(out[0])/DW_P02SRGBToLinear(out[1])-2.0)<1e-9,"HDR hue ratio");
 double dark[3]={0.1,0.2,0.4};DW_P02HDRToSDR(dark,1.0,out);
 for(unsigned j=0;j<3;++j)ck(std::abs(DW_P02SRGBToLinear(out[j])-dark[j])<1e-9,"SDR below knee");
 double previous=0;for(unsigned i=0;i<1000;++i){double x=DW_P02HDRShoulder(i/10.0);ck(x>=previous&&x<1.0,"monotone bounded shoulder");previous=x;}
 // Validate the entire accepted scalar light response, including low
 // codes, colored channel gains, zero light, and the old floor.
 for(double base: {0.0,0.01,0.05,0.18,0.4,0.7,1.0})
 for(double light: {0.0,0.1,0.3,1.0,3.2,8.0})
 for(double spec: {0.0,0.04,0.4,2.0})
 for(double legacy: {0.0,0.35,0.65,1.0})
 for(double cavity: {0.75,1.0})
 for(double vis: {0.1,0.7,1.0}){
  double reference=base*legacy*vis+(1.0-legacy)*(std::max)(base*light*cavity+spec,base*0.15);
  double actual=DW_P02CalibratedRadiance(base,light,spec,cavity,vis,legacy);
  ck(std::abs(actual-DW_P02SRGBToLinear(reference))<1e-9,"accepted light response");
  ck(actual>=0&&std::isfinite(actual),"finite nonnegative energy");
 }
 ck(DW_P02CalibratedRadiance(0.4,3.2,0.0,1.0,1.0,0.65)>DW_P02CalibratedRadiance(0.4,0.5,0.0,1.0,1.0,0.65),"local light retained");
 ck(DW_P02CalibratedRadiance(0.4,3.2,0.1,1.0,1.0,0.65)>DW_P02CalibratedRadiance(0.4,3.2,0.0,1.0,1.0,0.65),"specular additive");
 double reconstructed=DW_P02LinearToSRGB(DW_P02SRGBToLinear(0.4))*0.5*0.8;
 ck(std::abs(reconstructed-0.16)<1e-9,"legacy lightmap multiplier not independently decoded");
 // Zero/partial/full opacity and multiple ordered passes, without
 // altering the independent material or reapplying the fog twice.
 double a[4]={0,0,0,1},fog[3]={0.35,0.4,0.5},mist[3]={0.6,0.4,0.25};
 DW_P02AtmosAccumulate(a,fog,0.0);
 ck(a[3]==1.0&&a[0]==0.0,"zero fog");
 DW_P02AtmosAccumulate(a,fog,0.25);
 DW_P02AtmosAccumulate(a,mist,0.6);
 for(unsigned j=0;j<3;++j){double base=0.2+0.1*j;
  double expected=(base*0.75+fog[j]*0.25)*0.4+mist[j]*0.6;
  ck(std::abs(DW_P02AtmosApply(base,a[j],a[3])-expected)<1e-9,"ordered fog composition");}
 DW_P02AtmosAccumulate(a,fog,1.0);
 ck(a[3]==0.0&&a[0]==fog[0],"opaque atmosphere");
 for(double code:{0.0,0.001,0.02,0.18,0.5,1.0,2.0})
 for(double exposure:{0.5,1.0,1.15,2.0})
  ck(std::abs(DW_P02ExactExposureRadiance(DW_P02SRGBToLinear(code),exposure)-DW_P02SRGBToLinear(code*exposure))<1e-6,"exact code exposure");
 // Test composition and exact exposure together, including HDR above one.
 for(double base:{0.0,0.02,0.18,0.7,1.0})
 for(double alpha:{0.0,0.25,0.75,1.0})
 for(double exposure:{0.5,1.0,1.15,2.0}){
  double atmos[4]={0,0,0,1};DW_P02AtmosAccumulate(atmos,fog,alpha);
  double code=DW_P02AtmosApply(base,atmos[0],atmos[3]);
  double light=DW_P02CalibratedRadiance(code,3.2,0.1,0.85,1.0,0.65);
  double exact=DW_P02ExactExposureRadiance(light,exposure);
  double ref=(code*0.65+0.35*(std::max)(code*3.2*0.85+0.1,code*0.15))*exposure;
  ck(std::isfinite(exact)&&std::abs(exact-DW_P02SRGBToLinear(ref))<1e-6,"combined atmosphere calibrated light exposure");
  double rgb[3]={exact,exact*0.5,exact*0.1},sdr[3];DW_P02HDRToSDR(rgb,1.0,sdr);
  ck(sdr[0]>=sdr[1]&&sdr[1]>=sdr[2]&&sdr[0]<=1.0,"combined SDR resolve bounded");
 }
 std::puts("P02B6E COLOR CONTRACT PASS: calibration, atmosphere, exact exposure, combined HDR output");
}
