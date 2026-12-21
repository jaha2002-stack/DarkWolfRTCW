#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

// Local client diagnostics. Nothing in these types is networked or saved.
namespace DW_Events {
enum Kind { Mobile, Constant, Projectile, Muzzle, Blast, Sprite, Kinds };
constexpr int limit=256;
struct Sample {
    Kind kind;int owner,birth,until;
    float pos[3],radius,rgb[3];
};
inline bool finite(const Sample& a){
    if(unsigned(a.kind)>=Kinds || unsigned(a.owner)>=1024 || !(a.radius>0) || !std::isfinite(a.radius))return false;
    for(int i=0;i<3;++i)if(!std::isfinite(a.pos[i]) || !std::isfinite(a.rgb[i]))return false;
    return a.kind<Muzzle || a.until>a.birth;
}
struct Batch {
    Sample data[limit];int count,overflow,invalid;
    void clear(){count=overflow=invalid=0;}
    void add(Kind kind,int owner,int birth,int until,const float* p,float radius,const float* rgb){
        Sample s{kind,owner,birth,until,{p[0],p[1],p[2]},radius,{rgb[0],rgb[1],rgb[2]}};
        if(!finite(s)){++invalid;return;}
        if(count==limit){++overflow;return;}
        data[count++]=s;
    }
};
struct Slot {
    Sample value;
    std::uint64_t generation,transform,physical;
    int seen;
};
struct View {
    std::uint64_t epoch;
    int time,count,born,expired,moved,changed,repeated,held,overflow,invalid;
    Slot entries[limit];
};
// Dense CPU snapshot, copied between two fixed buffers. Mobile, constant and
// projectile membership comes from the complete server set, never the view.
// Transients are observed at CGame submission and live until game-time expiry.
class Registry {
    View frames[2]{};
    int current=0;
    std::uint64_t nextID=0;
    static bool key(const Sample& a,const Sample& b){
        return a.kind==b.kind && a.owner==b.owner && a.birth==b.birth;
    }
public:
    void reset(){frames[0].count=frames[1].count=0;frames[0].epoch=frames[1].epoch=0;}
    const View& view()const{return frames[current];}
    const View& publish(std::uint64_t epoch,int time,const Batch& input){
        const View& old=frames[current];current^=1;View& v=frames[current];
        v.epoch=epoch;v.time=time;v.count=v.born=v.expired=v.moved=v.changed=v.repeated=v.held=0;
        v.invalid=input.invalid;v.overflow=input.overflow;
        const int n=old.epoch==epoch && time>=old.time?old.count:0;
        bool used[limit]{};
        for(int i=0;i<input.count;++i){
            const auto& s=input.data[i];
            if(s.kind>=Muzzle && (time<s.birth || time>=s.until))continue;
            int d=0;while(d<v.count && !key(v.entries[d].value,s))++d;
            if(d<v.count){++v.repeated;continue;}
            int j=0;while(j<n && !key(old.entries[j].value,s))++j;
            Slot& dst=v.entries[v.count++];
            if(j==n){
                dst={s,++nextID,1,1,time};++v.born;
            }else{
                used[j]=true;dst=old.entries[j];
                if(std::memcmp(dst.value.pos,s.pos,sizeof(s.pos))){++dst.transform;++v.moved;}
                if(dst.value.radius!=s.radius || std::memcmp(dst.value.rgb,s.rgb,sizeof(s.rgb))){++dst.physical;++v.changed;}
                dst.value=s;dst.seen=time;
            }
        }
        for(int j=0;j<n;++j)if(!used[j]){
            const auto& prior=old.entries[j];const auto& s=prior.value;
            if(s.kind<Muzzle || time>=s.until){++v.expired;continue;}
            if(v.count==limit){++v.overflow;continue;}
            v.entries[v.count++]=prior;++v.held;
        }
        return v;
    }
};
}
