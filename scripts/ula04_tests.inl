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
    static unsigned desired[3169]{},gpu[3169]{},shadow[3169]{};
    unsigned resident=0;
    for(unsigned step=0;step<10000;++step){
        unsigned length=step%3==0?353:step%3==1?1+rng()%256:1121+rng()%2049;
        if(step%101==0){resident=0;std::memset(gpu,0xff,sizeof(gpu));}
        if(step%4)desired[rng()%length]=rng();
        const unsigned copied=prefix(desired,shadow,length,resident,step%5?0:length);
        assert(copied<=length);
        std::memcpy(gpu,desired,copied*sizeof(unsigned));
        std::memcpy(shadow,desired,copied*sizeof(unsigned));
        if(length>resident)resident=length;
        assert(!std::memcmp(gpu,desired,length*sizeof(unsigned)));
    }
    static Membership cache{};
    static Snapshot snapshot4{};
    Sphere active[256]{};
    Word out[64]{};
    for(unsigned i=0;i<2048;++i)snapshot4.lights[i].xyz[0]=float(i);
    for(unsigned i=0;i<256;++i)active[i]=snapshot4.lights[i];
    snapshot4.count=2048;
    assert(cache.resolve(snapshot4,active,256,1,0,true,out)==1792 && !cache.errors);
    assert(cache.resolve(snapshot4,active,256,1,2,true,out)==1792 && cache.hit);
    cache.bits[10]^=1;
    assert(cache.resolve(snapshot4,active,256,1,2,true,out)==1792 && cache.errors && !cache.valid);
    for(unsigned i=0;i<3000;++i){
        if(i%11==0)snapshot4.count=rng()%2049;
        unsigned n=(i/7)%257;
        if(i%3==0)active[rng()%256].xyz[0]=float(rng()%300)+.25f;
        if(i%5==0)snapshot4.lights[rng()%2048].xyz[1]=float(rng()%3)*.251f;
        auto count4=cache.resolve(snapshot4,active,n,i/41,i%3,true,out);
        assert(!cache.errors && count4<=snapshot4.count);
        if(i%41==0)assert(!cache.hit);
    }
    puts("ULA04A full registry, reorder, movement, reset, corruption fallback PASS");
}
