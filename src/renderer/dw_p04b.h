#pragma once
#include <cstdint>
#include <cstring>
namespace DW_P04C {
constexpr unsigned pack(unsigned tag,unsigned id,unsigned epoch){
    return (tag&63u)|((id<=2048?id:0u)<<6)|((epoch&63u)<<18);
}
constexpr unsigned material(unsigned word){return (word>>6)&4095u;}
constexpr bool valid(unsigned word,unsigned expected,unsigned primitive,unsigned count){
    return word==expected && material(word)>0 && material(word)<=2048 && primitive<count;
}
}
namespace DW_P04B {
// CPU: shader slot + 1, zero is unbound. A slot is local to one shader table.
// Persistent matches use the canonical shader name and stage/resource signature.
enum Feature : unsigned { Cutout=1, Blend=2, Add=4, Environment=8, Animated=16,
    Baked=32, Vertex=64, Emission=128, Video=256, Transformed=512, Sky=1024, Pulsed=2048 };
struct Signature {
    std::uint64_t value=14695981039346656037ULL;
    void octet(unsigned x){value=(value^(x&255u))*1099511628211ULL;}
    void word(unsigned x){for(unsigned i=0;i<32;i+=8)octet(x>>i);}
    void path(const char* p){
        for(;*p;p++){
            unsigned char c=*p;
            octet(c=='\\'?'/':(c>='A' && c<='Z'?c+32:c));
        }
        octet(0);
    }
};
inline bool letter(char c){return (c>='a'&&c<='z') || (c>='A'&&c<='Z');}
inline bool token(const char* s,const char* key){
    const auto n=std::strlen(key);
    for(const char* p=s;(p=std::strstr(p,key))!=nullptr;++p)
        if((p==s || !letter(p[-1])) && !letter(p[n]))return true;
    return false;
}
inline unsigned hint(const char* name){
    char buf[128];unsigned len=0;
    for(;*name && len+1<sizeof(buf);++name){
        char c=*name;
        buf[len++]=c=='\\'?'/':(c>='A'&&c<='Z'?char(c+32):c);
    }
    buf[len]=0;
    const char* p=std::strrchr(buf,'/');p=p?p+1:buf;
    if(token(p,"glass")||token(p,"windowpane")||token(p,"glas"))return 11;
    if(token(p,"brick")||token(p,"bricks")||token(p,"brickwall"))return 3;
    if(token(p,"oak")||token(p,"pinewood")||token(p,"boards")||token(p,"board")||
       token(p,"parquet")||token(p,"crate")||token(p,"barrelwood")||token(p,"wooden")||
       token(p,"wood")||token(p,"planks")||token(p,"wdoor"))return 4;
    if(token(p,"brass")||token(p,"copper")||token(p,"chrome")||token(p,"bronze")||
       token(p,"aluminium")||token(p,"rust")||token(p,"vent")||token(p,"rail")||
       token(p,"meshmetal")||token(p,"metal")||token(p,"steel")||token(p,"iron"))return 5;
    if(token(p,"marble")||token(p,"granite")||token(p,"slate")||token(p,"stone")||
       token(p,"limestone")||token(p,"cobble")||token(p,"cobblestone")||token(p,"sandstone")||
       token(p,"cement")||token(p,"masonry")||token(p,"stucco")||token(p,"concrete"))return 2;
    if(token(p,"rug")||token(p,"curtain")||token(p,"canvas")||token(p,"tapestry"))return 6;
    if(token(p,"grass")||token(p,"leaves")||token(p,"fern")||token(p,"ivy"))return 10;
    if(token(p,"bark")||token(p,"trunk"))return 13;
    if(token(p,"snow"))return 9;
    if(std::strstr(buf,"/metal_misc/")||std::strstr(buf,"/metal/"))return 5;
    if(std::strstr(buf,"/wood/")||std::strstr(buf,"/wood_misc/"))return 4;
    if(std::strstr(buf,"/stone/")||std::strstr(buf,"/rock/"))return 2;
    return 1;
}
inline unsigned legacyClass(unsigned optical,unsigned explicitClass,unsigned features,
                         const char* shader,const char* resource){
    unsigned c=explicitClass?explicitClass:optical;
    if(!explicitClass && !(features&Sky) && (c==1||c==2)){
        const unsigned h=hint(shader);
        if(c==1)c=h==1?hint(resource):h;
        else if(h==3)c=3;
    }
    return c==5 && (features&Cutout)?14:c;
}
// Verified stock resource stems. Check both names so a remapped shader
// cannot silently inherit a classification from a different image.
inline bool stem(const char* path,const char* key){
    for(;*key;++key){
        char c=*path++;
        if(c>='A'&&c<='Z')c=char(c+32);
        if((c=='\\'?'/':c)!=*key)return false;
    }
    return !*path || *path=='.';
}
inline unsigned classify(unsigned optical,unsigned explicitClass,unsigned features,
                         const char* shader,const char* resource){
    const unsigned old=legacyClass(optical,explicitClass,features,shader,resource);
    if(features&(Sky|Video|Add|Animated))return old;
    // Footstep flags can describe the ground under the surface.
    if(explicitClass==10 && optical==2 && !(features&(Cutout|Blend)) &&
       hint(shader)==2 && hint(resource)==2)return 2;
    if(old!=1 || explicitClass)return old;
    struct Entry{const char* path;unsigned type;};
    static constexpr Entry verified[]={
        {"textures/tree/branch_pine5",10},
        {"textures/tree/branch_pine5a",10},
        {"textures/tree/branch_pine6",10},
        {"textures/tree/ivy_c03a",10},
        {"textures/tree/snowtree_c02a",10},
        {"textures/tree/tree_m07_lod",10},
        {"textures/tree/tree_m08",10},
        {"textures/tree/tree_m08_lod",10},
        {"textures/tree/tree_m08snow",10},
        {"textures/tree/weed_c01",10},
        {"textures/tree/pine_trunk_m01",13},
        {"textures/tree/pine_trunk_m02",13},
        {"textures/tree/trunck3",13},
        {"textures/tree/trunck3a",13},
        {"textures/tree/trunck3asnow",13},
        {"textures/tree/trunck3snow",13},
        {"textures/chat/chateau_c05",2},
        {"textures/nxlab/xlab_m01",2},
        {"textures/nxlab/xlab_m03",2},
        {"textures/town_floor/floor_c02",2},
        {"textures/town_roof/roof_c04dm",2},
        {"textures/town_roof/roof_c05",2},
        {"textures/village/vill_c01adm",2},
        {"textures/village/vill_c02dm",2},
        {"textures/xlab_floor/xfloor_c03b",2},
        {"textures/xlab_floor/xfloor_c07",2},
        {"textures/decals/drain",5},
        {"textures/miltary_wall/miltary_m04",5},
        {"textures/miltary_wall/mroof_m01a",5},
        {"textures/nxlab/ndoor_m01",5},
        {"textures/nxlab/ndoor_m02",5},
        {"textures/nxlab/xlab_m02",5},
        {"textures/nxlab/xlab_m04",5},
        {"textures/xlab_door/xdoor_m01",5},
        {"textures/xlab_door/xdoor_m01f",5},
        {"textures/chat/bedlinen_c02",6},
        {"textures/chat/bedlinenpillow_c02",6},
        {"textures/snow/s_roof_c04dm",9},
        {"textures/awf/awf_w_m12",2},
        {"textures/awf/awf_w_m2",2},
        {"textures/awf/awf_w_m6",2},
        {"textures/awf/awf_w_m7",2},
        {"textures/castle_wall/castle_c46_on_grid",2},
        {"textures/castle_wall/castle_grid_c19m",2},
        {"textures/crypt/crypt_tablet_01",2},
        {"textures/rubble/debri_m01",2},
        {"textures/rubble/debri_m01d",2},
        {"textures/rubble/debri_m01e",2},
        {"textures/rubble/rub_wall_m03b",2},
        {"textures/town_wall/town_c22a1burn",2},
        {"textures/castle_door/door_c16",4},
        {"textures/chat/wd_sr_va7",4},
        {"textures/rubble/floor_m01",4},
        {"textures/town_door/door_c03b",4},
        {"textures/alpha/truss_m06",5},
        {"textures/alpha/truss_m06a",5},
        {"textures/props/controlpanel_c02",5},
        {"textures/props/controlpanel_c03",5},
    };
    for(const auto& e:verified)
        if(stem(resource,e.path) && stem(shader,e.path))
            return e.type==5 && (features&Cutout)?14:e.type;
    return old;
}
// The draw constant stays an exact integer representable by binary32.
// Bits 0..6 are the accepted optical flags, 7..10 semantic class, 11..21 slot.
constexpr unsigned draw(unsigned flags,unsigned slot,unsigned semantic){
    return (flags&127u)|((semantic&15u)<<7)|((slot&2047u)<<11);
}
}

