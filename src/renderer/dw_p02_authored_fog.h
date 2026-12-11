#pragma once
#include <cmath>
namespace DW_AuthoredFog {
// Original material values from pak0 scripts/sky.shader, compared with
// sp_pak9 override and BSP worldspawn fogclip. Restore only the exact
// known replacement signature; custom and already-correct shaders unchanged.
struct Entry { const char* name; float r,g,b,distance; };
constexpr Entry original[] = {
 {"textures/skies/sky_norway",0.4f,0.4f,0.45f,2700.0f},
 {"textures/skies/sky_tram",0.4f,0.4f,0.45f,2700.0f},
 {"textures/skies/sky_dark",0.09f,0.09f,0.13f,2400.0f},
 {"textures/skies/sky_dig",0.09f,0.09f,0.13f,2400.0f}
};
inline char lower(char c){return c>='A'&&c<='Z'?char(c+'a'-'A'):c;}
inline bool same(const char* a,const char* b){
 if(!a||!b)return false;
 while(*a&&*b&&lower(*a)==lower(*b)){++a;++b;}
 return *a==0&&*b==0;
}
inline bool restore(const char* name,float* rgb,float& density){
 if(!rgb||std::fabs(density-0.000375f)>0.00000001f||
    std::fabs(rgb[0]-0.15f)>0.000001f||std::fabs(rgb[1]-0.15f)>0.000001f||
    std::fabs(rgb[2]-0.155f)>0.000001f)return false;
 for(const auto& e:original)if(same(name,e.name)){
  rgb[0]=e.r;rgb[1]=e.g;rgb[2]=e.b;density=e.distance;return true;
 }
 return false;
}
}
