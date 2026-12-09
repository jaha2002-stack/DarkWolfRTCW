#include "../src/renderer/dw_p02b_mip_quality.h"
#include <cstdio>
#include <vector>
#include <cstdlib>
static void require(bool ok,const char* s){if(!ok){std::fprintf(stderr,"FAIL %s\n",s);std::exit(1);}}
int main(){
    require(dwmip::levels(4096,4096)==13,"4096 chain");
    require(dwmip::levels(4096,1)==13,"1D chain");
    require(dwmip::levels(1,1)==1,"1x1");
    require(dwmip::levels(5,3)==3,"NPOT chain");
    require(dwmip::levels(4097,1)==0,"limit");
    for(int h=1;h<=17;++h)for(int w=1;w<=17;++w)for(int mode=0;mode<2;++mode){
        std::vector<unsigned char> p(size_t(w)*h*4+16,219);
        for(size_t i=0;i<size_t(w)*h*4;++i)p[i]=i%4==3?255:73;
        int x=w,y=h,n=1;
        while(x>1||y>1){
            require(dwmip::reduce(p.data(),x,y,mode!=0),"reduce");
            x=dwmip::half(x);y=dwmip::half(y);++n;
            for(size_t i=0;i<size_t(x)*y*4;++i)require(p[i]==(i%4==3?255:73),"constant and alpha");
            for(size_t i=size_t(w)*h*4;i<p.size();++i)require(p[i]==219,"guard");
        }
        require(n==dwmip::levels(w,h),"levels");
    }
    unsigned char odd[20]={0,0,0,255,0,0,0,255,100,100,100,255,200,200,200,255,200,200,200,255};
    require(dwmip::reduce(odd,5,1,false)&&odd[0]==20&&odd[4]==180,"odd area weighted");
    unsigned char vert[12]={0,0,0,255,90,90,90,255,180,180,180,255};
    require(dwmip::reduce(vert,1,3,false)&&vert[0]==90,"vertical odd ramp");
    unsigned char check[16]={0,0,0,255,255,255,255,255,255,255,255,255,0,0,0,255};
    require(dwmip::reduce(check,2,2,false)&&check[0]==127&&check[3]==255,"checker byte average");
    std::vector<unsigned char> edge(4*4*4,0);
    for(int y=0;y<4;++y)for(int x=0;x<4;++x){
        auto* p=edge.data()+4*(y*4+x);p[0]=p[1]=p[2]=x==3?240:0;p[3]=255;
    }
    require(dwmip::reduce(edge.data(),4,4,true)&&edge[0]==0&&edge[4]==120,"clamp no opposite edge");
    std::puts("P02B_MIP_UNIT PASS rectangular NPOT 1D 1x1 odd checker ramp clamp guard 4K");
}