#include <cmath>
namespace DW_P04D {
template<class Target,class Mesh>
inline bool aim(Target& t,const Mesh& m,const float* tr,unsigned serial){
    const auto& indices=m.indicesCpu;const auto& verts=m.verticesCpu;
    const unsigned count=unsigned(indices.size()/3);if(!count)return false;
    for(unsigned attempt=0;attempt<4;attempt++){
        unsigned start=3*((serial*17+attempt)%count);
        float pts[3][3]{};
        for(unsigned j=0;j<3;j++){
            auto k=indices[start+j];if(k>=verts.size())return false;
            auto v=verts[k].xyz;
            for(int axis=0;axis<3;++axis){
                auto a=tr+axis*4;
                pts[j][axis]=a[0]*v[0]+a[1]*v[1]+a[2]*v[2]+a[3];
            }
        }
        float e[3],f[3];
        for(int k=0;k<3;k++){e[k]=pts[1][k]-pts[0][k];f[k]=pts[2][k]-pts[0][k];}
        float len=0;
        for(int k=0;k<3;k++){
            int i=(k+1)%3,j=(k+2)%3;
            t.direction[k]=e[i]*f[j]-e[j]*f[i];len+=t.direction[k]*t.direction[k];
        }
        if(!std::isfinite(len)||len<1.e-10f)continue;
        for(int k=0;k<3;k++){
            t.direction[k]/=sqrtf(len);
            t.origin[k]=(pts[0][k]+pts[1][k]+pts[2][k])/3.f-t.direction[k]*0.05f;
            if(!std::isfinite(t.origin[k]))return false;
        }
        return true;
    }
    return false;
}
}

