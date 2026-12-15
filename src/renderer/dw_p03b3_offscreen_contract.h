#pragma once
namespace DW_P03B3 {
constexpr int viewLimit=512;
constexpr int frameLimit=2048;
inline bool queueRoom(int viewCount,int frameCount){
    return viewCount>=0 && frameCount>=0 && viewCount<viewLimit && frameCount<frameLimit;
}
enum class Exclusion { eligible, sky, overlay, additive, blendOrNoDepth, noStage, legacyShadow, invalidEntity, unsupportedSurface };
}
