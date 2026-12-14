#pragma once
namespace DW_LightVisibility {
constexpr int ClientSnapshotLimit=256;
constexpr int ReservedSlots=16;
constexpr int ExtraLimit=16;
constexpr bool canAppend(int count,int added){
 return count>=0 && added>=0 && count<ClientSnapshotLimit-ReservedSlots && added<ExtraLimit;
}
constexpr bool validRadius(float radius){return radius>0.0f && radius<=4096.0f;}
inline bool clusterVisible(const unsigned char* pvs,int cluster){
 return pvs && cluster>=0 && (pvs[cluster>>3]&(1<<(cluster&7)))!=0;
}
}
