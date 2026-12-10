#include "../src/opengl/dw_p02b_color_contract.h"
#include <cstdlib>
#include <cstdio>
static void ck(bool x,const char* msg){if(!x){std::fprintf(stderr,"FAIL %s\n",msg);std::exit(1);}}
int main(){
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
 double raw[3]={0.5,0.25,0.125},same[3],ref[3]={0.72,0.22,0.08},out[3];
 for(unsigned j=0;j<3;++j)same[j]=DW_P02SRGBToLinear(raw[j]);
 ck(DW_P02AnchoredDiffuse(ref,same,raw,out),"matched material eligible");
 for(unsigned j=0;j<3;++j)ck(std::abs(out[j]-ref[j])<1e-9,"identity retains colored illumination");
 double changed[3]={same[0]*1.1,same[1]*1.1,same[2]*1.1};
 ck(DW_P02AnchoredDiffuse(ref,changed,raw,out),"valid substitution");
 for(unsigned j=0;j<3;++j)ck(std::abs(DW_P02SRGBToLinear(out[j])-DW_P02SRGBToLinear(ref[j])*1.1)<1e-9,"linear relative energy");
 double black[3]={0,0.25,0.125};
 ck(!DW_P02AnchoredDiffuse(ref,same,black,out)&&out[0]==ref[0]&&out[1]==ref[1],"weak denominator fallback");
 changed[0]=same[0]*3;
 ck(!DW_P02AnchoredDiffuse(ref,changed,raw,out)&&out[0]==ref[0],"large ratio fallback");
 std::puts("P02B6 COLOR CONTRACT PASS: transfer, role, mip, cutout, FP16 and anchored diffuse");
}
