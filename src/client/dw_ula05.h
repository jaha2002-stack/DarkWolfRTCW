#pragma once
#include "../game/dw_ula03.h"
#include "dw_ula02.h"
#include "../game/dw_ula02d.h"
#include "../game/dw_ula08a.h"

// One synchronous SP submission, not a second light list. RE_AddLightToScene
// can reject before glRaytracingLightingAddLight, so tag only a successful push.
// The client, renderer and GL adapter link into WolfSP. No DLL ABI changes.
namespace DW_Direct {
// Preserve 0x7f and 0xff membership. Static BSP 1, general live 2,
// door 4, tagged NPC 8 and personal 128. Solar live union is 142.
constexpr unsigned char casterMask(unsigned mask,unsigned role=0){
    return (mask==1 || mask==17 || mask==33)?mask:mask==128?128:mask==4 && (role==4 || role==16)?4:(role==32 || (role==0 && mask==8))?8:2;
}
// Only exact, already-bound POINT fixtures. The authored radius remains
// the registry key. No second row, no change to the selection budget.
constexpr float fixtureReach(float r,float height,unsigned card){
    return height>=1 ? (std::max)(r,160.f) :
        height<0 || (height>0 && card) ? (std::max)(r,(std::min)(240.f,(std::max)(160.f,r*1.5f))) : r;
}
constexpr unsigned checkPass(unsigned serial,bool linked){
    // The same comparison slot rotates through cone, flame, props and overlap.
    if(serial&1u)return 16u+((serial>>1)%4u);
    return 9u+(serial>>1)%(linked?5u:3u);
}
// Parallel rays have constant (xy*L.z-z*L.xy). Conservative rectangles
// reject whole blocks, never reorder the closest/auxiliary sky tie break.
struct SkyBounds {
    float x0=1.e30f,y0=1.e30f,x1=-1.e30f,y1=-1.e30f;
    void include(const DW_ALDR::V& p,const DW_ALDR::V& L){
        const float x=p[0]*L[2]-p[2]*L[0],y=p[1]*L[2]-p[2]*L[1];
        x0=(std::min)(x0,x-.25f);y0=(std::min)(y0,y-.25f);
        x1=(std::max)(x1,x+.25f);y1=(std::max)(y1,y+.25f);
    }
};
// One additional sparse reference at most. Skip maps without verified fixtures.
constexpr unsigned fixturePass(unsigned available,unsigned serial){
    const unsigned f=available&12u;
    return !f?0u:f==4?7u:f==8?8u:7u+(serial&1u);
}
struct SourceContrast {
    unsigned strong[5]{},mixed=0,mask=0;
    void add(unsigned kinds,bool significant){
        if(!significant || !kinds || kinds>31)return;
        if(kinds&(kinds-1)){++mixed;return;}
        for(unsigned i=0;i<5;++i)if(kinds==(1u<<i)){++strong[i];mask|=kinds;}
    }
};
constexpr unsigned Limit = DW_StaticLight::Capacity;
static_assert(DW_ULA::Capacity==DW_Events::owners && DW_Events::limit<65535,"ULA05 owner lanes");
// Particle-only grenade impacts carry an authored light but no native row.
// Reuse the client impact lifetime. No extra entity, particle tracking or history.
struct ImpactPlan {
    static constexpr unsigned capacity=4;
    static constexpr float gain=.125f; // conservative diagnostic exposure
    DW_Events::Impact rows[capacity]{};
    unsigned count=0,blocked=0,overflow=0;
    void clear(){count=blocked=overflow=0;}
    static bool sameOrigin(const DW_Events::Impact& a,const DW_Events::Impact& b){
        return a.origin[0]==b.origin[0] && a.origin[1]==b.origin[1] && a.origin[2]==b.origin[2];
    }
    void collect(const DW_Events::Impacts& live,const DW_ULA::Frame& frame,int grenade,int pineapple){
        clear();
        if(live.epoch!=frame.epoch || live.now!=frame.time)return;
        for(int i=0;i<live.count;++i){
            const auto& e=live.live[i];
            if(e.local || (e.weapon!=grenade && e.weapon!=pineapple))continue;
            const auto age=std::int64_t(frame.time)-e.start;
            if(!e.id || age<0 || age>=e.duration || !(e.weight>0 && e.weight<=1))continue;
            if(count==capacity){++overflow;continue;}
            bool conflict=false;
            for(unsigned j=0;j<count;++j){
                const auto& prev=rows[j];
                if(prev.id==e.id || (prev.start==e.start && sameOrigin(prev,e)))conflict=true;
            }
            if(conflict){++blocked;continue;}
            rows[count++]=e;
        }
    }
    // Append only after native selection, before camera fill and cluster masks.
    template<class Point>
    unsigned append(Point* scene,unsigned native,unsigned budget,unsigned pointType)const{
        unsigned added=0;
        for(unsigned i=0;i<count && native+added<(std::min)(budget,Limit);++i){
            const auto& e=rows[i];
            bool occupied=false;
            for(unsigned j=0;j<native;++j){
                const auto& p=scene[j];
                if(p.type==pointType && p.position.x==e.origin[0] &&
                   p.position.y==e.origin[1] && p.position.z==e.origin[2]){occupied=true;break;}
            }
            if(occupied)continue;
            auto& dst=scene[native+added++];
            dst=Point{};
            dst.type=pointType;
            dst.position={e.origin[0],e.origin[1],e.origin[2]};
            dst.radius=e.radius;
            dst.intensity=1.f;
            const float weight=e.weight*gain;
            dst.color={weight*e.rgb[0],weight*e.rgb[1],weight*e.rgb[2]};
            dst.axisU=dst.color;
            dst.halfWidth=float(DW_Events::limit+1+i);
        }
        return added;
    }
};
// Sample one active impact early without rebuilding the scene for visibility.
// Limit extra probes even when several grenades arrive in consecutive frames.
struct ImpactAudit {
    std::uint64_t epoch=0,lastSerial=0,lastId=0;
    bool sample(const DW_ULA::Frame& frame,std::uint64_t id,bool regular){
        if(epoch!=frame.epoch || frame.serial<lastSerial){
            epoch=frame.epoch;lastSerial=lastId=0;
        }
        if(!id || id==lastId)return false;
        if(!regular && lastSerial && frame.serial-lastSerial<45)return false;
        lastSerial=frame.serial;lastId=id;
        return !regular;
    }
};
// CPU-only range above event lanes. GPU points use the entity lane.
constexpr int StyleBase=DW_Events::limit;
constexpr int MovingBase=StyleBase+DW_Events::owners;
constexpr int RocketBase=MovingBase+DW_Events::owners;
constexpr int ArcBase=RocketBase+DW_Events::owners;
static_assert(ArcBase+DW_Events::owners<=65535,"dynamic tag storage");
// Four six-bit gains fit exactly in the unused float sunColor.w.
struct Density {
    float master=1,sun=1,lamp=1,fire=1,electric=1;
    static float limit(float x){
        return std::isfinite(x)?(std::min)(2.f,(std::max)(0.f,x)):1.f;
    }
    float gain(float category)const{return limit(limit(master)*limit(category));}
    unsigned pack()const{
        auto channel=[&](float x){return unsigned(gain(x)*30.f+.5f);};
        return channel(1)|(channel(lamp)<<6)|(channel(fire)<<12)|(channel(electric)<<18);
    }
};
constexpr unsigned arcMarker=0x40000000u;
struct Batch {
    Density density{};
    unsigned acceptedArcs=0;
    ImpactPlan impacts;
    // CGame reports the event immediately before the corresponding renderer call.
    // Only the accepted row keeps a key. A held registry slot cannot emit alone.
    const DW_Events::Sample* nextEvent=nullptr;
    const DW_Events::View* events=nullptr;
    struct Key {DW_Events::Kind kind;int birth,until;};
    Key keys[Limit]{};
    unsigned reported=0,acceptedEvents=0;
    void arm(const DW_Events::Sample& s){
        nextEvent=nullptr;
        if(directed && s.kind>=DW_Events::Projectile && DW_Events::finite(s)){
            nextEvent=&s;
            if(s.kind!=DW_Events::Projectile)++reported;
        }
    }
    const DW_ULA::Frame* frame = nullptr; // static client frame, valid until next begin/reset
    bool enabled = false, lamps = false, fire = false, directed = false;
    DW_ALDR::V solarAxis{};
    const DW_ALDR::Solar* sky=nullptr; // consumed synchronously before map unload
    bool solarReady(unsigned count)const{
        return directed && frame && sky && solarAxis[2]>0 && sky->fits(count);
    }
    // F12 already prevents deferral. Periodic audits may use a fresh scene
    // required by gameplay, but must never force a synchronous rebuild.
    bool needsHardScene(unsigned count,bool capture)const{
        return capture && directed && frame && unsigned(frame->count)==count &&
            (count || (runtimeHard && sky && !sky->panels.empty()));
    }
    bool runtimeHard=false;
    bool needsRuntimeScene(unsigned count,bool legacy)const{
        return runtimeHard && !legacy && needsHardScene(count,true);
    }
    bool needsSolarScene(unsigned count,bool capture,bool engineSun)const{
        return capture && !engineSun && solarReady(count);
    }
    const DW_ALDR::Fixture* surfaces = nullptr; // same lifetime as client frame
    int submitting = -1;
    unsigned short tags[Limit]{}; // CPU light index -> entity + 1, zero = unrelated

