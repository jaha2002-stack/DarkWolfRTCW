#include "../src/client/dw_ula01.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <utility>
#include <initializer_list>
using namespace DW_ULA;
int main(){
    static Registry<Capacity> r{};
    static Frame f{},previous{};
    static Source v[Capacity]{};
    for(int i=0;i<Capacity;++i)v[i]={i,{float(i),0,0},1,{1,.25f,.5f}};
    static_assert(Capacity==2048 && DW_StaticLight::Capacity==256,"independent budgets");
    for(int n:{0,1,255,256,257,571,1024,2047,2048}){
        assert(r.publish(v,n,1,99,f) && f.matches(v,n));
        assert(DW_StaticLight::canUse(n)==(n>0 && n<=256));
        assert(legacyRoute(n)==(n>256));
    }
    r.reset();
    assert(r.publish(v,Capacity,1,100,f) && f.born==Capacity && f.matches(v,Capacity));
    auto id=f.lights[0].id;
    previous=f;
    std::swap(v[0],v[2]);
    assert(r.publish(v,Capacity,1,100,f) && !f.born && !f.changed && r.current(id));
    assert(f.lights[2].id.same(id) && !previous.matches(v,Capacity));
    const float eye[3]={0,0,0};
    assert(f.select(Pass::Direct,eye).count==2);
    assert(f.select(Pass::Shadow,eye).count==Capacity && f.select(Pass::Volume,eye).count==Capacity);
    v[2].color[1]=0;v[2].origin[2]=4;
    assert(r.publish(v,Capacity,1,101,f) && f.changed==1 && f.matches(v,Capacity));
    assert(f.lights[2].transform==2 && f.lights[2].physical==2 && previous.lights[0].state.color[1]==.25f);
    assert(!r.publish(v,Capacity+1,1,102,f) && !r.publish(nullptr,-1,1,102,f));
    v[1].entity=0;assert(!r.publish(v,3,1,102,f));v[1].entity=1;
    v[1].radius=std::numeric_limits<float>::quiet_NaN();
    assert(!r.publish(v,2,1,102,f) && r.current(id));v[1].radius=1;
    assert(r.publish(v,2,1,102,f) && !r.current(id) && f.retired==Capacity-2);
    assert(r.publish(v,3,1,103,f) && !r.current(id) && f.born==1);
    id=f.lights[2].id;
    assert(r.publish(v,3,1,0,f) && !r.current(id));
    id=f.lights[2].id;assert(r.publish(v,3,2,0,f) && !r.current(id));
    assert(r.publish(nullptr,0,2,1,f) && f.retired==3);
    for(int i=0;i<10000;++i){
        std::swap(v[i%Capacity],v[(i*7)%Capacity]);
        assert(r.publish(v,Capacity,2,i+2,f) && f.matches(v,Capacity));
        assert(i==0 || (!f.born && !f.retired));
    }
    r.reset();assert(!r.current(f.lights[0].id));
    puts("ULA.02C dense map, lifecycle, isolation, capacity, selection and 10000 exact batches PASS");
}
