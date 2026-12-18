#pragma once
#include <cstdint>
#include <cstring>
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
inline unsigned classify(unsigned optical,unsigned explicitClass,unsigned features,
                         const char* shader,const char* resource){
    unsigned c=explicitClass?explicitClass:optical;
    if(!explicitClass && !(features&Sky) && (c==1||c==2)){
        const unsigned h=hint(shader);
        if(c==1)c=h==1?hint(resource):h;
        else if(h==3)c=3;
    }
    return c==5 && (features&Cutout)?14:c;
}
// The draw constant stays an exact integer representable by binary32.
// Bits 0..6 are the accepted optical flags, 7..10 semantic class, 11..21 slot.
constexpr unsigned draw(unsigned flags,unsigned slot,unsigned semantic){
    return (flags&127u)|((semantic&15u)<<7)|((slot&2047u)<<11);
}
}
