#pragma once
#include <cmath>
#include "../renderer/dw_p04f.h"
#include <cstring>
namespace DW_P04A {
constexpr unsigned count=32*18;
struct Pixel {
    float pos[4],normal[4],velocity[4],color[4],base[4],baked[4],atmos[4],screen[4];
};
static_assert(sizeof(Pixel)==128,"G-buffer probe ABI");
struct ViewRect {
    float x=0,y=0,w=0,h=0;
    bool valid(unsigned width,unsigned height)const{
        return x>=0 && y>=0 && w>0 && h>0 && x+w<=width && y+h<=height;
    }
};
struct Metrics {
    DW_P04F::Audit channels{};
    unsigned short hits[2048]{},noSource[2048]{},noResponse[2048]{};
    unsigned outside=0,rockToGrass=0;
    unsigned identified=0,missing=0,mismatch=0,unknown=0,refined=0,unique=0;
    unsigned semanticCounts[16]{},seen[64]{};
    unsigned fraction=0,outOfRange=0;
    unsigned foreground=0,invalid=0,range=0,flagError=0,weapon=0,zeroNormal=0,nonUnit=0;
    unsigned packed[16]{},validBase=0,hdr=0,fog=0,moving=0,depthMotion=0;
    unsigned projected=0,xyBad=0,mirrorBetter=0,zBad=0,quiet=0,quietZ=0;
    double motionPixels=0,depthAbs=0;
    static bool finite4(const float* a){
        for(int i=0;i<4;++i)if(!std::isfinite(a[i]))return false;
        return true;
    }
    void add(const Pixel& v,const float* m,unsigned width,unsigned height,const unsigned char* expected=nullptr,const ViewRect* rect=nullptr,const unsigned* descriptors=nullptr){
        if(!finite4(v.screen)){++invalid;return;}
        if(rect && (v.screen[0]<rect->x || v.screen[1]<rect->y ||
                    v.screen[0]>=rect->x+rect->w || v.screen[1]>=rect->y+rect->h)){
            ++outside;return;
        }
        const double z=v.screen[2];
        if(z<0 || z>1){++range;return;}
        if(z==0 || z==1)return;
        ++foreground;
        if(!finite4(v.pos)||!finite4(v.normal)||!finite4(v.velocity)||!finite4(v.color)||
           !finite4(v.base)||!finite4(v.baked)||!finite4(v.atmos)){++invalid;return;}
        float flags=v.pos[3];
        unsigned raw=0;static_assert(sizeof(raw)==sizeof(flags),"binary32 required");
        std::memcpy(&raw,&flags,sizeof(raw));
        unsigned payload=raw-0x90000000u;
        if(payload<0x40000000u){
            unsigned slot=payload>>19u,c=(payload>>15)&15u;
            unsigned mask=1u<<(slot&31u);
            if(!(seen[slot/32]&mask)){seen[slot/32]|=mask;++unique;}
            ++identified;++semanticCounts[c];unknown+=c==1;
            mismatch+=!c || (expected && expected[slot]!=c);
            unsigned optical=(payload>>10)&15u;
            ++hits[slot];rockToGrass+=optical==2 && c==10;
            refined+=optical==1 && c>1;
            flags=float(((payload>>8)&127u)|((payload&255u)<<8));
            if(descriptors){
                const unsigned x=channels.noBase,y=channels.noBake;
                channels.add(descriptors[slot],c,unsigned(flags),v.base,v.baked,v.normal,v.atmos);
                if(x!=channels.noBase)++noSource[slot];
                if(y!=channels.noBake)++noResponse[slot];
            }
        }else ++missing;
        if(flags<0 || flags>65535){++flagError;++outOfRange;return;}
        if(flags!=std::floor(flags)){++flagError;++fraction;return;}
        unsigned f=unsigned(flags);
        ++packed[(f>>2)&15];fog+=(f>>8)!=0;validBase+=v.base[3]>.5f;
        const auto* n=v.normal;
        double n2=double(n[0])*n[0]+double(n[1])*n[1]+double(n[2])*n[2];
        zeroNormal+=n2<1e-8;nonUnit+=n2<.81 || n2>1.21;
        bool high=false;
        for(int i=0;i<3;++i)high|=v.base[i]>1 || v.baked[i]>1;
        hdr+=high;
        if(f&64u){++weapon;return;} // independent weapon FOV/depth range
        double dx=double(v.velocity[0])*width,dy=double(v.velocity[1])*height;
        double speed=std::sqrt(dx*dx+dy*dy);
        motionPixels+=speed;moving+=speed>.5;
        depthMotion+=std::fabs(v.velocity[2])>.0001;
        if(speed<.05){++quiet;quietZ+=std::fabs(v.velocity[2])>.0001;}
        double c[4]{};
        for(int r=0;r<4;++r)c[r]=double(m[r])*v.pos[0]+double(m[r+4])*v.pos[1]+double(m[r+8])*v.pos[2]+m[r+12];
        if(!(c[3]>1e-6) || !std::isfinite(c[3]))return;
        ++projected;
        const double x=(rect?rect->x:0)+(.5+.5*c[0]/c[3])*(rect?rect->w:width);
        const double y=(rect?rect->y:0)+(.5-.5*c[1]/c[3])*(rect?rect->h:height);
        const double ex=std::fabs(x-v.screen[0]),ey=std::fabs(y-v.screen[1]);
        xyBad+=ex>1.5 || ey>1.5;
        mirrorBetter+=ex>1.5 && std::fabs((rect?2*rect->x+rect->w:width)-x-v.screen[0])<1.5 && ey<=1.5;
        const double dz=std::fabs(.5+.5*c[2]/c[3]-z);
        zBad+=dz>.0002;depthAbs+=dz;
    }
};
}
