#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

// Local client diagnostics. Nothing in these types is networked or saved.
namespace DW_Events {
enum Kind { Mobile, Constant, Projectile, Muzzle, Blast, Sprite, Kinds };
// One authoritative state and one muzzle per network owner, plus CGame locals.
constexpr int owners=2048,locals=768,limit=owners*2+locals;
struct Sample {
    Kind kind;int owner,birth,until;
    float pos[3],radius,rgb[3];
    bool presentationOnly=false;
};
inline bool finite(const Sample& a){
    if(unsigned(a.kind)>=Kinds || unsigned(a.owner)>=unsigned(a.kind>=Blast?locals:owners) || !(a.radius>0) || !std::isfinite(a.radius))return false;
    for(int i=0;i<3;++i)if(!std::isfinite(a.pos[i]) || !std::isfinite(a.rgb[i]))return false;
    return a.kind<Muzzle || a.until>a.birth;
}
struct Batch {
    Sample data[limit];int count,overflow,invalid;
    bool witness(int owner,int birth,float radius,const float* rgb)const{
        for(int i=0;i<count;++i){
            const auto& s=data[i];
            if(s.kind==Projectile && s.owner==owner && s.birth==birth)
                return s.radius==radius && !std::memcmp(s.rgb,rgb,sizeof(s.rgb));
        }
        return false;
    }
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
    int rocketBorn,rocketEnd,rocketMoved;
    Slot entries[limit];
    // Index plus one. Recycle just the touched lanes in each buffer.
    int byLane[limit];
    static int lane(const Sample& s){
        return s.owner+(s.kind<Muzzle?0:s.kind==Muzzle?owners:owners*2);
    }
    void clear(){
        for(int i=0;i<count;++i)byLane[lane(entries[i].value)]=0;
        count=0;
    }
    Slot& insert(const Sample& s){
        byLane[lane(s)]=count+1;
        return entries[count++];
    }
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
    void reset(){frames[0].clear();frames[1].clear();frames[0].epoch=frames[1].epoch=0;}
    const View& view()const{return frames[current];}
    const View& publish(std::uint64_t epoch,int time,const Batch& input){
        const View& old=frames[current];current^=1;View& v=frames[current];
        v.clear();v.rocketBorn=v.rocketEnd=v.rocketMoved=0;
        v.epoch=epoch;v.time=time;v.count=v.born=v.expired=v.moved=v.changed=v.repeated=v.held=0;
        v.invalid=input.invalid;v.overflow=input.overflow;
        const int n=old.epoch==epoch && time>=old.time?old.count:0;
        for(int i=0;i<input.count;++i){
            const auto& s=input.data[i];
            if(s.kind>=Muzzle && (time<s.birth || time>=s.until))continue;
            const int lane=View::lane(s);
            if(v.byLane[lane]){
                if(key(v.entries[v.byLane[lane]-1].value,s))++v.repeated;
                else ++v.invalid;
                continue;
            }
            int j=n?old.byLane[lane]-1:-1;
            Slot& dst=v.insert(s);
            if(j<0 || !key(old.entries[j].value,s)){
                dst={s,++nextID,1,1,time};++v.born;
                if(s.kind==Projectile)++v.rocketBorn;
            }else{
                dst=old.entries[j];
                if(std::memcmp(dst.value.pos,s.pos,sizeof(s.pos))){
                    ++dst.transform;++v.moved;
                    if(s.kind==Projectile)++v.rocketMoved;
                }
                if(dst.value.radius!=s.radius || std::memcmp(dst.value.rgb,s.rgb,sizeof(s.rgb))){++dst.physical;++v.changed;}
                dst.value=s;if(!s.presentationOnly)dst.seen=time;
            }
        }
        for(int j=0;j<n;++j){
            const auto& prior=old.entries[j];const auto& s=prior.value;
            const int index=v.byLane[View::lane(s)]-1;
            if(index>=0 && v.entries[index].generation==prior.generation)continue;
            if(index>=0 || s.kind<Muzzle || time>=s.until){
                ++v.expired;if(s.kind==Projectile)++v.rocketEnd;
            }else{
                v.insert(s)=prior;++v.held;
            }
        }
        return v;
    }
};
}
