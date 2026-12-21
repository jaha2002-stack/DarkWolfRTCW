#pragma once
#include "../game/dw_p02_static_light.h"
#include <cstdint>
#include <cmath>
#include <cstring>

// ULA.01: authoritative, complete stationary batch only. Single client thread.
// GPU consumers receive value copies through RE_AddLightToScene, never pointers here.
namespace DW_ULA {
using Source = DW_StaticLight::Record;
using Counter = std::uint64_t;
// SP has 11-bit entity numbers. Keep the renderer adapter's all-or-none policy.
constexpr int Capacity = 2048;
constexpr bool legacyRoute(int count){return count>DW_StaticLight::Capacity && count<=Capacity;}
struct LightID {
    Counter epoch, generation;
    int owner; // stationary ET_LIGHT, sub-emitter 0
    bool same(LightID b) const {
        return epoch==b.epoch && generation==b.generation && owner==b.owner;
    }
};
struct Light {
    LightID id;
    Source state; // legacy RGB and RTCW units, no invented radiometric calibration
    Counter physical, transform;
};
enum class Pass { Direct, Shadow, Volume };
struct Selection { int index[Capacity], count; };
struct Frame {
    static constexpr unsigned ABI=2;
    Counter serial, epoch;
    int time, count, born, retired, changed;
    Light lights[Capacity];
    bool matches(const Source* src,int n) const {
        if(count!=n || n<0 || n>Capacity || (n && !src))return false;
        for(int i=0;i<n;++i){
            const auto& a=lights[i].state;
            const auto& b=src[i];
            if(a.entity!=b.entity || std::memcmp(a.origin,b.origin,sizeof(a.origin)) ||
               std::memcmp(a.color,b.color,sizeof(a.color)) ||
               std::memcmp(&a.radius,&b.radius,sizeof(float)))return false;
        }
        return true;
    }
    // Diagnostic sphere receiver only. Without a defined receiver, keep all.
    // Shadow and volume passes must not inherit direct camera culling.
    Selection select(Pass pass,const float* point=nullptr) const {
        Selection out{};
        for(int i=0;i<count;++i){
            const Source& s=lights[i].state;
            if(pass==Pass::Direct && point){
                double d=0;
                for(int j=0;j<3;++j){
                    double x=double(point[j])-s.origin[j];d+=x*x;
                }
                if(d>double(s.radius)*s.radius)continue;
            }
            out.index[out.count++]=i;
        }
        return out;
    }
};
template<int Owners> class Registry {
    struct Slot {Light value; Counter seen;};
    Slot slots[Owners]{};
    Counter epoch=1,serial=0,birth=0;
    int lastTime=0,server=0,live=0;
    bool valid=false;
public:
    void reset(){++epoch;valid=false;live=0;}
    bool current(LightID id) const {
        if(!valid || id.epoch!=epoch || id.owner<0 || id.owner>=Owners)return false;
        const auto& slot=slots[id.owner];
        return slot.seen==serial && slot.value.id.same(id);
    }
    // Validate atomically before changing any state. Empty means authoritative
    // absence. A rejected partial batch cannot withdraw any light.
    bool publish(const Source* input,int n,int map,int time,Frame& out){
        if(n<0 || n>Capacity || (n && !input))return false;
        bool used[Owners]{};
        for(int i=0;i<n;++i){
            const Source& s=input[i];
            if(s.entity<0 || s.entity>=Owners || used[s.entity] ||
               !(s.radius>0) || !std::isfinite(s.radius))return false;
            used[s.entity]=true;
            for(int j=0;j<3;++j)
                if(!std::isfinite(s.origin[j]) || !std::isfinite(s.color[j]))return false;
        }
        if(valid && (server!=map || time<lastTime))reset();
        out.epoch=epoch;out.time=time;out.count=n;out.serial=serial+1;
        out.born=out.changed=0;
        for(int i=0;i<n;++i){
            const Source& s=input[i];
            Slot& slot=slots[s.entity];
            Light& l=slot.value;
            if(!valid || slot.seen!=serial || l.id.epoch!=epoch){
                l=Light{{epoch,++birth,s.entity},s,1,1};++out.born;
            }else{
                bool moved=std::memcmp(l.state.origin,s.origin,sizeof(s.origin))!=0;
                bool physical=l.state.radius!=s.radius ||
                    std::memcmp(l.state.color,s.color,sizeof(s.color))!=0;
                l.transform+=moved;l.physical+=physical;
                out.changed+=moved||physical;l.state=s;
            }
            slot.seen=out.serial;out.lights[i]=l;
        }
        out.retired=live+out.born-n;
        live=n;server=map;lastTime=time;valid=true;serial=out.serial;
        return true;
    }
};
}
