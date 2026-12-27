#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

// Temporal scheduling metadata only. No previously shaded pixel or visibility
// result is allowed to replace a current receiver or transient.
namespace DW_Temporal {
using ID=std::uint64_t;
inline std::atomic<ID>& queueSample(){static std::atomic<ID> v{0};return v;}
inline std::atomic<unsigned>& device(){static std::atomic<unsigned> v{1};return v;}
inline void submit(unsigned frame,double ms){
    if(std::isfinite(ms) && ms>0 && ms<1000)
        queueSample().store((ID(frame)<<32)|unsigned(ms*1000+.5),std::memory_order_relaxed);
}
struct Budget {
    ID last=0;
    double mean=0;
    unsigned level=0,age=0,pressure=0,relief=0,stale=0;
    // Measured queue span includes scheduling/idle time. It is a pressure
    // signal, not pure GPU work and is never added to CPU or DXR timings.
    bool update(ID sample){
        if(!sample || sample==last){++stale;return false;}
        last=sample;stale=0;
        double ms=double(unsigned(sample))/1000.;
        mean=mean>0?mean+(ms-mean)/16.:ms;
        ++age;
        constexpr double budget=1000./75.;
        pressure=mean>budget*(level==0?.90:.99)?pressure+1:0;
        relief=mean<budget*(level==2?.94:.85)?relief+1:0;
        if(age<60)return false;
        if(level<2 && pressure>=12)++level;
        else if(level && relief>=45)--level;
        else return false;
        age=pressure=relief=0;
        return true;
    }
    unsigned stride()const{return level==0?45:level==1?75:120;}
};
struct View {
    ID epoch; int time,w,h,mode,teleport; float x,y;
    unsigned deviceId;
};
inline bool cut(const View& a,const View& b){
    return !a.epoch || a.epoch!=b.epoch || b.time<a.time || std::int64_t(b.time)-a.time>250 ||
        a.w!=b.w || a.h!=b.h || a.mode!=b.mode || a.teleport!=b.teleport ||
        a.x!=b.x || a.y!=b.y || a.deviceId!=b.deviceId;
}
struct Key {ID generation,physical,transform;};
struct Entry {Key key;ID seen,era;unsigned hold;bool high;};
struct History {
    // Stationary owners and event lanes have disjoint namespaces.
    Entry lanes[2048+4864]{};
    ID serial=0,era=0;
    View view{};
    Budget budget{};
    unsigned reused=0,fresh=0,invalid=0,urgent=0,swaps=0,high=0,bad=0,leader=0;
    float priority=-1;
    bool reset=false,changed=false;
    void begin(View next,ID sample){
        reset=cut(view,next);
        if(reset){++era;budget=Budget{};budget.last=sample;}
        view=next;++serial;
        changed=budget.update(sample);
        reused=fresh=invalid=urgent=swaps=high=bad=0;
        leader=0;priority=-1;
    }
    void visit(unsigned lane,Key k,float score,bool transient){
        if(lane>=2048+4864 || !std::isfinite(score) || score<0){++bad;return;}
        auto& e=lanes[lane];
        if(e.seen==serial){++bad;return;}
        bool same=e.era==era && e.seen+1==serial && e.key.generation==k.generation;
        bool valid=same && e.key.physical==k.physical && e.key.transform==k.transform;
        if(!same)++fresh;else if(!valid)++invalid;else ++reused;
        bool immediate=transient || !valid;
        if(transient)++urgent;
        // Hysteresis affects optional warm queries only. Physical state is
        // consumed immediately even when the scheduling tier is held.
        const float enter=.10f+.04f*budget.level;
        bool above=score>=enter;
        if(immediate){e.high=transient || above;e.hold=30;}
        else if(e.hold)--e.hold;
        else if(e.high?score<.65f*enter:above){e.high=!e.high;e.hold=30;++swaps;}
        e.era=era;e.key=k;e.seen=serial;high+=e.high;
        float rank=score*(e.high?1.15f:1.f)+(transient?2.f:0.f)+(!valid?.25f:0.f);
        if(rank>priority || (rank==priority && lane+1<leader)){priority=rank;leader=lane+1;}
    }
};
inline float importance(const float* p,float radius,const float* rgb,const float* eye,const float* axis,float cost){
    float d2=0,z=0;
    for(int j=0;j<3;++j){float d=p[j]-eye[j];d2+=d*d;z+=d*axis[j];}
    float rr=radius*radius;
    float coverage=rr/(rr+d2+.001f);
    float gap=std::sqrt(d2)-radius;
    float proximity=gap<=0?1.f:radius/(radius+gap+.001f);
    float facing=z+radius>0?1.f:.5f;
    float power=.2126f*rgb[0]+.7152f*rgb[1]+.0722f*rgb[2];
    return power*(.5f*coverage+.5f*proximity)*facing/cost;
}
inline History& history(){static History h{};return h;}
// Upload only a contiguous prefix. The persistent suffix is safe because
// BeginCmd has waited for the previous dispatch and no other path writes it.
template<class T> unsigned prefix(const T* now,const T* prior,unsigned count,unsigned valid,unsigned minimum){
    if(count>valid)return count;
    unsigned end=count;
    while(end>minimum){
        const unsigned n=end-minimum>32?32:end-minimum;
        if(std::memcmp(now+end-n,prior+end-n,n*sizeof(T)))break;
        end-=n;
    }
    return end;
}
struct Schedule {
    ID era=0;unsigned remaining=0;
    bool due(ID current,unsigned stride){
        if(era!=current){era=current;remaining=0;}
        if(remaining){--remaining;return false;}
        remaining=stride-1;return true;
    }
};
}

