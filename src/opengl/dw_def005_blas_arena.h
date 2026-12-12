#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
namespace DW_BLAS {
using Size = uint64_t;
constexpr Size Alignment = 256, InputAlignment = 16, PageLimit = 64ull * 1024 * 1024;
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
