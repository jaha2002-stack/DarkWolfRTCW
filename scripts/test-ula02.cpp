#include "../src/game/dw_ula08a1.h"
#include "../src/client/dw_ula02.h"
#include <cassert>
#include <cstdio>
using namespace DW_ALDR;
static void put(Text& b,int offset,int value){std::memcpy(&b[offset],&value,4);}
static Text fixture(){
    Text b(152,0);b.replace(0,4,"IBSP");put(b,4,47);
    auto lump=[&](int i,Text data){
        put(b,8+8*i,int(b.size()));put(b,12+8*i,int(data.size()));b+=data;
    };
    lump(0,R"({"classname" "light" "origin" "1 2 3" "light" "35" "fade" "0,2"}
              {"classname" "light" "origin" "1 2 3" "light" "40" "fade" ".2"}
              {"classname" "light" "origin" "2 2 3" "light" "75" "fade" "2"}
              {"classname" "light" "origin" "3 2 3" "light" "35" "fade" "0,2x" "target" "t1"}
              {"classname" "info_null" "targetname" "t1" "origin" "3 2 103"})");
    Text shader(72,0);shader.replace(0,3,"sky");put(shader,64,4);lump(1,shader);
    Text model(40,0);put(model,28,2);lump(7,model);
    lump(13,Text(208,0));return b;
}
#include "../src/game/dw_ula02d.h"
static void lifecycle(){
    using namespace DW_Events;
    static Registry r{};static Batch b{};float p[3]={1,2,3},c[3]={1,1,1};
    b.add(Mobile,1,0,0,p,10,c);
    b.add(Muzzle,1,100,131,p,15,c);
    b.add(Muzzle,1,100,131,p,15,c);
    const auto& first=r.publish(1,100,b);
    assert(first.count==2 && first.born==2 && first.repeated==1);
    const auto original=first.entries[0].generation;
    b.clear();p[0]=5;
    b.add(Muzzle,1,100,131,p,15,c);
    b.add(Mobile,1,0,0,p,20,c);
    const auto& second=r.publish(1,110,b);
    assert(second.entries[1].generation==first.entries[0].generation && !second.born);
    assert(second.moved==2 && second.changed==1 && second.entries[1].physical==2);
    b.clear();const auto& third=r.publish(1,130,b);
    assert(third.held==1 && third.expired==1 && third.count==1);
    assert(!r.publish(1,131,b).count);
    b.add(Mobile,1,0,0,p,20,c);
    assert(r.publish(1,132,b).entries[0].generation!=original);
    assert(r.publish(2,133,b).born==1 && r.publish(2,99,b).born==1);
    r.reset();assert(!r.view().count);
    b.clear();b.add(Blast,1,20,20,p,12,c);b.add(Projectile,-1,0,0,p,12,c);
    for(int i=0;i<owners;++i){
        b.add(Constant,i,0,0,p,1,c);
        b.add(Muzzle,i,200,231,p,1,c);
    }
    for(int i=0;i<locals;++i)b.add(Sprite,i,200,800,p,1,c);
    b.add(Mobile,0,0,0,p,1,c);
    const auto& full=r.publish(3,200,b);
    assert(full.count==limit && full.overflow==1 && full.invalid==2);
    b.clear();assert(r.publish(3,231,b).held==locals);
    assert(!r.publish(3,800,b).count);
    float rgb[]={.75f,.3f,0};
    b.add(Projectile,1800,120,0,p,200,rgb);
    assert(b.witness(1800,120,200,rgb) && !b.witness(1800,121,200,rgb));
    assert(!b.witness(1800,120,199,rgb) && !b.witness(1800,120,200,c));
    assert(r.publish(4,130,b).rocketBorn==1);
    p[2]+=20;b.clear();b.add(Projectile,1800,120,0,p,200,rgb);
    assert(r.publish(4,155,b).rocketMoved==1);
    b.clear();b.add(Blast,767,161,261,p,300,c);b.add(Sprite,766,161,261,p,600,c);
    assert(r.publish(4,161,b).rocketEnd==1);
    b.clear();c[1]=.4f;b.add(Blast,767,161,261,p,120,c);b.add(Sprite,766,161,261,p,600,c);
    assert(r.publish(4,240,b).changed==2);
    b.clear();b.add(Sprite,767,241,300,p,100,c);
    const auto& recycled=r.publish(4,241,b);
    assert(recycled.born==1 && recycled.expired==1 && recycled.held==1);
    b.clear();assert(!r.publish(4,301,b).count);
}
static void replay(){
    using namespace DW_Events;
    static Registry r;static Presentation render;static Batch b;static Impacts impacts;
    float p[3]={1,2,3},rgb[3]={.75f,.3f,0};
    // ULA.02C frame boundaries. Owner and positions are synthetic.
    int spans[][3]={{2984,3059,3062},{3423,3498,3501},{3959,4026,4029},{4326,4394,4397},
        {11494,11551,11553},{11648,11723,11726},{14923,14964,14967},{15148,15155,15158},{15654,15725,15728}};
    int direct=0,bridged=0;
    for(auto& span:spans){
        const int first=span[0],retire=span[1],hit=span[2];
        for(int f=first;f<=hit;++f){
            b.clear();render.begin();p[0]=float(f);
            if(f<retire)b.add(Projectile,75,first,0,p,200,rgb);
            if(f>=first+3 && f<hit)render.observed.add(Projectile,75,first,0,p,200,rgb);
            render.reconcile(r.view(),1,f*1000/75,b);
            direct+=render.direct;bridged+=render.bridged;
            const auto& v=r.publish(1,f*1000/75,b);
            assert(!render.missing && v.rocketBorn==(f==first) && v.rocketEnd==(f==hit));
            assert(v.count==(f<hit));
        }
        impacts.add(7,hit,1000,p,600,rgb,false);impacts.advance(1,hit);
        assert(impacts.born==1 && impacts.count==1 && !impacts.live[0].local);
        impacts.advance(1,hit+750);assert(impacts.live[0].weight==.5f);
        impacts.advance(1,hit+1000);assert(!impacts.count && impacts.ended==1);
    }
    assert(direct==509 && bridged==26);
    b.clear();b.add(Projectile,75,500,0,p,200,rgb);r.publish(2,700,b);
    b.clear();render.begin();render.observed.add(Projectile,75,500,0,p,200,rgb);
    render.reconcile(r.view(),2,801,b);assert(render.stale && !b.count);
    render.begin();render.observed.add(Projectile,75,501,0,p,200,rgb);
    render.reconcile(r.view(),2,720,b);assert(render.conflicts && !b.count);
    render.begin();render.observed.add(Projectile,75,500,0,p,200,rgb);
    render.reconcile(r.view(),3,720,b);assert(render.missing && !b.count);
    impacts.add(7,100,1000,p,600,rgb,false);impacts.add(7,100,1000,p,600,rgb,true);
    impacts.advance(2,100);assert(impacts.count==2 && impacts.live[0].id!=impacts.live[1].id);
    impacts.advance(2,100);assert(impacts.count==2 && !impacts.born && impacts.live[0].weight==1);
    impacts.advance(2,99);assert(!impacts.count);
    impacts.add(7,100,1000,p,600,rgb,false);impacts.advance(2,100);impacts.advance(3,101);
    assert(!impacts.count);
    for(int i=0;i<=locals;++i)impacts.add(7,300,1000,p,600,rgb,false);
    impacts.advance(3,300);assert(impacts.count==locals && impacts.dropped==1);
    impacts.reset();impacts.add(7,300,0,p,600,rgb,false);assert(impacts.invalid==1 && !impacts.queued);
    b.clear();b.add(Projectile,75,500,0,p,200,rgb);r.publish(5,800,b);
    render.begin();render.observed.add(Projectile,75,500,0,p,200,rgb);
    b.clear();b.add(Projectile,75,501,0,p,200,rgb);
    render.reconcile(r.view(),5,810,b);assert(render.conflicts==1 && b.count==1);
    render.begin();render.observed.add(Projectile,75,500,0,p,200,rgb);
    b.clear();render.reconcile(r.view(),5,890,b);assert(render.bridged==1);
    r.publish(5,890,b);
    b.clear();render.begin();render.observed.add(Projectile,75,500,0,p,200,rgb);
    render.reconcile(r.view(),5,901,b);assert(render.stale==1 && !b.count);
}
#ifdef DW_TEST_CLEAN_LOADER
// Exercise the real loader with a deterministic VFS boundary, no commercial data.
namespace CleanTest {
constexpr int MAX_GENTITIES=2048,MAX_QPATH=64,GT_SINGLE_PLAYER=2,qtrue=1;
using fileHandle_t=int;
struct Server { int integer; } server{1};
static Server* com_sv_running=&server;
static int Cvar_VariableIntegerValue(const char*){return GT_SINGLE_PLAYER;}
static bool QD3D12_P01Enabled(){return false;}
struct Profile{int registry;};
static Profile ULAProfile(){return {2};}
static unsigned Sys_Milliseconds(){return 0;}
static void Com_Printf(const char*,...){}
static void FS_WriteFile(const char*,const char*,int){assert(false);}
static char** FS_ListFiles(const char* path,const char*,int* count){
    assert(Text(path)=="scripts");
    static char shader[]="a.shader";static char* list[]={shader};
    *count=1;return list;
}
static void FS_FreeFileList(char**){}
static std::map<Text,Text> basePack,overridePack;
static const Text* current=nullptr;
static int FS_FOpenFileRead(const char* path,int* f,int){
    assert(!current);
    for(auto pack:{&overridePack,&basePack}){
        auto it=pack->find(path);
        if(it!=pack->end()){current=&it->second;*f=1;return int(current->size());}
    }
    return -1;
}
static int FS_Read(char* out,int bytes,int){std::memcpy(out,current->data(),bytes);return bytes;}
static void FS_FCloseFile(int){current=nullptr;}
}
using namespace CleanTest;
#include "clean-loader.inc"
static void testLoader(){
    const char* map="maps/test.bsp";
    const char* shader="scripts/a.shader";
    basePack[map]=fixture();
    basePack[shader]="sky { surfaceparm sky\n q3map_sun 1 1 0 150 90 30 }";
    load(map);assert(active.suns==1 && active.entities.size()==4);
    assert(active.solarAxis[2]>0); // Clean launch must build the directed index without logging.
    const auto original=active.fingerprint;
    overridePack[shader]="sky { surfaceparm sky }";
    load(map);assert(!active.suns && campaignScripts && active.solarAxis[2]==0);
    overridePack[map]=fixture()+"x";
    load(map);assert(active.fingerprint!=original);
    overridePack[map]="IBSP";
    load(map);assert(active.name.empty() && active.entities.empty());
    overridePack.clear();
    for(int i=0;i<32;++i){
        load(map);assert(!current && active.suns==1 && active.solarAxis[2]>0 && active.fingerprint==original);
        assert(!dynamicRegistry.view().count && !previousEpoch);
        previousEpoch=1;
    }
    basePack.erase(shader);
    load(map);assert(active.name.empty() && !current);
    puts("P04U loader reload, VFS override, restore and missing input PASS");
}
#endif
int main(){
#ifdef DW_TEST_CLEAN_LOADER
    testLoader();
#endif
    {
        using namespace DW_Provenance;
        Pose pose{};pose.width=1920;pose.height=1080;
        DW_Provenance::Pair seq{};
        for(int i=0;i<180;++i)assert(!seq.next(pose));
        assert(seq.legacy());
        for(int i=0;i<19;++i)assert(!seq.next(pose));
        assert(seq.next(pose)==1 && seq.pending==1);
        seq.finish(true);assert(!seq.legacy());
        Pose moved=pose;moved.v[4]=.1f;
        for(int i=0;i<12;++i)assert(!seq.next(moved));
        assert(seq.phase==1 && !seq.pending);
        for(int i=0;i<20;++i)seq.next(pose);
        seq.finish(true);
        for(int i=0;i<11;++i)assert(!seq.next(pose));
        assert(seq.next(pose)==2);seq.finish(true);assert(seq.phase==5);
        for(int i=0;i<500;++i)assert(!seq.next(pose));
        DW_Provenance::Pair failed{};
        for(int i=0;i<400;++i)failed.next(pose);
        assert(failed.phase==6 && !failed.pending && !failed.legacy());
        for(unsigned role=0;role<16;++role)for(unsigned i=0;i<64;++i){
            bool allowed=opaque(role,i&1,i&2,i&4,i&8,i&16,i&32);
            assert(allowed==((i==34 && (role==1||role==8))||(i==35 && role==2)));
        }
        for(unsigned slot=0;slot<=2048;++slot)for(unsigned c=0;c<Count;++c){
            float code=float((slot<<5)|c);
            assert(unsigned(code)>>5==slot && (unsigned(code)&31)==c);
        }
        assert(stageFailure("intrinsic_tint_or_emission_unknown")==Tint);
        assert(stageFailure("role_or_upload_transform")==Role);
        assert(stageFailure("unproven_lightmap_pass")==Lightmap);
        puts("ULA081 pose, acknowledgement, timeout, 1024 material combinations and all diagnostic slots PASS");
    }
    {
        using namespace DW_Composition;
        assert(composition(Unknown,true)==Policy::Blocked && composition(Runtime,false)==Policy::Blocked);
        assert(composition(Sun,true)==Policy::Preserve && composition(Decoration,true)==Policy::Visual);
        assert(composition(Baked,true)==Policy::Preserve && composition(Cage,false)==Policy::Blocked);
        for(auto r:{Receiver::World,Receiver::Model,Receiver::Weapon,Receiver::Particle,Receiver::Translucent}){
            for(unsigned i=0;i<8;i++){
                bool submitted=i&1,ready=i&2,trusted=i&4;
                for(auto p:{Policy::Visual,Policy::Preserve,Policy::Blocked,Policy::Replacement})
                    assert(resolve(p,r,submitted,ready,trusted)==Route::Keep);
                auto native=resolve(Policy::Native,r,submitted,ready,trusted);
                auto hybrid=resolve(Policy::Hybrid,r,submitted,ready,trusted);
                assert((native==Route::Existing)==submitted);
                assert((hybrid==Route::Modulate)==(!submitted && ready && trusted &&
                       (r==Receiver::World || r==Receiver::Model)));
                assert(native==Route::Keep || hybrid==Route::Keep);
            }
        }
        DW_Composition::Evidence ev{};
        for(unsigned bits=0;bits<4096;++bits)ev.add(float(bits|4096));
        assert(ev.decoded==3584 && ev.invalid==512 && ev.weapon==1792 && ev.taggedBake==1792);
        ev.add(0);ev.add(8192.f);ev.add(4097.5f);assert(ev.invalid==515);
        puts("ULA08A receiver ownership, fail closed and diagnostic words PASS");
    }
    replay();
    lifecycle();
    assert(catalogOK());
    Rules r;Text src="SKY { surfaceparm sky // sun\n q3map_sun 1 1 0 150 90 30 }";
    parse(r,src);assert(r["sky"].solarOK());
    assert(std::abs(r["sky"].dir[2]-.5f)<.0001f);
    assert(norm("Models\\LAMP")=="models/lamp");
    World w;std::ostringstream report;
    Text b=fixture();assert(scan("map",b,r,w,report));
    assert(w.suns==1 && w.groups.size()==1 && w.entities.size()==4);
    assert(w.entities[0].valid && w.entities[0].legacyComma && w.entities[0].radius==35000 && w.entities[1].valid);
    assert(w.entities[2].radius==37 && !w.entities[3].valid);
    assert(w.entities[3].aimed && w.entities[3].axis[2]==1 && w.entities[3].width==64);
    Rules aliases;
    parse(aliases,"dup { q3map_surfacelight 10 } dup { q3map_surfacelight 10 }");
    assert(classify("dup",aliases["dup"])==Baked);
    parse(aliases,"dup { q3map_surfacelight 20 }");
    assert(classify("dup",aliases["dup"])==Unknown);
    DW_ULA::Source s{2,{1,2,3},200,{1,1,1}};
    assert(w.match(s)==1);
    s.origin[0]+=.5f;assert(w.match(s)==-1);s.origin[0]-=.5f;
    w.entities.push_back(w.entities[1]);assert(w.match(s)==-2);
    auto prev=w.fingerprint;
    parse(r,src);assert(scan("map",b,r,w,report) && !w.suns);
    b.push_back(0);assert(scan("map",b,r,w,report) && w.fingerprint!=prev);
    put(b,8,-1);assert(!scan("map",b,r,w,report));
    assert(!scan("map","IBSP",r,w,report));
    Rules fake;parse(fake,"glow { { blendfunc add } } fake { q3map_sun 1 0 0 10 0 90 }");
    assert(classify("glow",fake["glow"])==Decoration && !fake["fake"].solarOK());
    Rule cage;cage.definitions=1;cage.power=7000;cage.hasRGB=true;cage.rgb={.8f,.72f,.6f};
    cage.image="textures/lightimage/cage_lightn.tga";cage.stages=2;cage.add=true;
    assert(classify("models/mapobjects/light/cage_lightn",cage)==Cage);
    cage.power=0;assert(classify("models/mapobjects/light/cage_lightn",cage)!=Cage);
    cage.power=5000;cage.image="textures/lightimage/cagelight_a.tga";
    assert(classify("models/mapobjects/light/cage_light5k",cage)==Cage);
    assert(classify("models/mapobjects/light/cage_light9k",cage)!=Cage);
    cage.power=5500;cage.flameSequence=true;
    assert(classify("textures/sfx/flame2",cage)==Fire);
    cage.add=false;assert(classify("textures/sfx/flame2",cage)!=Fire);
    Card a{0,{-1189,-3318,-564},{-1178,-3330,-564},-532};
    Card b2{1,{-1190,-3330,-564},{-1179,-3318,-564},-532};
    Card nearby{2,{-1189,-3330,-564},{-1178,-3318,-564},-532};
    assert(crosses(a,b2) && !crosses(b2,nearby));
    std::vector<Piece> pieces(3);for(int i=0;i<3;++i)pieces[i].parent=i;
    pairCards(pieces,{a,b2,nearby});assert(pieces[1].parent==1 && pieces[2].parent==2);
    pieces[1].owner=1;pairCards(pieces,{a,b2});assert(pieces[1].parent==1);
    pieces[1].owner=0;pairCards(pieces,{a,b2});assert(pieces[1].parent==0);
    Card separate=b2;separate.a[0]+=20;separate.b[0]+=20;assert(!crosses(a,separate));
    puts("ULA.02D sync, impact, cone, coverage, rocket, explosions, lifecycle, VFS payload, profiles, conflicting sky, invalid fade, alias and bounds PASS");
}
