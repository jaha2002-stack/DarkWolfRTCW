#include "../src/game/dw_ula04.h"
static void testTemporal(){
    using namespace DW_Temporal;
    static History hist{};
    View v{1,0,1920,1080,1,0,90,60,1};
    Key k{1,1,1};
    hist.begin(v,0);hist.visit(17,k,.2f,false);hist.visit(1,k,.2f,false);
    assert(hist.leader==2 && hist.fresh==2 && hist.reset);
    hist.begin(v,0);hist.visit(1,k,.2f,false);hist.visit(17,k,.2f,false);
    assert(hist.leader==2 && hist.reused==2 && !hist.reset);
    hist.begin(v,0);hist.visit(17,{1,1,2},.03f,false);hist.visit(1,{2,1,1},.1f,false);
    hist.visit(2048,k,.0001f,true);
    assert(hist.fresh==2 && hist.invalid==1 && hist.urgent==1 && hist.leader==2049);
    hist.begin(v,0);hist.visit(17,{1,2,2},.02f,false);assert(hist.invalid==1);
    hist.begin(v,0);hist.visit(1,k,.08f,false);assert(hist.fresh==1);
    for(unsigned i=0;i<120;++i){
        hist.begin(v,0);hist.visit(1,k,i%2?.081f:.089f,false);
        assert(!hist.swaps && !hist.bad);
    }
    for(unsigned i=0;i<8;++i){
        auto b=v;
        switch(i){case 0:++b.epoch;break;case 1:--b.time;break;case 2:b.time+=501;break;
            case 3:++b.w;break;case 4:++b.mode;break;case 5:++b.teleport;break;
            case 6:++b.x;break;case 7:++b.deviceId;break;}
        assert(cut(v,b));
    }
    Budget ctrl;unsigned transitions=0;
    for(unsigned i=1;i<=200;++i)transitions+=ctrl.update((ID(i)<<32)|13400);
    assert(ctrl.level==2 && transitions==2);
    for(unsigned i=201;i<=400;++i)transitions+=ctrl.update((ID(i)<<32)|11000);
    assert(ctrl.level==0 && transitions==4);
    assert(!ctrl.update(ctrl.last) && ctrl.stale==1);
    Schedule schedule;unsigned samples=0;
    for(unsigned i=0;i<90;++i)samples+=schedule.due(1,45);
    assert(samples==2 && schedule.due(2,120));
    unsigned now[128]{},prior[128]{},mirror[128]{};
    std::mt19937 rng(5105037);
    unsigned valid=0;
    for(int i=0;i<10000;++i){
        const unsigned count=32+rng()%97;
        if(i%17==0)valid=0;
        now[rng()%count]=rng();
        unsigned bytes=prefix(now,prior,count,valid,32)*sizeof(unsigned);
        std::memcpy(mirror,now,bytes);std::memcpy(prior,now,bytes);valid=count;
        assert(!std::memcmp(mirror,now,count*sizeof(unsigned)));
    }
    puts("ULA04 identity, permutation, transient, resets, hysteresis, GPU pacing and upload replay PASS");
}
