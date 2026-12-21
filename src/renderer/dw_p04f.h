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
    bool baseOK=false,normalOK=false,opacityOK=false,emissionHint=false,emissionOK=false;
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
    for(int i=0;i<3;i++){
        if(a.normalOK)a.normal[i]=float(n[i]/std::sqrt(len));
        if(a.baseOK)a.albedo[i]=base[i];
        if(b)a.bakedCode[i]=bake[i];
        if(a.emissionOK)a.emissive[i]=linearEmission[i];
    }
    if(a.composition==Solid){a.opacityOK=true;a.opacity=1;}
    else if(stageAlpha>=0 && stageAlpha<=1 && a.composition!=Plus && a.composition!=SkyPass){
        a.opacityOK=true;a.opacity=stageAlpha;
    }
    return a;
}
struct Audit {
    unsigned bad=0,noBase=0,noBake=0,baked=0,unbaked=0,unlit=0,metal=0,unknownAlpha=0,
        normalFallback=0,emissionHint=0,overlay=0,invalidTransmission=0;
    void add(unsigned w,unsigned semantic,unsigned flags,const float* base,const float* bake,const float* n,const float* atmos){
        if(!valid(w)||(w&15)!=semantic){++bad;return;}
        const auto a=resolve(w,base,bake,n);
        metal+=a.metallic==1;unknownAlpha+=!a.opacityOK;normalFallback+=!a.normalOK;
        emissionHint+=a.emissionHint;
        invalidTransmission+=!(atmos[3]>=0 && atmos[3]<=1);
        overlay+=atmos[3]<1;
        if((flags&3)==2)++unlit;
        else if(!a.baseOK)++noBase;
        else if(!a.mode)++noBake;
        else if(a.mode==1)++baked;
        else ++unbaked;
    }
};
}
