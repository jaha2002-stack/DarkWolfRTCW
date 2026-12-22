#include "../src/game/dw_ula03.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <limits>
#ifdef _WIN32
#include "ula03b_warp.inl"
#endif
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
static void testPages();
#include "ula04_tests.inl"
int main(){
    testTemporal();
    for(int stale=0;stale<=4;++stale){
        auto clean=runtime(false,true,stale,stale,false);
        auto f2=runtime(true,true,2,1,true);
        assert(clean.registry==2 && clean.cluster==1 && clean.hdr);
        assert(clean.registry==f2.registry && clean.cluster==f2.cluster && clean.hdr==f2.hdr);
        assert(!runtime(false,false,stale,1,true).registry);
        assert(!runtime(true,false,stale,1,true).hdr);
    }
    assert(!runtime(true,true,1,1,true).cluster && !runtime(true,true,2,2,true).hdr);
    puts("ULA03 native SP and F2 parity, inactive paths and stale settings PASS");
#ifdef _WIN32
    warpFog();
#endif
    testPages();
    static World world; static Events events;static Scene grid;
    float behind[]={-64,0,0},wall[]={32,0,0};
    world.set(0,behind,100);world.finish(1);assert(world.point(wall).has(0));
    for(int i=0;i<2048;++i)world.set(i,behind,35000);
    world.finish(2048);
    auto mask=world.point(wall);for(int i=0;i<2048;++i)assert(mask.has(i));
    for(int i=0;i<4864;++i)events.set(i,behind,100);
    events.finish(4864);assert(events.point(wall).has(4863));events.finish(0);assert(!events.point(wall).has(4863));
    float remoteCenter[]={60000,0,0};world.set(0,remoteCenter,3);world.finish(1);
    assert(!world.point(wall).has(0) && !world.point(wall).has(1) && world.point(remoteCenter).has(0));
    world.dirty=0;world.set(0,remoteCenter,3);assert(!world.dirty);
    grid.set(0,remoteCenter,1,true);grid.finish(1);assert(grid.point(wall).has(0));
    grid.set(0,remoteCenter,std::numeric_limits<float>::infinity());assert(grid.point(wall).has(0));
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
static void testPages(){
    static Pages paged;
    static Snapshot s{};
    float origin[3]={};
    for(unsigned n:{0u,1u,255u,256u,257u,571u,2048u,180u,0u}){
        s.count=n;
        for(unsigned i=0;i<n;++i)s.lights[i]={{-100,0,0},150};
        paged.build(s,1);
        for(unsigned i=0;i<2048;++i)assert(paged.page[i/256].point(origin).has(i%256)==(i<n));
    }
    Summary a{};Pair p{};p.stamp=2;p.route=7;
    p.fast.tag=p.full.tag=3;p.tail=2;p.miss=1;p.absent=(2048u<<16)|3u;a.add(p,2);
    p.fast.rgb[1]=1;a.add(p,2);p.full.tag=1;a.add(p,2);
    p.full.tag=3;p.fast.rgb[2]=std::numeric_limits<float>::infinity();a.add(p,2);
    assert(a.compared==2 && a.mismatch==1 && a.invalid==1 && a.missing==1 && a.absent==12 && a.tail==8 && a.miss==4);
    Summary d{};Pair q{};q.fast.tag=q.full.tag=q.stamp=4;q.route=6;
    q.inside=3;q.tail=2;q.miss=1;q.absent=1;d.add(q,4);
    assert(!d.compared && d.receivers==1 && d.inside==3 && d.tail==2 && d.miss==1 && d.absent==1);
    q.route=9;q.baseDelta=.05f;d.add(q,4);assert(d.baseRejected==1);
    q.route=8;q.fast.tag=q.full.tag=5;q.displayDelta=.003f;d.add(q,4);
    assert(d.compared==1 && d.routes[8]==1 && d.displayPeak==.003f);
    q.stamp=2;d.add(q,4);assert(d.staleDense==1 && d.receivers==3);
    Sphere list[2]={{{1,0,0},10},{{0,0,0},20}};
    Sphere at={{.25f,0,0},64};
    assert(!submitted(at,list,0) && !submitted(at,list,1) && submitted(at,list,2));
    at.xyz[0]=.2501f;assert(!submitted(at,list,2));
    static Snapshot demand{};
    demand.count=2;demand.lights[0]=list[0];demand.lights[1]=list[1];
    assert(!needsVisibility(demand,list,2,256));
    assert(needsVisibility(demand,list,1,256) && needsVisibility(demand,list,2,1));
    demand.lights[1].xyz[1]=1;
    assert(needsVisibility(demand,list,2,256) && !needsVisibility(demand,list,2,0));
    demand.count=0;assert(!needsVisibility(demand,list,2,256));
    Summary w{};Pair r{};
    r.stamp=r.stampD=12;r.route=11;r.world.tag=r.reference.tag=r.fast.tag=r.full.tag=13;
    r.routed=r.absent=3;r.visible=1;r.blocked=65537;r.selected=2048;r.firstVisible=(2u<<16)|2048u;
    r.traceState=2;r.applied=1;r.world.rgb[2]=.002f;w.add(r,12);
    assert(!w.wrong && !w.pickErrors && w.zero==1 && w.partial==1 && w.blocked==1 &&
        w.adjusted==1 && w.applied==1 && w.routes[11]==1 && w.changed==0);
    assert(w.spent==3 && !w.disagree && !w.guarded && w.blockedChanged==1);
    Summary ev{};Pair qv=r;qv.traceState=1;ev.add(qv,12);assert(ev.disagree==1);
    qv.traceState=8;qv.applied=0;qv.world.rgb[2]=0;ev.add(qv,12);
    assert(ev.reasons[8]==1 && ev.bypass==1 && !ev.pickErrors);
    qv.traceState=6;qv.applied=1;ev.add(qv,12);assert(ev.pickErrors==1);
    puts("ULA.03E active geometry, transitions, raw reference mismatch and bypass reasons PASS");
    r.selected=3;w.add(r,12);r.selected=2048;r.stampD=10;w.add(r,12);
    assert(w.pickErrors==2);
    puts("ULA.03D matching boundary, raw occlusion, selection mismatch and stale audit PASS");
    Summary c{};
    Pair t{};t.route=10;t.stamp=8;t.fast.tag=t.full.tag=t.reference.tag=t.world.tag=9;
    t.routed=t.absent=2;t.visible=t.blocked=1;t.world.rgb[0]=.1f;
    c.add(t,8);
    assert(c.major==1 && c.changed==1 && c.visible==1 && c.blocked==1 && !c.wrong && c.routes[10]==1);
    t.routed=t.visible=t.blocked=0;c.add(t,8);
    assert(c.wrong==1 && c.controls==1 && c.drift==1);
    t.world.tag=7;c.add(t,8);t.world.tag=9;
    t.world.rgb[0]=std::numeric_limits<float>::quiet_NaN();c.add(t,8);
    assert(c.stale==2 && c.evaluated==2);
    puts("ULA.03C supplemental light, occlusion, control drift and incomplete pair PASS");
    puts("ULA.03B HDR rejection, independent dense coverage and stale ticket PASS");
    puts("ULA.03A pages, shrink, injected errors, stale and nonfinite samples PASS");
}
