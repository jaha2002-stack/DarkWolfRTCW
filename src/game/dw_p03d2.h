#pragma once
#include "dw_p03d_offscreen_brush.h"
namespace DW_P03D2 {
constexpr unsigned magic=0x50334400u;
constexpr int actors=16, objects=24, parts=112;
inline bool tagged(unsigned tag){return (tag&0xffffff00u)==magic && (tag&255u)>0 && (tag&255u)<=159;}
struct Source {
    int number,client,flags,legs,torso,model,frame,weapon,character;
    float origin[3],angles[3],scale[3],distanceSq;
    bool npc,scaled,interpolate,hidden;
};
struct Batch {
    int count,eligible,dropped,invalid,marked,unproven,blocked,hiddenEligible;
    bool adaptive,persistent,complete;
    int carried,returning;
    Source entries[actors+objects];
};
struct Stats {
    int enabled,eligible,selected,dropped,invalid,duplicate,unresolved,npc,objectsSent,submitted,rejected,partLimit;
    int marked,unproven,blocked,hiddenEligible,hiddenSubmitted,deferred;
    int persistent,carried,continued,restarted;
    int complete,returning,rejectedBody,rejectedObject,rejectedExtra;
};
struct Stamp {
    int server,time,message,local;
    bool matches(int s,int t,int m,int c) const {
        return server==s && time==t && message==m && local==c;
    }
};
// A proof is a property of a single simulation tick, never a cached pose.
enum Proof { missing=0, fresh=1, carried=2, returning=3 };
struct Witness {
    Proof proof;
    int character,teleport;
};
inline Witness observe(const Stamp& now,const Stamp& prev,const Witness& last,
                       int character,int teleport,bool nodraw,bool active,bool persistent){
    if(!active)return {};
    if(!nodraw)return {fresh,character,teleport};
    if(!persistent || !last.proof || last.character!=character || last.teleport!=teleport ||
       now.message<=0 || !prev.matches(now.server,now.time,now.message-1,now.local))return {};
    return {carried,character,teleport};
}
// Ordinary visibility can return before RunFrame clears the sound-only flag.
// Never originate a proof on this path, or retain one for a drawable actor.
inline Witness handoff(const Stamp& now,const Stamp& prev,const Witness& last,
                       int character,int teleport,bool nodraw,bool active){
    if(!nodraw || !active)return {};
    auto result=observe(now,prev,last,character,teleport,true,true,true);
    if(result.proof==carried)result.proof=returning;
    return result;
}
inline bool allowHidden(bool proven,bool active,bool sameActor,bool suppressed,bool excluded){
    return proven && active && sameActor && suppressed && !excluded;
}
inline int partBudget(bool complete,int npcs){
    // Allow six additional pieces per borrowed actor slot, bounded at 160.
    if(!complete || npcs<=actors)return parts;
    return npcs>=actors+8?160:parts+6*(npcs-actors);
}
inline bool roomForExtra(int used,int remainingNPC,int remainingObjects,int limit=parts){
    return used < limit - remainingNPC*3 - remainingObjects;
}
inline void insert(Batch& batch,const Source& r){
    ++batch.eligible;
    int start=0,stop=batch.count;
    while(start<stop && batch.entries[start].npc && !r.npc)++start;
    stop=start;
    while(stop<batch.count && batch.entries[stop].npc==r.npc)++stop;
    int at=start;
    while(at<stop){
        const auto& a=batch.entries[at];
        if(r.distanceSq<a.distanceSq || (r.distanceSq==a.distanceSq && r.number<a.number))break;
        ++at;
    }
    // Loan vacant actor slots to ordinary models. A later actor evicts the farthest loan.
    const int actorCap=batch.complete?actors+objects:actors;
    if(batch.adaptive && r.npc && stop<actorCap && batch.count==actors+objects){
        --batch.count;
        ++batch.dropped;
    }
    const int cap=r.npc?actorCap:(batch.adaptive?actors+objects-start:objects);
    if(stop-start==cap){
        ++batch.dropped;
        if(at==stop)return;
        for(int i=stop-1;i>at;--i)batch.entries[i]=batch.entries[i-1];
    }else{
        for(int i=batch.count;i>at;--i)batch.entries[i]=batch.entries[i-1];
        ++batch.count;
    }
    batch.entries[at]=r;
}
inline bool frameOK(int frame,int old,int count){return frame>=0 && old>=0 && frame<count && old<count;}
inline bool continuous(unsigned previous,unsigned epoch,int last,int now,int oldFlags,int flags,int teleport){
    return previous && previous+1==epoch && now>=last && unsigned(now)-unsigned(last)<=250u && !((oldFlags^flags)&teleport);
}
struct Pose {int frame,old; float back;};
inline Pose sample(int first,int count,int loop,int step,unsigned elapsed,bool end){
    if(first<0 || count<1 || first>1000000 || count>1000000 || step<1)return {-1,-1,0};
    if(loop<0 || loop>count)loop=count;
    auto index=[=](unsigned t){
        if(t<unsigned(count))return first+int(t);
        return first+count-(loop?loop-int((t-count)%loop):1);
    };
    if(end)return {first+count-1,first+count-1,0};
    const unsigned tick=elapsed/unsigned(step);
    const int old=index(tick),frame=index(tick+1);
    return {frame,old,frame==old?0.f:1.f-float(elapsed%unsigned(step))/float(step)};
}
}
