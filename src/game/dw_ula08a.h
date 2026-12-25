#pragma once
#include <cmath>
namespace DW_Composition {
enum class Policy { Blocked, Native, Preserve, Hybrid, Replacement, Visual };
enum class Receiver { World, Model, Weapon, Translucent, Particle };
inline const char* name(Policy p){
    switch(p){
    case Policy::Native:return "runtime-native";
    case Policy::Preserve:return "baked-only";
    case Policy::Hybrid:return "baked-associated-hybrid";
    case Policy::Replacement:return "reconstructed-replacement";
    case Policy::Visual:return "emissive-only";
    default:return "blocked";
    }
}
// One owner. The hybrid path modulates the accepted response, never adds
// reconstructed flux. This stage has no per-emitter baked decomposition.
enum class Route { Keep, Existing, Modulate };
inline Route resolve(Policy p,Receiver receiver,bool submitted,bool worldReady,bool trusted){
    if(p==Policy::Native && submitted)return Route::Existing;
    if(p==Policy::Hybrid && !submitted && trusted && worldReady &&
       (receiver==Receiver::World || receiver==Receiver::Model))return Route::Modulate;
    return Route::Keep;
}
struct Evidence {
    unsigned reason[8]{},kind[16]{},geo[4]{},weapon=0,fog=0,taggedBake=0,decoded=0,invalid=0;
    void add(float v){
        if(!std::isfinite(v)||v<4096.f||v>=8192.f||float(unsigned(v))!=v || !(unsigned(v)&7u)){
            ++invalid;return;
        }
        const unsigned word=unsigned(v);
        ++reason[word&7u];++kind[(word>>3)&15u];++geo[(word>>7)&3u];
        weapon+=(word>>9)&1u;fog+=(word>>10)&1u;taggedBake+=(word>>11)&1u;++decoded;
    }
};
}
