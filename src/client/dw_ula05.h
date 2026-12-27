#pragma once
#include "dw_ula01.h"
#include "../game/dw_ula08a.h"

// One synchronous SP submission, not a second light list. RE_AddLightToScene
// can reject before glRaytracingLightingAddLight, so tag only a successful push.
// The client, renderer and GL adapter link into WolfSP. No DLL ABI changes.
namespace DW_Direct {
constexpr unsigned Limit = DW_StaticLight::Capacity;
struct Batch {
    const DW_ULA::Frame* frame = nullptr; // static client frame, valid until next begin/reset
    bool enabled = false;
    int submitting = -1;
    unsigned short tags[Limit]{}; // CPU light index -> entity + 1, zero = unrelated

    void begin(bool on) {
        frame = nullptr;
        submitting = -1;
        if (on) std::memset(tags, 0, sizeof(tags));
        enabled = on;
    }
    void accepted(unsigned index) {
        if (enabled && index < Limit)
            tags[index] = submitting >= 0 && submitting < DW_ULA::Capacity ? submitting + 1 : 0;
    }
    void publish(const DW_ULA::Frame& f) {
        frame = nullptr;
        if (!enabled || !f.epoch || !f.serial || f.count <= 0 || f.count > DW_ULA::Capacity) return;
        // SV_DWCollectStationaryLights emits strictly increasing entity numbers.
        for (int i=0; i<f.count; ++i) {
            const auto& l = f.lights[i];
            if (l.id.epoch != f.epoch || !l.id.generation || l.id.owner != l.state.entity ||
                l.id.owner < 0 || l.id.owner >= DW_ULA::Capacity ||
                (i && f.lights[i-1].id.owner >= l.id.owner)) return;
        }
        frame = &f;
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

struct Routing {
    unsigned seen[DW_ULA::Capacity/32]{};
    unsigned bound=0, duplicates=0, fallback=0;
    DW_ULA::LightID first{};
    // Called after scene admission and sorting. Leave ambiguous or divergent
    // submissions untouched. The point-only halfWidth field labels GPU probes.
    template<class Point>
    void bind(const Batch& b, unsigned index, Point& point) {
        if (!b.enabled || index>=Limit || !b.tags[index]) return;
        const auto* l=b.find(index);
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
    }
};

// Disjoint tail of the existing fenced diagnostic UAV. No extra dispatch.
struct Probe { float rgb[3]; unsigned ticket; };
struct Pair { Probe clustered, reference; float first[3]; unsigned ownerPlusOne; };
static_assert(sizeof(Pair)==48,"ULA05 probe layout");
struct Summary {
    unsigned compared=0, invalid=0, mismatch=0, positive=0;
    float peak=0, rgb[3]{};
    unsigned lane=0, ownerPlusOne=0;
    float first[3]{};
    void add(const Pair& p,unsigned ticket,unsigned i) {
        if (!ticket || p.clustered.ticket!=ticket || p.reference.ticket!=ticket) { ++invalid; return; }
        bool bad=false;
        float energy=0;
        for (int k=0;k<3;++k) {
            const float a=p.clustered.rgb[k], b=p.reference.rgb[k];
            if (!std::isfinite(a) || !std::isfinite(b) || a<0 || b<0) { ++invalid; return; }
            bad |= std::abs(a-b)>1e-5f*(1.f+b);
            energy+=a;
        }
        if (energy>0) {
            if (!p.ownerPlusOne || p.ownerPlusOne>DW_ULA::Capacity) { ++invalid; return; }
            for (int k=0;k<3;++k)
                if (!(p.first[k]>=0 && p.first[k]<=p.clustered.rgb[k])) { ++invalid; return; }
            if (!(p.first[0]+p.first[1]+p.first[2]>0)) { ++invalid; return; }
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
