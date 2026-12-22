// Query by receiver position. Other passes may query their own receivers.
// Stationary slots and event slots are independent. Never promote an ALDR
// candidate, camera fill or shadow-only occluder into the emitter set here.
namespace DW_World {
static DW_Spatial::World stationary;
static DW_Spatial::Events moving;
static DW_ULA::Counter epoch;
static void update(const DW_ULA::Frame& frame,const DW_Events::View& events,const refdef_t* fd){
    auto start=std::chrono::steady_clock::now();
    stationary.dirty=moving.dirty=0;
    if(epoch!=frame.epoch){
        stationary.finish(0);moving.finish(0);epoch=frame.epoch;
    }
    // Recheck dense order even when identity and transform revisions agree.
    for(int i=0;i<frame.count;++i){
        const auto& s=frame.lights[i].state;stationary.set(i,s.origin,s.radius);
    }
    stationary.finish(frame.count);
    DW_Spatial::snapshot().count=0;
    if(DW_Spatial::mode()==1 && frame.count>0 && frame.count<=2048){
        auto& out=DW_Spatial::snapshot();
        for(int i=0;i<frame.count;++i){
            const auto& l=frame.lights[i].state;
            out.lights[i]={{l.origin[0],l.origin[1],l.origin[2]},l.radius};
            for(int k=0;k<3;++k)out.rgb[i][k]=l.color[k];
        }
        out.count=unsigned(frame.count);
    }
    for(int i=0;i<events.count;++i){
        const auto& s=events.entries[i].value;moving.set(i,s.pos,s.radius);
    }
    moving.finish(events.count);
    if(!QD3D12_P01Enabled())return;
    QD3D12_P01Sample("ula03_static_dirty",stationary.dirty);
    QD3D12_P01Sample("ula03_event_dirty",moving.dirty);
    // Amortized reference probes. These are world queries, not G-buffer samples.
    if(frame.serial%15==1){
        int tested=0,candidates=0,inside=0,miss=0,behind=0,guard=0;
        for(int j=0;j<12;++j){
            float p[3];
            for(int a=0;a<3;++a)p[a]=fd->vieworg[a]+fd->viewaxis[0][a]*(64<<int(j%5))+
                fd->viewaxis[1][a]*(j<5?0.f:j<10?128.f:-128.f);
            auto mask=stationary.point(p);auto dyn=moving.point(p);
            auto check=[&](const float* pos,float radius,bool has){
                ++tested;candidates+=has;
                double sq=0,front=0;
                for(int a=0;a<3;++a){
                    double d=double(pos[a])-p[a];sq+=d*d;
                    front+=(double(pos[a])-fd->vieworg[a])*fd->viewaxis[0][a];
                }
                if(sq<=double(radius)*radius){++inside;miss+=!has;behind+=front<0;}
                else if(sq<=(radius+128.)*(radius+128.))++guard;
            };
            for(int i=0;i<frame.count;++i){
                const auto& s=frame.lights[i].state;check(s.origin,s.radius,mask.has(i));
            }
            for(int i=0;i<events.count;++i){
                const auto& s=events.entries[i].value;check(s.pos,s.radius,dyn.has(i));
            }
        }
        QD3D12_P01Sample("ula03_tests",tested);
        QD3D12_P01Sample("ula03_candidates",candidates);
        QD3D12_P01Sample("ula03_inside",inside);
        QD3D12_P01Sample("ula03_behind",behind);
        QD3D12_P01Sample("ula03_warm",guard);
        QD3D12_P01Sample("ula03_false_negative",miss);
    }
    QD3D12_P01Sample("ula03_world_ms",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
}
}
