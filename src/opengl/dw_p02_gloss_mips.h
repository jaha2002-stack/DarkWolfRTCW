#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
namespace DW_GlossMip {
// Existing legacy blend consumes stored RGB and destination alpha in code
// space; alpha is a gloss coefficient, not coverage. Never premultiply,
// threshold, or alter level zero. Only complete POT chains are supported.
inline bool valid(unsigned w,unsigned h,size_t bytes){
 return w&&h&&w<=2048&&h<=2048&&!(w&(w-1))&&!(h&(h-1))&&bytes==size_t(w)*h*4;
}
inline bool next(const std::vector<uint8_t>& in,unsigned w,unsigned h,std::vector<uint8_t>& out){
 if(!valid(w,h,in.size())||(w==1&&h==1))return false;
 const unsigned nw=w>1?w/2:1,nh=h>1?h/2:1,sx=w>1?2:1,sy=h>1?2:1,n=sx*sy;
 out.resize(size_t(nw)*nh*4);
 for(unsigned y=0;y<nh;++y)for(unsigned x=0;x<nw;++x)for(unsigned c=0;c<4;++c){
  unsigned sum=0;
  for(unsigned j=0;j<sy;++j)for(unsigned i=0;i<sx;++i)sum+=in[(size_t(y*sy+j)*w+x*sx+i)*4+c];
  out[(size_t(y)*nw+x)*4+c]=uint8_t((sum+n/2)/n);
 }
 return true;
}
constexpr bool enabled(unsigned mode,unsigned role){
 return (role==13&&(mode==5||mode==6||(mode>=8&&mode<=10)))||(role==14&&(mode==5||mode==7));
}
constexpr bool opaqueLegacy(unsigned mode){return mode==8||mode==9;}
constexpr bool opaqueLinear(unsigned mode){return mode==8||mode==10;}
constexpr bool opaqueBaseRole(unsigned semantic){return semantic==1||semantic==2||semantic==8;}
// Mode 11 retains the complete accepted mode 9; the extra sampler policy
// is independent of the existing gloss/opaque companion selection.
constexpr unsigned acceptedMipMode(unsigned mode){return mode==11?9u:mode;}
constexpr bool propCutoutMode(unsigned mode){return mode==11;}
constexpr unsigned baseSemantic(unsigned tag){return tag&~48u;}
constexpr bool opaqueTag(unsigned tag){return (tag&16u)!=0 && opaqueBaseRole(baseSemantic(tag));}
constexpr bool modelTag(unsigned tag){return (tag&32u)!=0 && opaqueTag(tag);}
constexpr bool highAlphaCutout(bool alphaTest,bool gequal,float reference){
 return alphaTest && gequal && reference>=0.49f && reference<=0.51f;
}
}
