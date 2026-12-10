#include "../src/renderer/dw_p02b_cutout_mips.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
static void check(bool ok,const char* why){if(!ok){std::fprintf(stderr,"FAIL %s\n",why);std::exit(1);}}
int main(){
 for(int w=1;w<=64;w*=2)for(int h=1;h<=64;h*=2)for(int a: {0,255}){
  std::vector<unsigned char> data(size_t(w)*h*4+16,199);
  for(int i=0;i<w*h;++i){data[4*i]=120;data[4*i+1]=60;data[4*i+2]=30;data[4*i+3]=a;}
  int x=w,y=h;
  while(x>1||y>1){
   R_P02ACutoutMip(data.data(),x,y);x=x>1?x/2:1;y=y>1?y/2:1;
   for(int i=0;i<x*y;++i)check(data[4*i+3]==a,"constant alpha");
   for(size_t i=size_t(w)*h*4;i<data.size();++i)check(data[i]==199,"guard");
  }
 }
 unsigned char line[]={255,64,32,255,0,0,0,0};
 R_P02ACutoutMip(line,2,1);
 check(line[0]==255&&line[1]==64&&line[2]==32&&line[3]==128,"thin edge opacity weighted RGB");
 unsigned char src[]={100,50,25,64,100,50,25,128,100,50,25,192,100,50,25,255};
 unsigned char dst[16]={};R_P02ACorrectCutoutCoverage(dst,src,4,0.75);
 for(int i=0;i<4;++i)for(int c=0;c<3;++c)check(dst[4*i+c]==src[4*i+c],"coverage preserves RGB");
 int count=0;for(int i=0;i<4;++i)count+=dst[4*i+3]>=128;check(count==3,"coverage target");
 std::puts("P02B_CUTOUT_UNIT PASS POT rectangular 1D opaque transparent thin edge coverage guard");
}
