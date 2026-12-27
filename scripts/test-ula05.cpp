#include "../src/client/dw_ula05.h"
#include "../src/game/dw_ula03.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <limits>

namespace {
struct RGB { float x,y,z; };
struct Point {
    RGB position;
    float radius;
    RGB color;
    float intensity;
    RGB axisU{};
    float halfWidth=0, persistant=0, skipLegacyShadow=0;
};
Point point(const DW_ULA::Source& s) {
    return {{s.origin[0],s.origin[1],s.origin[2]},s.radius,{s.color[0],s.color[1],s.color[2]},1};
}
// RTCW point response along X, receiver normal -X, unit scales, no shadow.
RGB direct(const Point& p,float x,bool reference=false) {
    float d=std::abs(x-p.position.x);
    if (d>=p.radius) return {};
    float a=(p.radius-d)/p.radius;
    float weight=p.intensity*a*a*((x==p.position.x)?.35f/1.35f:1.f);
    RGB c=(!reference && p.halfWidth>0) ? p.axisU : p.color;
    return {c.x*weight,c.y*weight,c.z*weight};
}
void check(RGB v,float x,float y,float z) {
    assert(std::abs(v.x-x)<1e-6f && std::abs(v.y-y)<1e-6f && std::abs(v.z-z)<1e-6f);
}
void tag(unsigned slot,int id) {
    DW_Direct::Submission active(id);
    DW_Direct::batch().accepted(slot);
}
}
int main() {
    using namespace DW_Direct;
    static DW_ULA::Registry<DW_ULA::Capacity> registry;
    static DW_ULA::Frame frame;
    DW_ULA::Source src[]={{0,{-128,0,0},512,{1,.5f,.25f}},
                          {2047,{-128,0,0},512,{.25f,1,.5f}}};
    auto& b=batch();
    b.begin(true);
    assert(registry.publish(src,2,1,10,frame));
    tag(2,0); tag(1,2047); tag(0,0);
    tag(256,0); tag(3,-1); tag(4,2048);
    b.publish(frame);
    assert(b.find(1) && !b.find(3) && !b.find(4) && !b.find(256));
    assert(b.submitting==-1);
    Routing r;
    auto a=point(src[0]), copy=a, other=point(src[1]);
    // P04U would accumulate both identical pushes. Selection order is not identity.
    auto legacy=direct(a,128);
    assert(legacy.x+direct(copy,128).x==.5f);
    r.bind(b,2,a);r.bind(b,0,copy);r.bind(b,1,other);
    assert(r.bound==2 && r.duplicates==1 && !r.fallback && a.halfWidth==1 && other.halfWidth==2048);
    check(direct(copy,128),0,0,0);
    check(direct(a,128),.25f,.125f,.0625f);
    check(direct(a,128,true),.25f,.125f,.0625f);
    auto x=direct(a,128),y=direct(other,128);
    check({x.x+y.x,x.y+y.y,x.z+y.z},.3125f,.375f,.1875f);
    check(direct(a,-128),.35f/1.35f,.175f/1.35f,.0875f/1.35f);
    check(direct(a,384),0,0,0);check(direct(a,385),0,0,0);
    assert(direct(a,383.9f).x>0 && direct(a,383.9f).x<1e-6f);
    DW_Spatial::Scene grid{};
    for (float eye:{0.f,128.f,-128.f}) {
        float pos[]={-128-eye,0,0};
        grid.set(0,pos,512); grid.finish(1);
        for(float world:{127.99f,128.f,128.01f}) {
            float receiver[]={world-eye,0,0};
            assert(grid.point(receiver).has(0));
            assert(direct(a,world).x==direct(a,world,true).x);
        }
    }
    auto changed=point(src[0]);changed.position.x+=.01f;
    r.bind(b,2,changed);
    assert(r.fallback==1 && changed.halfWidth==0 && changed.intensity==1);
    auto stale=point(src[0]);stale.radius=std::numeric_limits<float>::quiet_NaN();
    r.bind(b,2,stale);assert(r.fallback==2 && !stale.halfWidth);
    auto first=r.first;
    assert(registry.publish(src,2,1,10,frame) && registry.current(first)); // pause
    assert(registry.publish(src,2,1,9,frame) && !registry.current(first)); // rewind
    b.begin(true); b.publish(frame); assert(!b.find(2));
    tag(2,0);assert(!b.find(2)->id.same(first));
    assert(registry.publish(src+1,1,2,0,frame));b.publish(frame);assert(!b.find(2));
    assert(registry.publish(nullptr,0,2,1,frame));b.publish(frame);assert(!b.frame);
    assert(!registry.publish(src,2049,2,2,frame));
    src[1].entity=0;assert(!registry.publish(src,2,2,2,frame));
    src[1].entity=1;src[1].origin[0]+=.01f;
    assert(registry.publish(src,2,2,2,frame));
    b.begin(true);b.publish(frame);tag(0,0);tag(1,1);
    Routing close;
    a=point(src[0]);other=point(src[1]);close.bind(b,0,a);close.bind(b,1,other);
    assert(close.bound==2 && !close.duplicates);
    b.begin(false);b.publish(frame);
    copy=point(src[0]);r.bind(b,0,copy);assert(!copy.halfWidth && copy.intensity==1);
    Summary sum;
    Pair pair{{{.25f,.125f,.0625f},2},{{.25f,.125f,.0625f},2},{.125f,.125f,.0625f},2048};
    sum.add(pair,2,17);sum.add(pair,4,18);
    assert(sum.ownerPlusOne==2048 && sum.first[0]==.125f);
    pair.ownerPlusOne=0;sum.add(pair,2,18);
    pair.ownerPlusOne=2048;
    pair.reference.rgb[0]=0;sum.add(pair,2,19);
    pair.clustered.rgb[1]=std::numeric_limits<float>::quiet_NaN();sum.add(pair,2,20);
    assert(sum.compared==2 && sum.invalid==3 && sum.mismatch==1 && sum.lane==17);
    std::puts("ULA05 owner, duplicate, near lights, RGB, grid, reset, fallback and probe PASS");
}
