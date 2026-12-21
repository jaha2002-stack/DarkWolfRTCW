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
              {"classname" "light" "origin" "3 2 3" "light" "35" "fade" "0,2x"})");
    Text shader(72,0);shader.replace(0,3,"sky");put(shader,64,4);lump(1,shader);
    Text model(40,0);put(model,28,2);lump(7,model);
    lump(13,Text(208,0));return b;
}
#include "../src/game/dw_ula02b.h"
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
int main(){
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
    puts("ULA.02C rocket, explosions, lifecycle, VFS payload, profiles, conflicting sky, invalid fade, alias and bounds PASS");
}
