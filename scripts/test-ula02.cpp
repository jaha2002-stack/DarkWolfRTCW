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
              {"classname" "light" "origin" "1 2 3" "light" "40" "fade" ".2"})");
    Text shader(72,0);shader.replace(0,3,"sky");put(shader,64,4);lump(1,shader);
    Text model(40,0);put(model,28,2);lump(7,model);
    lump(13,Text(208,0));return b;
}
int main(){
    assert(catalogOK());
    Rules r;Text src="SKY { surfaceparm sky // sun\n q3map_sun 1 1 0 150 90 30 }";
    parse(r,src);assert(r["sky"].solarOK());
    assert(std::abs(r["sky"].dir[2]-.5f)<.0001f);
    assert(norm("Models\\LAMP")=="models/lamp");
    World w;std::ostringstream report;
    Text b=fixture();assert(scan("map",b,r,w,report));
    assert(w.suns==1 && w.groups.size()==1 && w.entities.size()==2);
    assert(!w.entities[0].valid && w.entities[1].valid);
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
    Card a{0,{-1189,-3318,-564},{-1178,-3330,-564},-532};
    Card b2{1,{-1190,-3330,-564},{-1179,-3318,-564},-532};
    Card nearby{2,{-1189,-3330,-564},{-1178,-3318,-564},-532};
    assert(crosses(a,b2) && !crosses(b2,nearby));
    std::vector<Piece> pieces(3);for(int i=0;i<3;++i)pieces[i].parent=i;
    pairCards(pieces,{a,b2,nearby});assert(pieces[1].parent==1 && pieces[2].parent==2);
    pieces[1].owner=1;pairCards(pieces,{a,b2});assert(pieces[1].parent==1);
    pieces[1].owner=0;pairCards(pieces,{a,b2});assert(pieces[1].parent==0);
    Card separate=b2;separate.a[0]+=20;separate.b[0]+=20;assert(!crosses(a,separate));
    puts("ULA.02A VFS payload, profiles, conflicting sky, invalid fade, alias and bounds PASS");
}
