#include "../src/game/dw_ula03.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <limits>
using namespace DW_Spatial;
struct Ball {float p[3],r;};
static int visits=0,positive=0;
static void compare(Scene& scene,Ball* lights,int n,float* p){
    auto m=scene.point(p);
    bool visited[257]{};
    unsigned remaining=0;
    // Mirror shader's ascending set-bit iteration, including dedicated fill.
    for(unsigned i=0;i<unsigned(n);++i){
        if(i<256){
            while(i<256 && i<unsigned(n)){
                if(!(i&31))remaining=m.bits[i>>5];
                if(remaining){
                    unsigned bit=0;while(!(remaining&(1u<<bit)))++bit;
                    i=(i&~31u)+bit;
                    remaining&=remaining-1;break;
                }
                i=(i&~31u)+32;
            }
            if(i>=unsigned(n))break;
        }
        assert(!visited[i]);visited[i]=true;++visits;
    }
    double ref=0,fast=0;
    for(int i=0;i<n;++i){
        assert(visited[i]==(i==256 || m.has(i)));
        double d=0;for(int j=0;j<3;++j){double x=lights[i].p[j]-p[j];d+=x*x;}
        if(i==256 || d<lights[i].r*lights[i].r){
            ++positive;assert(visited[i]);
            const double gain=(i+1.)/(1.+d);ref+=gain;if(visited[i])fast+=gain;
        }
    }
    assert(ref==fast);
}
int main(){
    static World world; static Events events;static Scene grid;
    float behind[]={-64,0,0},wall[]={32,0,0};
    world.set(0,behind,100);world.finish(1);assert(world.point(wall).has(0));
    for(int i=0;i<2048;++i)world.set(i,behind,35000);
    world.finish(2048);
    auto mask=world.point(wall);for(int i=0;i<2048;++i)assert(mask.has(i));
    for(int i=0;i<4864;++i)events.set(i,behind,100);
    events.finish(4864);assert(events.point(wall).has(4863));events.finish(0);assert(!events.point(wall).has(4863));
    float far[]={60000,0,0};world.set(0,far,3);world.finish(1);
    assert(!world.point(wall).has(0) && !world.point(wall).has(1) && world.point(far).has(0));
    world.dirty=0;world.set(0,far,3);assert(!world.dirty);
    grid.set(0,far,1,true);grid.finish(1);assert(grid.point(wall).has(0));
    grid.set(0,far,std::numeric_limits<float>::infinity());assert(grid.point(wall).has(0));
    std::mt19937 rng(507971u);Ball lights[257]{};
    for(int round=0;round<516;++round){
        int n=round%258;
        for(int i=0;i<n;++i){
            auto& l=lights[i];l.r=float(1+rng()%1024);
            for(float& x:l.p)x=float(int(rng()%8192)-4096);
            if(i<256)grid.set(i,l.p,l.r);
        }
        grid.finish(n>256?256:n);
        for(int j=0;j<128;++j){
            float p[3];for(float& x:p)x=float(int(rng()%48)-24)*128.f;
            if(n && j<64){auto& l=lights[j%n];p[0]=l.p[0]+l.r-.001f;p[1]=l.p[1];p[2]=l.p[2];}
            compare(grid,lights,n,p);
        }
    }
    std::printf("ULA.03 dense, edges, lifecycle, offscreen, order and reference PASS visits=%d positive=%d\n",visits,positive);
}
