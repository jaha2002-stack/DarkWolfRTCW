#pragma once
#include <cmath>
namespace DW_P03B2 {
inline bool lateProxy(bool depthWrite,bool alphaTest,bool blended,bool overlay){
    return !overlay && (alphaTest || (depthWrite && !blended));
}
inline float smokeLimit(float base,bool candidate,bool black){
    if(!candidate || !black || !std::isfinite(base) || base<=0.f) return base;
    return base<4096.f?4096.f:base;
}
inline float smokeFade(float distance,float base,float limit){
    if(limit<=base)return 1.f;
    const float begin=base>limit*.75f?base:limit*.75f;
    if(distance<=begin)return 1.f;
    if(distance>=limit)return 0.f;
    const float t=(distance-begin)/(limit-begin);
    return 1.f-t*t*(3.f-2.f*t);
}
}
