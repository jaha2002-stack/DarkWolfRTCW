#pragma once
#include <cstdint>
#include <tuple>
namespace DW_P03C {
constexpr unsigned magic=0x50334300u;
constexpr unsigned capacity=2048;
struct Key {
    int number,role,model,skin,shader,skinNum;
    unsigned generation;
    bool operator<(const Key& o) const {
        return std::tie(number,role,model,skin,shader,skinNum,generation) <
               std::tie(o.number,o.role,o.model,o.skin,o.shader,o.skinNum,o.generation);
    }
};
inline bool valid(unsigned tag,unsigned generation,int number,int maxEntities){
    return (tag&0xffffff00u)==magic && (tag&255u)>=1 && (tag&255u)<=159 &&
        generation!=0 && number>=0 && number<maxEntities;
}
inline bool consecutive(std::uint64_t previous,std::uint64_t now){
    return previous!=0 && now>previous && now-previous==1;
}
inline bool room(unsigned count){return count<capacity;}
inline bool expired(std::uint64_t seen,std::uint64_t now){return seen!=0 && now>seen && now-seen>=900;}
}
