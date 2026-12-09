#ifndef DW_P02B_MIP_QUALITY_H
#define DW_P02B_MIP_QUALITY_H
#include <cstdint>
#include <cstring>
#include <vector>
namespace dwmip {
inline int half(int n) { return n>1?n/2:1; }
inline bool pot(int n) { return n>0 && !(n&(n-1)); }
inline int levels(int w,int h) {
    if(w<1||h<1||w>4096||h>4096) return 0;
    int n=1; while(w>1||h>1) {w=half(w);h=half(h);++n;} return n;
}
inline int clampCoord(int i,int n) {return i<0?0:(i>=n?n-1:i);}
inline int lo(int a,int b) {return a<b?a:b;}
inline int hi(int a,int b) {return a>b?a:b;}
// Byte-space area filter, exact coverage of odd source dimensions.
// The output is separate from the input until all reads are complete.
// On POT clamp textures the historical 1,2,2,1 kernel is retained,
// with edge addressing corrected rather than wrapping to the opposite edge.
inline bool reduce(unsigned char* data,int w,int h,bool clampKernel) {
    if(!data||!levels(w,h)) return false;
    if(w==1&&h==1) return true;
    const int ow=half(w),oh=half(h);
    std::vector<unsigned char> out(size_t(ow)*oh*4);
    const bool weighted=clampKernel&&pot(w)&&pot(h)&&w>1&&h>1;
    const int weights[4]={1,2,2,1};
    for(int y=0;y<oh;++y) for(int x=0;x<ow;++x) {
        uint64_t sums[4]={0,0,0,0};
        uint64_t total=0;
        if(weighted) {
            for(int j=0;j<4;++j) for(int i=0;i<4;++i) {
                const int sy=clampCoord(2*y+j-1,h),sx=clampCoord(2*x+i-1,w);
                const unsigned wt=weights[i]*weights[j];
                const auto* p=data+4*(size_t(sy)*w+sx);
                for(int c=0;c<4;++c) sums[c]+=uint64_t(p[c])*wt;
                total+=wt;
            }
        } else {
            // Source cell spans [sx*ow,(sx+1)*ow) in scaled integer units.
            const int left=x*w,right=(x+1)*w,top=y*h,bottom=(y+1)*h;
            for(int sy=top/oh;sy<(bottom+oh-1)/oh;++sy)
                for(int sx=left/ow;sx<(right+ow-1)/ow;++sx) {
                    const int wx=lo(right,(sx+1)*ow)-hi(left,sx*ow);
                    const int wy=lo(bottom,(sy+1)*oh)-hi(top,sy*oh);
                    const unsigned wt=unsigned(wx*wy);
                    const auto* p=data+4*(size_t(sy)*w+sx);
                    for(int c=0;c<4;++c) sums[c]+=uint64_t(p[c])*wt;
                    total+=wt;
                }
        }
        auto* d=out.data()+4*(size_t(y)*ow+x);
        for(int c=0;c<4;++c) d[c]=static_cast<unsigned char>(sums[c]/total);
    }
    std::memcpy(data,out.data(),out.size()); return true;
}
}
#endif
