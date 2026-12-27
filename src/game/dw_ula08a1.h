#pragma once
#include <cmath>
#include <cstring>
namespace DW_Provenance {
// Only independent RGB. No implicit permission to replace a blend, coverage or lightmap.
inline bool opaque(unsigned role,bool second,bool depth,bool blend,bool alpha,bool offset,bool full){
    return ((role==2 && second) || ((role==1 || role==8) && !second)) &&
        depth && !blend && !alpha && !offset && full;
}
enum Cause:unsigned {NoWriter,NoStage,Gloss,Blended,Partial,NoTexture,Format,NonPot,
    AlphaMips,Budget,Upload,StageMismatch,LowCoverage,Untextured,Other,SpecialView,SkyDecal,Sort,DepthDetail,Tint,UV,Role,Lightmap,Complex,Secondary,Terrain,Count};
inline unsigned& rejection(){static thread_local unsigned v=0;return v;}
inline unsigned stageFailure(const char* reason){
    if(!std::strcmp(reason,"special_view"))return SpecialView;
    if(!std::strcmp(reason,"sky_or_decal"))return SkyDecal;
    if(!std::strcmp(reason,"late_or_blended_sort"))return Sort;
    if(!std::strcmp(reason,"blend_depth_detail"))return DepthDetail;
    if(!std::strcmp(reason,"intrinsic_tint_or_emission_unknown"))return Tint;
    if(!std::strcmp(reason,"nonbase_or_special_uv"))return UV;
    if(!std::strcmp(reason,"role_or_upload_transform"))return Role;
    if(!std::strcmp(reason,"secondary_stage"))return Secondary;
    if(!std::strcmp(reason,"complex_multistage"))return Complex;
    if(std::strstr(reason,"lightmap"))return Lightmap;
    if(std::strstr(reason,"terrain"))return Terrain;
    return NoStage;
}
struct Pose{
    float v[14]{};
    int width=0,height=0;
    bool same(const Pose& b)const{
        if(width!=b.width || height!=b.height || width<=0 || height<=0)return false;
        for(int i=0;i<14;++i)
            if(!(std::abs(v[i]-b.v[i])<=(i<3?.02f:.00005f)))return false;
        return true;
    }
};
// Render and client share the native non-SMP thread. Advance only on a completed save.
struct Pair {
    unsigned phase=0,age=0,attempts=0,pending=0;
    Pose reference{};
    bool legacy()const{return phase==1 || phase==2;}
    void finish(bool saved){
        if(!pending)return;
        if(saved && pending==2)phase=5;
        else if(saved)phase=3;
        else phase=attempts<3?1:6;
        pending=age=0;
    }
    unsigned next(const Pose& p){
        if(phase>=5)return 0;
        if(pending){if(++age>=30)finish(false);return 0;}
        if(phase==0){if(++age>=180){phase=1;age=0;}return 0;}
        if(phase==1 && ++age>=20){
            reference=p;age=0;++attempts;phase=2;return pending=1;
        }
        if(phase==3 && ++age>=12){
            if(!reference.same(p)){phase=attempts<3?1:6;age=0;return 0;}
            age=0;phase=4;return pending=2;
        }
        return 0;
    }
};
inline Pair& pairState(){static Pair p{};return p;}
}
