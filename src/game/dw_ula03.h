#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>

// Separable conservative world-space grid. One bit per slot, no per-cell list cap.
// The two outer slabs on each axis cover the infinite tails. No PVS dependency.
namespace DW_Spatial {
using Word=std::uint32_t;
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
