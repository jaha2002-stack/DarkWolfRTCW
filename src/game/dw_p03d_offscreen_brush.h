#pragma once
#include <cmath>
namespace DW_P03D {
constexpr int capacity=64;
constexpr int surfaceCapacity=2048;
constexpr float maxDistance=4096.f;
struct Record {
    int number,model;
    float origin[3],angles[3],distanceSq;
};
struct Batch {
    int count,eligible,dropped,invalid;
    Record records[capacity];
};
inline bool validModel(int model,int count){return model>0 && model<count;}
inline bool surfaceRoom(int used,int count){return used>=0 && used<=surfaceCapacity && count>0 && count<=surfaceCapacity-used;}
inline bool enabledMode(int mode){return mode==1 || mode==2;}
enum class SurfaceDecision { invalid, empty, limit, admit };
inline SurfaceDecision classifySurfaces(int used,int eligible){
    if(used<0 || used>surfaceCapacity || eligible<0)return SurfaceDecision::invalid;
    if(eligible==0)return SurfaceDecision::empty;
    return surfaceRoom(used,eligible)?SurfaceDecision::admit:SurfaceDecision::limit;
}
inline bool reuseComplete(bool active,bool complete,bool changed){return active && complete && !changed;}
inline bool finite3(const float* v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
inline float distanceSq(const float* p,const float* mins,const float* maxs){
    float result=0;
    for(int i=0;i<3;++i){if(mins[i]>maxs[i])return -1.f;const float d=p[i]<mins[i]?mins[i]-p[i]:(p[i]>maxs[i]?p[i]-maxs[i]:0.f);result+=d*d;}
    return result;
}
inline bool inRange(float d){return std::isfinite(d)&&d>=0.f&&d<=maxDistance*maxDistance;}
inline bool earlier(const Record& a,const Record& b){
    return a.distanceSq<b.distanceSq || (a.distanceSq==b.distanceSq && a.number<b.number);
}
// Bounded nearest-first selection, deterministic for equal distances.
inline void add(Batch& b,const Record& r){
    ++b.eligible;
    int i=0;while(i<b.count && !earlier(r,b.records[i]))++i;
    if(b.count==capacity){++b.dropped;if(i==capacity)return;}
    else ++b.count;
    for(int j=b.count-1;j>i;--j)b.records[j]=b.records[j-1];
    b.records[i]=r;
}
}
