#pragma once
#include <cmath>
namespace DW_P03 {
inline bool worldOwns(int index,int first,int count) {
    return index>=first && count>0 && index-first<count;
}
inline bool identityInstance(bool candidate,bool world) { return !candidate || world; }
inline void transform(const float* matrix,float* out) {
    for(int r=0;r<3;++r) for(int c=0;c<4;++c) out[r*4+c]=matrix[c*4+r];
}
inline bool validTransform(const float* m) {
    for(int i=0;i<12;++i) if(!std::isfinite(m[i])) return false;
    const double det=double(m[0])*(double(m[5])*m[10]-double(m[6])*m[9])
                    -double(m[1])*(double(m[4])*m[10]-double(m[6])*m[8])
                    +double(m[2])*(double(m[4])*m[9]-double(m[5])*m[8]);
    return std::isfinite(det) && std::abs(det)>1e-12;
}
inline bool retainSlot(unsigned ordinal,unsigned submitted) { return ordinal<submitted; }
}
