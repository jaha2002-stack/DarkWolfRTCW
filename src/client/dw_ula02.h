#pragma once
#include "../game/dw_ula08a.h"
#include "dw_ula01.h"
#include <array>
#include <map>
#include <set>
#include <vector>
#include <string>
#include <sstream>
#include <algorithm>
#include <cstdlib>
#include <utility>

// ULA.02A. Portable import shared by the engine and the campaign replay.
// Metadata only. No inserted renderer lights, no inferred radiometric conversions.
namespace DW_ALDR {
using Text=std::string;
using V=std::array<float,3>;
using U=DW_ULA::Counter;
constexpr unsigned schema=2;
enum Family { Runtime, Sun, Cage, Fire, Decoration, Unknown, Baked, Spot, Attached, Flash, ImpactProfile, RocketProfile, JuniorProfile, Families };
inline DW_Composition::Policy composition(Family family,bool verified){
    using P=DW_Composition::Policy;
    switch(family){
    case Runtime:case Attached:case Flash:case ImpactProfile:case RocketProfile:
        return verified?P::Native:P::Blocked;
    case Decoration:return P::Visual;
    case JuniorProfile:case Baked:case Sun:return P::Preserve;
    case Cage:case Fire:return verified?P::Hybrid:P::Blocked;
    default:return P::Blocked;
    }
}
struct Profile { unsigned revision; const char *key,*shape,*units,*policy; };
constexpr Profile library[]={
    {1,"stationary","point","legacy_rgb_radius","runtime_wins"},
    {1,"sky","directional","q3map_sun","preserve_bake"},
    {2,"cage","area","q3map_surfacelight","preserve_bake"},
    {2,"fire","area","uncalibrated","review_animation"},
    {1,"visual","none","none","emission_only"},
    {1,"unknown","none","none","review"},
    {1,"baked","none","none","preserve_bake"},
    {1,"spot","cone","target_required","review"},
    {1,"attached","owner","legacy","owner_required"},
    {1,"transient","event","game_ms","event_required"},
    {1,"impact","event","legacy_rgb_radius","evidence_only"},
    {1,"rocket","point","legacy_rgb_radius","server_then_client"},
    {1,"junior","point","model_only","preserve_legacy"}
};
static_assert(sizeof(library)/sizeof(Profile)==Families,"profile count");
inline bool catalogOK(){
    for(int i=0;i<Families;++i){
        const auto& p=library[i];
        if(!p.revision || !*p.key || !*p.shape || !*p.units || !*p.policy)return false;
        for(int j=0;j<i;++j)if(!std::strcmp(p.key,library[j].key))return false;
    }
    return true;
}
inline Text norm(Text s){
    for(char& c:s)if(c=='\\')c='/';else if(c>='A' && c<='Z')c+=32;
    return s;
}
inline U hash(const Text& s,U h=14695981039346656037ull){
    for(unsigned char c:s)h=(h^c)*1099511628211ull;
    return h;
}
inline bool number(const Text& s,float& v){
    char* end=nullptr;float n=std::strtof(s.c_str(),&end);
    if(end==s.c_str() || *end || !std::isfinite(n) || std::abs(n)>1e7f)return false;
    v=n;return true;
}
inline bool triple(const Text& s,V& v){
    std::istringstream in(s);Text a,b,c,extra;
    return (in>>a>>b>>c) && !(in>>extra) && number(a,v[0]) && number(b,v[1]) && number(c,v[2]);
}
inline Text xyz(V v){
    std::ostringstream out;out.precision(9);out<<v[0]<<' '<<v[1]<<' '<<v[2];return out.str();
}
inline bool unit(V& a){
    double n=0;for(float x:a)n+=double(x)*x;
    if(!(n>0) || !std::isfinite(n))return false;
    for(float& x:a)x=float(x/std::sqrt(n));
    return true;
}
struct Tokens {
    const Text& s;size_t pos=0;
    bool next(Text& t){
        for(;;){
            while(pos<s.size() && (unsigned char)s[pos]<=32)++pos;
            if(pos>=s.size())return false;
            if(s.compare(pos,2,"//")==0){pos=s.find('\n',pos);continue;}
            if(s.compare(pos,2,"/*")==0){pos=s.find("*/",pos+2);if(pos==Text::npos)return false;pos+=2;continue;}
            break;
        }
        const size_t start=pos;
        if(s[pos]=='"'){
            size_t stop=s.find('"',pos+1);if(stop==Text::npos)return false;
            t=s.substr(pos+1,stop-pos-1);pos=stop+1;
        }else{
            if(s[pos]=='{' || s[pos]=='}')++pos;
            else while(pos<s.size() && (unsigned char)s[pos]>32 && s[pos]!='{' && s[pos]!='}')++pos;
            t=s.substr(start,pos-start);
        }
        t=norm(t);return true;
    }
};
struct Rule {
    U fingerprint=0;
    int definitions=0,stages=0,suns=0;
    bool equivalentBake=true,flameSequence=false,sky=false,add=false,bad=false,hasRGB=false;
    float power=0,solar=0;
    V rgb{},sunRGB{},dir{};
    Text image;
    bool solarOK()const{return definitions==1 && sky && !bad && suns==1 && solar>0;}
};
using Rules=std::map<Text,Rule>;
inline void parse(Rules& rules,const Text& script){
    Tokens t{script};Text name,x;
    while(t.next(name)){
        if(!t.next(x) || x!="{")break;
        size_t start=t.pos-1;
        Rule r;int depth=1;
        auto scalar=[&](float& a){Text z;if(!t.next(z)||!number(z,a))r.bad=true;};
        auto color=[&](V& v){for(float& a:v){scalar(a);if(a<0)r.bad=true;}};
        while(depth && t.next(x)){
            if(x=="{"){++depth;++r.stages;continue;}
            if(x=="}"){--depth;continue;}
            if(depth==1){
                if(x=="q3map_sun"){
                    ++r.suns;color(r.sunRGB);scalar(r.solar);float yaw=0,pitch=0;scalar(yaw);scalar(pitch);
                    if(!unit(r.sunRGB) || std::abs(pitch)>90 || std::abs(yaw)>360)r.bad=true;
                    yaw*=0.01745329252f;pitch*=0.01745329252f;
                    r.dir={std::cos(yaw)*std::cos(pitch),std::sin(yaw)*std::cos(pitch),std::sin(pitch)};
                }else if(x=="surfaceparm"){if(t.next(x) && x=="sky")r.sky=true;}
                else if(x=="skyparms")r.sky=true;
                else if(x=="q3map_lightimage")t.next(r.image);
                else if(x=="q3map_lightrgb"){color(r.rgb);r.hasRGB=true;}
                else if(x=="q3map_surfacelight")scalar(r.power);
            }else if(x=="animmap"){
                Text hz,first;
                if(t.next(hz) && t.next(first) && hz=="10" && first=="textures/sfx/flame1.tga")r.flameSequence=true;
            }else if(x=="blendfunc" && t.next(x)){
                if(x=="add" || ((x=="gl_one" || x=="gl_src_alpha") && t.next(x) && x=="gl_one"))r.add=true;
            }
        }
        r.bad|=depth!=0;
        r.fingerprint=hash(script.substr(start,t.pos-start));
        auto& old=rules[name];
        if(!old.definitions)old=r;
        else old.equivalentBake &= !r.bad && !r.sky && !old.sky && r.power>0 &&
            r.power==old.power && r.hasRGB==old.hasRGB && r.rgb==old.rgb && r.image==old.image;
        ++old.definitions;
    }
}
inline Family classify(const Text& name,const Rule& r){
    // Agreement only on compile-time energy permits preservation, never a new emitter.
    if(!r.bad && r.definitions>1 && r.equivalentBake && r.power>0)return Baked;
    if(r.bad || r.definitions!=1)return Unknown;
    if(r.sky)return Sun;
    if(name=="models/mapobjects/light/cage_lightn" && r.image=="textures/lightimage/cage_lightn.tga" &&
       r.hasRGB && r.power==7000 && r.stages && r.add && r.rgb==V{.80f,.72f,.60f})return Cage;
    if(r.add && r.stages>=2){
        if(r.hasRGB && r.rgb==V{.80f,.72f,.60f} && r.image=="textures/lightimage/cagelight_a.tga" &&
           ((name=="models/mapobjects/light/cage_light5k" && r.power==5000) ||
            (name=="models/mapobjects/light/cage_light9k" && r.power==9000)))return Cage;
        if(name=="models/mapobjects/light/cagelight_r" && r.hasRGB && r.rgb==V{1,.1f,.1f} &&
           r.image=="textures/lightimage/cagelight_r.tga" && r.power==7000)return Cage;
        if(name=="textures/sfx/flame2" && r.flameSequence && r.power==5500)return Fire;
    }
    if(r.image=="textures/lightimage/flame_color.tga" && r.power>0 && r.add)return Fire;
    if(r.power>0)return Baked;
    if(r.add)return Decoration;
    return Unknown;
}
struct Candidate {
    int owner=0,first=0,faces=0;
    Family family=Unknown;
    Text material;
    V lo{},hi{},anchor{},direction{},rgb{};
    float strength=0;
    bool verified=false;
    U shaderHash=0;
    bool crossed=false;
};
struct Evidence {
    Text target;
    bool staticPoint=false,steady=false,modelOnly=false;
    V axis{},end{};float width=64;bool aimed=false,located=false;
    V p{},rgb{};float radius=0;int index=0;bool valid=false,legacyComma=false;
    bool agrees(const DW_ULA::Source& s)const{
        if(!valid || std::abs(s.radius-radius)>.01f)return false;
        for(int k=0;k<3;++k)if(std::abs(p[k]-s.origin[k])>.001f || std::abs(rgb[k]-s.color[k])>.0001f)return false;
        return true;
    }
};
// Only paired flame cards with known, unique active shader definitions.
// Strength is a compile-time unit and is never used to generate radiance.
inline bool fireProfile(const Candidate& g,const Evidence& e){
    if(!g.crossed || g.faces!=2 || g.first<0 || g.first>=200000 ||
       !e.staticPoint || !e.valid || !e.target.empty() || e.legacyComma)return false;
    const float x=std::abs(e.p[0]-g.anchor[0]),y=std::abs(e.p[1]-g.anchor[1]);
    const float z=e.p[2]-g.anchor[2];
    if(!(x*x+y*y+z*z<e.radius*e.radius))return false;
    const float along=(std::max)(x,y),across=(std::min)(x,y);
    if(g.material=="textures/sfx/xflame2_1200" && g.shaderHash==12801452308493447917ull)
        return along==0 && z==0 && e.radius==65 && e.rgb==V{1,.501961f,0};
    if(e.rgb!=V{1,.686275f,.454902f} || across>1.f)return false;
    if(e.radius==16){
        if(g.material=="textures/sfx/xflame2_800" && g.shaderHash==12294822692993927671ull)
            return along==1 && (z==2 || z==10);
        if(g.material=="textures/sfx/xflame2_2250" && g.shaderHash==3825295043107075656ull)
            return along==1 && z==1;
        if(g.material=="textures/sfx/xflame2_3250" && g.shaderHash==10631861453305269122ull)
            return along==4 && z==-4;
        return g.material=="textures/sfx/xflame2_3750" && g.shaderHash==17304001520387985495ull &&
               along==4 && z==4;
    }
    if(e.radius!=100 && e.radius!=140)return false;
    if(g.material=="textures/sfx/xflame2_800" && g.shaderHash==12294822692993927671ull)
        return along>=13 && along<=17 && (z==0 || z==-4 || z==-8);
    if(g.material=="textures/sfx/xflame2_2250" && g.shaderHash==3825295043107075656ull)
        return along==13 && z==0;
    return g.material=="textures/sfx/xflame2_3750" && g.shaderHash==17304001520387985495ull &&
           along>=12 && along<=18 && (z==0 || z==-8 || z==8);
}
// Directed flame cards keep the native spot transform and game RGB.
// This is an association only. Never create a second light or use the
// shader's q3map power as a runtime intensity.
inline bool directedFlame(const Candidate& g,const Evidence& e){
    if(g.family!=Fire || !g.crossed || g.owner || g.faces!=2 || g.first<0 || g.first>=200000 ||
       !e.located || !e.aimed || !e.steady || !e.valid || e.legacyComma || e.target.empty() ||
       !(e.width>0 && e.radius>0 && e.rgb[0]==1.f && e.rgb[1]>=.5f &&
         e.rgb[1]<=.7f && e.rgb[2]>=0 && e.rgb[2]<=.3f))return false;
    const bool known=(g.material=="textures/sfx/xflame2_2500_nolick" && g.shaderHash==5962287219757108919ull) ||
                     (g.material=="textures/sfx/xflame2_1750_nolick" && g.shaderHash==1701640367652575787ull);
    float d2=0;
    for(unsigned j=0;j<3;++j){float d=g.anchor[j]-e.p[j];d2+=d*d;}
    return known && d2<=400 && d2<e.radius*e.radius;
}
struct Fixture {
    unsigned face=0; // surface + 1
    V origin{},rgb{};
    float radius=0;
    unsigned fireSeed=0; // zero denotes a steady lamp
    V axis{},target{};
    float outer=0; // spot cosine
    unsigned flameCard=0; // optional paired spot evidence, surface + 1
    bool exact(const DW_ULA::Source& s)const{
        return ((face && face<=200000) || (outer>0 && outer<1)) && s.radius==radius &&
            !std::memcmp(origin.data(),s.origin,sizeof(s.origin)) &&
            !std::memcmp(rgb.data(),s.color,sizeof(s.color));
    }
};
// Static BSP sky triangles only. An auxiliary sky can block a ray but
// never supplies energy. Keep this list separate from all light budgets.
struct SkyTriangle {
    V a,b,c;
    bool emitter;
};
struct Solar {
    struct Panel { V p,axis;float radius,power;bool fire; };
    std::vector<Panel> panels;
    unsigned nearby=0,merged=0,flames=0,rejected=0;
    bool overflow=false;
    std::vector<std::array<unsigned,17>> cells;
    static unsigned slice(unsigned axis,unsigned position){
        return axis*256+(position&255u);
    }
    static constexpr unsigned limit=1536;
    std::vector<SkyTriangle> triangles;
    V rgb{};
    float strength=0;
    bool incomplete=false;
    bool fits(unsigned count)const{
        return strength>0 && !incomplete && !triangles.empty() &&
               triangles.size()<=limit && count<=2048 && triangles.size()<=2048-count;
    }
};
struct World {
    Text name; U fingerprint=0;
    std::vector<Evidence> entities;
    std::vector<Candidate> groups;
    int suns=0;
    // BSP entity index -> world surface + 1. A link is evidence, never an emitter.
    std::map<int,Fixture> fixtures;
    unsigned lampCandidates=0, lampConflicts=0;
    bool lampLimit=false;
    // Visibility proxies for the existing bake. No flux, no new light IDs.
    void indexPanels(){
        auto& s=solar;
        s.panels.clear();s.nearby=s.merged=s.flames=s.rejected=0;s.overflow=false;
        s.cells.clear();
        size_t budget=3000000;
        for(const auto& g:groups){
            const auto& m=g.material;
            const bool fire=g.family==Fire || (g.family==Baked && !m.find("textures/sfx/c_flame_"));
            const bool lamp=g.family==Cage || (g.family==Baked &&
                (!m.find("textures/lights/light_") || !m.find("textures/lights/mlight_") ||
                 !m.find("textures/decals/light_") || !m.find("models/mapobjects/light/") ||
                 !m.find("models/mapobjects/lamps/") || m=="textures/props/light" || m=="textures/props/refer_light"));
            if(!fire && !lamp)continue;
            const auto& p=g.anchor;
            if(g.owner || !g.shaderHash || g.first<0 || g.faces<1 ||
               !(g.strength>0 && g.strength<=100000) ||
               !(std::abs(p[0])<65536 && std::abs(p[1])<65536 && std::abs(p[2])<65536)){
                ++s.rejected;continue;
            }
            if(entities.size()+s.panels.size()>budget){s.overflow=true;break;}
            budget-=entities.size()+s.panels.size();
            auto distance2=[&](const V& q){
                float r=0;
                for(int k=0;k<3;k++){float t=p[k]-q[k];r+=t*t;}
                return r;
            };
            bool occupied=false;
            for(const auto& e:entities)if(e.located && !e.modelOnly && distance2(e.p)<=1024){occupied=true;break;}
            if(occupied){++s.nearby;continue;}
            // Collapse crossed cards and multiple luminous skins. Never sum duplicate power.
            for(auto& a:s.panels)if(distance2(a.p)<=64){
                if(fire==a.fire && m=="textures/sfx/flame2"){
                    a.axis={};
                    for(int k=0;k<3;k++)a.p[k]=.5f*(a.p[k]+p[k]);
                }
                occupied=true;break;
            }
            if(occupied){++s.merged;continue;}
            if(s.panels.size()==512){s.overflow=true;break;}
            // Compiler power supplies only a bounded relative weight, not lumens.
            const float power=g.strength/(g.strength+2500.f);
            V axis=g.direction;
            if(fire || !unit(axis))axis={};
            // Give downward area fixtures enough support to reach tall bays.
            // Use the same bound for slice membership and the GPU distance test.
            const float reach=fire ? 160.f+144.f*power :
                288.f+192.f*power+320.f*power*(std::max)(0.f,-axis[2]);
            s.panels.push_back({p,axis,reach,power,fire});
            s.flames+=fire;
        }
        if(s.overflow){s.panels.clear();s.flames=0;}
        if(s.panels.empty())return;
        s.cells.resize(768);
        for(unsigned i=0;i<s.panels.size();i++){
            const auto& a=s.panels[i];
            for(int j=0;j<3;j++){
                const float p=a.p[j]+a.axis[j];
                const int lo=int(std::floor((p-a.radius)/64.f));
                const int hi=int(std::floor((p+a.radius)/64.f));
                for(int k=lo;k<=hi;k++){
                    auto& cell=s.cells[Solar::slice(j,k)];
                    cell[i/32]|=1u<<(i%32);
                    cell[16]|=1u<<(i/32);
                }
            }
        }
    }
    void indexLamps(){
        indexPanels();
        fixtures.clear();lampCandidates=lampConflicts=0;lampLimit=false;
        // Only the active map, once per load. Reject the entire join on overflow.
        size_t budget=2000000;
        for(const auto& g:groups){
            if(g.family!=Cage || g.owner!=0)continue;
            ++lampCandidates;
            if(entities.size()>budget){fixtures.clear();lampLimit=true;return;}
            budget-=entities.size();
            // The calibrated offsets are in RTCW units below the luminous surface.
            // Never use the AABB centre as the point or q3map power as intensity.
            const Evidence* unique=nullptr;
            unsigned nearby=0;
            for(const auto& e:entities){
                if(!e.located)continue;
                float d2=0;
                for(int j=0;j<3;++j){float d=g.anchor[j]-e.p[j];d2+=d*d;}
                if(d2<=16*16){
                    // Invalidate both directions, including a second fixture
                    // whose own set of possible points is ambiguous.
                    ++nearby;
                    auto slot=fixtures.emplace(e.index,Fixture{});
                    if(!slot.second){slot.first->second={};++lampConflicts;}
                    else unique=&e;
                }
            }
            if(nearby!=1 || !unique){lampConflicts+=nearby>1;continue;}
            const auto& e=*unique;
            if(g.faces!=1 || g.first<0 || g.first>=200000 ||
               g.material!="models/mapobjects/light/cage_lightn" ||
               g.shaderHash!=2316671431012637466ull || !e.valid || !e.staticPoint ||
               !e.target.empty() || e.legacyComma || e.radius<=0 ||
               std::abs(g.anchor[0]-e.p[0]-.0234375f)>.01f ||
               std::abs(g.anchor[1]-e.p[1]-.0234375f)>.01f)continue;
            float z=g.anchor[2]-e.p[2]-.0703125f;
            if(!(std::abs(z-9)<=.01f || std::abs(z-11)<=.01f || std::abs(z-13)<=.01f))continue;
            if(!(e.rgb[0]==1.f && e.rgb[1]>=.90f && e.rgb[1]<=.93f &&
                 e.rgb[2]>=.81f && e.rgb[2]<=.85f))continue;
            fixtures[e.index]={unsigned(g.first)+1,e.p,e.rgb,e.radius};
        }
        for(auto it=fixtures.begin();it!=fixtures.end();)
            if(!it->second.face)it=fixtures.erase(it);else ++it;
    }
    unsigned fireCandidates=0,fireLinks=0,fireConflicts=0,fireRejected=0;
    bool fireLimit=false;
    std::map<int,unsigned> directedCards;
    void indexFire(){
        directedCards.clear();
        fireCandidates=fireLinks=fireConflicts=fireRejected=0;fireLimit=false;
        for(auto it=fixtures.begin();it!=fixtures.end();)
            if(it->second.fireSeed)it=fixtures.erase(it);else ++it;
        if(lampLimit){fireLimit=true;return;}
        // Load-time reverse multiplicity only. Keep the old cage bindings on failure.
        size_t budget=2000000;
        std::map<int,unsigned> touches;
        std::vector<std::pair<const Candidate*,const Evidence*>> pairs;
        for(const auto& g:groups){
            if(g.family!=Fire || g.owner!=0)continue;
            ++fireCandidates;
            if(entities.size()>budget){fireLimit=true;return;}
            budget-=entities.size();
            const Evidence* point=nullptr;
            unsigned nearby=0;
            for(const auto& e:entities){
                if(!e.located)continue;
                float d2=0;
                for(int j=0;j<3;++j){const float d=g.anchor[j]-e.p[j];d2+=d*d;}
                if(d2<=20*20){++touches[e.index];++nearby;point=&e;}
            }
            if(nearby>1){++fireConflicts;continue;}
            if(!point || !(fireProfile(g,*point) || directedFlame(g,*point))){++fireRejected;continue;}
            pairs.emplace_back(&g,point);
        }
        for(const auto& pair:pairs){
            const auto& g=*pair.first;const auto& e=*pair.second;
            if(touches[e.index]!=1 || fixtures.count(e.index)){++fireConflicts;continue;}
            const unsigned face=unsigned(g.first)+1;
            if(e.aimed){directedCards[e.index]=face;continue;}
            const unsigned seed=(unsigned(fingerprint)^unsigned(fingerprint>>32)^(face*2654435761u))|1u;
            fixtures[e.index]={face,e.p,e.rgb,e.radius,seed};
            ++fireLinks;
        }
    }
    Solar solar;
    V solarAxis{};
    void indexDirected(){
        solarAxis={};
        for(const auto& g:groups)
            if(suns==1 && g.family==Sun && g.verified && g.direction[2]>0)
                solarAxis=g.direction;
        for(const auto& e:entities){
            if(!e.steady || !e.aimed || e.legacyComma || !(e.width>0))continue;
            double d2=0;
            for(int k=0;k<3;++k){
                const double delta=double(e.end[k])-e.p[k];
                d2+=delta*delta;
            }
            const float outer=float(std::sqrt(d2/(d2+double(e.width)*e.width)));
            if(!(outer>0 && outer<.99999f))continue;
            const auto card=directedCards.find(e.index);
            fixtures.emplace(e.index,Fixture{0,e.p,e.rgb,e.radius,0,e.axis,e.end,outer,
                card==directedCards.end()?0u:card->second});
        }
    }
    Fixture fixtureFor(int bspHint) const {
        const auto it=fixtures.find(bspHint);
        return it==fixtures.end()?Fixture{}:it->second;
    }
    int match(const DW_ULA::Source& s)const{
        int found=-1;
        for(const auto& e:entities)if(e.agrees(s)){if(found!=-1)return -2;found=e.index;}
        return found;
    }
};
inline int get(const Text& data,size_t offset){
    int x;std::memcpy(&x,data.data()+offset,4);return x;
}
inline bool range(int first,int count,int size){return first>=0 && count>=0 && first<=size && count<=size-first;}
struct Piece {
    int owner,face;Text material;V lo,hi,normal;int parent;bool crossed=false;
};
// Two independently indexed vertical cards can describe one flame. Require
// matching ownership and material plus a unique geometric cross, never distance.
struct Card { int part; V a,b; float top; };
inline bool crosses(const Card& a,const Card& b){
    if(a.top!=b.top || a.a[2]!=b.a[2])return false;
    const double x=a.b[0]-a.a[0],y=a.b[1]-a.a[1];
    const double u=b.b[0]-b.a[0],v=b.b[1]-b.a[1];
    const double m=x*x+y*y,n=u*u+v*v,d=x*v-y*u,dot=x*u+y*v;
    if(m==0 || n==0 || m>1.21*n || n>1.21*m || dot*dot>.0625*m*n || d==0)return false;
    const double dx=b.a[0]-a.a[0],dy=b.a[1]-a.a[1];
    return std::abs((dx*v-dy*u)/d-.5)<=.14 && std::abs((dx*y-dy*x)/d-.5)<=.14;
}
inline void pairCards(std::vector<Piece>& parts,const std::vector<Card>& cards){
    if(cards.size()>512)return; // preserve ambiguous candidates under load
    std::vector<int> mate(cards.size(),-1);
    for(int i=0;i<int(cards.size());++i)for(int j=i+1;j<int(cards.size());++j){
        if(!crosses(cards[i],cards[j]))continue;
        mate[i]=mate[i]==-1?j:-2;mate[j]=mate[j]==-1?i:-2;
    }
    for(int i=0;i<int(cards.size());++i){
        int j=mate[i];if(j<=i || mate[j]!=i)continue;
        int x=cards[i].part,y=cards[j].part;
        if(parts[x].owner==parts[y].owner && parts[x].material==parts[y].material &&
           parts[x].parent==x && parts[y].parent==y){parts[y].parent=x;parts[x].crossed=true;}
    }
}
using Edge=std::pair<V,V>;
inline bool scan(const Text& name,const Text& b,const Rules& rules,World& world,std::ostream& out){
    if(b.size()<152 || b.size()>128u*1024*1024 || b.compare(0,4,"IBSP") || get(b,4)!=47)return false;
    int at[17],len[17];
    for(int i=0;i<17;++i){
        at[i]=get(b,8+i*8);len[i]=get(b,12+i*8);
        if(!range(at[i],len[i],int(b.size())))return false;
    }
    if(len[1]%72 || len[7]%40 || len[10]%44 || len[11]%4 || len[13]%104 || len[13]/104>200000 || len[0]>4194304)return false;
    World w;w.name=name;w.fingerprint=hash(b);
    Text entities=b.substr(at[0],len[0]);Tokens tokens{entities};Text k,v;
    int index=0;
    std::map<Text,std::pair<int,V>> targets;
    while(tokens.next(k)){
        if(k!="{")return false;
        std::map<Text,Text> e;
        while(tokens.next(k) && k!="}"){
            if(!tokens.next(v))return false;
            e[k]=v;
        }
        if(k!="}")return false;
        ++index;
        if(e.count("targetname") && !e["targetname"].empty()){
            auto& t=targets[e["targetname"]];
            ++t.first;
            if(!triple(e["origin"],t.second))++t.first;
        }
        for(const char* field:{"model","model2"})if(e.count(field) && !e[field].empty())
            out<<"MODEL "<<name<<' '<<index-1<<' '<<e[field]<<" owner="<<e["classname"]<<"\n";
        if(e["classname"]!="light" && e["classname"]!="lightjunior")continue;
        Evidence a;a.index=index-1;
        float fade=1,p=0;
        Text color=e.count("_color")?e["_color"]:e["color"];
        // G_SpawnFloat uses atof, SP_light clamps fade then assigns to int.
        // Accept one decimal comma only for the legacy join. Preserve raw evidence.
        bool fadeOK=!e.count("fade") || number(e["fade"],fade);
        if(!fadeOK){
            const Text& raw=e["fade"];const auto comma=raw.find(',');
            if(comma!=Text::npos && comma>0 && comma+1<raw.size() &&
               raw.find_first_not_of("0123456789",comma+1)==Text::npos &&
               raw.substr(0,comma).find_first_not_of("0123456789")==Text::npos &&
               number(raw.substr(0,comma),fade))a.legacyComma=true;
        }
        a.modelOnly=e["classname"]=="lightjunior";
        a.located=triple(e["origin"],a.p);
        a.valid=e["classname"]=="light" && a.located &&
            number(e["light"],p) && p>0 && p==std::floor(p) &&
            (fadeOK || a.legacyComma) &&
            (color.empty() || triple(color,a.rgb));
        if(a.rgb==V{})a.rgb={1,1,1};
        if(a.valid){
            const float raw=p/(std::max)(.001f,fade);
            a.valid=raw>=1.f && raw<2147483648.f;
            if(a.valid)a.radius=float(int(raw));
        }
        a.target=e["target"];
        a.steady=a.valid && e["targetname"].empty() &&
            e["scriptname"].empty() && e["style"].empty() && e["stylestring"].empty() &&
            (e["spawnflags"].empty() || e["spawnflags"]=="0");
        a.staticPoint=a.steady && a.target.empty();
        if(e.count("radius") && !number(e["radius"],a.width))a.width=0;
        w.entities.push_back(a);
        out<<"ENTITY "<<name<<' '<<a.index<<' '<<e["classname"]<<" xyz="<<xyz(a.p)<<" rgb="<<xyz(a.rgb)
           <<" light="<<e["light"]<<" fade="<<e["fade"]<<" range="<<a.radius<<" target="<<e["target"]
           <<" profile="<<(e["classname"]=="lightjunior"?"junior@1":"stationary@1")
           <<" composition="<<DW_Composition::name(e["classname"]=="lightjunior" || a.valid?
               DW_Composition::Policy::Preserve:DW_Composition::Policy::Blocked)
           <<" state="<<(e["classname"]=="lightjunior"?"MODEL_ONLY":a.legacyComma?"REVIEW_COMMA":a.valid?"AUTHORED":"REVIEW_REQUIRED")<<" activated=0\n";
    }
    int directed=0,unresolved=0;
    for(auto& a:w.entities)if(!a.target.empty()){
        const auto it=targets.find(a.target);
        if(a.located && a.width>0 && it!=targets.end() && it->second.first==1){
            a.end=it->second.second;
            for(int k=0;k<3;++k)a.axis[k]=a.end[k]-a.p[k];
            a.aimed=unit(a.axis);
        }
        if(a.aimed)++directed;else ++unresolved;
        out<<"AIM "<<name<<" entity="<<a.index<<" profile=spot@1 target="<<a.target
           <<" axis="<<xyz(a.axis)<<" end="<<xyz(a.end)<<" radius="<<a.width
           <<" rangeEvidence="<<(a.valid?"authored":"review")<<" status="<<(a.aimed?"AUTHORED_GEOMETRY":"REVIEW_REQUIRED")
           <<" reason="<<(a.aimed?"unique_target":"missing_ambiguous_or_invalid")
           <<" policy=preserve_bake composition=baked-only activated=0\n";
    }
    out<<"AIM_SUM "<<name<<" resolved="<<directed<<" review="<<unresolved<<"\n";
    const int nf=len[13]/104;
    std::vector<int> owners(nf,-1);
    for(int j=0;j<len[7]/40;++j){
        int a=at[7]+40*j,first=get(b,a+24),n=get(b,a+28);
        if(!range(first,n,nf))return false;
        for(int i=first;i<first+n;++i){if(owners[i]!=-1)return false;owners[i]=j;}
    }
    std::vector<Piece> parts;
    std::map<std::pair<int,int>,std::vector<Card>> cards;
    std::map<std::pair<std::pair<int,int>,Edge>,int> edges;
    std::set<Text> skies,seen;
    auto root=[&](int a){
        while(parts[a].parent!=a){parts[a].parent=parts[parts[a].parent].parent;a=parts[a].parent;}
        return a;
    };
    int budget=1000000,indices=2000000;
    for(int i=0;i<nf;++i){
        int f=at[13]+104*i,id=get(b,f),start=get(b,f+12),n=get(b,f+16);
        if(id<0 || id>=len[1]/72 || !range(start,n,len[10]/44))return false;
        int sh=at[1]+id*72;
        Text mat=norm(b.substr(sh,64));mat.resize(mat.find(char(0))==Text::npos?64:mat.find(char(0)));
        const auto it=rules.find(mat);
        if(it==rules.end()){
            if(get(b,sh+64)&4)skies.insert(mat);
            if(seen.insert(mat).second)out<<"UNRESOLVED "<<name<<' '<<mat<<"\n";
            continue;
        }
        const Rule& r=it->second;
        if(seen.insert(mat).second)out<<"MATERIAL "<<name<<' '<<mat<<" hash="<<r.fingerprint<<" definitions="<<r.definitions<<" stages="<<r.stages<<" image="<<r.image<<"\n";
        if((get(b,sh+64)&4) || r.sky){
            skies.insert(mat);
            auto& sky=w.solar;
            const int first=get(b,f+20),count=get(b,f+24);
            if(owners[i]!=0 || (get(b,f+8)!=1 && get(b,f+8)!=3) ||
               !range(first,count,len[11]/4) || count<3 || count%3 ||
               sky.triangles.size()+count/3>Solar::limit)sky.incomplete=true;
            for(int j=0;!sky.incomplete && j<count;j+=3){
                V v[3]{};
                for(int k=0;k<3;++k){
                    const int vi=get(b,at[11]+4*(first+j+k));
                    if(vi<0 || vi>=n){sky.incomplete=true;break;}
                    std::memcpy(v[k].data(),b.data()+at[10]+44*(start+vi),12);
                    for(float x:v[k])if(!std::isfinite(x) || std::abs(x)>1e7f)sky.incomplete=true;
                }
                if(!sky.incomplete)sky.triangles.push_back({v[0],v[1],v[2],r.solarOK()});
            }
            continue;
        }
        if(n<3 || (!r.add && r.power<=0 && r.image.empty()))continue;
        if(n>budget)return false;
        budget-=n;
        int idx=int(parts.size());Piece part{owners[i],i,mat,{},{},{},idx};
        std::memcpy(part.normal.data(),b.data()+f+84,12);
        if(get(b,f+8)!=1 || !unit(part.normal))part.normal={};
        parts.push_back(part);
        auto vertex=[&](int j){
            V p{};std::memcpy(p.data(),b.data()+at[10]+44*(start+j),12);return p;
        };
        for(int j=0;j<n;++j){
            V p=vertex(j);
            for(int c=0;c<3;++c){
                if(!std::isfinite(p[c]) || std::abs(p[c])>1e7f)return false;
                if(!j || p[c]<parts[idx].lo[c])parts[idx].lo[c]=p[c];
                if(!j || p[c]>parts[idx].hi[c])parts[idx].hi[c]=p[c];
            }
        }
        const int first=get(b,f+20),count=get(b,f+24);
        if(!range(first,count,len[11]/4) || count>indices || count%3)return false;
        if(get(b,f+8)==1 && n==4 && count==6 && classify(mat,r)==Fire){
            V q[4]={vertex(0),vertex(1),vertex(2),vertex(3)};
            std::sort(q,q+4,[](const V& a,const V& b){return a[2]==b[2]?a<b:a[2]<b[2];});
            if(q[0][2]==q[1][2] && q[2][2]==q[3][2] && q[0][2]<q[2][2] &&
               q[0][0]==q[2][0] && q[0][1]==q[2][1] && q[1][0]==q[3][0] && q[1][1]==q[3][1])
                cards[{owners[i],id}].push_back(Card{idx,q[0],q[1],q[2][2]});
        }
        indices-=count;
        for(int j=0;j<count;j+=3){
            V triangle[3];
            for(int c=0;c<3;++c){
                int vi=get(b,at[11]+4*(first+j+c));if(vi<0 || vi>=n)return false;
                triangle[c]=vertex(vi);
            }
            for(int c=0;c<3;++c){
                V u=triangle[c],vtx=triangle[(c+1)%3];if(u==vtx)continue;
                Edge edge=u<vtx?Edge{u,vtx}:Edge{vtx,u};
                auto pair=edges.emplace(std::make_pair(std::make_pair(owners[i],id),edge),idx);
                if(!pair.second)parts[root(idx)].parent=root(pair.first->second);
            }
        }
    }
    for(const auto& batch:cards)pairCards(parts,batch.second);
    std::map<int,Candidate> groups;
    for(int i=0;i<int(parts.size());++i){
        const auto& p=parts[i];auto& g=groups[root(i)];
        if(!g.faces){
            g.first=p.face;g.material=p.material;g.owner=p.owner;g.lo=p.lo;g.hi=p.hi;g.direction=p.normal;
        }else if(g.direction!=p.normal)g.direction={};
        g.crossed|=p.crossed;
        ++g.faces;
        for(int j=0;j<3;++j){g.lo[j]=(std::min)(g.lo[j],p.lo[j]);g.hi[j]=(std::max)(g.hi[j],p.hi[j]);}
    }
    for(auto& item:groups){
        auto& g=item.second;const Rule& r=rules.at(g.material);
        for(int j=0;j<3;++j)g.anchor[j]=(g.lo[j]+g.hi[j])*.5f;
        g.family=classify(g.material,r);g.shaderHash=r.fingerprint;g.strength=r.power;g.rgb=r.rgb;
        // An area candidate describes geometry only. No invented radius or additive light.
        w.groups.push_back(g);
    }
    // Verify every referenced definition before accepting the sole sun.
    // A missing, duplicate or malformed companion must not resolve a conflict.
    bool resolved=true;
    unsigned emitters=0;
    for(const auto& mat:skies){
        const auto it=rules.find(mat);
        if(it==rules.end()){resolved=false;break;}
        const auto& r=it->second;
        if(r.definitions!=1 || !r.sky || r.bad || (r.suns && !r.solarOK()))resolved=false;
        emitters+=r.solarOK();
    }
    for(const auto& mat:skies){
        const Rule missing{};const Rule& r=rules.count(mat)?rules.at(mat):missing;Candidate g;g.material=mat;g.family=Sun;
        g.direction=r.dir;g.rgb=r.sunRGB;g.strength=r.solar;
        g.verified=resolved && emitters==1 && r.solarOK();
        if(g.verified){w.solar.rgb=g.rgb;w.solar.strength=g.strength;}
        w.suns+=g.verified;w.groups.push_back(g);
    }
    std::set<Text> ids;
    for(const auto& g:w.groups){
        const auto rule=rules.find(g.material);
        const Rule empty{};
        const auto& evidence=rule==rules.end()?empty:rule->second;
        const Text id=std::to_string(w.fingerprint)+":"+(g.family==Sun?"sky:"+g.material:
                "surface:"+std::to_string(g.owner)+":"+std::to_string(g.first));
        if(!ids.insert(id).second)return false;
        const char* reason=g.verified?"unique_sun":g.family==Sun && resolved && emitters==1?"auxiliary_sky":g.family==Sun?"sky_conflict_or_incomplete":
            evidence.definitions>1 && g.family==Baked?"shared_bake_only":
            evidence.definitions!=1?"shader_conflict":evidence.bad?"invalid_rule":
            g.family==Decoration?"visual_only":g.family==Baked?"bake_only":
            g.family==Unknown?"no_exact_profile":g.owner?"requires_owner":"profile_needs_runtime_proof";
        const Profile& p=library[g.family];
        const char* status=g.verified?"CONFIRMED_RECONSTRUCTED":g.family==Decoration?"EMISSIVE_ONLY":
            g.family==Baked?"BAKED_ONLY":"REVIEW_REQUIRED";
        out<<"GROUP "<<name<<' '<<(g.family==Sun?"sky:":"surface:")<<g.owner<<':'<<g.first<<' '<<g.material<<" profile="<<p.key<<'@'<<p.revision
           <<" faces="<<g.faces<<" anchor="<<xyz(g.anchor)<<" direction="<<xyz(g.direction)<<" rgb="<<xyz(g.rgb)
           <<" strength="<<g.strength<<" units="<<p.units<<" policy="<<p.policy<<" status="<<status<<" id="<<id
           <<" composition="<<DW_Composition::name(composition(g.family,g.verified))
           <<" reason="<<reason<<" shader_hash="<<evidence.fingerprint<<" definitions="<<evidence.definitions
           <<" merged_faces="<<(g.faces?g.faces-1:0)<<" baked=preserve activated=0\n";
    }
    out<<"WORLD "<<name<<" hash="<<w.fingerprint<<" entities="<<index<<" authoredRows="<<w.entities.size()
       <<" models="<<len[7]/40<<" lightmaps="<<len[14]/49152<<" gridBytes="<<len[15]<<" groups="<<w.groups.size()
       <<" skyTriangles="<<w.solar.triangles.size()<<" skyIncomplete="<<w.solar.incomplete<<" skies="<<skies.size()<<" sun="<<w.suns<<" activated=0\n";
    world=std::move(w);return true;
}
}
