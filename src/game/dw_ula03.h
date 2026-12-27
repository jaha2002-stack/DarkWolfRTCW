#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>

// Separable conservative world-space grid. One bit per slot, no per-cell list cap.
// The two outer slabs on each axis cover the infinite tails. No PVS dependency.
namespace DW_Spatial {
using Word=std::uint32_t;
struct Runtime {int registry,cluster;bool hdr;};
// A normal SP launch has no diagnostic environment or F-key configuration.
inline Runtime runtime(bool telemetry,bool supported,int requested,int spatial,bool hdr){
    if(!supported)return {0,0,false};
    if(!telemetry)return {2,1,true};
    return {requested,requested==2?spatial:0,requested==2 && spatial==1 && hdr};
}
inline int& mode(){static int value=0;return value;}
template<int N,int S,int Width> struct Grid {
    static_assert(N%32==0 && S%2==0,"word and origin alignment");
    static constexpr int words=N/32;
    struct Mask {
        Word bits[words];
        bool has(int i)const{return (bits[i/32]&(Word(1)<<(i%32)))!=0;}
    };
    Mask axis[3][S]{};
    struct Bounds {int lo[3],hi[3];};
    Bounds bounds[N]{};
    int count=0,dirty=0;
    static int cell(double p){
        double t=std::floor(p/Width)+S/2;
        return t<=0?0:t>=S-1?S-1:int(t);
    }
    void mark(int i,const Bounds& b,bool insert){
        const Word bit=Word(1)<<(i%32);
        for(int a=0;a<3;++a)for(int j=b.lo[a];j<=b.hi[a];++j){
            auto& w=axis[a][j].bits[i/32];
            if(insert)w|=bit;else w&=~bit;
        }
    }
    // Call in dense snapshot order, then finish. A slot permutation changes
    // its bounds, never its canonical identity in the immutable source array.
    void set(int i,const float* p,float r,bool global=false){
        Bounds b{};
        global=global || !(r>0) || !std::isfinite(r) || r>=Width*S;
        // Expand broad phase only. Final attenuation still uses exact GPU radius.
        const double guard=double(r)*1.00001+0.125;
        for(int a=0;a<3;++a){
            bool all=global || !std::isfinite(p[a]) || std::abs(p[a])>1e7f;
            b.lo[a]=all?0:cell(double(p[a])-guard);
            b.hi[a]=all?S-1:cell(double(p[a])+guard);
        }
        if(i<count){
            if(!std::memcmp(&bounds[i],&b,sizeof(b)))return;
            mark(i,bounds[i],false);
        }
        bounds[i]=b;mark(i,b,true);++dirty;
    }
    void finish(int n){
        for(int i=n;i<count;++i){mark(i,bounds[i],false);++dirty;}
        count=n;
    }
    Mask point(const float* p)const{
        Mask m{};
        if(!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])){
            for(auto& w:m.bits)w=~Word(0);
            return m;
        }
        const auto& x=axis[0][cell(p[0])];const auto& y=axis[1][cell(p[1])];const auto& z=axis[2][cell(p[2])];
        for(int k=0;k<words;++k)m.bits[k]=x.bits[k]&y.bits[k]&z.bits[k];
        return m;
    }
};
using World=Grid<2048,128,128>;
using Events=Grid<4864,128,128>;
using Scene=Grid<256,32,128>;
}

