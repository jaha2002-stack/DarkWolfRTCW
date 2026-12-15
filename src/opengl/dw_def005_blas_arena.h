#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
namespace DW_BLAS {
using Size = uint64_t;
constexpr Size Alignment = 256, InputAlignment = 16, PageLimit = 64ull * 1024 * 1024;
// P02B.9B: conservative permission checks; never bypass a ray consumer,
 // diagnostic capture, invalid AS or bounded retirement maintenance.
constexpr bool deferUnusedAS(unsigned mode,bool qualified,bool validAS,bool rayConsumer,bool capture,size_t retained){
    return mode<=3u && (mode&1u)!=0u && qualified && validAS && !rayConsumer && !capture && retained<64;
}
constexpr bool queueRaster(unsigned mode,bool qualified,bool sameQueue,bool capture){
    return mode<=3u && (mode&2u)!=0u && qualified && sameQueue && !capture;
}
constexpr bool combatReuse(unsigned mode){return mode<=3u && (mode&1u)!=0u;}
constexpr bool combatPool(unsigned mode,bool pooled){return pooled && mode<=3u && (mode&2u)!=0u;}
constexpr bool canRefit(bool built,bool forceFull,bool allowUpdate,bool source,Size capacity,Size required){
    return built && !forceFull && allowUpdate && source && capacity>=required && required>0;
}
constexpr int destinationSlot(int current,bool built,bool allowUpdate){return built && allowUpdate?(current&1)^1:current&1;}
constexpr bool cacheMatches(uint32_t oldV,uint32_t oldI,uint32_t oldB,uint32_t oldG,
    uint32_t v,uint32_t i,uint32_t b,uint32_t g){
    return oldV==v && oldI==i && oldB==b && oldG==g;
}
constexpr bool retainDynamicUpload(bool pooledDynamic,size_t staticCount,Size size){
    return pooledDynamic && staticCount==0 && size<=16ull*1024*1024;
}
inline bool align(Size bytes, Size a, Size& out) {
    if (!a || (a & (a-1)) || bytes > UINT64_MAX-(a-1)) return false;
    out = (bytes+a-1)&~(a-1); return true;
}
inline bool append(Size& used, Size bytes, Size a, Size& offset) {
    Size start;
    if (!align(used,a,start) || bytes > UINT64_MAX-start) return false;
    offset=start; used=start+bytes; return true;
}
inline bool resultSlice(std::vector<Size>& pages, Size bytes, size_t& page, Size& offset) {
    Size size;
    if (!align(bytes,Alignment,size) || !size) return false;
    if (pages.empty() || pages.back()>PageLimit || size>PageLimit-pages.back()) pages.push_back(0);
    page=pages.size()-1; return append(pages.back(),size,Alignment,offset);
}
inline Size addScratchBudget(Size total, Size bytes) {
    return total>=PageLimit || bytes>=PageLimit-total ? PageLimit : total+bytes;
}
inline bool scratchSlice(Size capacity, Size size, Size& cursor, Size& offset, bool& wrap) {
    if (!size || size>capacity || cursor>capacity || ((capacity|size|cursor)&(Alignment-1))) return false;
    wrap=size>capacity-cursor; if(wrap)cursor=0;
    offset=cursor; cursor+=size; return true;
}
}
