#include "../src/client/dw_ula05.h"
#include "../src/game/dw_p02_static_light.h"
#include "../src/game/dw_ula03.h"
#include "../src/game/dw_ula04.h"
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
    RGB axisU{},axisV{};
    float halfWidth=0, persistant=0, skipLegacyShadow=0, halfHeight=0;
    unsigned twoSided=0;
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
    if(reference && p.halfHeight<0)c={c.x*p.axisV.x,c.y*p.axisV.y,c.z*p.axisV.z};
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
// Replay the topology of a single world cage and two distinct nearby owners.
// Only live ET_LIGHT provides energy. The surface alone cannot submit a row.
static void lampTest() {
    using namespace DW_ALDR;
    using namespace DW_Direct;
    World w;
    Candidate g;
    g.family=Cage;g.first=13363;g.faces=1;g.material="models/mapobjects/light/cage_lightn";
    g.shaderHash=2316671431012637466ull;
    g.anchor={116.0234375f,416.0234375f,-429.9296875f};
    Evidence e;
    e.index=1285;e.valid=e.located=e.staticPoint=true;
    e.p={116,416,-439};e.radius=21;e.rgb={1,.909804f,.819608f};
    w.groups={g};w.indexLamps();assert(w.fixtures.empty());
    w.entities={e};
    w.indexLamps();assert(w.fixtureFor(1285).face==13364);
    auto reject=[&](){w.indexLamps();assert(w.fixtures.empty());w.entities={e};w.groups={g};};
    w.groups[0].shaderHash++;reject();
    w.groups[0].owner=1;reject();
    w.groups[0].family=Baked;reject();
    w.groups[0].family=Decoration;reject();
    w.groups[0].anchor[0]+=.1f;reject();
    w.groups[0].faces=2;reject();
    w.groups.push_back(g);reject();
    w.entities[0].staticPoint=false;reject();
    w.entities[0].target="spot";reject();
    w.entities[0].legacyComma=true;reject();
    w.entities.push_back(e);w.entities[1].index++;w.entities[1].p[0]+=1;reject();
    w.indexLamps();
    static Fixture links[DW_ULA::Capacity];
    static DW_ULA::Registry<DW_ULA::Capacity> registry;
    static DW_ULA::Frame frame;
    DW_ULA::Source s{1308,{116,416,-439},21,{1,.909804f,.819608f}};
    links[s.entity]=w.fixtureFor(w.match(s));
    assert(links[s.entity].exact(s) && !w.fixtureFor(-2).face);
    assert(registry.publish(&s,1,1,0,frame));
    auto& b=batch();
    for(bool lamps:{false,true}){
        b.begin(true,lamps);tag(2,s.entity);tag(3,s.entity);b.publish(frame,links);
        Routing r;
        Point p=point(s),copy=p;
        r.bind(b,2,p);r.bind(b,3,copy);
        assert(r.bound==1 && r.duplicates==1 && r.lamps==unsigned(lamps));
        assert(p.halfHeight==(lamps?13364:0) && !copy.intensity && !copy.halfHeight);
        check(direct(p,126.5f),.25f,.227451f,.204902f);
        check(direct(copy,126.5f),0,0,0);
    }
    // A light changed since association must keep the existing native path.
    s.color[1]+=.00001f;
    assert(registry.publish(&s,1,1,1,frame));
    b.publish(frame,links);
    Routing changed;Point p=point(s);changed.bind(b,2,p);
    assert(!changed.lamps && changed.bound==1 && !p.halfHeight && p.axisU.y==s.color[1]);
    assert(registry.publish(nullptr,0,1,2,frame));b.publish(frame,links);
    assert(!b.find(2));
    Pair pair{{{1,.5f,.25f},8},{{1,.5f,.25f},8},{1,.5f,.25f},1309};
    pair.lamp=pair.lampReference={{.25f,.125f,.0625f},13364};
    Summary sum;sum.add(pair,8,18);
    assert(sum.lampPositive==1 && sum.lampSurface==13364 && sum.lampLane==18);
    pair.lampReference.rgb[0]=.5f;sum.add(pair,8,19);
    pair.lamp.surfacePlusOne=0;sum.add(pair,8,20);
    pair.lamp.rgb[0]=2.f;pair.lamp.surfacePlusOne=1;sum.add(pair,8,21);
    assert(sum.lampMismatch==1 && sum.invalid==2 && sum.compared==2);
    std::puts("ULA05 cage ownership, preservation, competing lights, fallback and RGB probes PASS");
}
// A synthetic IBSP with two crossing flame cards. Exercise the actual importer,
// including active VFS shader classification, without shipping campaign data.
static void fireTest(){
    using namespace DW_ALDR;
    using namespace DW_Direct;
    const Text material="textures/sfx/xflame2_3750";
    Rules rules;
    Rule& rule=rules[material];
    rule.definitions=1;rule.add=true;rule.power=3750;rule.stages=2;
    rule.image="textures/lightimage/flame_color.tga";rule.fingerprint=17304001520387985495ull;
    Text bsp(152,0);bsp.replace(0,4,"IBSP");
    auto put=[](Text& dst,int at,int v){std::memcpy(&dst[at],&v,4);};
    put(bsp,4,47);
    auto lump=[&](int id,Text bytes){
        put(bsp,8+8*id,int(bsp.size()));put(bsp,12+8*id,int(bytes.size()));bsp+=bytes;
    };
    lump(0,R"({"classname" "worldspawn"} {"classname" "light" "origin" "0 18 -8" "light" "25" "fade" ".25" "_color" "1 0.686275 0.454902"})");
    Text shader=material;shader.resize(72);lump(1,shader);
    Text model(40,0);put(model,28,2);lump(7,model);
    Text vertices(8*44,0),indices(12*4,0),faces(2*104,0);
    for(int n=0;n<2;++n){
        for(int j=0;j<4;++j){
            V v{};v[n]=(j&1)?8.f:-8.f;v[2]=(j&2)?16.f:-16.f;
            std::memcpy(&vertices[(4*n+j)*44],v.data(),12);
        }
        int offset=6*n;for(int x:{0,1,2,2,1,3})put(indices,4*offset++,x);
        int base=n*104;
        put(faces,base+8,1);put(faces,base+12,4*n);put(faces,base+16,4);
        put(faces,base+20,6*n);put(faces,base+24,6);
    }
    lump(10,vertices);lump(11,indices);lump(13,faces);
    World w;std::ostringstream report;
    assert(scan("synthetic",bsp,rules,w,report));w.indexLamps();w.indexFire();
    assert(w.groups.size()==1 && w.groups[0].crossed && w.fireLinks==1);
    DW_ULA::Source s{77,{0,18,-8},100,{1,.686275f,.454902f}};
    static Fixture links[DW_ULA::Capacity];
    auto& linked=links[s.entity];linked=w.fixtureFor(w.match(s));
    assert(linked.fireSeed && linked.face==1 && linked.exact(s));
    auto reject=[&](World bad){bad.indexFire();assert(!bad.fireLinks && bad.fixtures.empty());};
    auto bad=w;bad.groups[0].shaderHash++;reject(bad);
    bad=w;bad.groups[0].crossed=false;reject(bad);
    bad=w;bad.groups[0].owner=2;reject(bad);
    bad=w;bad.groups.push_back(w.groups[0]);reject(bad);
    bad=w;bad.groups[0].family=Decoration;reject(bad);
    bad=w;bad.entities[0].target="spot";reject(bad);
    bad=w;bad.entities[0].staticPoint=false;reject(bad);
    bad=w;bad.entities.clear();reject(bad);
    bad=w;bad.entities.push_back(w.entities[0]);bad.entities.back().index=2;reject(bad);
    bad=w;bad.entities[0].rgb[1]=.2f;reject(bad);
    bad=w;bad.entities[0].p[0]=20;reject(bad);
    bad=w;bad.groups.resize(1001,w.groups[0]);bad.entities.resize(2000,w.entities[0]);
    bad.indexFire();assert(bad.fireLimit && bad.fixtures.empty());
    auto twin=w.groups[0];twin.first=3;twin.anchor[0]+=48;
    auto second=w.entities[0];second.index=2;second.p[0]+=48;
    w.groups.push_back(twin);w.entities.push_back(second);w.indexFire();
    assert(w.fireLinks==2 && linked.fireSeed!=w.fixtureFor(2).fireSeed);
    assert(flameGain(linked.fireSeed,123)!=flameGain(w.fixtureFor(2).fireSeed,123));
    auto last=flameGain(linked.fireSeed,0);
    for(int time=0;time<120000;time+=13){
        const auto v=flameGain(linked.fireSeed,time);
        assert(v[0]<=1 && v[0]>=v[1] && v[1]>=v[2] && v[2]>=.974f);
        for(int j=0;j<3;++j)assert(std::abs(v[j]-last[j])<.003f);
        last=v;
    }
    static DW_ULA::Registry<DW_ULA::Capacity> registry;
    static DW_ULA::Frame frame;
    auto& b=batch();
    auto run=[&](int time,unsigned index,bool fire){
        assert(registry.publish(&s,1,1,time,frame));
        b.begin(true,true,fire);tag(index,s.entity);tag(index+1,s.entity);b.publish(frame,links);
        Routing r;auto p=point(s),duplicate=p;
        r.bind(b,index,p);r.bind(b,index+1,duplicate);
        assert(r.duplicates==1 && !duplicate.intensity && r.bound==1 && !r.lamps);
        assert(r.fires==unsigned(fire) && p.halfHeight==(fire?-1.f:0.f));
        auto ref=direct(p,20,true),x=direct(p,20);
        check(x,ref.x,ref.y,ref.z);
        check(direct(p,100),0,0,0);
        return x;
    };
    auto base=run(300,0,false),on=run(300,0,true);
    assert(on.x<base.x && on.y<base.y && on.z<base.z);
    check(run(300,12,true),on.x,on.y,on.z); // pause and reordered upload
    assert(run(650,0,true).x!=on.x);
    check(run(300,3,true),on.x,on.y,on.z); // rewind
    assert(registry.publish(nullptr,0,1,301,frame));b.publish(frame,links);
    assert(!b.find(3));
    check(run(300,5,true),on.x,on.y,on.z); // owner re-created
    std::puts("ULA05 fire cross, ambiguity, time, range, replay, duplicate and RGB PASS");
}
static void directedFireTest(){
    using namespace DW_ALDR;
    World w;Candidate g{};Evidence e{};
    g.family=Fire;g.crossed=true;g.faces=2;g.first=867;g.anchor={558,448,-450};
    g.material="textures/sfx/xflame2_2500_nolick";g.shaderHash=5962287219757108919ull;
    e.valid=e.located=e.steady=e.aimed=true;e.index=1307;e.target="t391";
    e.p={548,448,-439};e.end={380,316,-532};e.axis={-.720976949f,-.566481888f,-.399112225f};
    e.radius=300;e.width=64;e.rgb={1,.615686f,.235294f};
    assert(directedFlame(g,e));
    // Second shader, near the 20-unit ownership boundary in Escape1.
    auto torch=g;auto aimed=e;
    torch.material="textures/sfx/xflame2_1750_nolick";torch.shaderHash=1701640367652575787ull;
    torch.first=1168;torch.anchor={1664,286,-646};
    aimed.p={1664,272,-660};aimed.rgb={1,.501961f,0};aimed.radius=150;
    aimed.target="t1023";aimed.index=1438;aimed.end={1660,196,-650};
    aimed.axis={-.052110907f,-.990107238f,.130277261f};
    assert(directedFlame(torch,aimed));
    torch.anchor[2]+=1;
    assert(!directedFlame(torch,aimed));
    for(int k=0;k<7;++k){
        auto bad=g;auto row=e;
        if(!k)bad.shaderHash++;
        if(k==1)bad.crossed=false;
        if(k==2)row.aimed=false;
        if(k==3)row.rgb[2]=1;
        if(k==4)row.p[0]+=40;
        if(k==5)row.rgb[1]=std::numeric_limits<float>::quiet_NaN();
        if(k==6)row.located=false;
        assert(!directedFlame(bad,row));
    }
    w.entities.push_back(e);w.groups.push_back(g);
    auto ambiguous=w;ambiguous.groups.push_back(g);ambiguous.indexFire();ambiguous.indexDirected();
    assert(!ambiguous.fixtureFor(e.index).flameCard && ambiguous.fixtureFor(e.index).outer>0);
    w.indexFire();w.indexDirected();
    auto fx=w.fixtureFor(e.index);
    assert(fx.flameCard==868 && fx.outer>0 && !fx.fireSeed && !fx.face);
    DW_ULA::Source src{77,{548,448,-439},300,{1,.615686f,.235294f}};
    static Fixture links[DW_ULA::Capacity];links[77]=fx;
    static DW_ULA::Registry<DW_ULA::Capacity> reg;static DW_ULA::Frame frame;
    assert(reg.publish(&src,1,1,0,frame));
    for(bool hard:{false,true}){
        auto& b=DW_Direct::batch();b.begin(true,true,true,true,hard);
        tag(1,77);b.publish(frame,links);
        DW_Direct::Routing route;Point p=point(src);route.bind(b,1,p);
        assert(route.spots==1 && !route.fires && route.directedFires==unsigned(hard));
        assert(p.twoSided==(hard?868:0) && p.axisV.z==e.axis[2] && p.halfHeight==fx.outer);
        assert(p.radius==300 && p.axisU.y==src.color[1]);
    }
    std::puts("ULA06B directed fire identity, ambiguity, spot preservation and rollback PASS");
}
static void directedTest(){
    directedFireTest();
    using namespace DW_Direct;
    using namespace DW_ALDR;
    World w;
    Candidate sun{};
    sun.family=Sun;sun.verified=true;sun.direction={0,0,1};
    w.groups.push_back(sun);w.suns=1;
    Evidence e{};
    e.valid=e.steady=e.aimed=true;e.index=529;e.target="t515";
    e.p={320,-384,312};e.end={320,-384,256};e.axis={0,0,-1};
    e.radius=175;e.width=64;e.rgb={1,.623529017f,.25097999f};
    w.entities.push_back(e);
    for(int i=0;i<5;++i){
        auto bad=w;
        auto& a=bad.entities.front();
        if(i==0)a.aimed=false;
        if(i==1)a.end=a.p;
        if(i==2)a.width=0;
        if(i==3)a.steady=false;
        if(i==4)a.legacyComma=true;
        bad.suns=2;bad.indexDirected();
        assert(bad.fixtures.empty() && bad.solarAxis==V{});
    }
    w.indexDirected();
    DW_ULA::Source s{652,{320,-384,312},175,{1,.623529017f,.25097999f}};
    static Fixture links[DW_ULA::Capacity];
    links[s.entity]=w.fixtureFor(w.match(s));
    static DW_ULA::Registry<DW_ULA::Capacity> registry;
    static DW_ULA::Frame frame;
    assert(registry.publish(&s,1,1,0,frame));
    auto& b=batch();
    for(bool enabled:{false,true,false}){
        b.begin(true,true,true,enabled);tag(1,s.entity);tag(2,s.entity);
        b.publish(frame,links,w.solarAxis);
        Routing route;
        Point p=point(s),duplicate=p;
        route.bind(b,1,p);route.bind(b,2,duplicate);
        assert(route.spots==unsigned(enabled) && !route.lamps && !route.fires && !duplicate.intensity);
        assert(b.solarAxis[2]==float(enabled));
        if(!enabled){assert(!p.halfHeight);continue;}
        assert(p.axisV.z==-1 && std::abs(p.halfHeight-56/std::hypot(56.,64.))<1e-6);
        const float outer=p.halfHeight,inner=outer+.36f*(1-outer);
        auto gain=[&](float cosine){
            const float t=std::clamp((cosine-outer)/(inner-outer),0.f,1.f);
            return .98f+.02f*t*t*(3-2*t);
        };
        assert(gain(-1)==gain(outer) && gain(outer)==.98f && gain(inner)==1 && gain(1)==1);
        assert(std::abs(gain((outer+inner)*.5f)-.99f)<1e-6f);
    }
    Pair pair{{{1,0,0},6},{{1,0,0},6},{1,0,0},653,{{1,0,0},653},{{1,0,0},653|(15u<<18)}};
    Summary sum;
    sum.add(pair,6,0);
    assert(sum.compared && !sum.lampMismatch && sum.inRange && sum.inCone && sum.sunFacing && sum.sunClear);
    pair.lampReference.surfacePlusOne=653|(8u<<18);
    sum.add(pair,6,1);assert(sum.invalid==1);
    std::puts("ULA05 Crypt2 spot geometry, transitions, bounds and sparse flags PASS");
}
static void solarTest(){
    using namespace DW_ALDR;
    using namespace DW_Direct;
    auto put=[](Text& dst,int at,int v){std::memcpy(&dst[at],&v,4);};
    Text bsp(152,0);bsp.replace(0,4,"IBSP");put(bsp,4,47);
    auto lump=[&](int id,Text bytes){
        put(bsp,8+8*id,int(bsp.size()));put(bsp,12+8*id,int(bytes.size()));bsp+=bytes;
    };
    lump(0,R"({"classname" "worldspawn"})");
    Text materials(144,0),model(40,0),vertices(6*44,0),indices(24,0),faces(208,0);
    materials.replace(0,3,"sky");materials.replace(72,5,"block");
    put(model,28,2);
    for(int n=0;n<2;++n){
        put(materials,72*n+64,4);
        int f=104*n;
        put(faces,f,n);put(faces,f+8,1);put(faces,f+12,n*3);put(faces,f+16,3);
        put(faces,f+20,n*3);put(faces,f+24,3);
        for(int j=0;j<3;++j){
            V v={float(j==1),float(j==2),float(6-n)};
            std::memcpy(&vertices[44*(3*n+j)],v.data(),12);put(indices,4*(3*n+j),j);
        }
    }
    lump(1,materials);lump(7,model);lump(10,vertices);lump(11,indices);lump(13,faces);
    const Text emitter="sky { surfaceparm sky q3map_sun 1 .8 .6 130 220 50 } ";
    const Text aux="block { surfaceparm sky } ";
    auto load=[&](const Text& script){
        Rules rules;parse(rules,script);
        World w;std::ostringstream log;
        assert(scan("synthetic",bsp,rules,w,log));w.indexDirected();return w;
    };
    auto forest=load(emitter+aux);
    assert(forest.suns==1 && std::abs(forest.solarAxis[2]-.76604444f)<1e-5f);
    assert(forest.solar.strength==130 && forest.solar.triangles.size()==2);
    assert(forest.solar.triangles[0].emitter && !forest.solar.triangles[1].emitter);
    assert(forest.solar.fits(2046) && !forest.solar.fits(2047));
    assert(!load(emitter).suns && !load(emitter+aux+aux).suns);
    assert(!load(emitter+"block { surfaceparm sky q3map_sun 1 1 1 50 0 45 }").suns);
    assert(!load(emitter+"block { surfaceparm sky q3map_sun 0 0 0 50 0 45 }").suns);
    put(bsp,get(bsp,8+11*8)+12,3);
    assert(!load(emitter+aux).solar.fits(1));
    put(bsp,get(bsp,8+7*8)+28,1);put(bsp,12+13*8,104);
    auto assault=load("sky { surfaceparm sky q3map_sun 1 .8 .8 160 -65 15 }");
    assert(assault.suns==1 && assault.solar.fits(417) && assault.solar.triangles.size()==1);
    static DW_ULA::Frame frame;
    static DW_ULA::Registry<DW_ULA::Capacity> registry;
    DW_ULA::Source s{1,{0,0,1},5,{1,1,1}};
    assert(registry.publish(&s,1,1,0,frame));
    auto& b=batch();
    b.begin(true,true,true,true);
    b.publish(frame,nullptr,forest.solarAxis,&forest.solar);
    assert(b.solarReady(112) && !b.solarReady(2047));
    for(unsigned count:{81u,94u}){
        assert(!b.needsSolarScene(count,false,false));
        assert(b.needsSolarScene(count,true,false));
        assert(!b.needsSolarScene(count,true,true));
    }
    assert(!b.needsSolarScene(2047,true,false));
    b.begin(true,true,true);
    assert(!b.solarReady(112) && !b.needsSolarScene(81,true,false));
    Summary sum;
    Pair p{};p.clustered.ticket=p.reference.ticket=6;
    for(unsigned flags:{28u|(255u<<6),20u,44u,12u}){
        p.lampReference.surfacePlusOne=flags<<18;
        sum.add(p,6,0);
    }
    assert(sum.sunFacing==4 && sum.sunClear==3 && sum.sunSky==2 && sum.sunAux==1);
    assert(sum.sunVisible==1 && sum.sunPeak==255 && !sum.invalid && sum.compared==4);
    p.lampReference.surfacePlusOne=(44u|(1u<<6))<<18;
    sum.add(p,6,0);assert(sum.invalid==1);
    std::puts("ULA05 dual sky, authored source, conflicts, missing geometry and probe decode PASS");
}
static void transientTest(){
    using namespace DW_Direct;
    static DW_ULA::Registry<DW_ULA::Capacity> registry;
    static DW_ULA::Frame f;
    static DW_Events::Registry live;
    static DW_Events::Batch input;
    DW_ULA::Source s{7,{0,0,0},128,{1,.5f,.25f}};
    auto& b=batch();
    std::uint64_t generation=0;
    for(int time:{100,105,110,120,130}){
        assert(registry.publish(&s,1,2,time,f));
        b.begin(true,true,true,true);
        input.clear();
        if(time!=105 && time!=120){
            const int birth=time==130?130:100;
            input.add(DW_Events::Muzzle,7,birth,birth+20,s.origin,s.radius,s.color);
            b.arm(input.data[0]);b.accepted(4);
            b.arm(input.data[0]);b.accepted(5);
        }
        b.accepted(6);tag(3,s.entity);
        const auto& v=live.publish(f.epoch,time,input);
        b.publish(f,nullptr,{},nullptr,&v);
        Routing r;
        Point flash=point(s),other=flash,steady=flash;
        r.bind(b,3,steady);r.bind(b,4,flash);r.bind(b,5,other);
        assert(!b.event(6) && !b.event(3) && steady.halfWidth==8 && r.bound==1);
        if(time==105 || time==120){
            assert(!r.flashes && !flash.halfWidth && !r.firstEvent);
            assert(time==105?v.held==1:v.expired==1);
            continue;
        }
        assert(r.flashes==1 && flash.halfWidth==2056 && r.duplicates==1 && !other.intensity);
        check(direct(flash,64),.25f,.125f,.0625f);
        if(time==100)generation=r.firstEvent;
        if(time==110)assert(r.firstEvent==generation);
        if(time==130)assert(r.firstEvent!=generation);
        Point changed=point(s);changed.radius+=1;
        Routing fallback;fallback.bind(b,4,changed);
        assert(fallback.eventFallback==1 && !changed.halfWidth && changed.intensity==1);
    }
    for(auto kind:{DW_Events::Blast,DW_Events::Sprite}){
        live.reset();
        for(int t:{150,175,200}){
            b.begin(true,true,true,true);input.clear();
            assert(registry.publish(&s,1,2,t,f));
            auto p=point(s);
            const float k=t==150?1.f:.5f;
            if(kind==DW_Events::Blast)p.radius*=k;
            else p.color={k,k*.5f,k*.25f};
            const float rgb[]={p.color.x,p.color.y,p.color.z};
            input.add(kind,767,100,200,s.origin,p.radius,rgb);
            b.arm(input.data[0]);b.accepted(0);
            const auto& v=live.publish(f.epoch,t,input);
            b.publish(f,nullptr,{},nullptr,&v);
            Routing r;r.bind(b,0,p);
            if(t==200){assert(!p.halfWidth && !r.blasts && r.eventFallback);continue;}
            assert(r.blasts && p.halfWidth==DW_Events::limit);
            auto expected=direct(p,32,true);
            check(direct(p,32),expected.x,expected.y,expected.z);
        }
    }
    b.begin(true,true,true,false);b.arm(input.data[0]);b.accepted(0);
    assert(!b.tags[0] && !b.reported);
    std::puts("ULA05 flash lifetime, held slots, owner reuse, collision, blast and sprite fade PASS");
}
// Replay the authored grenade profile from Run 52268640785. A particle
// without a local entity must not displace an existing light or camera fill.
static void impactTest(){
    using namespace DW_Direct;
    static DW_Events::Impacts live;
    static DW_ULA::Frame frame;
    struct Row {RGB position{},color{},axisU{};float radius=0,intensity=0,halfWidth=0;unsigned type=0;};
    Row rows[8]{};
    rows[0].type=1;rows[0].radius=77;
    float pos[]={4716,7062,1152},rgb[]={.75f,.5f,.1f};
    frame.epoch=6;
    ImpactPlan plan;
    ImpactAudit audit;
    auto observe=[&](int age){
        frame.time=81008+age;
        live.advance(frame.epoch,frame.time);
        plan.collect(live,frame,6,14);
    };
    live.add(6,81008,1000,pos,300,rgb,false);
    for(int age:{0,500,750,999}){
        observe(age);
        assert(plan.count==1 && plan.append(rows,1,1,1)==0);
        assert(plan.append(rows,1,2,1)==1 && rows[0].radius==77);
        const auto& r=rows[1];
        const float w=age<=500?1.f:(1000-age)/500.f;
        assert(r.halfWidth==4865 && r.type==1 && r.radius==300 && r.intensity==1);
        check(r.color,.75f*w*.125f,.5f*w*.125f,.1f*w*.125f);
        check(r.axisU,r.color.x,r.color.y,r.color.z);
        assert(plan.append(rows,2,3,1)==0);
    }
    observe(1000);assert(!plan.count && !plan.append(rows,1,3,1));
    live.add(6,83000,1000,pos,300,rgb,true);
    live.add(7,83000,1000,pos,300,rgb,false);
    observe(1992);assert(!plan.count);
    for(int j=0;j<6;++j){
        pos[0]+=8;
        live.add(14,85000,1000,pos,300,rgb,false);
        if(!j)live.add(14,85000,1000,pos,300,rgb,false);
    }
    observe(3992);
    assert(plan.count==4 && plan.blocked==1 && plan.overflow==2);
    assert(plan.append(rows,1,3,1)==2);
    frame.serial=10;assert(audit.sample(frame,1,false));
    frame.serial=11;assert(!audit.sample(frame,2,false));
    frame.serial=55;assert(!audit.sample(frame,1,false) && audit.sample(frame,2,false));
    frame.serial=58;assert(!audit.sample(frame,3,true));
    frame.serial=140;assert(!audit.sample(frame,3,false));
    frame.epoch=10;plan.collect(live,frame,6,14);assert(!plan.count);
    assert(audit.sample(frame,1,false));
    Pair pair{{{1,0,0},2},{{1,0,0},2},{1,0,0},4865,{{1,0,0},4865},{{1,0,0},4865}};
    Summary sum;sum.add(pair,2,0);
    assert(sum.compared==1 && sum.lampPositive==1 && !sum.invalid);
    pair.ownerPlusOne=4869;sum.add(pair,2,1);assert(sum.invalid==1);
    std::puts("ULA05 particle grenade fade, expiry, collision, native priority and probe budget PASS");
}
static void styleTest(){
    using namespace DW_Direct;
    static DW_ULA::Registry<DW_ULA::Capacity> registry;
    static DW_ULA::Frame f;
    static DW_Events::Registry live;
    static DW_Events::Batch input;
    DW_ULA::Source anchor{7,{0,0,0},128,{1,.5f,.25f}};
    DW_ULA::Source lamp{2047,{328,448,-532},500,{117.f/255,221.f/255,1}};
    static_assert(!DW_StaticLight::tagged(DW_StaticLight::style(2047)));
    static_assert(!DW_StaticLight::styled(DW_StaticLight::encode(7)));
    static_assert(DW_StaticLight::style(-1)==0 && DW_StaticLight::style(2048)==0);
    static_assert(DW_StaticLight::styled(DW_StaticLight::style(0)));
    auto& b=batch();
    std::uint64_t first=0;
    for(int t:{0,3000,3100,3200,7000,9000,13000}){
        const bool on=(t>=3000 && t<7000) || t==9000;
        input.clear();
        if(on)input.add(DW_Events::Constant,lamp.entity,0,0,lamp.origin,lamp.radius,lamp.color);
        assert(registry.publish(&anchor,1,2,t,f));
        const auto& v=live.publish(f.epoch,t,input);
        b.begin(true,true,true,true);
        tag(0,StyleBase+lamp.entity);tag(1,StyleBase+lamp.entity);
        b.publish(f,nullptr,{},nullptr,&v);
        Routing r;
        auto p=point(lamp);
        p.radius=t==3100?0:216.67f;
        auto copy=p;
        r.bind(b,0,p);
        if(!on || !p.radius){
            assert(!r.styles && r.styleFallback && !p.halfWidth && p.intensity==1);
            if(t==7000 || t==13000)assert(v.expired==1);
            continue;
        }
        assert(r.styles==1 && r.styleOwner==2047 && p.halfWidth==2048 && p.radius==copy.radius);
        assert(direct(p,400).x==direct(copy,400).x && direct(p,400).x>0);
        if(t==3000)first=r.styleGeneration;
        if(t==3200)assert(first==r.styleGeneration);
        if(t==9000)assert(first!=r.styleGeneration);
        r.bind(b,1,copy);
        assert(r.duplicates==1 && copy.intensity==0);
        auto wrong=point(lamp);wrong.position.x+=1;
        r.bind(b,0,wrong);
        assert(r.styleFallback==1 && !wrong.halfWidth && wrong.intensity==1);
        b.begin(true,true,true,false);
        tag(0,StyleBase+lamp.entity);
        assert(!b.tags[0]);
    }
    // Escape1 alarm_box t295. Four red dlights share RGB but not identity.
    DW_ULA::Source red[]={{21,{-924,444,-300},500,{1,0,0}},{22,{-155,819,-298},500,{1,0,0}},
                          {23,{-160,344,564},500,{1,0,0}},{24,{112,152,536},500,{1,0,0}}};
    for(int time:{115580,115581,137047}){
        const bool on=time==115581;
        input.clear();
        b.begin(true,true,true,true);
        assert(registry.publish(&anchor,1,2,time,f));
        if(on)for(const auto& s:red){
            input.add(DW_Events::Constant,s.entity,0,0,s.origin,s.radius,s.color);
            tag(s.entity,StyleBase+s.entity);
        }
        const auto& v=live.publish(f.epoch,time,input);
        b.publish(f,nullptr,{},nullptr,&v);
        Routing r;
        for(const auto& s:red){
            auto p=point(s);p.radius=100;
            r.bind(b,s.entity,p);
            assert(p.intensity==1 && p.halfWidth==(on?s.entity+1:0));
        }
        assert(r.styles==(on?4u:0u) && r.redStyles==r.styles && !r.duplicates);
        if(time==137047)assert(v.expired==4);
    }
    std::puts("ULA05 lightstyle ON/OFF, generation, radius, duplicate and fallback PASS");
}
static void motionTest(){
    using namespace DW_Direct;
    static DW_ULA::Registry<DW_ULA::Capacity> registry;
    static DW_ULA::Frame f;
    static DW_Events::Registry live;
    static DW_Events::Batch input;
    static DW_Events::Presentation view;
    DW_ULA::Source anchor{7,{0,0,0},128,{1,.5f,.25f}};
    DW_ULA::Source light{2047,{10,1,2},200,{.75f,.3f,0}};
    auto& b=batch();
    static_assert(DW_StaticLight::mobile(DW_StaticLight::moving(2047)));
    static_assert(!DW_StaticLight::styled(DW_StaticLight::moving(0)));
    static_assert(!DW_StaticLight::tagged(DW_StaticLight::moving(1)));
    static_assert(!DW_StaticLight::moving(-1) && !DW_StaticLight::moving(2048));
    std::uint64_t generation=0;
    for(int t:{100,110,120,130,230,231,240,250}){
        const bool rocket=t>=120;
        assert(registry.publish(&anchor,1,9,t,f));
        b.begin(true,true,true,true);
        input.clear();view.begin();
        light.origin[0]=float(t);
        auto row=point(light);
        row.position.x+=8; // client interpolation differs from authoritative pose
        const float pos[]={row.position.x,1,2};
        if(!rocket){
            input.add(DW_Events::Mobile,light.entity,t==100?10:0,0,light.origin,200,light.color);
            tag(0,(t==100?0:MovingBase)+light.entity);
            tag(1,(t==100?0:MovingBase)+light.entity);
        }else{
            if(t<=130 || t>=240)
                input.add(DW_Events::Projectile,light.entity,t>=240?240:120,0,light.origin,200,light.color);
            view.observed.add(DW_Events::Projectile,light.entity,t==250?240:120,0,pos,200,light.color);
            for(int i:{0,1}){b.arm(view.observed.data[0]);b.accepted(i);}
        }
        view.reconcile(live.view(),f.epoch,t,input);
        const auto& v=live.publish(f.epoch,t,input);
        b.publish(f,nullptr,{},nullptr,&v);
        Routing r;
        auto copy=row,wrong=row;
        wrong.radius=201;
        Routing reject;
        reject.bind(b,0,wrong);
        assert(!wrong.halfWidth && wrong.intensity==1);
        r.bind(b,0,row);
        if(t==231 || t==240){
            assert(!row.halfWidth && row.intensity==1 && r.motionFallback==1);
            continue;
        }
        assert(row.position.x==pos[0] && row.halfWidth==2048 && r.motionOwner==2047);
        assert(r.motionPosition[0]==pos[0] && r.motionPosition[1]==1 && r.motionPosition[2]==2);
        assert(direct(row,pos[0]+10).x==direct(copy,pos[0]+10).x);
        assert(r.moving==unsigned(!rocket) && r.attached==unsigned(t==100));
        assert(r.rockets==unsigned(rocket) && r.bridged==unsigned(t==230));
        if(t==120)generation=r.motionGeneration;
        if(t==130 || t==230)assert(generation==r.motionGeneration);
        if(t==250)assert(generation!=r.motionGeneration);
        r.bind(b,1,copy);
        assert(r.duplicates==1 && copy.intensity==0);
        b.begin(true,true,true,false);
        tag(0,MovingBase+light.entity);
        assert(!b.tags[0]);
    }
    std::puts("ULA05 mover, trajectory, interpolation, rocket reuse and 100ms boundary PASS");
}
#include "../src/renderer/dw_p04b.h"
static void targetTest(){
    using namespace DW_Direct;
    static_assert(119808+64*sizeof(TargetResult)==DW_P04E2::segmentOffset(576));
    struct Vertex { float xyz[3]; };
    struct Mesh { std::vector<Vertex> verticesCpu;std::vector<unsigned> indicesCpu; };
    struct Target {float origin[3],direction[3];} t{};
    Mesh mesh{{{{0,0,0}},{{3,0,0}},{{0,3,0}}},{0,1,2}};
    const float tr[]={0,0,1,2925, 1,0,0,2825, 0,1,0,160};
    assert(DW_P04D::aim(t,mesh,tr,0));
    assert(std::abs(t.origin[0]+.05f*t.direction[0]-2925)<.001f);
    assert(t.origin[1]==2826 && t.origin[2]==161);
    PairRanks ranks;
    for(int i=0;i<32;++i)assert(ranks.admit(1)==i);
    assert(ranks.admit(1)==-1);
    for(int i=0;i<32;++i)assert(ranks.admit(.5f)==i);
    assert(ranks.admit(.6f)==-1 && ranks.admit(.1f)==0 && ranks.count==32);
    PairLights lights;
    lights.consider(8,0,2);lights.consider(9,4,2);lights.consider(7,1,-2);
    assert(lights.count==0);
    lights.consider(0,9,4);lights.consider(1,4,4);lights.consider(2,16,10);lights.consider(3,1,2);
    assert(lights.count==3 && lights.index[0]==2 && lights.index[1]==1 && lights.index[2]==3);
    for(unsigned tag:{16u,32u}){
        TargetSummary a;
        unsigned id=(8557u<<6)|tag;
        a.add({12,id,id,id,18,id},12,tag);
        a.add({12,id,id,id,0,0},12,tag);
        a.add({12,id,id,id+64,18,id+64},12,tag); // same role, wrong instance
        a.add({12,id,0,id,0,0},12,tag);
        a.add({12,0,0,0,0,0},12,tag);
        a.add({10,id,id,id,0,0},12,tag); // stale ticket
        a.add({12,id,id,id,0,id},12,tag);
        a.add({12,id,id,id,0,0},12,48-tag);
        assert(a.count==4 && a.both==2 && a.miss==1 && a.other==1);
        assert(a.invalid==3 && a.lit==2 && a.lightHit==1);
        assert(a.firstInstancePlusOne==8557 && a.firstLightPlusOne==18);
        assert(a.unresolved==2 && !a.recovered);
        TargetSummary b;
        // Parallel planes at 0.04 and 0.05 on a segment of length 0.1.
        // Neighbour wins forward, target wins reverse. Filtering must retain raw other.
        b.add({12,id,id+64,id,(9u<<16)|18u,id},12,tag);
        b.add({12,id,id+64,id+128,1u<<16,0},12,tag);
        b.add({12,id,id+64,id+128,3u<<16,0},12,tag);
        b.add({12,id,id,id,1u<<16,0},12,tag);
        b.add({12,id,id,id,4u<<16,0},12,tag);
        b.add({12,id,id,id,12u<<16,0},12,tag);
        assert(b.other==3 && b.recovered==2 && b.unresolved==1 && b.invalid==3);
        assert(b.retries==2 && b.lightHit==1 && b.firstLightPlusOne==18);
    }
    std::puts("ULA06 target transform, index, role, independent light ray and stale ticket PASS");
}
static void hardTest(){
    using namespace DW_Direct;
    static DW_ULA::Frame frame;
    static DW_ULA::Registry<DW_ULA::Capacity> registry;
    DW_ULA::Source light{17,{100,0,5},200,{1,.8f,.4f}};
    assert(registry.publish(&light,1,1,50,frame));
    auto& b=batch();
    for(bool enabled:{false,true}){
        b.begin(true,true,true,enabled);
        b.publish(frame);
        assert(!b.needsHardScene(0,true) && !b.needsHardScene(2,true));
        assert(b.needsHardScene(1,true)==enabled);
        for(int i=0;i<18000;++i)assert(!b.needsHardScene(1,false));
    }
    b.begin(true,true,true,true);
    assert(!b.needsHardScene(1,true));
    assert(!b.needsRuntimeScene(1,false));
    b.begin(true,true,true,true,true);
    assert(!b.needsRuntimeScene(1,false));
    b.publish(frame);
    assert(!b.needsRuntimeScene(0,false) && !b.needsRuntimeScene(2,false));
    assert(!b.needsRuntimeScene(1,true)); // legacy shadows already own visibility
    for(int i=0;i<18000;++i)assert(b.needsRuntimeScene(1,false));
    b.begin(true,true,true,true);
    b.publish(frame);
    assert(!b.needsRuntimeScene(1,false) && b.needsHardScene(1,true));
    b.begin(false);
    assert(!b.runtimeHard && !b.needsRuntimeScene(1,false));
    // Fully occluded lanes have zero direct energy and no first positive owner.
    Summary live;
    Pair dark{};
    dark.clustered.ticket=dark.reference.ticket=2;
    dark.lamp.surfacePlusOne=15u<<27;
    live.add(dark,2,0);
    assert(live.compared==1 && live.tested==1 && live.occluded==1 && live.modelBlocked==1 &&
           live.dynamicBlocker==1 && !live.invalid && !live.positive && !live.hard.blocked);
    dark.lamp.surfacePlusOne=16u<<27;
    live.add(dark,2,1);
    assert(live.guarded==1 && live.tested==1);
    for(unsigned malformed:{2u,4u,8u}){
        dark.lamp.surfacePlusOne=malformed<<27;
        live.add(dark,2,2);
    }
    assert(live.invalid==3);
    std::puts("ULA06B current AS, legacy bypass, reset and dark receiver flags PASS");
    // Validate both metadata halves on the same 80-byte lane.
    Pair p{{{1,0,0},2},{{1,0,0},2},{1,0,0},18,{{1,0,0},18},{{1,0,0},18|(28u<<18)}};
    Summary a,repeat;
    unsigned lane=0;
    for(unsigned word:{1u,2u,2u|(4u<<3),2u|(16u<<3),2u|(32u<<3),3u,4u,5u}){
        p.lamp.surfacePlusOne=18|(word<<18);
        a.add(p,2,lane);repeat.add(p,2,lane++);
    }
    const auto& h=a.hard;
    assert(h.clear==1 && h.blocked==4 && h.brush==1 && h.hiddenNPC==1 && h.offBrush==1);
    assert(h.invalid==1 && h.range==1 && h.asymmetric==1 && !h.personal);
    assert(h.signature==repeat.hard.signature && h.signature && a.sunVisible==8);
    assert(a.compared==8 && !a.invalid && !a.lampMismatch && !a.mismatch);
    p.lamp.surfacePlusOne=18|(9u<<18);
    a.add(p,2,8);
    assert(a.invalid==1 && a.hard.signature==repeat.hard.signature);
    p.lamp.surfacePlusOne=18|(1u<<18);
    a.add(p,4,8);
    assert(a.invalid==2 && a.hard.clear==1);
    std::puts("ULA06 capture gate, offscreen tags, paired metadata and stale ticket PASS");
}
static void runtimeRouteTest(){
    using namespace DW_Direct;
    constexpr unsigned native=0x90000000u,asReady=0x20000000u;
    // AUTO marked the request active, but the shader rejected compact frames.
    static_assert(!hardActive(native|0x00100000u));
    static_assert(hardActive(native|0x00100000u|asReady));
    for(unsigned i=0;i<8912;++i){
        const bool audit=i<273;
        const unsigned start=native|(i%2?0x01000000u:0u);
        const unsigned flags=runtimeFlags(start,true,true);
        assert(hardActive(flags) && (flags&65535u)==0 && !(flags&0x40000000u));
        assert(hardActive(flags|(audit?asReady|94u:0u)));
        assert(!hardActive(flags&~0x1ff00000u)); // original-row retry
        assert(!hardActive(runtimeFlags(start,false,true)|asReady)); // Home / legacy
        assert(!hardActive(runtimeFlags(start,true,false)));
        assert(!hardActive(runtimeFlags(0x80000000u,true,true)|0x12000000u)); // solar probe only
    }
    std::puts("ULA06B compact and extended constant masks, rollback, AS and retry PASS");
}
static void autoTest(){
    using namespace DW_Direct;
    Contrast ab;
    DW_Spatial::Result on{{.2f,.4f,.4f},9},off=on;
    ab.add(on,off,8,1);
    assert(ab.valid==1 && !ab.changed && !ab.bad);
    off.rgb[0]+=.04f;
    ab.add(on,off,8,77);
    assert(ab.strong==1 && ab.changed==1 && ab.peak>10 && ab.lane==77);
    ab.add(off,on,8,78);
    assert(ab.brighter==1 && ab.strong==1);
    ab.add(on,off,12,1);
    off.rgb[2]=std::numeric_limits<float>::quiet_NaN();
    ab.add(on,off,8,1);
    assert(ab.bad==2 && ab.valid==3);
    ControlLane range{};
    range.ticket=9;range.nearestPlusOne=20;range.normalized=1;
    ab.reach(range,8,2);
    range.normalized=.75f;ab.reach(range,8,4);
    range.ticket=8;ab.reach(range,8,5);
    range.ticket=9;range.slot=256;ab.reach(range,8,6);
    assert(ab.inside==1 && ab.outside==1 && ab.closestLane==4 && ab.bad==3);
    static_assert(casterMask(1)==1 && casterMask(255)==2 && casterMask(128)==128);
    for(unsigned m:{1u,255u,128u}){
        assert((casterMask(m)&255)!=0);
        assert(bool(casterMask(m)&127)==bool(m&127));
        assert(bool(casterMask(m)&130)==(m!=1));
    }
    SkyBounds box;
    const DW_ALDR::V sun{.40821782f,-.87542611f,.25881904f};
    const DW_ALDR::V origin{3561.38f,650.45f,160.33f};
    box.include(origin,sun);
    for(float d:{-131072.f,-1.f,0.f,100.f,131072.f}){
        float z=origin[2]+d*sun[2];
        float x=(origin[0]+d*sun[0])*sun[2]-z*sun[0];
        float y=(origin[1]+d*sun[1])*sun[2]-z*sun[1];
        assert(x>=box.x0 && x<=box.x1 && y>=box.y0 && y<=box.y1);
    }
    SourceContrast counts;
    counts.add(1,false);counts.add(3,true);counts.add(0,true);counts.add(32,true);
    assert(!counts.mask && counts.mixed==1);
    for(unsigned k=0;k<4;++k)counts.add(1u<<k,true);
    assert(counts.mask==15 && counts.strong[0]==1 && counts.strong[3]==1);
    counts.add(16,true);assert(counts.strong[4]==1 && counts.mask==31);
    static_assert(fixturePass(19,0)==0 && fixturePass(4,1)==7 && fixturePass(8,0)==8);
    static_assert(fixturePass(15,0)==7 && fixturePass(15,1)==8);
    static_assert(casterMask(4,4)==4 && casterMask(4,16)==4 && casterMask(255,32)==8);
    static_assert(casterMask(1,4)==1 && casterMask(128,8)==128);
    static_assert(fixtureReach(21,13299,0)==160 && fixtureReach(50,1,0)==160);
    static_assert(fixtureReach(100,-1,0)==160 && fixtureReach(140,-1,0)==210);
    static_assert(fixtureReach(575,.8f,971)==575 && fixtureReach(150,.8f,1169)==225);
    static_assert(fixtureReach(65,.8f,0)==65 && fixtureReach(32,0,0)==32);
    for(unsigned j=0;j<15;++j){
        assert(checkPass(2*j,true)==9+j%5 && checkPass(2*j,false)==9+j%3);
        assert(checkPass(2*j+1,true)==16+j%4 && checkPass(2*j+1,false)==16+j%4);
        static_assert(DW_StaticLight::uprightBar(0,4,96) && DW_StaticLight::uprightBar(3,3,64));
        static_assert(!DW_StaticLight::uprightBar(0,64,96) && !DW_StaticLight::uprightBar(4,4,4));
        static_assert(!DW_StaticLight::uprightBar(0,0,48) && !DW_StaticLight::uprightBar(-1,4,48));
    }
    DW_Spatial::Scene bounds{};
    float center[]={0,0,0},floor[]={0,0,-139};
    bounds.set(0,center,21);bounds.finish(1);
    assert(!bounds.point(floor).has(0));
    bounds.set(0,center,fixtureReach(21,1,0));bounds.finish(1);
    assert(bounds.point(floor).has(0));
    static_assert(casterMask(255,4)==2 && casterMask(255,16)==2);
    DW_DoorProbe::Models models;
    models.record(models.index("*22"),true);assert(models.door(22));
    models.record(models.index("*22"),false);assert(!models.door(22));
    assert(!models.index("*22x") && !models.index("*2048") && !models.index("door") && !models.index("*0"));
    AutoEvidence maps;
    assert(!maps.doorDue(100,false) && maps.doorDue(100,true) && !maps.doorDue(114,true) && maps.doorDue(115,true));
    maps.map(10);maps.offer(100,8);maps.observe(300,8,2);maps.offer(310,8);
    assert(maps.eligible(310));maps.finish(310,8,true);
    maps.map(10);maps.offer(400,8);assert(!maps.eligible(400));
    maps.map(14);maps.offer(410,8);maps.offer(600,8);assert(!maps.eligible(600));
    maps.observe(600,8,3);maps.offer(610,8);assert(maps.eligible(610) && maps.saved==1);
    std::puts("ULA06B caster masks, coverage, controls and cross-map evidence PASS");
    AutoEvidence idle;
    idle.offer(100,4);idle.offer(400,4);assert(!idle.eligible(400));
    idle.observe(400,7,1);idle.offer(450,4);assert(idle.eligible(450));
    idle.offer(551,4);assert(!idle.eligible(551));
    idle.offer(552,16);assert(!idle.eligible(552));
    AutoEvidence plan;
    assert(!plan.eventDue(100,false) && plan.eventDue(100,true) && !plan.eventDue(144,true));
    assert(plan.eventDue(145,true) && !plan.eligible(224));
    plan.observe(826,8,1);plan.offer(828,9);
    assert(!plan.eligible(828) && !plan.eligible(977));
    plan.stage(978,32,18);
    plan.review(978,16,0,0);
    assert(!plan.reason);
    DW_Spatial::Result dark{{0,.2f,0},9},bright{{0,.4f,0},9};
    plan.record(575,8,true,dark,bright,8);
    assert(plan.count==1 && plan.samples[0].x==31 && plan.samples[0].y==17);
    std::uint8_t pixels[18*256]{};
    auto& channel=pixels[17*256+31*4+1];
    channel=51;assert(plan.compare(pixels,256).on==1);
    channel=102;assert(plan.compare(pixels,256).off==1);
    channel=78;assert(plan.compare(pixels,256).other==1);
    plan.review(978,64,1,1);assert(!plan.reason);
    plan.review(979,8,1,0);assert(!plan.reason);
    plan.review(978,8,1,8);assert(plan.reason==8);
    channel=51;assert(plan.compare(pixels,256).targetOn==1);
    channel=102;assert(plan.compare(pixels,256).targetOff==1);
    plan.finish(978,8,true);
    assert(plan.eligible(2000));
    for(unsigned j=0;j<3;++j){
        unsigned f=2000+75*j;
        plan.observe(f,7,2);plan.offer(f,15);
        assert(plan.eligible(f));
        plan.stage(f,1920,1080);
        for(unsigned k=0;k<20;++k)plan.record(k,8,false,dark,bright,1);
        assert(plan.samples[0].x==41 && plan.samples[0].y==20);
        plan.review(f,15,20,15);
        assert(plan.reason==(j==0?2u:j==1?4u:1u));
        plan.finish(f,plan.reason,true);
        assert(!plan.eligible(f+74));
    }
    assert(!plan.eligible(90000));
    AutoEvidence fail;fail.offer(1,15);
    for(unsigned j=0;j<8;++j)fail.finish(j*225,1,false);
    assert(!fail.eligible(90000) && !fail.saved && !fail.seen);
    std::puts("ULA06B AUTO same-frame control, invalid samples, deduplication and shot budget PASS");
}
static void universalTest(){
    using namespace DW_ALDR;
    using namespace DW_Direct;
    World w;
    Candidate g;
    g.family=Baked;g.faces=1;g.material="textures/lights/light_xlight_2500";
    g.shaderHash=3827948618448853482ull;g.direction={0,0,-1};g.strength=2500;
    for(int i=0;i<48;++i){
        g.first=700+i;g.anchor={-2048.f+100*i,3152,320};
        w.groups.push_back(g);
    }
    w.indexLamps();assert(w.solar.panels.size()==48 && w.fixtures.empty());
    static DW_ULA::Frame empty{};
    empty.serial=1;empty.epoch=1;
    auto& local=batch();local.begin(true,true,true,true,true);
    local.publish(empty,nullptr,{},&w.solar);
    assert(local.needsRuntimeScene(0,false) && !local.solarReady(0));
    local.begin(false);assert(!local.needsRuntimeScene(0,false));
    assert(w.solar.panels[0].radius==544);
    assert(384*384<320*320+300*300 && 544*544>320*320+300*300);
    Evidence e;e.located=true;e.p=g.anchor;w.entities={e};
    w.indexLamps();assert(w.solar.panels.size()==47 && w.solar.nearby==1);
    w.entities.clear();w.groups.push_back(g);w.indexLamps();assert(w.solar.merged==1);
    w.groups.pop_back();++w.fingerprint;w.indexLamps();assert(w.solar.panels.size()==48);
    w.groups[0].owner=1;w.groups[1].shaderHash=0;w.groups[2].strength=0;
    w.groups[3].strength=7000;w.indexLamps();
    assert(w.solar.panels.size()==45 && w.solar.panels[0].power>w.solar.panels[1].power);
    for(unsigned i=0;i<w.solar.panels.size();++i){
        auto& s=w.solar.panels[i];
        for(float x:{-s.radius,0.f,s.radius}){
            for(int k=0;k<3;k++){
                int position=int(std::floor((s.p[k]+s.axis[k]+x)/64.f));
                auto& cell=w.solar.cells[Solar::slice(k,position)];
                assert((cell[i/32]&(1u<<(i%32))) && (cell[16]&(1u<<(i/32))));
            }
        }
    }
    w.groups.clear();g.family=Fire;g.material="textures/sfx/flame2";g.anchor={-768,-3134,-598};
    w.groups.push_back(g);g.anchor={-766,-3136,-598};w.groups.push_back(g);
    w.indexLamps();assert(w.solar.panels.size()==1 && w.solar.flames==1);
    assert(w.solar.panels[0].p[0]==-767 && w.solar.panels[0].axis==V{});
    w.groups.clear();w.indexLamps();assert(w.solar.cells.empty() && !w.solar.flames);
    for(int j=0;j<513;++j){g.anchor[0]=float(j*10);w.groups.push_back(g);}
    w.indexLamps();assert(w.solar.overflow && w.solar.panels.empty());
    static_assert((casterMask(17)&1)==1 && (casterMask(33)&1)==1 && !(casterMask(17)&142));
    static_assert(DW_StaticLight::electric(DW_StaticLight::arc(11,true)) && DW_StaticLight::interval(0)==1);
    auto& b=batch();Routing r;
    Point p={{0,0,1},200,{.2f,.6f,1},1};
    b.begin(true,true,true,true,true);tag(17,ArcBase+14);r.bind(b,17,p);
    assert(r.arcs==1 && b.acceptedArcs==1 && p.twoSided==arcMarker && p.halfWidth==15 && p.axisU.y==p.color.y);
    AutoEvidence scheduler{};
    assert(!scheduler.arcDue(5,false) && scheduler.arcDue(6,true));
    assert(!scheduler.arcDue(50,true) && scheduler.arcDue(51,true));
    assert(!scheduler.arcPair(6,16) && scheduler.arcPair(7,32));
    assert(!scheduler.arcPair(51,36) && scheduler.arcPair(52,36));
    scheduler.map(5);assert(scheduler.arcDue(53,true) && scheduler.arcPair(53,32));
    Density gains;
    assert(gains.pack()==30u*266305u);
    gains.master=0;assert(!gains.pack() && !gains.gain(gains.sun));
    gains={1.5f,1,2,.5f,-1};
    assert((gains.pack()&63)==45 && ((gains.pack()>>6)&63)==60 &&
           ((gains.pack()>>12)&63)==23 && !(gains.pack()>>18));
    assert(Density::limit(std::numeric_limits<float>::infinity())==1);
    for(int j=0;j<=60;++j){
        gains={float(j)/30.f,1,1,1,1};
        assert(unsigned(float(gains.pack()))==unsigned(j)*266305u);
    }
    b.begin(true,true,true,true,false);tag(17,ArcBase+14);assert(!b.tags[17]);
    b.begin(false);
    static_assert(DW_Direct::casterMask(8)==8 && DW_Direct::casterMask(8,4)==2);
    float phase=.2f,alpha=1;
    DW_FlameVisual::stopped(500,0,1000,420,phase,alpha);
    assert(phase==.5f && alpha==.5f);
    DW_FlameVisual::stopped(580,0,1000,420,phase,alpha);
    assert(phase>.5f && !alpha);
    phase=.9f;alpha=1;
    DW_FlameVisual::stopped(500,0,1000,500,phase,alpha);
    assert(phase==.9f && alpha==1);
    DW_FlameVisual::stopped(500,0,500,500,phase,alpha);assert(!alpha);
}
int main() {
    universalTest();
    runtimeRouteTest();
    autoTest();
    targetTest();
    hardTest();
    motionTest();
    styleTest();
    impactTest();
    transientTest();
    solarTest();
    directedTest();
    fireTest();
    lampTest();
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