namespace DW_Spatial {
struct Sphere {float xyz[3],radius;};
struct Snapshot {Sphere lights[2048];float rgb[2048][3]; unsigned count;};
inline Snapshot& snapshot(){static Snapshot s{};return s;}
// Match against actual submitted centres, excluding camera fill. Rebuild for every view.
inline bool submitted(const Sphere& l,const Sphere* scene,unsigned count){
    for(unsigned j=0;j<count;++j){
        float d=0;
        for(int k=0;k<3;++k){float x=l.xyz[k]-scene[j].xyz[k];d+=x*x;}
        if(d<=.0625f)return true;
    }
    return false;
}
// Conservative before final scene selection. Oversubscription can remove a match.
inline bool needsVisibility(const Snapshot& s,const Sphere* scene,unsigned count,unsigned limit){
    if(!s.count || !limit)return false;
    if(count>limit || s.count>count)return true;
    for(unsigned i=0;i<s.count;++i)if(!submitted(s.lights[i],scene,count))return true;
    return false;
}
struct Pages {
    Scene page[8];
    void build(const Snapshot& s,float scale){
        for(unsigned i=0;i<s.count;++i){
            const auto& l=s.lights[i];
            float r=l.radius*scale;
            page[i/256].set(i%256,l.xyz,r>.01f?r:.01f);
        }
        for(unsigned j=0;j<8;++j){
            unsigned n=s.count>j*256?s.count-j*256:0;
            page[j].finish(n>256?256:n);
        }
    }
};
struct Result {float rgb[3];unsigned tag;};
// Each pass owns its result. Fast also writes coverage and routing metadata.
struct Pair {Result fast,full;unsigned inside,tail,miss,absent;
    unsigned stamp,route;float baseDelta,displayDelta;
    Result reference,world;
    unsigned routed,visible,blocked,firstVisible;
    unsigned selected,traceState,applied,stampD;
};
inline bool& recover(){static bool on=false;return on;}
static_assert(sizeof(Pair)==128 && sizeof(Sphere)==16,"ULA03A readback layout");
struct Summary {
    unsigned compared=0,invalid=0,missing=0,mismatch=0,inside=0,tail=0,miss=0,absent=0;
    unsigned evaluated=0,stale=0,routed=0,visible=0,blocked=0,wrong=0,changed=0,controls=0,drift=0,major=0;
    unsigned pickErrors=0,traced=0,partial=0,bypass=0,applied=0,selected=0,zero=0,adjusted=0;
    unsigned reasons[9]{},disagree=0,guarded=0,refSkipped=0,spent=0,clearChanged=0,blockedChanged=0;
    float displayShift=0;
    void compareWorld(const Pair& p,unsigned ticket){
        if(p.reference.tag!=p.world.tag || (p.world.tag!=ticket && p.world.tag!=(ticket|1u))){++stale;return;}
        if(p.world.tag==ticket)return;
        float delta=0;
        for(int k=0;k<3;++k){
            float a=p.reference.rgb[k],b=p.world.rgb[k];
            if(!std::isfinite(a)||!std::isfinite(b)){++stale;return;}
            float d=255.f*std::abs(a-b);if(d>delta)delta=d;
        }
        ++evaluated;
        if(p.routed!=(p.absent&65535u)||p.visible+(p.blocked&65535u)+(p.blocked>>16)>p.routed)++wrong;
        routed+=p.routed;visible+=p.visible;
        blocked+=p.blocked&65535u;partial+=p.blocked>>16;
        if(p.stampD!=ticket || p.selected!=(p.firstVisible&65535u) || p.traceState>8 || p.applied>1)++pickErrors;
        selected+=p.selected!=0;traced+=p.traceState==1||p.traceState==2;
        if(p.traceState<=8)++reasons[p.traceState];
        const bool hit=p.traceState==1 || p.traceState==2;
        if(hit && (p.firstVisible>>16)!=p.traceState)++disagree;
        if((p.applied && !hit) || (!p.selected && p.traceState) || (p.selected && !p.traceState))++pickErrors;
        if(delta>.01f && !p.applied)++guarded;
        if(delta>.01f && p.traceState==2)++blockedChanged;
        if(delta>.01f && p.traceState==1)++clearChanged;
        spent+=p.visible+(p.blocked&65535u)+(p.blocked>>16);
        if(p.routed>=p.visible+(p.blocked&65535u)+(p.blocked>>16))
            refSkipped+=p.routed-p.visible-(p.blocked&65535u)-(p.blocked>>16);
        bypass+=p.traceState>=3;zero+=p.traceState==2;applied+=p.applied;
        adjusted+=delta>.01f;
        if(!p.routed){++controls;drift+=delta>.01f;}
        else {changed+=delta>1.5f;major+=delta>5.f;if(delta>displayShift)displayShift=delta;}
    }
    unsigned routes[12]{},receivers=0,staleDense=0,baseRejected=0;
    float peak=0,basePeak=0,displayPeak=0;
    void add(const Pair& p,unsigned ticket){
        if(p.stamp!=ticket || p.route>=12){++staleDense;return;}
        ++routes[p.route];compareWorld(p,ticket);
        if(p.route>=2){
            ++receivers;
            inside+=p.inside;tail+=p.tail;miss+=p.miss;absent+=(p.absent&65535u);
        }
        if(p.route==9 && !(p.baseDelta<=2.f/255.f))++baseRejected;
        if(p.route==8 || p.route==10 || p.route==11){
            if(p.baseDelta>basePeak)basePeak=p.baseDelta;
            if(p.displayDelta>displayPeak)displayPeak=p.displayDelta;
        }
        if(p.fast.tag!=p.full.tag || (p.fast.tag!=ticket && p.fast.tag!=(ticket|1u))){++missing;return;}
        if(p.fast.tag==ticket)return; // both paths skipped a non-HDR pixel
        bool bad=false;
        for(int j=0;j<3;++j){
            float a=p.fast.rgb[j],b=p.full.rgb[j];
            if(!std::isfinite(a)||!std::isfinite(b)){++invalid;return;}
            float d=std::abs(a-b);
            bad|=d>1e-5f+1e-5f*std::abs(b);
            if(d>peak)peak=d;
        }
        ++compared;mismatch+=bad;
    }
};
}
