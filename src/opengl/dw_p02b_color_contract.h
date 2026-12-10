#ifndef DW_P02B_COLOR_CONTRACT_H
#define DW_P02B_COLOR_CONTRACT_H
#include <cmath>
#include <cstdint>
#include <vector>
#include <cstddef>
#include <algorithm>
// Metadata describes legacy upload, not a declaration that the artist used sRGB.
enum DW_P02ColorRole { DW_P02Unknown=0, DW_P02ColorCandidate=1, DW_P02Lightmap=2, DW_P02DataCandidate=3, DW_P02Generated=4 };
enum DW_P02UploadFlags { DW_P02Resized=1, DW_P02GammaChanged=2, DW_P02LegacyMips=4 };
inline double DW_P02SRGBToLinear(double x) {return x<=0.04045?x/12.92:std::pow((x+0.055)/1.055,2.4);}
inline double DW_P02LinearToSRGB(double x) {return x<=0.0031308?x*12.92:1.055*std::pow(x,1.0/2.4)-0.055;}
// Normalize for classification only, not cache identity.
inline char DW_P02PathChar(char c){return c=='\\'?'/':c>='A'&&c<='Z'?char(c-'A'+'a'):c;}
inline bool DW_P02PathPrefix(const char* path,const char* prefix){
 if(!path||!prefix)return false;
 while(*prefix){if(!*path||DW_P02PathChar(*path++)!=DW_P02PathChar(*prefix++))return false;}return true;
}
inline bool DW_P02SourceEligible(unsigned role,unsigned flags) {return role==DW_P02ColorCandidate && !(flags&(DW_P02Resized|DW_P02GammaChanged));}
inline uint8_t DW_P02LinearPreview(uint8_t x) {return (uint8_t)std::floor(DW_P02SRGBToLinear(x/255.0)*255.0+0.5);}
// Input is untransformed color code values under an explicit sRGB assumption.
// Decode RGB before averaging; alpha remains linear. Only POT reduction.
inline bool DW_P02LinearMip(const std::vector<uint8_t>& src,unsigned w,unsigned h,std::vector<uint8_t>& dst){
 if(!w||!h||(w&(w-1))||(h&(h-1))||src.size()!=size_t(w)*h*4||(w==1&&h==1))return false;
 const unsigned nw=(std::max)(1u,w/2),nh=(std::max)(1u,h/2),nx=w>1?2:1,ny=h>1?2:1,n=nx*ny;
 static const auto decode=[](){std::vector<double> a(256);for(unsigned i=0;i<256;++i)a[i]=DW_P02SRGBToLinear(i/255.0);return a;}();
 static const auto threshold=[](){std::vector<double> a(255);for(unsigned i=0;i<255;++i)a[i]=DW_P02SRGBToLinear((i+0.5)/255.0);return a;}();
 dst.resize(size_t(nw)*nh*4);
 for(unsigned y=0;y<nh;++y)for(unsigned x=0;x<nw;++x){
  double rgb[3]={};unsigned alpha=0;
  for(unsigned j=0;j<ny;++j)for(unsigned i=0;i<nx;++i){const auto* q=src.data()+4*(size_t(y*ny+j)*w+x*nx+i);for(unsigned k=0;k<3;++k)rgb[k]+=decode[q[k]];alpha+=q[3];}
  auto* q=dst.data()+4*(size_t(y)*nw+x);for(unsigned k=0;k<3;++k)q[k]=(uint8_t)(std::upper_bound(threshold.begin(),threshold.end(),rgb[k]/n)-threshold.begin());q[3]=(uint8_t)((alpha+n/2)/n);
 }
 return true;
}
// Coverage-premultiplied RGB encoded to sRGB. Alpha is untouched. Hardware
// SRGB sampling decodes RGB before interpolation, alpha stays linear.
inline void DW_P02PremultiplyCoverage(std::vector<uint8_t>& data){
 static const auto lut=[](){std::vector<uint8_t> a(256*256);
  for(unsigned alpha=0;alpha<256;++alpha)for(unsigned rgb=0;rgb<256;++rgb)
   a[alpha*256+rgb]=(uint8_t)std::floor(DW_P02LinearToSRGB(DW_P02SRGBToLinear(rgb/255.0)*alpha/255.0)*255.0+0.5);
  return a;}();
 for(size_t i=0;i+3<data.size();i+=4)if(data[i+3]!=255)for(unsigned k=0;k<3;++k)data[i+k]=lut[data[i+3]*256+data[i+k]];
}
// P02B.6D: linear lighting and hue-preserving SDR transfer reference.
inline double DW_P02HDRShoulder(double peak){return peak<=0.95?peak:0.95+0.05*(peak-0.95)/(peak-0.90);}
inline void DW_P02HDRToSDR(const double radiance[3],double exposure,double out[3]){
 double c[3];for(unsigned k=0;k<3;++k)c[k]=(std::max)(0.0,radiance[k])*std::pow((std::max)(exposure,0.001),2.4);
 const double p=(std::max)(c[0],(std::max)(c[1],c[2]));
 const double scale=p>0.95?DW_P02HDRShoulder(p)/p:1.0;
 for(unsigned k=0;k<3;++k)out[k]=DW_P02LinearToSRGB(c[k]*scale);
}
// CPU oracle mirrors the shader. The inputs are legacy artistic gains and
// the reconstructed independent-material modulation product. No photometric claim.
inline double DW_P02CalibratedRadiance(double base,double light,double spec,double cavity,double visibility,double legacy){
 double rt=1.0-legacy,b=base*legacy*visibility,l=base*(std::max)(0.0,light)*rt*cavity,s=(std::max)(0.0,spec)*rt;
 double baked=DW_P02SRGBToLinear(b),diffuse=(std::max)(0.0,DW_P02SRGBToLinear(b+l)-baked);
 double specular=(std::max)(0.0,DW_P02SRGBToLinear(b+l+s)-DW_P02SRGBToLinear(b+l));
 return (std::max)(baked+diffuse+specular,DW_P02SRGBToLinear(b+base*rt*0.15));
}
// Affine source-alpha composition in the calibrated legacy domain.
inline void DW_P02AtmosAccumulate(double rgba[4],const double color[3],double alpha){
 for(unsigned j=0;j<3;++j)rgba[j]=color[j]*alpha+rgba[j]*(1.0-alpha);
 rgba[3]*=1.0-alpha;
}
inline double DW_P02AtmosApply(double base,double overlay,double transmittance){return base*transmittance+overlay;}
inline double DW_P02ExactExposureRadiance(double calibratedRadiance,double exposure){
 return DW_P02SRGBToLinear(DW_P02LinearToSRGB(calibratedRadiance)*exposure);
}
inline float DW_P02Half(uint16_t x){
 const int exponent=(x>>10)&31;const unsigned fraction=x&1023;
 if(exponent==31)return fraction?NAN:((x&0x8000)?-INFINITY:INFINITY);
 const float v=exponent?std::ldexp(float(1024+fraction),exponent-25):std::ldexp(float(fraction),-24);
 return (x&0x8000)?-v:v;
}
inline uint64_t DW_P02Hash(const uint8_t* data,size_t n,uint64_t hash=14695981039346656037ull){for(size_t i=0;i<n;++i){hash^=data[i];hash*=1099511628211ull;}return hash;}
#endif
