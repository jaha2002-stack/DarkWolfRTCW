#pragma once
#include "dw_p04b.h"
#include <cmath>
namespace DW_P04F {
// v1: semantic 0..3, composition 4..7, estimated perceptual roughness
// 8..15, metal 16, shader features 17..28. No map or slot-specific rules.
enum Route : unsigned { Solid, Mask, Water, Glass, Smoke, Flame, Plus, Layer, SkyPass, Decal, Movie, Routes };
inline unsigned route(unsigned w){return (w>>4)&15u;}
inline bool valid(unsigned w){return (w>>29)==1 && (w&15) && route(w)<Routes && (w&0xff00);}
inline unsigned describe(unsigned c,unsigned features,bool liquid,bool decal,bool blended,bool plus,
                         const char* name,const char* image){
    using namespace DW_P04B;
    if(!c || c>15)return 0;
    char path[256]{};unsigned n=0;
    for(int i=0;i<2;i++){
        for(auto p=i?image:name;*p && n+3<sizeof(path);++p)
            path[n++]=*p>='A'&&*p<='Z'?char(*p+32):(*p=='\\'?'/':*p);
        path[n++]=' ';
    }
    const bool effect=blended || plus;
    unsigned r=(features&Sky)?SkyPass:decal?Decal:(features&Video)?Movie:
        liquid?Water:effect && std::strstr(path,"smoke")?Smoke:
        effect && (std::strstr(path,"flame")||token(path,"fire"))?Flame:
        c==11 || (effect && std::strstr(path,"glass") && !std::strstr(path,"models/players/"))?Glass:
        plus?Plus:blended?Layer:(features&Cutout)?Mask:Solid;
    constexpr unsigned rough[16]={0,180,198,208,160,96,226,150,160,210,176,32,200,217,106,68};
    unsigned q=r==Water?24:r==Glass?32:rough[c];
    return (1u<<29)|((features&4095)<<17)|(((c==5||c==14)&&r<=Mask)?65536u:0u)|(q<<8)|(r<<4)|c;
}
struct Channels {
    float albedo[3]{},normal[3]{},bakedCode[3]{},emissive[3]{};
    float roughness=0,metallic=0,opacity=0;
    unsigned mode=0,composition=0;
    bool preFog=false,baseOK=false,normalOK=false,opacityOK=false,emissionHint=false,emissionOK=false;
};
// Only independent linear RGB is albedo. bakedCode is the legacy combined
// response, not irradiance. Stage source alpha must include vertex modulation.
inline Channels resolve(unsigned w,const float* base,const float* bake,const float* n,
                        float stageAlpha=-1,const float* linearEmission=nullptr){
    Channels a{};
    if(!valid(w))return a;
    a.composition=route(w);a.roughness=float((w>>8)&255)/255.f;a.metallic=float((w>>16)&1);
    a.emissionHint=((w>>17)&DW_P04B::Emission)!=0;
    a.emissionOK=linearEmission!=nullptr;
    a.baseOK=base[3]==1;
    bool b=bake[3]==1 || bake[3]==2;
    double len=0;
    for(int i=0;i<3;i++){
        len+=double(n[i])*n[i];
        a.baseOK &= base[i]>=0 && base[i]<=1.001f;
        b &= std::isfinite(bake[i]) && bake[i]>=0;
        if(linearEmission)a.emissionOK &= std::isfinite(linearEmission[i]) && linearEmission[i]>=0;
    }
    a.normalOK=std::isfinite(len) && len>1e-8;
    a.mode=b?unsigned(bake[3]):0;
    // Separate pre-fog response in legacy code units, not scene-linear albedo.
    a.preFog=bake[3]==-1 || bake[3]==-2 || bake[3]==-.75f;
    for(int i=0;i<3;i++)a.preFog &= std::isfinite(bake[i]) && bake[i]>=0;
    for(int i=0;i<3;i++){
        if(a.normalOK)a.normal[i]=float(n[i]/std::sqrt(len));
        if(a.baseOK)a.albedo[i]=base[i];
        if(b || a.preFog)a.bakedCode[i]=bake[i];
        if(a.emissionOK)a.emissive[i]=linearEmission[i];
    }
    if(a.composition==Solid){a.opacityOK=true;a.opacity=1;}
    else if(stageAlpha>=0 && stageAlpha<=1 && a.composition!=Plus && a.composition!=SkyPass){
        a.opacityOK=true;a.opacity=stageAlpha;
    }
    return a;
}
// Sampled before legacy fog, never eligible for automatic replacement of
// scene radiance. In particular an invalidating overlay is not a lightmap.
enum class Response { Absent, Ready, PreFog, Overlay, Combine, Terrain, Invalid };
inline Response response(const float* v){
    if(v[3]==0)return Response::Absent;
    if(v[3]==-3)return Response::Overlay;
    if(v[3]==-4 || v[3]==-5)return Response::Combine;
    if(v[3]==-6 || v[3]==-.75f || v[3]==.125f)return Response::Terrain;
    for(unsigned i=0;i<3;i++)if(!std::isfinite(v[i]) || v[i]<0)return Response::Invalid;
    if(v[3]==-1 || v[3]==-2)return Response::PreFog;
    if(v[3]==1 || v[3]==2)return Response::Ready;
    return Response::Invalid;
}
// A raster sample is authoritative only for the primary covered pixel.
// Never use it to override ray traversal, another primitive or a shadow.
inline float rasterAlpha(float witness){
    return witness>=-2 && witness<=-1 ? -witness-1 : -1;
}
// Distinguish a displaced surface from an alpha boundary. These are
// diagnostic buckets, not tolerances used to change the alpha test.
inline unsigned loss(unsigned flags,float raster,float ray,float dz){
    if(std::fabs(dz)>.01f)return 2;
    if(raster>=0 && ((flags>>16)&7)==4 && std::fabs(ray-.5f)<=1.f/255.f &&
        std::fabs(raster-.5f)<=1.f/255.f)return 1;
    return 3;
}
struct DrawStats {
    unsigned pre=0,post=0,alpha=0,plus=0,other=0,depth=0,rejected=0,native=0,depthTest=0,multiply=0;
    void record(bool after,bool output,bool test,bool write,unsigned role){
        if(after)++post;else ++pre;
        native+=output;depth+=write;depthTest+=test;
        rejected+=!output && role==12;
    }
};
struct Audit {
    unsigned terrainStack=0,terrainInvalid=0,preFog=0,preFogUnlit=0,blocked=0,combine=0,terrain=0,absent=0,malformed=0,coverage=0;
    unsigned bad=0,noBase=0,noBake=0,baked=0,unbaked=0,unlit=0,metal=0,unknownAlpha=0,
        normalFallback=0,emissionHint=0,overlay=0,invalidTransmission=0;
    void add(unsigned w,unsigned semantic,unsigned flags,const float* base,const float* bake,const float* n,const float* atmos){
        if(!valid(w)||(w&15)!=semantic){++bad;return;}
        float alpha=route(w)==Mask?rasterAlpha(n[3]):-1.f;
        coverage+=alpha>=0;
        const auto a=resolve(w,base,bake,n,alpha);
        metal+=a.metallic==1;unknownAlpha+=!a.opacityOK;normalFallback+=!a.normalOK;
        emissionHint+=a.emissionHint;
        invalidTransmission+=!(atmos[3]>=0 && atmos[3]<=1);
        overlay+=atmos[3]<1;
        if((flags&3)==2)++unlit;
        else if(!a.baseOK)++noBase;
        else if(!a.mode){
            ++noBake;
            switch(response(bake)){
            case Response::PreFog:++preFog;preFogUnlit+=bake[3]==-2;break;
            case Response::Overlay:++blocked;break;
            case Response::Combine:++combine;break;
            case Response::Terrain:++terrain;
                if(a.preFog)++terrainStack;else ++terrainInvalid;
                break;
            case Response::Absent:++absent;break;
            default:++malformed;break;
            }
        }
        else if(a.mode==1)++baked;
        else ++unbaked;
    }
};
}
