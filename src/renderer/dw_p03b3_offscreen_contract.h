#pragma once
namespace DW_P03B3 {
constexpr int viewLimit=512;
constexpr int frameLimit=2048;
inline bool queueRoom(int viewCount,int frameCount){
    return viewCount>=0 && frameCount>=0 && viewCount<viewLimit && frameCount<frameLimit;
}
// Single main views can borrow unused frame capacity. Never advance past
// the actual frame arena or alter a range already submitted by another view.
inline bool canAppend(int count,int used,bool complete){
    return complete ? count>=0 && count<=used && used<frameLimit : queueRoom(count,used);
}
enum Rank { object=0, attachment=1, body=2 };
template<class ReadRank>
inline int victim(int count,int incoming,ReadRank rank){
    if(count<=0 || count>frameLimit || incoming<=object)return -1;
    int best=-1,limit=incoming;
    for(int i=count-1;i>=0;--i){
        const int r=rank(i);
        if(r<limit){limit=r;best=i;if(r==object)break;}
    }
    return best;
}
enum class Exclusion { eligible, sky, overlay, additive, blendOrNoDepth, noStage, legacyShadow, invalidEntity, unsupportedSurface };
}
