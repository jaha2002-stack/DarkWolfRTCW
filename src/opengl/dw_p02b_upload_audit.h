#ifndef DW_P02B_UPLOAD_AUDIT_H
#define DW_P02B_UPLOAD_AUDIT_H
#include <cstddef>
#include <cstring>
inline bool DW_P02BCompareRows(const unsigned char* cpu, size_t cpuSize,
 const unsigned char* gpu, size_t gpuSize, size_t rowBytes, size_t pitch,
 size_t rows, size_t& mismatch)
{
 mismatch=0;
 if (!cpu || !gpu || !rowBytes || !rows || pitch<rowBytes ||
     rows>cpuSize/rowBytes || cpuSize!=rows*rowBytes ||
     rowBytes>gpuSize || (rows-1)>(gpuSize-rowBytes)/pitch) return false;
 for (size_t y=0;y<rows;++y) {
  if (std::memcmp(cpu+y*rowBytes,gpu+y*pitch,rowBytes)) {
   for(size_t x=0;x<rowBytes;++x)
    if(cpu[y*rowBytes+x]!=gpu[y*pitch+x]) { mismatch=y*rowBytes+x; return false; }
  }
 }
 mismatch=cpuSize; return true;
}
#endif
