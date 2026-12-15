#pragma once
#include <cmath>
// Engine/CGame adapter only: no network or save-format change.
// Tagged overdraw is intercepted by the local engine before reaching renderer.
namespace DW_StaticLight {
constexpr int Tag=0x40000000, Capacity=256;
constexpr int encode(int id){return Tag|id;}
constexpr bool tagged(int value){return (unsigned(value)&0xffff0000u)==unsigned(Tag);}
constexpr int id(int value){return value&0xffff;}
struct Record { int entity; float origin[3], radius, color[3]; };
constexpr bool canUse(int count){return count>0 && count<=Capacity;}
constexpr bool fitsUpload(int stationary,int other){return stationary>=0 && other>=0 && other<=Capacity && stationary<=Capacity-other;}
inline double dot(const float* a,const float* b){return double(a[0])*b[0]+double(a[1])*b[1]+double(a[2])*b[2];}
struct ReceiverFrustum {
    float origin[3], axis[3][3];
    double sx,cx,sy,cy;
    bool valid=false;
    bool init(const float* eye,const float axes[3][3],float fovX,float fovY){
        valid=false;
        if(!std::isfinite(fovX)||!std::isfinite(fovY)||fovX<=1||fovY<=1||fovX>=179||fovY>=179)return false;
        for(int k=0;k<3;++k){
            if(!std::isfinite(eye[k]))return false;
            origin[k]=eye[k];
            for(int j=0;j<3;++j){
                if(!std::isfinite(axes[k][j]))return false;
                axis[k][j]=axes[k][j];
            }
        }
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)
            if(std::abs(dot(axis[i],axis[j])-(i==j?1.0:0.0))>0.0001)return false;
        constexpr double toHalfRadians=3.14159265358979323846/360.0;
        sx=std::sin(fovX*toHalfRadians);cx=std::cos(fovX*toHalfRadians);
        sy=std::sin(fovY*toHalfRadians);cy=std::cos(fovY*toHalfRadians);
        valid=true;return true;
    }
    // No far-plane cutoff, no origin/PVS culling, no distance top-N.
    // Keep the complete sphere of shader influence plus receiver guard.
    bool keep(const Record& l,float scale,float guard)const{
        if(!valid||!std::isfinite(scale)||!std::isfinite(guard)||guard<0||
           !std::isfinite(l.radius)||l.radius<=0)return true;
        // Match glRaytracingLightingSetEffects and HLSL radius clamps.
        const double s=scale<0.05f?0.05f:(scale>8.0f?8.0f:scale);
        const double raw=double(l.radius)*s;
        const double radius=(raw<0.01?0.01:raw)+guard;
        double v[3];double lengthSq=0;
        for(int k=0;k<3;++k){v[k]=double(l.origin[k])-origin[k];if(!std::isfinite(v[k]))return true;lengthSq+=v[k]*v[k];}
        double p[3]={};
        for(int i=0;i<3;++i)for(int k=0;k<3;++k)p[i]+=v[k]*axis[i][k];
        // Numerical safety for approximate unit axes and float GPU positions.
        const double r=radius+1.0+0.001*std::sqrt(lengthSq);
        return !(p[0]<-r || p[0]*sx-std::abs(p[1])*cx < -r ||
                            p[0]*sy-std::abs(p[2])*cy < -r);
    }
};
}