namespace DW_P04E2 {
// One segment per raster grid cell. GPU byte offsets are checked at compile time.
struct Segment {
    float origin[3],distance,dir[3],spec;
    unsigned serial,status,rawDone,alphaDone,waterStatus,contributors;
    float totalEnergy;
    unsigned reserved;
    bool complete(unsigned expected) const {
        return expected && serial==expected && rawDone==expected && alphaDone==expected;
    }
};
constexpr unsigned segmentBase=84480,gridCells=32*18;
constexpr unsigned segmentOffset(unsigned i){return segmentBase+i*sizeof(Segment);}
constexpr unsigned batchEnd(unsigned cursor,unsigned count){
    return cursor>=count || count-cursor<=4 ? count : cursor+4;
}
constexpr bool sameFramePair(unsigned epoch,unsigned prevEpoch,unsigned serial,unsigned prevSerial,
                             std::uint64_t frame,std::uint64_t prevFrame){
    return epoch==prevEpoch && serial!=0 && serial==prevSerial+1 && frame>prevFrame && frame-prevFrame==16;
}
// RTCW stretches about the texture center. Singular waves stay unsupported.
inline bool stretch(float* st,float wave){
    if(!std::isfinite(wave) || std::abs(wave)<1.e-6f)return false;
    const float scale=1.f/wave,offset=.5f-.5f*scale;
    for(unsigned j=0;j<2;++j)st[j]=st[j]*scale+offset;
    return true;
}
}
