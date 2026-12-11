#pragma once
#include <cmath>
namespace DW_Fog {
struct State {
    bool enabled=false;
    bool finalComposition=false;
    unsigned mode=0;
    float density=0, start=0, end=0;
    float color[4]={};
    float eyeZ[4]={};
};
inline void captureEyeZ(State& s,const float* m){
    s.eyeZ[0]=m[2];s.eyeZ[1]=m[6];s.eyeZ[2]=m[10];s.eyeZ[3]=m[14];
}
inline bool equal(const State& a,const State& b){
    if(a.enabled!=b.enabled)return false;
    if(!a.enabled)return true;
    if(a.finalComposition!=b.finalComposition||a.mode!=b.mode||a.density!=b.density||a.start!=b.start||a.end!=b.end)return false;
    for(int i=0;i<4;++i)if(a.color[i]!=b.color[i]||a.eyeZ[i]!=b.eyeZ[i])return false;
    return true;
}
inline float eyeDepth(const State& s,float x,float y,float z){
    return std::fabs(s.eyeZ[0]*x+s.eyeZ[1]*y+s.eyeZ[2]*z+s.eyeZ[3]);
}
// Only world distance fog that clears the background belongs in final HDR composition.
inline bool useFinalComposition(bool worldServerFog,bool linear,bool clearBackground){
    return worldServerFog && linear && clearBackground;
}
inline unsigned pack(unsigned flags,float t){
    t=t<0?0:t>1?1:t;return (flags&255u)|(unsigned(std::floor((1-t)*255+0.5f))<<8u);
}
inline float compose(float lit,float fogColor,float t){return lit*t+fogColor*(1-t);}
inline float factor(const State& s,float d){
    if(!s.enabled)return 1;
    d=std::fabs(d);
    float f=1;
    if(s.mode==0){float den=s.end-s.start;f=(s.end-d)/(den>0.00001f?den:0.00001f);}
    else if(s.mode==1)f=std::exp(-s.density*d);
    else {float x=s.density*d;f=std::exp(-x*x);}
    return f<0?0:f>1?1:f;
}
}
