#ifndef DW_P02B_COLOR_CONTRACT_H
#define DW_P02B_COLOR_CONTRACT_H
#include <cmath>
#include <cstdint>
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
#endif