#include "dw_ula03.h"
namespace DW_Temporal {
// Cache membership only. Hits never replace radiance, occlusion or event state.
struct Membership {
    using Sphere=DW_Spatial::Sphere;
    using Word=DW_Spatial::Word;
    Sphere world[2048]{},scene[256]{};
    Word bits[64]{};
    unsigned hints[2048]{},wc=0,sc=0,missing=0;
    ID era=0;
    bool valid=false,hit=false;
    unsigned fast=0,scans=0,errors=0;
    unsigned resolve(const DW_Spatial::Snapshot& s,const Sphere* active,unsigned n,
                     ID current,unsigned pressure,bool verify,Word (&out)[64]){
        fast=scans=errors=0;
        const bool warm=valid && current==era;
        hit=warm && wc==s.count && sc==n &&
            !std::memcmp(world,s.lights,wc*sizeof(Sphere)) &&
            (!n || !std::memcmp(scene,active,n*sizeof(Sphere)));
        if(!hit){
            std::memset(bits,0,sizeof(bits));
            missing=0;
            for(unsigned i=0;i<s.count;++i){
                const auto& light=s.lights[i];
                // A hint can only prove a positive via the current coordinates.
                if(pressure && warm && i<wc && hints[i]<n &&
                   DW_Spatial::submitted(light,active+hints[i],1)){++fast;continue;}
                ++scans;
                unsigned j=0;
                while(j<n && !DW_Spatial::submitted(light,active+j,1))++j;
                hints[i]=j;
                if(j==n){bits[i/32]|=1u<<(i%32);++missing;}
            }
            wc=s.count;sc=n;era=current;
            std::memcpy(world,s.lights,wc*sizeof(Sphere));
            if(n)std::memcpy(scene,active,n*sizeof(Sphere));
            valid=true;
        }
        std::memcpy(out,bits,sizeof(bits));
        if(verify){
            Word reference[64]{};
            unsigned count=0;
            for(unsigned i=0;i<s.count;++i)
                if(!DW_Spatial::submitted(s.lights[i],active,n)){
                    reference[i/32]|=1u<<(i%32);++count;
                }
            if(count!=missing || std::memcmp(reference,out,sizeof(bits))){
                ++errors;valid=false;
                std::memcpy(out,reference,sizeof(bits));return count;
            }
        }
        return missing;
    }
};
}
