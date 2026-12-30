// Included once by cl_cgame.cpp. The VFS and registry live on the client thread.
namespace DW_ALDR {
static World active;
static DW_Events::Registry dynamicRegistry;
static DW_Events::Batch pending;
static DW_Events::Presentation presentation;
static DW_Events::Impacts effects;
static bool observing=false,watch=false;
static int impacts=0,panzerHits=0,noLocalLight=0,submitted=0;
static bool campaignDone=false;
static U campaignScripts=0;
static U previousEpoch=0,previousSet=0;
static int matched=0,ambiguous=0,nextID=0;
static int linkHint[MAX_GENTITIES]{};
static Fixture fixtureSurface[MAX_GENTITIES]{};
static unsigned lampLinked=0,spotLinked=0,fireLinked=0;
static U generations[MAX_GENTITIES]{};
static void clearWorld(){
    dynamicRegistry.reset();pending.clear();effects.reset();presentation.begin();observing=watch=false;
    std::fill_n(fixtureSurface,MAX_GENTITIES,Fixture{});lampLinked=spotLinked=0;
    fireLinked=0;
    active=World{};previousEpoch=previousSet=0;matched=ambiguous=0;
}
static Text readActive(const Text& path,int limit){
    if(path.empty() || path.size()>=MAX_QPATH || path.find("..")!=Text::npos ||
       path.find(':')!=Text::npos || path[0]=='/')return {};
    fileHandle_t f=0;
    int bytes=FS_FOpenFileRead(path.c_str(),&f,qtrue);
    if(!f)return {};
    Text data;
    if(bytes>0 && bytes<=limit){
        data.resize(bytes);
        if(FS_Read(&data[0],bytes,f)!=bytes)data.clear();
    }
    FS_FCloseFile(f);
    return data;
}
static void report(const char* path,const Text& data){
    if(!data.empty() && data.size()<64000000)FS_WriteFile(path,data.data(),int(data.size()));
    else Com_Printf("ULA02_REPORT_LIMIT size=%u\n",unsigned(data.size()));
}
static void load(const char* mapname){
    clearWorld();
    const bool diag=QD3D12_P01Enabled();
    if(!mapname || (diag?!Cvar_VariableIntegerValue("dw_ald"):ULAProfile().registry!=2) ||
       !com_sv_running || !com_sv_running->integer || Cvar_VariableIntegerValue("g_gametype")!=GT_SINGLE_PLAYER)return;
    if(!catalogOK()){Com_Printf("ULA02_INVALID_SCHEMA\n");return;}
    const unsigned start=unsigned(Sys_Milliseconds());
    const Text key=norm(mapname);
    Rules rules;
    std::ostringstream out;
    U scriptsHash=14695981039346656037ull;
    out<<"ULA02 schema="<<schema<<" active="<<key<<"\n";
    int n=0;
    char** scripts=FS_ListFiles("scripts",".shader",&n);
    if(!scripts){Com_Printf("ULA02_NO_SCRIPTS\n");return;}
    for(int i=(std::min)(4096,n)-1;i>=0;--i){
        Text path=Text("scripts/")+scripts[i];
        Text src=readActive(path,8*1024*1024);
        out<<"SCRIPT "<<path<<" bytes="<<src.size()<<" hash="<<hash(src)<<"\n";
        scriptsHash=hash(path+"="+std::to_string(hash(src)),scriptsHash);
        if(!src.empty())parse(rules,src);
        else {FS_FreeFileList(scripts);Com_Printf("ULA02_INCOMPLETE_SHADER_SET\n");return;}
    }
    FS_FreeFileList(scripts);
    if(scriptsHash!=campaignScripts)campaignDone=false;
    campaignScripts=scriptsHash;
    for(const auto& profile:library)
        out<<"PROFILE "<<profile.key<<'@'<<profile.revision<<" shape="<<profile.shape<<" units="<<profile.units<<" policy="<<profile.policy<<"\n";
    std::map<Text,Text> paths;
    if(diag && !campaignDone){
        char** maps=FS_ListFiles("maps",".bsp",&n);
        if(maps){
            for(int i=0;i<n;++i){
                Text path=Text("maps/")+maps[i];paths.emplace(norm(path),path);
            }
            FS_FreeFileList(maps);
        }
    }
    paths[key]=mapname;
    int ok=0,failed=0;
    for(const auto& row:paths){
        const Text data=readActive(row.second,128*1024*1024);
        World w;
        if(!scan(row.first,data,rules,w,out)){
            out<<"REJECT "<<row.first<<" bytes="<<data.size()<<"\n";++failed;continue;
        }
        ++ok;
        if(row.first==key)active=std::move(w);
    }
    // Runtime ownership and sky bounds must also exist without P01 logging.
    active.indexLamps();
    active.indexFire();
    active.indexDirected();
    if(!diag)return;
    const auto& local=active.solar;
    Com_Printf("ULA06B_LOCAL map=%s lamps=%u fire=%u nearby=%u merged=%u rejected=%u overflow=%d\n",
        active.name.c_str(),unsigned(local.panels.size())-local.flames,local.flames,
        local.nearby,local.merged,local.rejected,int(local.overflow));
    Com_Printf("ULA05_LAMPS cages=%u links=%u conflicts=%u limit=%d preserveBake=1 newEmitters=0\n",
        active.lampCandidates,unsigned(active.fixtures.size()),active.lampConflicts,int(active.lampLimit));
    Com_Printf("ULA05_SUN map=%s sources=%d triangles=%u incomplete=%d preserveBake=1\n",
        active.name.c_str(),active.suns,unsigned(active.solar.triangles.size()),int(active.solar.incomplete));
    Com_Printf("ULA05_FIRE groups=%u links=%u conflicts=%u rejected=%u limit=%d directedCards=%u preserveBake=1 newEmitters=0\n",
        active.fireCandidates,active.fireLinks,active.fireConflicts,active.fireRejected,int(active.fireLimit),unsigned(active.directedCards.size()));
    report(campaignDone?"ula02/reload.txt":"ula02/campaign.txt",out.str());
    campaignDone=campaignDone || (ok>0 && !failed);
    Com_Printf("ULA02_LOAD map=%s valid=%d failed=%d rules=%u groups=%u solar=%d ms=%u\n",
        mapname,ok,failed,unsigned(rules.size()),unsigned(active.groups.size()),active.suns,unsigned(Sys_Milliseconds())-start);
}
// Only a join hint. Never suppress a second owner because of a coincident position.
static void consume(const DW_ULA::Frame& snapshot,const refdef_t* fd){
    if(active.name.empty())return;
    const bool diag=QD3D12_P01Enabled();
    U signature=0;bool drift=false;
    QD3D12_P01Sample("ula02_overlay",Cvar_VariableIntegerValue("dw_anchors"));
    for(int i=0;i<snapshot.count;++i){
        const auto& l=snapshot.lights[i];
        signature+=((l.id.generation*1099511628211ull)^(U(l.id.owner)*2654435761ull));
        if(unsigned(l.id.owner)<MAX_GENTITIES){
            drift|=generations[l.id.owner]!=l.id.generation;
            generations[l.id.owner]=l.id.generation;
        }
    }
    const bool reset=snapshot.epoch!=previousEpoch;
    const bool churn=snapshot.born || snapshot.retired;
    QD3D12_P01Sample("ula02_id_drift",!reset && !churn && (drift || signature!=previousSet));
    QD3D12_P01Sample("ula02_sun",active.suns);
    if(reset || churn || snapshot.changed){
        if(diag && reset)Com_Printf("ULA02C_ROUTE map=%s registry=%d adapter=%d dense=%d count=%d\n",
            active.name.c_str(),DW_ULA::Capacity,DW_StaticLight::Capacity,int(DW_ULA::legacyRoute(snapshot.count)),snapshot.count);
        matched=ambiguous=0;
        std::fill_n(fixtureSurface,MAX_GENTITIES,Fixture{});lampLinked=spotLinked=0;
        fireLinked=0;
        std::map<int,int> multiplicity;
        auto& link=linkHint;
        for(int i=0;i<snapshot.count;++i){
            int owner=snapshot.lights[i].id.owner;
            link[owner]=active.match(snapshot.lights[i].state);
            if(link[owner]>=0)++multiplicity[link[owner]];
        }
        for(int i=0;i<snapshot.count;++i){
            int owner=snapshot.lights[i].id.owner;
            if(link[owner]>=0 && multiplicity[link[owner]]!=1)link[owner]=-2;
            fixtureSurface[owner]=active.fixtureFor(link[owner]);
            if(!fixtureSurface[owner].exact(snapshot.lights[i].state))fixtureSurface[owner]={};
            const auto& fixture=fixtureSurface[owner];
            if(fixture.outer>0)++spotLinked;
            else if(fixture.fireSeed)++fireLinked;
            else lampLinked+=fixture.face!=0;
            matched+=link[owner]>=0;ambiguous+=link[owner]==-2;
        }
        if(diag && (reset || churn)){
            Com_Printf("ULA02_JOIN map=%s epoch=%llu confirmed=%d matched=%d ambiguous=%d newDirect=0\n",
                active.name.c_str(),static_cast<unsigned long long>(snapshot.epoch),snapshot.count,matched,ambiguous);
            nextID=0;
        }
    }
    // Bound console writes, including the first frame on a dense map.
    for(int j=0;diag && j<2 && nextID<snapshot.count;++j){
        const auto& l=snapshot.lights[nextID++];const auto& s=l.state;
        Com_Printf("ULA02_ID %llu:%d:%llu profile=stationary@1 composition=runtime-native bspHint=%d lampSurfacePlus1=%u fireSurfacePlus1=%u xyz=%.3f,%.3f,%.3f r=%.3f rgb=%.4f,%.4f,%.4f\n",
            static_cast<unsigned long long>(l.id.epoch),l.id.owner,static_cast<unsigned long long>(l.id.generation),linkHint[l.id.owner],
                fixtureSurface[l.id.owner].fireSeed?0u:fixtureSurface[l.id.owner].face,
                fixtureSurface[l.id.owner].fireSeed?fixtureSurface[l.id.owner].face:fixtureSurface[l.id.owner].flameCard,s.origin[0],s.origin[1],s.origin[2],s.radius,s.color[0],s.color[1],s.color[2]);
    }
    if(diag){
        QD3D12_P01Sample("ula05_lamp_linked",lampLinked);
        QD3D12_P01Sample("ula05_spot_linked",spotLinked);
        QD3D12_P01Sample("ula05_fire_linked",fireLinked);
    }
    QD3D12_P01Sample("ula02_matched",matched);
    QD3D12_P01Sample("ula02_ambiguous",ambiguous);
    presentation.reconcile(dynamicRegistry.view(),snapshot.epoch,snapshot.time,pending);
    effects.advance(snapshot.epoch,snapshot.time);
    QD3D12_P01Sample("ula02d_effect_active",effects.count);
    QD3D12_P01Sample("ula02d_effect_born",effects.born);
    QD3D12_P01Sample("ula02d_effect_end",effects.ended);
    QD3D12_P01Sample("ula02d_effect_invalid_total",effects.invalid);
    QD3D12_P01Sample("ula02d_effect_dropped_total",effects.dropped);
    if(diag)for(int i=effects.count-effects.born;i<effects.count;++i){
        const auto& e=effects.live[i];
        Com_Printf("ULA02D_IMPACT epoch=%llu id=%llu weapon=%d start=%d duration=%d xyz=%.1f,%.1f,%.1f radius=%.1f rgb=%.3f,%.3f,%.3f local=%d profile=impact@1 stage=observed\n",
            static_cast<unsigned long long>(snapshot.epoch),static_cast<unsigned long long>(e.id),e.weapon,e.start,e.duration,
            e.origin[0],e.origin[1],e.origin[2],e.radius,e.rgb[0],e.rgb[1],e.rgb[2],int(e.local));
    }
    // Registry alternates two buffers. Compare complete server memberships
    // before the next publish. A dark style sample or PVS loss is not unlink.
    const auto& prior=dynamicRegistry.view();
    const auto& live=dynamicRegistry.publish(snapshot.epoch,snapshot.time,pending);
    if(diag && !live.overflow && !live.invalid && (live.born || live.expired)){
        const bool continuous=prior.epoch==live.epoch && prior.time<=live.time && !prior.overflow && !prior.invalid;
        auto changes=[&](const DW_Events::View& source,const DW_Events::View& other,int linked){
            for(int i=0;i<source.count;++i){
                const auto& slot=source.entries[i];const auto& s=slot.value;
                if(s.kind!=DW_Events::Constant)continue;
                const int j=other.byLane[s.owner]-1;
                if(continuous && j>=0 && other.entries[j].generation==slot.generation)continue;
                Com_Printf("ULA05_CONSTANT epoch=%llu time=%d owner=%d gen=%llu linked=%d xyz=%.1f,%.1f,%.1f\n",
                    static_cast<unsigned long long>(live.epoch),live.time,s.owner,
                    static_cast<unsigned long long>(slot.generation),linked,s.pos[0],s.pos[1],s.pos[2]);
            }
        };
        if(continuous && live.expired)changes(prior,live,0);
        if(live.born)changes(live,prior,1);
    }
    if(!diag){previousSet=signature;previousEpoch=snapshot.epoch;return;}
    if(live.rocketBorn || presentation.bridged || presentation.missing){
        for(int i=0;i<live.count;++i){
            const auto& entry=live.entries[i];const auto& r=entry.value;
            if(r.kind!=DW_Events::Projectile)continue;
            Com_Printf("ULA02D_ROCKET epoch=%llu gen=%llu owner=%d birth=%d now=%d lastServer=%d clientOnly=%d xyz=%.2f,%.2f,%.2f profile=rocket@1\n",
                static_cast<unsigned long long>(live.epoch),static_cast<unsigned long long>(entry.generation),
                r.owner,r.birth,live.time,entry.seen,int(r.presentationOnly),r.pos[0],r.pos[1],r.pos[2]);
        }
    }
    int counts[DW_Events::Kinds]{};
    for(int i=0;i<live.count;++i)++counts[live.entries[i].value.kind];
    QD3D12_P01Sample("ula02b_mobile",counts[DW_Events::Mobile]);
    QD3D12_P01Sample("ula02b_constant",counts[DW_Events::Constant]);
    QD3D12_P01Sample("ula02b_rocket",counts[DW_Events::Projectile]);
    QD3D12_P01Sample("ula02b_flash",counts[DW_Events::Muzzle]);
    QD3D12_P01Sample("ula02b_explosion",counts[DW_Events::Blast]+counts[DW_Events::Sprite]);
    QD3D12_P01Sample("ula02c_rocket_born",live.rocketBorn);
    QD3D12_P01Sample("ula02c_rocket_end",live.rocketEnd);
    QD3D12_P01Sample("ula02c_rocket_motion",live.rocketMoved);
    QD3D12_P01Sample("ula02b_birth",live.born);
    QD3D12_P01Sample("ula02b_end",live.expired);
    QD3D12_P01Sample("ula02b_motion",live.moved);
    QD3D12_P01Sample("ula02b_change",live.changed);
    QD3D12_P01Sample("ula02b_duplicate",live.repeated);
    QD3D12_P01Sample("ula02b_held",live.held);
    QD3D12_P01Sample("ula02b_overflow",live.overflow);
    QD3D12_P01Sample("ula02b_invalid",live.invalid);
    if(live.born || live.expired || snapshot.serial%150==0){
        Com_Printf("ULA02B_LIFE epoch=%llu time=%d active=%d born=%d end=%d motion=%d change=%d held=%d overflow=%d parentOnly=%d\n",
            static_cast<unsigned long long>(snapshot.epoch),live.time,live.count,live.born,live.expired,live.moved,
            live.changed,live.held,live.overflow,counts[DW_Events::Constant]);
    }
    previousSet=signature;previousEpoch=snapshot.epoch;
    if(reset || snapshot.serial%150==0){
        Com_Printf("ULA02_VIEW epoch=%llu ids=%llu time=%d eye=%.1f,%.1f,%.1f forward=%.3f,%.3f,%.3f\n",
            static_cast<unsigned long long>(snapshot.epoch),static_cast<unsigned long long>(signature),fd->time,fd->vieworg[0],fd->vieworg[1],fd->vieworg[2],
            fd->viewaxis[0][0],fd->viewaxis[0][1],fd->viewaxis[0][2]);
    }
}
// Explicit debug markers. They never gate light lifetime or admission.
static void overlay(const DW_ULA::Frame& snap,const refdef_t* fd){
    if(active.name.empty() || !Cvar_VariableIntegerValue("dw_anchors") || !cls.whiteShader)return;
    float tx=std::tan(fd->fov_x*.00872664626f),ty=std::tan(fd->fov_y*.00872664626f);
    if(!(tx>0 && ty>0))return;
    const float green[4]={0,1,.2f,.85f},amber[4]={1,.55f,0,.95f},blue[4]={.2f,.7f,1,1};
    auto draw=[&](const float* pos,float size,bool directional){
        float view[3]={};
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)
            view[i]+=fd->viewaxis[i][j]*(directional?pos[j]:pos[j]-fd->vieworg[j]);
        if(view[0]<=.01f)return;
        float x=view[1]/(tx*view[0]),y=view[2]/(ty*view[0]);
        if(!(std::abs(x)<.99f && std::abs(y)<.99f))return;
        re.DrawStretchPic(fd->x+.5f*(fd->width*(1-x)-size),fd->y+.5f*(fd->height*(1-y)-size),
            size,size,0,0,1,1,cls.whiteShader);
    };
    if(Cvar_VariableIntegerValue("dw_ula05Markers")==2){
        re.SetColor(amber);
        if(active.solarAxis[2]>0)draw(active.solarAxis.data(),14,true);
        re.SetColor(nullptr);
        return;
    }
    if(Cvar_VariableIntegerValue("dw_ula05Markers")==1){
        re.SetColor(amber);
        for(int i=0;i<snap.count;++i){
            const auto& s=snap.lights[i].state;
            const auto& fixture=fixtureSurface[s.entity];
            if(!fixture.exact(s))continue;
            if(fixture.fireSeed)draw(s.origin,10,false);
            if(fixture.outer>0){
                re.SetColor(green);
                draw(s.origin,10,false);
                draw(fixture.target.data(),5,false);
                re.SetColor(amber);
            }
        }
        re.SetColor(nullptr);
        return;
    }
    re.SetColor(green);
    for(int i=0;i<snap.count;++i)draw(snap.lights[i].state.origin,5,false);
    re.SetColor(amber);
    for(const auto& g:active.groups)if(!g.owner && (g.family==Cage || g.family==Fire))draw(g.anchor.data(),7,false);
    const float pink[4]={1,.1f,.75f,1};
    re.SetColor(pink);
    const auto& live=dynamicRegistry.view();
    for(int i=0;i<live.count;++i)draw(live.entries[i].value.pos,8,false);
    const float orange[4]={1,.23f,.05f,1};
    re.SetColor(orange);
    for(int i=0;i<effects.count;++i)if(!effects.live[i].local)
        draw(effects.live[i].origin,5+9*effects.live[i].weight,false);
    // F3 only. Plot sampled centreline and target radius for unambiguous cones.
    const float cyan[4]={0,.95f,1,.85f};
    re.SetColor(cyan);
    for(const auto& a:active.entities)if(a.aimed){
        V u{a.axis[1],-a.axis[0],0};
        if(!unit(u))u={1,0,0};
        V v{a.axis[1]*u[2]-a.axis[2]*u[1],a.axis[2]*u[0]-a.axis[0]*u[2],a.axis[0]*u[1]-a.axis[1]*u[0]};
        for(int i=0;i<8;++i){
            V point{},rim{};
            float t=i*.7853981634f;
            for(int j=0;j<3;++j){
                point[j]=a.p[j]+(a.end[j]-a.p[j])*(i+1)*.125f;
                rim[j]=a.end[j]+a.width*(std::cos(t)*u[j]+std::sin(t)*v[j]);
            }
            draw(point.data(),2,false);draw(rim.data(),3,false);
        }
    }
    re.SetColor(blue);
    for(const auto& g:active.groups)if(g.verified && g.family==Sun)draw(g.direction.data(),10,true);
    re.SetColor(nullptr);
}
}