    void begin(bool on,bool useLamps=false,bool useFire=false,bool useDirected=false,bool useHard=false) {
        impacts.clear();
        nextEvent=nullptr;events=nullptr;reported=acceptedEvents=acceptedArcs=0;
        solarAxis={};sky=nullptr;
        directed=on && useLamps && useFire && useDirected;
        runtimeHard=directed && useHard;
        fire=on && useLamps && useFire;
        lamps=on && useLamps;surfaces=nullptr;
        frame = nullptr;
        submitting = -1;
        if (on) std::memset(tags, 0, sizeof(tags));
        enabled = on;
    }
    void accepted(unsigned index) {
        const auto* s=nextEvent;
        nextEvent=nullptr;
        if (!enabled || index>=Limit)return;
        tags[index]=submitting>=0 && submitting<DW_ULA::Capacity ? submitting+1 : 0;
        if((directed && submitting>=StyleBase && submitting<RocketBase) ||
           (runtimeHard && submitting>=ArcBase && submitting<ArcBase+DW_Events::owners))
            tags[index]=submitting+1;
        if(tags[index]>ArcBase)++acceptedArcs;
        if(s && submitting<0 && directed){
            const bool rocket=s->kind==DW_Events::Projectile;
            tags[index]=(rocket?RocketBase+s->owner:DW_Events::View::lane(*s))+1;
            keys[index]={s->kind,s->birth,s->until};
            if(!rocket)++acceptedEvents;
        }
    }
    void publish(const DW_ULA::Frame& f,const DW_ALDR::Fixture* faces=nullptr,DW_ALDR::V sun={},const DW_ALDR::Solar* geometry=nullptr,
                 const DW_Events::View* live=nullptr) {
        impacts.clear();
        events=nullptr;nextEvent=nullptr;
        frame = nullptr;sky=nullptr;solarAxis={};
        if (!enabled || !f.epoch || !f.serial || f.count < 0 || f.count > DW_ULA::Capacity ||
            (!f.count && !(runtimeHard && geometry && !geometry->panels.empty()))) return;
        // SV_DWCollectStationaryLights emits strictly increasing entity numbers.
        for (int i=0; i<f.count; ++i) {
            const auto& l = f.lights[i];
            if (l.id.epoch != f.epoch || !l.id.generation || l.id.owner != l.state.entity ||
                l.id.owner < 0 || l.id.owner >= DW_ULA::Capacity ||
                (i && f.lights[i-1].id.owner >= l.id.owner)) return;
        }
        frame = &f;
        if(directed && live && live->epoch==f.epoch && live->time==f.time &&
           !live->overflow && !live->invalid)events=live;
        surfaces=lamps?faces:nullptr;
        if(directed)sky=geometry;
        if(directed && sun[2]>0 && DW_ALDR::unit(sun))solarAxis=sun;
    }
    const DW_Events::Slot* event(unsigned index)const{
        if(!frame || !events || index>=Limit || tags[index]<=DW_ULA::Capacity ||
           tags[index]>DW_Events::limit || events->epoch!=frame->epoch || events->time!=frame->time)return nullptr;
        const int lane=tags[index]-1;
        const int pos=events->byLane[lane]-1;
        if(pos<0 || pos>=events->count)return nullptr;
        const auto& slot=events->entries[pos];
        const auto& s=slot.value;
        const auto& key=keys[index];
        if(!slot.generation || slot.seen!=frame->time || s.presentationOnly ||
           s.kind!=key.kind || s.birth!=key.birth || s.until!=key.until ||
           frame->time<s.birth || frame->time>=s.until || DW_Events::View::lane(s)!=lane)return nullptr;
        return &slot;
    }
    const DW_ULA::Light* find(unsigned index) const {
        if (!frame || index >= Limit || !tags[index]) return nullptr;
        const int owner = tags[index]-1;
        int lo=0, hi=frame->count;
        while (lo<hi) {
            const int mid=(lo+hi)/2;
            if (frame->lights[mid].id.owner < owner) lo=mid+1;
            else hi=mid;
        }
        return lo<frame->count && frame->lights[lo].id.owner==owner ? &frame->lights[lo] : nullptr;
    }
};
inline Batch& batch() { static thread_local Batch value; return value; }
struct Submission {
    int previous;
    explicit Submission(int owner) : previous(batch().submitting) { batch().submitting=owner; }
    ~Submission() { batch().submitting=previous; }
};

// Smooth, time-addressable modulation of the existing diffuse response.
// No shared RNG, accumulation, camera state, frame index or transient owner ID.
inline float flameSample(unsigned seed,unsigned step){
    unsigned x=seed+0x9e3779b9u*step;
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
    return float(x>>8)*(1.f/16777216.f);
}
inline float flameNoise(unsigned seed,unsigned ms,unsigned period){
    unsigned step=ms/period;
    float t=float(ms%period)/float(period);
    t=t*t*(3.f-2.f*t);
    return (1.f-t)*flameSample(seed,step)+t*flameSample(seed,step+1);
}
inline DW_ALDR::V flameGain(unsigned seed,int time){
    unsigned ms=unsigned((std::max)(0,time));
    float low=flameNoise(seed,ms,311);
    float high=flameNoise(seed^0x51ed270bu,ms,113);
    float dip=.7f*low+.3f*high;
    return {1.f-.016f*dip,1.f-.021f*dip,1.f-.026f*dip};
}

struct Routing {
    unsigned arcs=0;
    unsigned moving=0,attached=0,rockets=0,bridged=0,motionFallback=0;
    std::uint64_t motionGeneration=0;
    int motionOwner=-1;
    DW_ALDR::V motionPosition{};
    // A stationary trajectory on a mover is absent from the stationary
    // snapshot. Only a current Mobile slot can claim that submission.
    template<class Point>
    bool bindMotion(const Batch& b,unsigned index,Point& p,int owner,bool rocket,bool stationary){
        const auto* v=b.events;
        if(!b.directed || !b.frame || !v || v->epoch!=b.frame->epoch || v->time!=b.frame->time ||
           unsigned(owner)>=DW_Events::owners || p.persistant || p.skipLegacyShadow ||
           p.halfWidth!=0 || p.halfHeight!=0 || p.intensity!=1 ||
           !std::isfinite(p.position.x) || !std::isfinite(p.position.y) || !std::isfinite(p.position.z))return false;
        const int j=v->byLane[owner]-1;
        if(j<0 || j>=v->count)return false;
        const auto& slot=v->entries[j];
        const auto& s=slot.value;
        if(!slot.generation || s.owner!=owner || s.kind!=(rocket?DW_Events::Projectile:DW_Events::Mobile) ||
           p.radius!=s.radius || p.color.x!=s.rgb[0] || p.color.y!=s.rgb[1] || p.color.z!=s.rgb[2] ||
           s.rgb[0]<0 || s.rgb[1]<0 || s.rgb[2]<0)return false;
        if(stationary && !s.birth)return false;
        if(rocket && (b.keys[index].kind!=s.kind || b.keys[index].birth!=s.birth))return false;
        if(s.presentationOnly){
            if(!rocket || slot.seen>v->time || std::int64_t(v->time)-slot.seen>100 ||
               p.position.x!=s.pos[0] || p.position.y!=s.pos[1] || p.position.z!=s.pos[2])return false;
        }else if(slot.seen!=v->time)return false;
        const unsigned bit=1u<<(owner&31);
        auto& word=seen[owner>>5];
        if(word&bit){p.intensity=0;++duplicates;return true;}
        word|=bit;
        // Keep lerpOrigin from the accepted row, including mover correction.
        p.axisU={s.rgb[0],s.rgb[1],s.rgb[2]};
        p.halfWidth=float(owner+1);
        if(motionOwner<0){
            motionOwner=owner;motionGeneration=slot.generation;
            motionPosition={p.position.x,p.position.y,p.position.z};
        }
        if(rocket){++rockets;if(s.presentationOnly)++bridged;}
        else {++moving;if(s.birth)++attached;}
        return true;
    }
    unsigned styles=0,styleFallback=0,styleOwner=0,redStyles=0;
    std::uint64_t styleGeneration=0;
    float styleRadius=0;
    template<class Point>
    bool bindStyle(const Batch& b,unsigned index,Point& p){
        const int owner=b.tags[index]-1-StyleBase;
        const auto* v=b.events;
        if(!b.directed || !b.frame || !v || v->epoch!=b.frame->epoch || v->time!=b.frame->time ||
           unsigned(owner)>=DW_Events::owners || p.persistant || p.skipLegacyShadow ||
           p.halfWidth!=0 || p.halfHeight!=0 || p.intensity!=1 || !(p.radius>0 && p.radius<=1000))return false;
        const int j=v->byLane[owner]-1;
        if(j<0 || j>=v->count)return false;
        const auto& slot=v->entries[j];
        const auto& s=slot.value;
        // Packed constantLight is only the initial style sample. Preserve the
        // live radius from CG_AddLightstyle, including its dark intervals.
        if(!slot.generation || slot.seen!=v->time || s.presentationOnly ||
           s.kind!=DW_Events::Constant || s.owner!=owner ||
           p.position.x!=s.pos[0] || p.position.y!=s.pos[1] || p.position.z!=s.pos[2] ||
           p.color.x!=s.rgb[0] || p.color.y!=s.rgb[1] || p.color.z!=s.rgb[2])return false;
        const unsigned bit=1u<<(owner&31);
        auto& word=seen[owner>>5];
        if(word&bit){p.intensity=0;++duplicates;return true;}
        word|=bit;
        p.axisU={s.rgb[0],s.rgb[1],s.rgb[2]};
        p.halfWidth=float(owner+1);
        if(!styles){styleOwner=owner;styleGeneration=slot.generation;styleRadius=p.radius;}
        // Colour is a diagnostic subset only, never a binding criterion.
        if(s.rgb[0]==1.f && s.rgb[1]==0.f && s.rgb[2]==0.f)++redStyles;
        ++styles;
        return true;
    }
    unsigned seen[(DW_Events::limit+31)/32]{};
    unsigned flashes=0,blasts=0,eventFallback=0;
    std::uint64_t firstEvent=0;
    template<class Point>
    void bindEvent(const Batch& b,unsigned index,Point& p){
        const auto* slot=b.event(index);
        if(!slot || p.persistant || p.skipLegacyShadow || p.intensity!=1.f ||
           p.halfWidth!=0 || p.halfHeight!=0){++eventFallback;return;}
        const auto& s=slot->value;
        if(p.radius!=s.radius || p.position.x!=s.pos[0] || p.position.y!=s.pos[1] || p.position.z!=s.pos[2] ||
           p.color.x!=s.rgb[0] || p.color.y!=s.rgb[1] || p.color.z!=s.rgb[2] ||
           s.rgb[0]<0 || s.rgb[1]<0 || s.rgb[2]<0){++eventFallback;return;}
        const unsigned lane=b.tags[index]-1;
        const unsigned bit=1u<<(lane&31);
        auto& word=seen[lane>>5];
        if(word&bit){p.intensity=0.f;++duplicates;return;}
        word|=bit;
        // Preserve gameplay's radius fade (Blast) or RGB fade (Sprite).
        p.axisU={s.rgb[0],s.rgb[1],s.rgb[2]};
        p.halfWidth=float(lane+1);
        if(!firstEvent)firstEvent=slot->generation;
        if(s.kind==DW_Events::Muzzle)++flashes;else ++blasts;
    }
    unsigned bound=0, duplicates=0, fallback=0;
    DW_ULA::LightID first{};
    unsigned directedFires=0;
    unsigned lamps=0,firstLamp=0,firstSurface=0;
    unsigned spots=0,firstSpot=0;
    unsigned fires=0,firstFire=0,fireFace=0,fireSeed=0;
    DW_ALDR::V fireGain{};
    // Called after scene admission and sorting. Leave ambiguous or divergent
    // submissions untouched. The point-only halfWidth field labels GPU probes.
    template<class Point>
    void bind(const Batch& b, unsigned index, Point& point) {
        if (!b.enabled || index>=Limit || !b.tags[index]) return;
        if(b.tags[index]>ArcBase){
            if(b.runtimeHard && point.radius>0 && point.intensity==1 && !point.halfWidth && !point.halfHeight){
                point.axisU=point.color;
                point.twoSided=arcMarker; // POINT has no two-sided area flag
                point.halfWidth=float(b.tags[index]-ArcBase);
                ++arcs;
            }
            return;
        }
        if(b.tags[index]>MovingBase){
            const bool rocket=b.tags[index]>RocketBase;
            const int owner=b.tags[index]-1-(rocket?RocketBase:MovingBase);
            if(!bindMotion(b,index,point,owner,rocket,false))++motionFallback;
            return;
        }
        if(b.tags[index]>StyleBase){if(!bindStyle(b,index,point))++styleFallback;return;}
        if(b.tags[index]>DW_ULA::Capacity){bindEvent(b,index,point);return;}
        const auto* l=b.find(index);
        if(!l && bindMotion(b,index,point,b.tags[index]-1,false,true))return;
        if (!l || point.persistant || point.skipLegacyShadow || point.intensity!=1.f ||
            point.halfWidth!=0.f || DW_Composition::resolve(DW_Composition::Policy::Native,
                DW_Composition::Receiver::World,true,false,false)!=DW_Composition::Route::Existing) {
            ++fallback; return;
        }
        const auto& s=l->state;
        if (!(s.radius>0) || !std::isfinite(s.radius) || point.radius!=s.radius ||
            point.position.x!=s.origin[0] || point.position.y!=s.origin[1] || point.position.z!=s.origin[2] ||
            point.color.x!=s.color[0] || point.color.y!=s.color[1] || point.color.z!=s.color[2]) {
            ++fallback; return;
        }
        for (int k=0;k<3;++k) {
            if (!std::isfinite(s.origin[k]) || !std::isfinite(s.color[k]) || s.color[k]<0) {
                ++fallback; return;
            }
        }
        const unsigned bit=1u<<(s.entity&31);
        auto& word=seen[s.entity>>5];
        if (word&bit) {
            // First row is in this same upload. Preserve masks/indexing and
            // exclude the repeated native row from diffuse, specular and energy.
            point.intensity=0.f;
            ++duplicates;
            return;
        }
        word|=bit;
        if (!bound) first=l->id;
        ++bound;
        // Keep the submitted color intact for the independent full-loop reference.
        point.axisU={s.color[0],s.color[1],s.color[2]};
        point.halfWidth=float(s.entity+1);
        // A linked fixture shares this exact native row. The authored surface
        // remains baked, including when its runtime partner is absent.
        const auto* fixture=b.surfaces?&b.surfaces[s.entity]:nullptr;
        if(fixture && fixture->exact(s) && point.halfHeight==0.f &&
           DW_Composition::resolve(DW_Composition::Policy::Hybrid,
              DW_Composition::Receiver::World,true,true,true)==DW_Composition::Route::Keep){
            // Authoritative switch state is still the live entity. Transfer
            // diffuse ownership only after exact physical parity with the BSP.
            const unsigned face=fixture->face;
            if(fixture->outer>0){
                if(!b.directed || face || fixture->fireSeed)return;
                const auto& axis=fixture->axis;
                point.axisV={axis[0],axis[1],axis[2]};
                point.halfHeight=fixture->outer; // (0,1), below every lamp ID
                // Only area lights consume twoSided. Preserve both spot axes.
                if(b.runtimeHard && b.fire && fixture->flameCard){
                    point.twoSided=fixture->flameCard;
                    ++directedFires;
                }
                if(!spots)firstSpot=s.entity+1;
                ++spots;
                return;
            }
            if(fixture->fireSeed){
                if(!b.fire)return;
                const auto gain=flameGain(fixture->fireSeed,b.frame->time);
                point.axisU={s.color[0]*gain[0],s.color[1]*gain[1],s.color[2]*gain[2]};
                point.axisV={gain[0],gain[1],gain[2]}; // full-loop reference
                point.halfHeight=-float(face);
                if(!fires){
                    firstFire=s.entity+1;fireFace=face;fireSeed=fixture->fireSeed;fireGain=gain;
                }
                ++fires;
                return;
            }
            point.axisU={fixture->rgb[0],fixture->rgb[1],fixture->rgb[2]};
            point.halfHeight=float(face);
            if(!lamps){firstLamp=s.entity+1;firstSurface=face;}
            ++lamps;
        }
    }
};

// Disjoint tail of the existing fenced diagnostic UAV. No extra dispatch.
struct Probe { float rgb[3]; unsigned ticket; };
struct LampProbe { float rgb[3]; unsigned surfacePlusOne; };
struct Pair {
    Probe clustered, reference;
    float first[3]; unsigned ownerPlusOne;
    LampProbe lamp{}, lampReference{};
};
static_assert(sizeof(Pair)==80,"ULA05 probe layout");
// ULA.06A. Clustered lamp metadata has 14 spare bits. The independent
// reference keeps its existing solar flags. No change to the UAV stride.
// F12 probes are separate from visible receiver statistics. Compare the
// exact TLAS index and P03 role, not merely any opaque intersection.
struct TargetResult {
    unsigned ticket,expected,forward,reverse,ownerPlusOne,fromLight;
};
static_assert(sizeof(TargetResult)==24,"ULA06 target UAV stride");
// Lower normalized distance wins. Keep unlit geometry as fallback only.
struct PairRanks {
    float score[32]{};
    unsigned count=0;
    int admit(float value){
        unsigned slot=count;
        if(count==32){
            slot=0;
            for(unsigned i=1;i<count;++i)if(score[i]>score[slot])slot=i;
            if(!(value<score[slot]))return -1;
        }else ++count;
        score[slot]=value;
        return int(slot);
    }
};
struct PairLights {
    unsigned index[3]{},count=0;
    float score[3]{1,1,1};
    void consider(unsigned j,float d2,float radius){
        if(!(radius>0 && d2>.01f && d2<radius*radius))return;
        const float v=d2/(radius*radius);
        unsigned k=0;
        while(k<count && score[k]<=v)++k;
        if(k==3)return;
        if(count<3)++count;
        for(unsigned i=count-1;i>k;--i){score[i]=score[i-1];index[i]=index[i-1];}
        score[k]=v;index[k]=j;
    }
};
struct TargetSummary {
    unsigned firstInstancePlusOne=0,firstLightPlusOne=0;
    unsigned count=0,both=0,miss=0,other=0,lit=0,lightHit=0,invalid=0;
    unsigned recovered=0,unresolved=0,retries=0;
    void add(TargetResult t,unsigned ticket,unsigned tag){
        if(!ticket || t.ticket!=ticket){++invalid;return;}
        if(!t.expected){
            if(t.forward || t.reverse || t.ownerPlusOne || t.fromLight)++invalid;
            return;
        }
        const unsigned meta=t.ownerPlusOne>>16;
        t.ownerPlusOne&=65535u;
        if(meta>=12 || ((meta&1) && t.forward==t.expected) || ((meta&2) && t.reverse==t.expected) ||
           ((meta>>2) && !t.ownerPlusOne) || (t.expected&63u)!=tag || !(t.expected>>6) ||
           t.ownerPlusOne>DW_Events::limit+ImpactPlan::capacity ||
           (!t.ownerPlusOne && t.fromLight)){++invalid;return;}
        ++count;
        if(t.forward==t.expected && t.reverse==t.expected)++both;
        else if(!t.forward || !t.reverse)++miss;
        else ++other;
        if(t.forward!=t.expected || t.reverse!=t.expected){
            if((t.forward==t.expected || (meta&1)) && (t.reverse==t.expected || (meta&2)))++recovered;
            else ++unresolved;
        }
        retries+=meta>>2;
        if(t.ownerPlusOne){
            ++lit;
            if(t.fromLight==t.expected){
                ++lightHit;
                if(lightHit>1)return;
                firstInstancePlusOne=t.expected>>6;
                firstLightPlusOne=t.ownerPlusOne;
            }
        }
    }
};
// A full-light-loop pass with only ULA06B disabled shares the exact camera,
// animation, exposure and sampled pixels of pass 4. No extra display frame.
struct ControlLane {
    DW_Spatial::Result hdr,display;
    unsigned nearestPlusOne;float normalized;unsigned slot,ticket;
};
static_assert(sizeof(ControlLane)==48,"ULA06B control stride");
struct Contrast {
    unsigned valid=0,bad=0,changed=0,strong=0,brighter=0,lane=0;
    float peak=0;
    unsigned outside=0,inside=0,withoutSource=0,nearest=0,closestLane=0;
    float minimum=1.e30f;
    void reach(const ControlLane& r,unsigned stamp,unsigned index){
        if(!stamp || (r.ticket!=stamp && r.ticket!=(stamp|1u))){++bad;return;}
        if(r.ticket==stamp)return;
        if(!r.nearestPlusOne){++withoutSource;return;}
        if(!std::isfinite(r.normalized) || r.normalized<0 || r.slot>=256 ||
           r.nearestPlusOne>DW_Events::limit+ImpactPlan::capacity){++bad;return;}
        if(r.normalized<1)++inside;else ++outside;
        if(r.normalized<minimum){minimum=r.normalized;nearest=r.nearestPlusOne;closestLane=index;}
    }
    void add(const DW_Spatial::Result& on,const DW_Spatial::Result& off,unsigned ticket,unsigned index){
        if(!ticket || on.tag!=off.tag || (on.tag!=ticket && on.tag!=(ticket|1u))){++bad;return;}
        if(on.tag==ticket)return;
        float delta=0;
        bool raised=false;
        for(unsigned k=0;k<3;++k){
            float a=on.rgb[k],b=off.rgb[k];
            if(!std::isfinite(a)||!std::isfinite(b)){++bad;return;}
            raised|=a-b>1.5f/255.f;
            delta=(std::max)(delta,(b-a)*255.f);
        }
        ++valid;changed+=delta>1.5f;strong+=delta>5; brighter+=raised;
        if(delta>peak){peak=delta;lane=index;}
    }
};
// Single renderer thread. Never toggle the user's active profile.
struct AutoEvidence {
    using FrameId=std::uint64_t;
    FrameId offered=0,reviewed=0,last=0,lastEvent=0,first=0,staged=0,lastCopy=0;
    unsigned saved=0,seen=0,reason=0,attempts=0;
    FrameId lastFixture[2]{},mapEpoch=0;
    void map(FrameId epoch){
        if(!epoch || mapEpoch==epoch)return;
        mapEpoch=epoch;lastArc=lastArcPair=0;
        // Allow one new fire/lamp example on a different map, with the
        // same global cap and no carry-over of stale fixture evidence.
        seen&=3u;lastFixture[0]=lastFixture[1]=0;
        first=available=offered=0;
    }
    void observe(FrameId frame,unsigned pass,unsigned changed){
        if((pass==7 || pass==8) && changed)lastFixture[pass-7]=frame;
    }
    unsigned available=0,stagedKinds=0;
    struct Pixel { unsigned x,y; float on,off; unsigned channel,kinds; };
    Pixel samples[576]{};
    unsigned count=0,width=0,height=0;
    struct Match { unsigned on=0,off=0,other=0,targetOn=0,targetOff=0,targetOther=0; };
    // Compare only separable hypotheses in the strongest darkened channel.
    // Native AA, HUD, particles and fades can invalidate either prediction.
    Match compare(const std::uint8_t* rgba,unsigned pitch)const{
        Match m{};
        for(unsigned i=0;i<count;++i){
            const auto& p=samples[i];
            float v=rgba[p.y*pitch+4*p.x+p.channel];
            const bool target=reason && p.kinds==reason;
            if(std::abs(v-p.on)<=2){++m.on;m.targetOn+=target;}
            else if(std::abs(v-p.off)<=2){++m.off;m.targetOff+=target;}
            else {++m.other;m.targetOther+=target;}
        }
        return m;
    }
    void record(unsigned i,unsigned ticket,bool fixed,const DW_Spatial::Result& on,
                const DW_Spatial::Result& off,unsigned kinds){
        if(count>=576 || i>=576 || on.tag!=(ticket|1u) || off.tag!=on.tag)return;
        float best=5;unsigned k=3;
        for(unsigned j=0;j<3;++j){
            float d=(off.rgb[j]-on.rgb[j])*255.f;
            if(d>best){best=d;k=j;}
        }
        if(k==3)return;
        const unsigned seed=fixed?1u:ticket>>1;
        samples[count++]={((i%32*32+(seed*13u)%31u+1u)*width)/1024u,
                          ((i/32*32+(seed*17u)%29u+1u)*height)/576u,
                          on.rgb[k]*255.f,off.rgb[k]*255.f,k,kinds};
    }
    FrameId lastArc=0,lastArcPair=0;
    bool arcPair(FrameId frame,unsigned kinds){
        // A missing AS or an empty GPU light list must not consume this slot.
        if(!(kinds&32u) || (lastArcPair && frame>=lastArcPair && frame-lastArcPair<45))return false;
        lastArcPair=frame;return true;
    }
    bool arcDue(FrameId frame,bool active){
        if(!active || (lastArc && frame>=lastArc && frame-lastArc<45))return false;
        lastArc=frame;return true;
    }
    FrameId lastDoor=0;
    bool doorDue(FrameId frame,bool moving){
        if(!moving || frame<lastDoor+15)return false;
        lastDoor=frame;return true;
    }
    bool eventDue(FrameId frame,bool event){
        if(!event || frame<lastEvent+45)return false;
        lastEvent=frame;return true;
    }
    void offer(FrameId frame,unsigned kinds){
        offered=frame;available=kinds&3u;
        for(unsigned j=0;j<2;++j)
            if(lastFixture[j] && frame>=lastFixture[j] && frame-lastFixture[j]<=150)
                available|=kinds&(4u<<j);
        if(!first)first=frame;
    }
    bool eligible(FrameId frame)const{
        // Reserve a slot for each source class. Never stage a quiet
        // frame just for a missing muzzle sample.
        return first && frame>=first+150 && frame>=last+75 && frame>=lastCopy+45 &&
            saved<4 && attempts<8 && (available&~seen);
    }
    void stage(FrameId frame,unsigned w,unsigned h){
        lastCopy=staged=frame;stagedKinds=available;width=w;height=h;count=reason=0;
    }
    void review(FrameId frame,unsigned flags,unsigned strong,unsigned kinds){
        if(frame!=staged)return;
        reviewed=frame;
        reason=0;
        if((flags&64) || !strong || count!=strong)return;
        const unsigned fresh=kinds&15u&~seen&stagedKinds;
        // Short-lived muzzle shadows take priority over daylight.
        reason=(fresh&2u)?2u:(fresh&4u)?4u:(fresh&8u)?8u:fresh;
    }
    void finish(FrameId frame,unsigned why,bool ok){
        ++attempts;last=frame;
        if(ok){++saved;seen|=why;}
    }
};
inline AutoEvidence& evidenceState(){static AutoEvidence state;return state;}
// The compact light SRV omits stationary recovery rows. Its native DXR
// consumers still need the current TLAS bit, even with no audit ticket.
constexpr unsigned hardMask=0x30100000u;
constexpr unsigned runtimeFlags(unsigned flags,bool requested,bool ready){
    return requested && ready && (flags&0x10000000u) ? flags|0x20100000u : flags;
}
constexpr bool hardActive(unsigned flags){return (flags&hardMask)==hardMask;}

struct HardSummary {
    unsigned clear=0,blocked=0,invalid=0,range=0,asymmetric=0;
    unsigned offBrush=0,hiddenNPC=0,brush=0,personal=0;
    unsigned signature=0;
    bool decode(unsigned word,unsigned lane,unsigned owner){
        if(!word)return true;
        const unsigned state=word&7u,tag=word>>3;
        if(!owner || owner>DW_Events::limit+ImpactPlan::capacity || !state || state>5 ||
           tag>63 || (state!=2 && tag))return false;
        clear+=state==1;blocked+=state==2;invalid+=state==3;range+=state==4;asymmetric+=state==5;
        brush+=tag==4;personal+=tag==8;offBrush+=tag==16;hiddenNPC+=tag==32;
        signature=signature*16777619u ^ ((lane<<22)|(owner<<9)|word);
        return true;
    }
};
struct Summary {
    HardSummary hard{};
    // OR across contributing sources per sampled receiver, including fully dark lanes.
    unsigned tested=0,occluded=0,modelBlocked=0,dynamicBlocker=0,guarded=0;
    unsigned compared=0, invalid=0, mismatch=0, positive=0;
    float peak=0, rgb[3]{};
    unsigned lane=0, ownerPlusOne=0;
    float first[3]{};
    unsigned lampPositive=0,lampMismatch=0,lampSurface=0,lampLane=0;
    float lampPeak=0,lampRGB[3]{};
    unsigned inRange=0,inCone=0,sunFacing=0,sunClear=0;
    unsigned sunSky=0,sunAux=0,sunVisible=0,sunPeak=0;
    void add(Pair p,unsigned ticket,unsigned i) {
        if (!ticket || p.clustered.ticket!=ticket || p.reference.ticket!=ticket) { ++invalid; return; }
        // Low 18 bits hold a surface or owner. Flags come from full traversal.
        const unsigned flags=p.lampReference.surfacePlusOne>>18;
        p.lampReference.surfacePlusOne&=0x3ffffu;
        // Bits 4..5 identify the first BSP sky. Bits 6..13 carry
        // quantized Lambert response only for unobstructed emitter hits.
        const unsigned hit=(flags>>4)&3u, response=flags>>6;
        if(((flags&2) && !(flags&1)) || ((flags&~3u) && !(flags&4)) ||
           hit==3 || (response && (hit!=1 || !(flags&8)))){++invalid;return;}
        sunSky+=hit==1;
        sunAux+=hit==2;
        sunVisible+=hit==1 && (flags&8);
        sunPeak=(std::max)(sunPeak,response);
        inRange+=flags&1;
        inCone+=(flags>>1)&1;
        sunFacing+=(flags>>2)&1;
        sunClear+=(flags>>3)&1;
        bool bad=false;
        float energy=0;
        for (int k=0;k<3;++k) {
            const float a=p.clustered.rgb[k], b=p.reference.rgb[k];
            if (!std::isfinite(a) || !std::isfinite(b) || a<0 || b<0) { ++invalid; return; }
            bad |= std::abs(a-b)>1e-5f*(1.f+b);
            energy+=a;
        }
        if (energy>0) {
            if (!p.ownerPlusOne || p.ownerPlusOne>DW_Events::limit+ImpactPlan::capacity) { ++invalid; return; }
            for (int k=0;k<3;++k)
                if (!(p.first[k]>=0 && p.first[k]<=p.clustered.rgb[k])) { ++invalid; return; }
            if (!(p.first[0]+p.first[1]+p.first[2]>0)) { ++invalid; return; }
        }
        const unsigned runtime=p.lamp.surfacePlusOne>>27;
        if(((runtime&2) && !(runtime&1)) || ((runtime&12) && !(runtime&2))){++invalid;return;}
        tested+=runtime&1;
        occluded+=(runtime>>1)&1;
        modelBlocked+=(runtime>>2)&1;
        dynamicBlocker+=(runtime>>3)&1;
        guarded+=(runtime>>4)&1;
        const unsigned hardWord=(p.lamp.surfacePlusOne>>18)&511u;
        p.lamp.surfacePlusOne&=0x3ffffu;
        if((hardWord && !energy) || !hard.decode(hardWord,i,p.ownerPlusOne)){++invalid;return;}
        float lampEnergy=0;
        bool lampBad=p.lamp.surfacePlusOne!=p.lampReference.surfacePlusOne;
        for(int k=0;k<3;++k){
            const float a=p.lamp.rgb[k],b=p.lampReference.rgb[k];
            if(!std::isfinite(a) || !std::isfinite(b) || a<0 || b<0 ||
               a>p.clustered.rgb[k]+1e-5f*(1.f+a) || b>p.reference.rgb[k]+1e-5f*(1.f+b)){
                ++invalid;return;
            }
            lampBad |= std::abs(a-b)>1e-5f*(1.f+b);
            lampEnergy+=a;
        }
        if((lampEnergy>0)!=(p.lamp.surfacePlusOne!=0) || p.lamp.surfacePlusOne>200000 ||
           p.lampReference.surfacePlusOne>200000){++invalid;return;}
        lampPositive+=lampEnergy>0;lampMismatch+=lampBad;
        if(lampEnergy>lampPeak){
            lampPeak=lampEnergy;lampLane=i;lampSurface=p.lamp.surfacePlusOne;
            std::memcpy(lampRGB,p.lamp.rgb,sizeof(lampRGB));
        }
        ++compared;
        mismatch+=bad;
        positive+=energy>0;
        if (energy>peak) {
            peak=energy; lane=i;
            ownerPlusOne=p.ownerPlusOne;
            std::memcpy(first,p.first,sizeof(first));
            std::memcpy(rgb,p.clustered.rgb,sizeof(rgb));
        }
    }
};
}
