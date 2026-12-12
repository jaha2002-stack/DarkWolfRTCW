#pragma once
#include <cmath>
namespace DW_VisualDefects {
constexpr unsigned ViewModelBit = 64u;
// Low bits 0..1: geometry; 2..5: material; 6: first-person view model.
// Bit 7 remains reserved; bits 8..15 belong to fixed-function fog.
constexpr unsigned pack(unsigned geometry,unsigned material,bool viewModel){
    return (geometry & 3u) | ((material & 15u) << 2u) | (viewModel ? ViewModelBit : 0u);
}
constexpr unsigned material(unsigned packed){return (packed >> 2u) & 15u;}
constexpr bool viewModel(unsigned packed){return (packed & ViewModelBit)!=0u;}
constexpr bool cameraSpecular(bool classifiedMetal,bool firstPerson){return classifiedMetal && firstPerson;}
constexpr bool environmentSpecular(bool classifiedMetal,bool firstPerson){return classifiedMetal && !firstPerson;}
// Scalar contract mirrors the stationary auxiliary lobe in HLSL.
inline float environmentWeight(float NoV,float reflectedAxis){
    NoV=NoV<0?0:NoV>1?1:NoV;
    float a=std::fabs(reflectedAxis); a=a>1?1:a;
    const float band=std::pow(a,8.0f), grazing=std::pow(1.0f-NoV,3.0f);
    return (0.18f+0.82f*(band>grazing?band:grazing))*(0.35f+0.65f*(1.0f-NoV));
}
inline float environmentChannel(float base,float light,float intensity,float cameraScale,float strength,float angular){
    base=base<0?0:base>1?1:base;
    return (0.16f*0.35f+base*0.65f)*light*(intensity*0.40f*cameraScale*strength*angular);
}
inline float environmentPeakScale(float peak){return peak>0.85f?0.85f/peak:1.0f;}
}
