#pragma once
#include "dw_ula02b.h"

namespace DW_Events {
// Client interpolation may still submit an already retired server trajectory.
// A witness can extend an existing generation, never create a new one.
struct Presentation {
    Batch observed{};
    int direct=0,bridged=0,missing=0,stale=0,conflicts=0;
    void begin(){observed.clear();direct=bridged=missing=stale=conflicts=0;}
    void reconcile(const View& old,std::uint64_t epoch,int now,Batch& frame){
        missing=observed.invalid+observed.overflow;
        for(int i=0;i<observed.count;++i){
            const Sample& s=observed.data[i];
            if(frame.witness(s.owner,s.birth,s.radius,s.rgb)){++direct;continue;}
            bool busy=false;
            for(int j=0;j<frame.count;++j)
                if(frame.data[j].kind<Muzzle && frame.data[j].owner==s.owner){busy=true;break;}
            if(busy){++conflicts;++missing;continue;}
            const int index=old.byLane[s.owner]-1;
            if(index<0 || old.epoch!=epoch || now<old.time){++missing;continue;}
            const Slot& prior=old.entries[index];
            const auto& prev=prior.value;
            if(prev.kind!=Projectile || prev.birth!=s.birth || prev.radius!=s.radius ||
               std::memcmp(prev.rgb,s.rgb,sizeof(s.rgb))){++conflicts;++missing;continue;}
            // 100 ms ceiling in game time, measured from last authoritative sighting.
            if(std::int64_t(now)-prior.seen>100){++stale;++missing;continue;}
            if(frame.count==limit){++frame.overflow;++missing;continue;}
            Sample copy=s;copy.presentationOnly=true;
            frame.data[frame.count++]=copy;++bridged;
        }
    }
};
// Separate event evidence, never injected into the scene or counted as submitted
// dlights. The nominal envelope is the RTCW sprite fade in game milliseconds.
struct Impact {
    std::uint64_t id;
    int weapon,start,duration;
    float origin[3],radius,rgb[3],weight;
    bool local;
};
struct Impacts {
    std::uint64_t epoch=0,next=0;
    int now=0,count=0,queued=0,invalid=0,dropped=0,born=0,ended=0;
    Impact live[locals]{},queue[locals]{};
    void reset(){epoch=0;count=queued=invalid=dropped=born=ended=0;}
    void add(int weapon,int start,int duration,const float* p,float radius,const float* rgb,bool local){
        if(duration<=0 || duration>60000 || !std::isfinite(radius) || radius<=0){++invalid;return;}
        for(int i=0;i<3;++i)if(!std::isfinite(p[i]) || !std::isfinite(rgb[i]) || rgb[i]<0){++invalid;return;}
        if(queued==locals){++dropped;return;}
        queue[queued++]={++next,weapon,start,duration,{p[0],p[1],p[2]},radius,{rgb[0],rgb[1],rgb[2]},1,local};
    }
    void advance(std::uint64_t map,int time){
        if(epoch!=map || time<now)count=0;
        epoch=map;now=time;born=ended=0;
        const int previous=count;count=0;
        for(int i=0;i<previous+queued;++i){
            Impact event=i<previous?live[i]:queue[i-previous];
            const auto age=std::int64_t(time)-event.start;
            if(age<0 || age>=event.duration){
                if(i<previous)++ended;else ++invalid;
                continue;
            }
            if(count==locals){++dropped;continue;}
            if(i>=previous)++born;
            event.weight=2*age<=event.duration?1.f:2.f*(1.f-float(age)/event.duration);
            live[count++]=event;
        }
        queued=0;
    }
};
}
