#include "../src/opengl/dw_p02b_upload_audit.h"
#include <cstdio>
#include <cstdlib>
static void check(bool x,const char* msg){if(!x){std::fprintf(stderr,"FAIL %s\n",msg);std::exit(1);}}
int main(){
 unsigned char cpu[24]={1,2,3,4,10,11,12,13,21,22,23,24,31,32,33,34,41,42,43,44,51,52,53,54};
 unsigned char gpu[512]={};std::memcpy(gpu,cpu,12);std::memcpy(gpu+256,cpu+12,12);
 size_t m=0;check(DW_P02BCompareRows(cpu,24,gpu,512,12,256,2,m)&&m==24,"odd width");
 gpu[259]^=1;check(!DW_P02BCompareRows(cpu,24,gpu,512,12,256,2,m)&&m==15,"alpha mismatch");gpu[259]^=1;
 check(!DW_P02BCompareRows(cpu,24,gpu,267,12,256,2,m),"truncation");
 check(!DW_P02BCompareRows(cpu,24,gpu,512,12,8,2,m),"invalid pitch");
 check(!DW_P02BCompareRows(cpu,23,gpu,512,12,256,2,m),"invalid CPU size");
 std::memcpy(gpu,cpu+12,12);check(!DW_P02BCompareRows(cpu,24,gpu,512,12,256,2,m)&&m==0,"orientation");
 unsigned char bc[16]={};check(DW_P02BCompareRows(bc,16,bc,16,16,256,1,m),"BC block row");
 std::puts("P02B_FORMAT_UNIT PASS row pitch, alpha, orientation, bounds, block rows");
}
