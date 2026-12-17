#include "../src/game/dw_p03d2.h"
#include "../src/renderer/dw_p03b_animated_contract.h"
#include "../src/renderer/dw_p03b2_coverage_contract.h"
#include "../src/renderer/dw_p03b3_offscreen_contract.h"
#include "../src/renderer/dw_p03c_identity_contract.h"
#include "../src/game/dw_p03d_offscreen_brush.h"
#include <map>
#include <cassert>
#include <cstdio>
static void persistentNPC(){
 using namespace DW_P03D2;
 // Simulate 75 local snapshots/s vs 20 server updates/s over many ring wraps.
 Stamp stamps[32]{};
 Witness witnesses[32]{};
 int restarted=0,retained=0,missedReference=0;
 unsigned seen=0;
 for(int m=1;m<=7500;++m){
    int t=(m-1)*20/75;
    Stamp now{17,t*50,m,0};
    int k=m&31,j=(m-1)&31;
    bool repeated=m>1 && now.time==stamps[j].time;
    Witness w=observe(now,stamps[j],witnesses[j],4,0,repeated,true,true);
    Witness ref=observe(now,stamps[j],witnesses[j],4,0,repeated,true,false);
    assert(w.proof==(repeated?carried:fresh));
    if(!ref.proof)++missedReference;
    if(!continuous(seen,m,(m-1)*1000/75,m*1000/75,0,0,4))++restarted;
    seen=m;
    if(w.proof==carried)++retained;
    stamps[k]=now;witnesses[k]=w;
 }
 assert(restarted==1 && retained==5500 && missedReference==5500);
 const Stamp prev{17,100,31,0},now{17,100,32,0};
 const Witness prior{fresh,4,0};
 for(Stamp bad : {Stamp{18,100,32,0},Stamp{17,150,32,0},Stamp{17,100,33,0},Stamp{17,100,32,1}})
    assert(!observe(bad,prev,prior,4,0,true,true,true).proof);
 assert(!observe(now,prev,{},4,0,true,true,true).proof);
 assert(!observe(now,prev,prior,5,0,true,true,true).proof);
 assert(!observe(now,prev,prior,4,4,true,true,true).proof);
 assert(!observe(now,prev,prior,4,0,true,false,true).proof);
 assert(!observe(now,prev,prior,4,0,false,false,true).proof);
 assert(!observe(now,prev,prior,4,0,true,true,false).proof);
 assert(observe(now,prev,{},4,0,false,true,true).proof==fresh);
 std::puts("P03D22 simulation 7500 snapshots, 5500 repeated, restart and invalidation PASS");
}
static void adaptiveCoverage(){
 namespace Q=DW_P03B3;
 namespace D=DW_P03D2;
 for(int n=0;n<=55;++n)for(int m=0;m<=60;++m)for(int order=0;order<3;++order){
    D::Batch b{};b.complete=b.adaptive=b.persistent=true;
    for(int i=0;i<n+m;++i){
        const int k=order==0?i:order==1?n+m-1-i:(i*127)%(n+m);
        D::Source r{};r.npc=k<n;r.number=k;r.distanceSq=float(k/3);
        D::insert(b,r);
        assert(b.count<=40 && b.eligible==b.count+b.dropped);
    }
    int a=n<40?n:40,o=m<40-a?m:40-a;
    assert(b.count==a+o && D::partBudget(true,a)>=a*3+o);
    for(int j=0;j<a+o;++j)assert(b.entries[j].npc==(j<a) && b.entries[j].number==(j<a?j:n+j-a));
 }
 assert(D::partBudget(false,21)==112 && D::partBudget(true,21)==142);
 assert(!D::roomForExtra(100,10,12,142) && D::roomForExtra(99,10,12,142));
 int oldLoss=0,newLoss=0;
 for(int i=0;i<548;++i){
    if(!Q::canAppend(i,i,false))++oldLoss;
    if(!Q::canAppend(i,i,true))++newLoss;
 }
 assert(oldLoss==36 && newLoss==0);
 assert(Q::canAppend(511,2047,true) && !Q::canAppend(512,2048,true));
 assert(!Q::canAppend(1,0,true) && !Q::canAppend(-1,0,true));
 int ranks[]={Q::body,Q::object,Q::body,Q::attachment};
 auto rank=[&](int i){return ranks[i];};
 assert(Q::victim(4,Q::body,rank)==1);
 ranks[1]=Q::body;
 assert(Q::victim(4,Q::body,rank)==3 && Q::victim(4,Q::attachment,rank)<0);
 assert(Q::victim(3,Q::body,rank)<0 && Q::victim(0,Q::object,rank)<0);
 for(int span : {2,3}){
    D::Stamp last{1,100,30,0};
    D::Witness w{D::fresh,5,0};
    for(int j=1;j<=span;++j){
        D::Stamp next{1,100,30+j,0};
        assert(!D::handoff(next,last,w,5,0,false,true).proof);
        assert(!D::handoff(next,last,w,5,0,true,false).proof);
        assert(!D::handoff(next,last,w,6,0,true,true).proof);
        assert(!D::handoff(next,last,w,5,4,true,true).proof);
        assert(!D::handoff(next,last,{},5,0,true,true).proof);
        w=D::handoff(next,last,w,5,0,true,true);
        assert(w.proof==D::returning);last=next;
    }
    assert(!D::handoff({1,150,last.message+1,0},last,w,5,0,true,true).proof);
 }
 std::puts("P03D23 borrowing, priority, capacity, visibility handoff and invalidation PASS");
}
int main(){
 adaptiveCoverage();
 persistentNPC();
 using namespace DW_P03B;
 assert(!touched(0,0)&&touched(8,8)&&!touched(7,8));
 assert(retire(true,7,8)&&!retire(false,7,8)&&!retire(true,8,8));
 assert(validTriangles(3,3)&&validTriangles(10,12)&&!validTriangles(3,4)&&!validTriangles(0,3));
 assert(!validIndex(-1,3)&&validIndex(0,3)&&validIndex(2,3)&&!validIndex(3,3));
 using namespace DW_P03B2;
 assert(lateProxy(true,false,false,false)&&lateProxy(false,true,true,false));
 assert(!lateProxy(false,false,true,false)&&!lateProxy(true,false,true,false)&&!lateProxy(true,true,false,true));
 assert(smokeLimit(1024,true,true)==4096&&smokeLimit(1024,false,true)==1024&&smokeLimit(1024,true,false)==1024&&smokeLimit(8192,true,true)==8192);
 assert(smokeFade(1024,1024,4096)==1&&smokeFade(3072,1024,4096)==1&&smokeFade(4096,1024,4096)==0);
 assert(std::abs(smokeFade(3584,1024,4096)-.5f)<.001f);
 using namespace DW_P03B3;
 assert(queueRoom(0,0)&&queueRoom(viewLimit-1,frameLimit-1));
 assert(!queueRoom(viewLimit,0)&&!queueRoom(0,frameLimit)&&!queueRoom(-1,0));
 using namespace DW_P03C;
 assert(valid(magic|3u,1,27,1024)&&!valid(0,1,27,1024)&&!valid(magic|3u,0,27,1024)&&valid(magic|6u,1,27,1024)&&valid(magic|159u,1,27,1024)&&!valid(magic|160u,1,27,1024));
 assert(!valid(magic|3u,1,-1,1024)&&!valid(magic|3u,1,1024,1024));
 assert(consecutive(1,2)&&!consecutive(0,1)&&!consecutive(1,3)&&!consecutive(3,1));
 std::map<Key,int> keys;
 Key a{27,3,4,5,6,0,1}, b{27,4,4,5,6,0,1}, c{27,3,4,5,6,0,2}, d{28,3,4,5,6,0,1};
 keys[a]=1;keys[b]=2;keys[c]=3;keys[d]=4;
 assert(keys.size()==4&&keys[a]==1&&keys[c]==3);
 assert(room(capacity-1)&&!room(capacity));
 assert(!expired(0,901)&&!expired(1,900)&&expired(1,901)&&!expired(1000,10));
 assert(DW_P03D::validModel(1,2)&&!DW_P03D::validModel(0,2)&&!DW_P03D::validModel(2,2));
 assert(DW_P03D::surfaceRoom(0,2048)&&!DW_P03D::surfaceRoom(1,2048)&&!DW_P03D::surfaceRoom(0,0));
 assert(DW_P03D::enabledMode(1)&&DW_P03D::enabledMode(2)&&!DW_P03D::enabledMode(0)&&!DW_P03D::enabledMode(3));
 using SD=DW_P03D::SurfaceDecision;
 assert(DW_P03D::classifySurfaces(2048,0)==SD::empty);
 assert(DW_P03D::classifySurfaces(2048,1)==SD::limit);
 assert(DW_P03D::classifySurfaces(2047,1)==SD::admit);
 assert(DW_P03D::classifySurfaces(0,2049)==SD::limit);
 assert(DW_P03D::classifySurfaces(-1,1)==SD::invalid&&DW_P03D::classifySurfaces(0,-1)==SD::invalid);
 // A 200-surface BSP with 3 eligible RT meshes fits a remaining 10-slot budget.
 assert(!DW_P03D::surfaceRoom(2038,200)&&DW_P03D::classifySurfaces(2038,3)==SD::admit);
 assert(DW_P03D::reuseComplete(true,true,false)&&!DW_P03D::reuseComplete(false,true,false)&&!DW_P03D::reuseComplete(true,false,false)&&!DW_P03D::reuseComplete(true,true,true));
 Key legacy{27,160,4,0,0,0,1},compact{27,161,4,0,0,0,1};
 keys[legacy]=5;keys[compact]=6;assert(keys.size()==6);
 float eye[3]={0,0,0}, lo[3]={3,4,-1}, hi[3]={8,9,1};
 assert(DW_P03D::distanceSq(eye,lo,hi)==25.f);
 assert(DW_P03D::distanceSq(eye,hi,lo)<0.f);
 assert(DW_P03D::inRange(4096.f*4096.f)&&!DW_P03D::inRange(4097.f*4097.f)&&!DW_P03D::inRange(-1.f));
 DW_P03D::Batch batch{};
 for(int i=80;i>=0;--i){DW_P03D::Record r{};r.number=i;r.distanceSq=float(i);DW_P03D::add(batch,r);}
 assert(batch.count==64&&batch.eligible==81&&batch.dropped==17&&batch.records[0].number==0&&batch.records[63].number==63);
 DW_P03D::Record tie{};tie.number=-1;tie.distanceSq=0;DW_P03D::add(batch,tie);
 assert(batch.records[0].number==-1&&batch.records[1].number==0&&batch.dropped==18);
 DW_P03D2::Stamp stamp{11,200,35,0};
 assert(stamp.matches(11,200,35,0) && !stamp.matches(10,200,35,0) && !stamp.matches(11,201,35,0));
 assert(!stamp.matches(11,200,3,0) && !stamp.matches(11,200,35,1));
 for(int flags=0;flags<32;++flags)
    assert(DW_P03D2::allowHidden(flags&1,flags&2,flags&4,flags&8,flags&16)==(flags==15));
 assert(DW_P03D2::roomForExtra(42,15,24) && !DW_P03D2::roomForExtra(43,15,24));
 for(int n=0;n<=25;++n)for(int m=0;m<=60;++m)for(int order=0;order<3;++order){
    DW_P03D2::Batch b{};b.adaptive=true;
    for(int i=0;i<n+m;++i){
        int k=order==0?i:order==1?n+m-1-i:(i*97)%(n+m);
        DW_P03D2::Source r{};r.npc=k<n;r.number=k;r.distanceSq=float(k/3);
        DW_P03D2::insert(b,r);
        assert(b.count<=40 && b.eligible==b.count+b.dropped);
    }
    int a=n<16?n:16,o=m<40-a?m:40-a;
    assert(b.count==a+o);
    for(int j=0;j<a+o;++j)assert(b.entries[j].npc==(j<a) && b.entries[j].number==(j<a?j:n+j-a));
 }
 DW_P03D2::Batch candidates{};
 for(int i=99;i>=0;--i){
    DW_P03D2::Source r{};r.number=i;r.npc=(i%2)==0;r.distanceSq=float(i/4);
    DW_P03D2::insert(candidates,r);
 }
 assert(candidates.count==40 && candidates.eligible==100 && candidates.dropped==60);
 for(int i=0;i<16;++i)assert(candidates.entries[i].npc && candidates.entries[i].number==2*i);
 for(int i=0;i<24;++i)assert(!candidates.entries[16+i].npc && candidates.entries[16+i].number==2*i+1);
 assert(DW_P03D2::frameOK(2,0,3)&&!DW_P03D2::frameOK(3,0,3)&&!DW_P03D2::frameOK(0,-1,3));
 assert(DW_P03D2::continuous(8,9,100,120,0,0,4)&&!DW_P03D2::continuous(8,10,100,120,0,0,4));
 assert(!DW_P03D2::continuous(8,9,100,120,0,4,4)&&!DW_P03D2::continuous(8,9,120,100,0,0,4));
 assert(DW_P03D2::tagged(DW_P03D2::magic|3u)&&!DW_P03D2::tagged(DW_P03C::magic|3u));
 auto pose=DW_P03D2::sample(10,5,2,100,450,false);
 assert(pose.old==14 && pose.frame==13 && pose.back==0.5f);
 assert(DW_P03D2::sample(10,5,0,100,900,false).frame==14);
 assert(DW_P03D2::sample(10,5,2,100,0,true).frame==14);
 assert(DW_P03D2::sample(10,5,2,0,100,false).frame<0);
 std::puts("P03D2 actor selection, poses, reentry and P03D11 exact RT budget, lifecycle, bounded server selection and prior contracts PASS");
}
