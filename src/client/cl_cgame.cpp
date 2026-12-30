#include "../game/dw_ula08a1.h"
/*
===========================================================================

Return to Castle Wolfenstein single player GPL Source Code
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company. 

This file is part of the Return to Castle Wolfenstein single player GPL Source Code (RTCW SP Source Code).  

RTCW SP Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

RTCW SP Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with RTCW SP Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the RTCW SP Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the RTCW SP Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

// cl_cgame.c  -- client system interaction with client game

#include <chrono>
#include "dw_ula02.h"
#include "dw_ula05.h"
#include "../game/dw_ula02d.h"
#include "../game/dw_ula03.h"
#include "../game/dw_ula04.h"
#include "client.h"
#include "../game/botlib.h"
#include "../game/dw_p02_static_light.h"
#include "../game/dw_p03d_offscreen_brush.h"

static dllhandle_t vmHandle = NULL;
idClientGameVM* cgvm = NULL;

extern botlib_export_t *botlib_export;

extern qboolean loadCamera( int camNum, const char *name );
extern void startCamera( int camNum, int time );
extern qboolean getCameraInfo(int camNum, int time, float* origin, float* angles, float* fov);

// RF, this is only used when running a local server
extern void SV_SendMoveSpeedsToGame( int entnum, char *text );
extern qboolean SV_GetModelInfo( int clientNum, char *modelName, animModelInfo_t **modelInfo );
extern int SV_DWCollectStationaryLights(DW_StaticLight::Record* out,int capacity,int clientNum,DW_Events::Batch* events);
extern void SV_DWCollectOffscreenBrushes(DW_P03D::Batch* out,const bool* present,int clientNum,const float* eye);
extern void R_P03DStageBrushes(const DW_P03D::Batch& batch);
extern int SV_P03D21Hidden(int,int,int,int);
extern void SV_P03D2Read(DW_P03D2::Batch&,const bool*,const bool*,int,const float*);
extern bool R_P03D2Submit(const refEntity_t*);
extern void R_P03D2Stats(const DW_P03D2::Stats&);
static void CL_P03DStageBrushes(const refdef_t* fd)
{
    DW_P03D::Batch batch{};
    if(fd && !(fd->rdflags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL)) &&
       com_sv_running && com_sv_running->integer && cls.state==CA_ACTIVE &&
       !clc.demoplaying && clc.serverAddress.type==NA_LOOPBACK && cl.snap.valid &&
       !(cl.snap.ps.eFlags&EF_VIEWING_CAMERA) &&
       Cvar_VariableIntegerValue("g_gametype")==GT_SINGLE_PLAYER &&
       Cvar_VariableIntegerValue("r_dxr") && !Cvar_VariableIntegerValue("r_smp") &&
       Cvar_VariableIntegerValue("dw_p03BrushOwnership")==1 &&
       Cvar_VariableIntegerValue("dw_p03Identity")==2 &&
       DW_P03D::enabledMode(Cvar_VariableIntegerValue("dw_p03Offscreen")) &&
       cl.snap.numEntities>=0 && cl.snap.numEntities<=MAX_PARSE_ENTITIES){
        bool present[MAX_GENTITIES]{};
        for(int i=0;i<cl.snap.numEntities;++i){
            const int n=cl.parseEntities[(cl.snap.parseEntitiesNum+i)&(MAX_PARSE_ENTITIES-1)].number;
            if(n>=0 && n<MAX_GENTITIES)present[n]=true;
        }
        SV_DWCollectOffscreenBrushes(&batch,present,cl.snap.ps.clientNum,fd->vieworg);
    }
    R_P03DStageBrushes(batch);
}

// Frame-local read-only light reference. No persistent game entity pointers.
static_assert(DW_ULA::Capacity==MAX_GENTITIES && DW_Events::owners==MAX_GENTITIES,"SP owner range");
static DW_StaticLight::Record dwStaticLights[DW_ULA::Capacity];
static int dwStaticLightCount=0,dwLightProbeMode=0,dwStaticSuppressed=0;
static bool dwLightProbeReady=false;
extern bool QD3D12_P01Enabled();
extern void QD3D12_P01Sample(const char*,double);
extern void QD3D12_RequestFinalCapture();
static bool ULA081Enabled(){
    return QD3D12_P01Enabled() && !clc.demoplaying && clc.serverAddress.type==NA_LOOPBACK &&
           Cvar_VariableIntegerValue("dw_ulaPair")==1 && !Q_stricmp(cl.mapname,"maps/escape1.bsp");
}
static DW_Spatial::Runtime ULAProfile(){
    const bool diagnostic=QD3D12_P01Enabled();
    const bool supported=com_sv_running && com_sv_running->integer &&
        Cvar_VariableIntegerValue("g_gametype")==GT_SINGLE_PLAYER &&
        Cvar_VariableIntegerValue("r_dxr") && !Cvar_VariableIntegerValue("r_smp") &&
        !Cvar_VariableIntegerValue("dw_p04Audit");
    if(supported && ULA081Enabled() && DW_Provenance::pairState().legacy())
        return DW_Spatial::runtime(true,true,1,0,false);
    return DW_Spatial::runtime(diagnostic,supported,Cvar_VariableIntegerValue("dw_ula"),
        Cvar_VariableIntegerValue("dw_cluster"),Cvar_VariableIntegerValue("dw_hdrRecovery")==1);
}
#include "dw_ula02.inl"
#include "dw_ula03.inl"
namespace {
using UClock=std::chrono::steady_clock;
DW_ULA::Registry<MAX_GENTITIES> ulaRegistry;
DW_ULA::Frame ulaFrame;
bool ulaCollected=false,ulaActive=false;
int ulaPhase=-1;
unsigned ulaStart=0;
void ULAStop(){
    if(ulaPhase>=0){
        Cvar_Set("com_maxfps","75");
        Cvar_Set("r_swapInterval","1");
        if(Cvar_VariableIntegerValue("dw_ula")==4)Cvar_Set("dw_ula","2");
        Com_Printf("ULA01_END 75 FPS VSync ON\n");
        ulaPhase=-1;
    }
}
void ULAReset(){
    DW_Direct::batch().begin(false);
    DW_Spatial::mode()=0;DW_Spatial::recover()=false;
    DW_Spatial::snapshot().count=0;
    DW_ALDR::clearWorld();
    ULAStop();
    ulaRegistry.reset();
    ulaCollected=ulaActive=false;
}
const DW_ULA::Frame* ULAScene(const refdef_t* fd){
    if(!ulaCollected || !fd || (fd->rdflags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL)))return nullptr;
    ulaCollected=false;
    DW_Direct::batch().frame=nullptr;
    const auto resolved=ULAProfile();
    int mode=resolved.registry;
    if(mode && ULA081Enabled()){
        auto& state=DW_Provenance::pairState();
        if(state.phase<5 && (state.legacy() || (mode==2 && resolved.cluster==1 && resolved.hdr))){
            DW_Provenance::Pose pose{};
            pose.width=fd->width;pose.height=fd->height;
            for(int i=0;i<3;++i){
                pose.v[i]=fd->vieworg[i];
                for(int j=0;j<3;++j)pose.v[3+i*3+j]=fd->viewaxis[i][j];
            }
            pose.v[12]=fd->fov_x;pose.v[13]=fd->fov_y;
            const unsigned leg=state.next(pose);
            if(leg){
                Com_Printf("ULA081_PAIR leg=%u attempt=%u profile=%d xyz=%.3f,%.3f,%.3f time=%d\n",
                    leg,state.attempts,mode,pose.v[0],pose.v[1],pose.v[2],fd->time);
                QD3D12_RequestFinalCapture();
            }
        }
        QD3D12_P01Sample("ula081_pair_phase",state.phase);
    }
    if(mode!=4)ULAStop();
    if(!mode)return nullptr;
    const unsigned now=unsigned(Sys_Milliseconds());
    if(mode==4){
        if(ulaPhase<0)ulaStart=now;
        const unsigned phase=(now-ulaStart)/6000u;
        if(phase>=8){ULAStop();mode=2;}
        else{
            if(int(phase)!=ulaPhase){
                ulaPhase=int(phase);
                Cvar_Set("com_maxfps",phase>=6?"0":"75");
                Cvar_Set("r_swapInterval",phase>=6?"0":"1");
                Com_Printf("ULA01_PAIR phase=%u enabled=%u uncapped=%u\n",phase,phase&1u,unsigned(phase>=6));
            }
            mode=1+int(phase&1u);
        }
    }
    QD3D12_P01Sample("ula_phase",ulaPhase);
    QD3D12_P01Sample("ula_enabled",mode==2);
    QD3D12_P01Sample("ula_sources",dwStaticLightCount);
    QD3D12_P01Sample("ula02c_dense_fallback",DW_ULA::legacyRoute(dwStaticLightCount));
    QD3D12_P01Sample("ula02c_adapter_count",dwLightProbeReady?dwStaticLightCount:0);
    QD3D12_P01Sample("ula02c_suppressed",dwStaticSuppressed);
    QD3D12_P01Sample("ula02c_gpu_requested",Cvar_VariableIntegerValue("r_dxrMaxLights"));
    QD3D12_P01Sample("ula_overflow",dwStaticLightCount<0);
    if(mode!=2){
        if(ulaActive)ulaRegistry.reset();
        ulaActive=false;
        return nullptr;
    }
    auto start=UClock::now();
    ulaActive=true;
    const bool ok=ulaRegistry.publish(dwStaticLights,dwStaticLightCount,cl.serverId,fd->time,ulaFrame);
    const auto& snap=ulaFrame;
    const bool parity=ok && snap.matches(dwStaticLights,dwStaticLightCount);
    auto receivers=parity && QD3D12_P01Enabled()?snap.select(DW_ULA::Pass::Direct,fd->vieworg):DW_ULA::Selection{};
    const auto elapsed=std::chrono::duration<double,std::milli>(UClock::now()-start).count();
    QD3D12_P01Sample("ula_cpu_ms",elapsed);
    QD3D12_P01Sample("ula_rejected",!ok);
    QD3D12_P01Sample("ula_mismatch",ok && !parity);
    if(!parity){ulaRegistry.reset();return nullptr;}
    QD3D12_P01Sample("ula_eye_candidates",receivers.count);
    QD3D12_P01Sample("ula_registered",snap.count);
    QD3D12_P01Sample("ula_born",snap.born);
    QD3D12_P01Sample("ula_changed",snap.changed);
    QD3D12_P01Sample("ula_retired",snap.retired);
    QD3D12_P01Sample("ula_epoch",double(snap.epoch));
    QD3D12_P01Sample("ula_serial",double(snap.serial));
    if(QD3D12_P01Enabled() && snap.count && (snap.born || snap.serial%300==0)){
        const auto& l=snap.lights[0];const auto& s=l.state;
        Com_Printf("ULA01_ROUTE map=%s count=%d epoch=%llu owner=%d gen=%llu xyz=%.2f,%.2f,%.2f radius=%.2f physical=%llu transform=%llu parity=1\n",
            cl.mapname,snap.count,snap.epoch,s.entity,l.id.generation,s.origin[0],s.origin[1],s.origin[2],s.radius,l.physical,l.transform);
    }
    auto importStart=UClock::now();
    DW_ALDR::consume(snap,fd);
    DW_World::update(snap,DW_ALDR::dynamicRegistry.view(),fd);
    auto& direct=DW_Direct::batch();
    if (direct.enabled && DW_Spatial::snapshot().count==unsigned(snap.count)){
        direct.publish(snap,DW_ALDR::fixtureSurface,DW_ALDR::active.solarAxis,&DW_ALDR::active.solar,&DW_ALDR::dynamicRegistry.view());
        if(direct.directed && direct.events && !DW_ALDR::active.name.empty())
            direct.impacts.collect(DW_ALDR::effects,snap,WP_GRENADE_LAUNCHER,WP_GRENADE_PINEAPPLE);
    }
    QD3D12_P01Sample("ula02b_discovery_ms",std::chrono::duration<double,std::milli>(UClock::now()-importStart).count());
    return &snap;
}
}
static void CL_DWBeginLightProbe()
{
    ulaCollected=false;
    dwStaticLightCount=0;dwStaticSuppressed=0;dwLightProbeReady=false;
    dwLightProbeMode=0;
    if(!com_sv_running || !com_sv_running->integer || cls.state!=CA_ACTIVE ||
       clc.demoplaying || clc.serverAddress.type!=NA_LOOPBACK || !cl.snap.valid ||
       Cvar_VariableIntegerValue("g_gametype")!=GT_SINGLE_PLAYER ||
       !Cvar_VariableIntegerValue("r_dxr") || Cvar_VariableIntegerValue("r_smp"))
        return;
    dwLightProbeMode=Cvar_VariableIntegerValue("dw_p02LightSource");
    if(dwLightProbeMode!=1)return;
    DW_ALDR::observing=DW_ALDR::watch;
    DW_Direct::batch().nextEvent=nullptr;
    DW_ALDR::pending.clear();
    dwStaticLightCount=SV_DWCollectStationaryLights(dwStaticLights,DW_ALDR::observing?DW_ULA::Capacity:DW_StaticLight::Capacity,cl.snap.ps.clientNum,
        DW_ALDR::observing?&DW_ALDR::pending:nullptr);
    ulaCollected=true;
    // Dense maps still submit the original CGame lights. Never suppress a
    // tagged light if the complete replacement would exceed the adapter budget.
    dwLightProbeReady=DW_StaticLight::canUse(dwStaticLightCount);
}
static bool CL_DWHasStationaryLight(int entity)
{
    if(!dwLightProbeReady)return false;
    int lo=0,hi=dwStaticLightCount;
    while(lo<hi){const int mid=lo+(hi-lo)/2;
        if(dwStaticLights[mid].entity<entity)lo=mid+1;else hi=mid;}
    return lo<dwStaticLightCount && dwStaticLights[lo].entity==entity;
}


/*
====================
CL_GetGameState
====================
*/
void CL_GetGameState( gameState_t *gs ) {
	*gs = cl.gameState;
}

/*
====================
CL_GetGlconfig
====================
*/
void CL_GetGlconfig( glconfig_t *glconfig ) {
	*glconfig = cls.glconfig;
}


/*
====================
CL_GetUserCmd
====================
*/
qboolean CL_GetUserCmd( int cmdNumber, usercmd_t *ucmd ) {
	// cmds[cmdNumber] is the last properly generated command

	// can't return anything that we haven't created yet
	if ( cmdNumber > cl.cmdNumber ) {
		Com_Error( ERR_DROP, "CL_GetUserCmd: %i >= %i", cmdNumber, cl.cmdNumber );
	}

	// the usercmd has been overwritten in the wrapping
	// buffer because it is too far out of date
	if ( cmdNumber <= cl.cmdNumber - CMD_BACKUP ) {
		return qfalse;
	}

	*ucmd = cl.cmds[ cmdNumber & CMD_MASK ];

	return qtrue;
}

int CL_GetCurrentCmdNumber( void ) {
	return cl.cmdNumber;
}


/*
====================
CL_GetParseEntityState
====================
*/
qboolean    CL_GetParseEntityState( int parseEntityNumber, entityState_t *state ) {
	// can't return anything that hasn't been parsed yet
	if ( parseEntityNumber >= cl.parseEntitiesNum ) {
		Com_Error( ERR_DROP, "CL_GetParseEntityState: %i >= %i",
				   parseEntityNumber, cl.parseEntitiesNum );
	}

	// can't return anything that has been overwritten in the circular buffer
	if ( parseEntityNumber <= cl.parseEntitiesNum - MAX_PARSE_ENTITIES ) {
		return qfalse;
	}

	*state = cl.parseEntities[ parseEntityNumber & ( MAX_PARSE_ENTITIES - 1 ) ];
	return qtrue;
}

/*
====================
CL_GetCurrentSnapshotNumber
====================
*/
void    CL_GetCurrentSnapshotNumber( int *snapshotNumber, int *serverTime ) {
	*snapshotNumber = cl.snap.messageNum;
	*serverTime = cl.snap.serverTime;
}

/*
====================
CL_GetSnapshot
====================
*/
qboolean    CL_GetSnapshot( int snapshotNumber, snapshot_t *snapshot ) {
	clSnapshot_t    *clSnap;
	int i, count;

	if ( snapshotNumber > cl.snap.messageNum ) {
		Com_Error( ERR_DROP, "CL_GetSnapshot: snapshotNumber > cl.snapshot.messageNum" );
	}

	// if the frame has fallen out of the circular buffer, we can't return it
	if ( cl.snap.messageNum - snapshotNumber >= PACKET_BACKUP ) {
		return qfalse;
	}

	// if the frame is not valid, we can't return it
	clSnap = &cl.snapshots[snapshotNumber & PACKET_MASK];
	if ( !clSnap->valid ) {
		return qfalse;
	}

	// if the entities in the frame have fallen out of their
	// circular buffer, we can't return it
	if ( cl.parseEntitiesNum - clSnap->parseEntitiesNum >= MAX_PARSE_ENTITIES ) {
		return qfalse;
	}

	// write the snapshot
	snapshot->snapFlags = clSnap->snapFlags;
	snapshot->serverCommandSequence = clSnap->serverCommandNum;
	snapshot->ping = clSnap->ping;
	snapshot->serverTime = clSnap->serverTime;
	memcpy( snapshot->areamask, clSnap->areamask, sizeof( snapshot->areamask ) );
	snapshot->ps = clSnap->ps;
	count = clSnap->numEntities;
	if ( count > MAX_ENTITIES_IN_SNAPSHOT ) {
		Com_DPrintf( "CL_GetSnapshot: truncated %i entities to %i\n", count, MAX_ENTITIES_IN_SNAPSHOT );
		count = MAX_ENTITIES_IN_SNAPSHOT;
	}
	snapshot->numEntities = count;
	for ( i = 0 ; i < count ; i++ ) {
		snapshot->entities[i] =
			cl.parseEntities[ ( clSnap->parseEntitiesNum + i ) & ( MAX_PARSE_ENTITIES - 1 ) ];
	}

	// FIXME: configstring changes and server commands!!!

	return qtrue;
}

/*
==============
CL_SetUserCmdValue
==============
*/
void CL_SetUserCmdValue( int userCmdValue, int holdableValue, float sensitivityScale, int cld ) {
	cl.cgameUserCmdValue        = userCmdValue;
	cl.cgameUserHoldableValue   = holdableValue;
	cl.cgameSensitivity         = sensitivityScale;
	cl.cgameCld                 = cld;
}

/*
==============
CL_AddCgameCommand
==============
*/
void CL_AddCgameCommand( const char *cmdName ) {
	Cmd_AddCommand( cmdName, NULL );
}

/*
==============
CL_CgameError
==============
*/
void CL_CgameError( const char *string ) {
	Com_Error( ERR_DROP, "%s", string );
}


/*
=====================
CL_ConfigstringModified
=====================
*/
void CL_ConfigstringModified( void ) {
	char        *old, *s;
	int i, index;
	char        *dup;
	gameState_t oldGs;
	int len;

	index = atoi( Cmd_Argv( 1 ) );
	if ( index < 0 || index >= MAX_CONFIGSTRINGS ) {
		Com_Error( ERR_DROP, "configstring > MAX_CONFIGSTRINGS" );
	}
//	s = Cmd_Argv(2);
	// get everything after "cs <num>"
	s = Cmd_ArgsFrom( 2 );

	old = cl.gameState.stringData + cl.gameState.stringOffsets[ index ];
	if ( !strcmp( old, s ) ) {
		return;     // unchanged
	}

	// build the new gameState_t
	oldGs = cl.gameState;

	memset( &cl.gameState, 0, sizeof( cl.gameState ) );

	// leave the first 0 for uninitialized strings
	cl.gameState.dataCount = 1;

	for ( i = 0 ; i < MAX_CONFIGSTRINGS ; i++ ) {
		if ( i == index ) {
			dup = s;
		} else {
			dup = oldGs.stringData + oldGs.stringOffsets[ i ];
		}
		if ( !dup[0] ) {
			continue;       // leave with the default empty string
		}

		len = strlen( dup );

		if ( len + 1 + cl.gameState.dataCount > MAX_GAMESTATE_CHARS ) {
			Com_Error( ERR_DROP, "MAX_GAMESTATE_CHARS exceeded" );
		}

		// append it to the gameState string buffer
		cl.gameState.stringOffsets[ i ] = cl.gameState.dataCount;
		memcpy( cl.gameState.stringData + cl.gameState.dataCount, dup, len + 1 );
		cl.gameState.dataCount += len + 1;
	}

	if ( index == CS_SYSTEMINFO ) {
		// parse serverId and other cvars
		CL_SystemInfoChanged();
	}

}


/*
===================
CL_GetServerCommand

Set up argc/argv for the given command
===================
*/
qboolean CL_GetServerCommand( int serverCommandNumber ) {
	char    *s;
	char    *cmd;
	static char bigConfigString[BIG_INFO_STRING];

	// if we have irretrievably lost a reliable command, drop the connection
	if ( serverCommandNumber <= clc.serverCommandSequence - MAX_RELIABLE_COMMANDS ) {
		// when a demo record was started after the client got a whole bunch of
		// reliable commands then the client never got those first reliable commands
		if ( clc.demoplaying ) {
			return qfalse;
		}
		Com_Error( ERR_DROP, "CL_GetServerCommand: a reliable command was cycled out" );
		return qfalse;
	}

	if ( serverCommandNumber > clc.serverCommandSequence ) {
		Com_Error( ERR_DROP, "CL_GetServerCommand: requested a command not received" );
		return qfalse;
	}

	s = clc.serverCommands[ serverCommandNumber & ( MAX_RELIABLE_COMMANDS - 1 ) ];
	clc.lastExecutedServerCommand = serverCommandNumber;

	Com_DPrintf( "serverCommand: %i : %s\n", serverCommandNumber, s );

rescan:
	Cmd_TokenizeString( s );
	cmd = Cmd_Argv( 0 );

	if ( !strcmp( cmd, "disconnect" ) ) {
		Com_Error( ERR_SERVERDISCONNECT,"Server disconnected\n" );
	}

	if ( !strcmp( cmd, "bcs0" ) ) {
		Com_sprintf( bigConfigString, BIG_INFO_STRING, "cs %s \"%s", Cmd_Argv( 1 ), Cmd_Argv( 2 ) );
		return qfalse;
	}

	if ( !strcmp( cmd, "bcs1" ) ) {
		s = Cmd_Argv( 2 );
		if ( strlen( bigConfigString ) + strlen( s ) >= BIG_INFO_STRING ) {
			Com_Error( ERR_DROP, "bcs exceeded BIG_INFO_STRING" );
		}
		strcat( bigConfigString, s );
		return qfalse;
	}

	if ( !strcmp( cmd, "bcs2" ) ) {
		s = Cmd_Argv( 2 );
		if ( strlen( bigConfigString ) + strlen( s ) + 1 >= BIG_INFO_STRING ) {
			Com_Error( ERR_DROP, "bcs exceeded BIG_INFO_STRING" );
		}
		strcat( bigConfigString, s );
		strcat( bigConfigString, "\"" );
		s = bigConfigString;
		goto rescan;
	}

	if ( !strcmp( cmd, "cs" ) ) {
		CL_ConfigstringModified();
		// reparse the string, because CL_ConfigstringModified may have done another Cmd_TokenizeString()
		Cmd_TokenizeString( s );
		return qtrue;
	}

	if ( !strcmp( cmd, "map_restart" ) ) {
		// clear notify lines and outgoing commands before passing
		// the restart to the cgame
		Con_ClearNotify();
		memset( cl.cmds, 0, sizeof( cl.cmds ) );
		return qtrue;
	}

	if ( !strcmp( cmd, "popup" ) ) { // direct server to client popup request, bypassing cgame
//		trap_UI_Popup(Cmd_Argv(1));
//		if ( cls.state == CA_ACTIVE && !clc.demoplaying ) {
//			VM_Call( uivm, UI_SET_ACTIVE_MENU, UIMENU_CLIPBOARD);
//			Menus_OpenByName(Cmd_Argv(1));
//		}
		return qfalse;
	}


	// the clientLevelShot command is used during development
	// to generate 128*128 screenshots from the intermission
	// point of levels for the menu system to use
	// we pass it along to the cgame to make apropriate adjustments,
	// but we also clear the console and notify lines here
	if ( !strcmp( cmd, "clientLevelShot" ) ) {
		// don't do it if we aren't running the server locally,
		// otherwise malicious remote servers could overwrite
		// the existing thumbnails
		if ( !com_sv_running->integer ) {
			return qfalse;
		}
		// close the console
		Con_Close();
		// take a special screenshot next frame
		Cbuf_AddText( "wait ; wait ; wait ; wait ; screenshot levelshot\n" );
		return qtrue;
	}

	// we may want to put a "connect to other server" command here

	// cgame can now act on the command
	return qtrue;
}


/*
====================
CL_CM_LoadMap

Just adds default parameters that cgame doesn't need to know about
====================
*/
void CL_CM_LoadMap( const char *mapname ) {
    ULAReset();
	int checksum;

	CM_LoadMap( mapname, qtrue, &checksum );
}

/*
====================
CL_ShutdonwCGame

====================
*/
void CL_ShutdownCGame( void ) {
    ULAReset();
	cls.keyCatchers &= ~KEYCATCH_CGAME;
	cls.cgameStarted = qfalse;

	if ( !cgvm ) {
		return;
	}

	cgvm->Shutdown();
	Sys_UnloadDll((void *)vmHandle);
	vmHandle = NULL;
	cgvm = NULL;
}
class idCGSystemCallsLocal : public idCGSystemCalls
{
public:
	virtual ~idCGSystemCallsLocal() override = default;

	virtual void Print(const char* fmt) override
	{
		::Com_Printf("%s", fmt);
	}

	virtual void Error(const char* fmt) override
	{
		::Com_Error(ERR_DROP, "%s", fmt);
	}

	virtual int Milliseconds(void) override
	{
		return ::Sys_Milliseconds();
	}

	virtual void RenderRaytracing(void) override
	{
		re.RenderRaytracing();
	}

	virtual void Cvar_Register(vmCvar_t* vmCvar, const char* varName, const char* defaultValue, int flags) override
	{
		::Cvar_Register(vmCvar, varName, defaultValue, flags);
	}

	virtual void Cvar_Update(vmCvar_t* vmCvar) override
	{
		::Cvar_Update(vmCvar);
	}

	virtual void Cvar_Set(const char* var_name, const char* value) override
	{
		::Cvar_Set(var_name, value);
	}

	virtual void Cvar_VariableStringBuffer(const char* var_name, char* buffer, int bufsize) override
	{
		::Cvar_VariableStringBuffer(var_name, buffer, bufsize);
	}

	virtual int Argc(void) override
	{
		return ::Cmd_Argc();
	}

	virtual void Argv(int n, char* buffer, int bufferLength) override
	{
		::Cmd_ArgvBuffer(n, buffer, bufferLength);
	}

	virtual void Args(char* buffer, int bufferLength) override
	{
		::Cmd_ArgsBuffer(buffer, bufferLength);
	}

	virtual int FS_FOpenFile(const char* qpath, fileHandle_t* f, fsMode_t mode) override
	{
		return ::FS_FOpenFileByMode(qpath, f, mode);
	}

	virtual void FS_Read(void* buffer, int len, fileHandle_t f) override
	{
		::FS_Read(buffer, len, f);
	}

	virtual void FS_Write(const void* buffer, int len, fileHandle_t f) override
	{
		::FS_Write(buffer, len, f);
	}

	virtual void FS_FCloseFile(fileHandle_t f) override
	{
		::FS_FCloseFile(f);
	}

	virtual void SendConsoleCommand(const char* text) override
	{
		::Cbuf_AddText(text);
	}

	virtual void AddCommand(const char* cmdName) override
	{
		::CL_AddCgameCommand(cmdName);
	}

	virtual void SendClientCommand(const char* s) override
	{
		::CL_AddReliableCommand(s);
	}

	virtual void UpdateScreen(void) override
	{
		::SCR_UpdateScreen();
	}

	virtual void CM_LoadMap(const char* mapname) override
	{
		::CL_CM_LoadMap(mapname);
	}

	virtual int CM_NumInlineModels(void) override
	{
		return ::CM_NumInlineModels();
	}

	virtual clipHandle_t CM_InlineModel(int index) override
	{
		return ::CM_InlineModel(index);
	}

	virtual clipHandle_t CM_TempBoxModel(const vec3_t mins, const vec3_t maxs) override
	{
		return ::CM_TempBoxModel(mins, maxs, qfalse);
	}

	virtual clipHandle_t CM_TempCapsuleModel(const vec3_t mins, const vec3_t maxs) override
	{
		return ::CM_TempBoxModel(mins, maxs, qtrue);
	}

	virtual int CM_PointContents(const vec3_t p, clipHandle_t model) override
	{
		return ::CM_PointContents(p, model);
	}

	virtual int CM_TransformedPointContents(const vec3_t p, clipHandle_t model, const vec3_t origin, const vec3_t angles) override
	{
		return ::CM_TransformedPointContents(p, model, origin, angles);
	}

	virtual void CM_BoxTrace(
		trace_t* results,
		const vec3_t start,
		const vec3_t end,
		const vec3_t mins,
		const vec3_t maxs,
		clipHandle_t model,
		int brushmask) override
	{
		::CM_BoxTrace(results, start, end, mins, maxs, model, brushmask, qfalse);
	}

	virtual void CM_TransformedBoxTrace(
		trace_t* results,
		const vec3_t start,
		const vec3_t end,
		const vec3_t mins,
		const vec3_t maxs,
		clipHandle_t model,
		int brushmask,
		const vec3_t origin,
		const vec3_t angles) override
	{
		::CM_TransformedBoxTrace(results, start, end, mins, maxs, model, brushmask, origin, angles, qfalse);
	}

	virtual void CM_CapsuleTrace(
		trace_t* results,
		const vec3_t start,
		const vec3_t end,
		const vec3_t mins,
		const vec3_t maxs,
		clipHandle_t model,
		int brushmask) override
	{
		::CM_BoxTrace(results, start, end, mins, maxs, model, brushmask, qtrue);
	}

	virtual void CM_TransformedCapsuleTrace(
		trace_t* results,
		const vec3_t start,
		const vec3_t end,
		const vec3_t mins,
		const vec3_t maxs,
		clipHandle_t model,
		int brushmask,
		const vec3_t origin,
		const vec3_t angles) override
	{
		::CM_TransformedBoxTrace(results, start, end, mins, maxs, model, brushmask, origin, angles, qtrue);
	}

	virtual int CM_MarkFragments(
		int numPoints,
		const vec3_t* points,
		const vec3_t projection,
		int maxPoints,
		vec3_t pointBuffer,
		int maxFragments,
		markFragment_t* fragmentBuffer) override
	{
		return re.MarkFragments(numPoints, points, projection, maxPoints, pointBuffer, maxFragments, fragmentBuffer);
	}

	virtual void S_StartSound(vec3_t origin, int entityNum, int entchannel, sfxHandle_t sfx) override
	{
		::S_StartSound(origin, entityNum, entchannel, sfx);
	}

	virtual void S_StartSoundEx(vec3_t origin, int entityNum, int entchannel, sfxHandle_t sfx, int flags) override
	{
		::S_StartSoundEx(origin, entityNum, entchannel, sfx, flags);
	}

	virtual void S_StartLocalSound(sfxHandle_t sfx, int channelNum) override
	{
		::S_StartLocalSound(sfx, channelNum);
	}

	virtual void S_ClearLoopingSounds(qboolean killall) override
	{
		::S_ClearLoopingSounds();

		if (killall == 1)
		{
			::S_ClearSounds(qtrue, qfalse);
		}
		else if (killall == 2)
		{
			::S_ClearSounds(qtrue, qtrue);
		}
	}

	virtual void S_AddLoopingSound(int entityNum, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx, int volume) override
	{
		::S_AddLoopingSound(entityNum, origin, velocity, sfx, volume, 0);
	}

	virtual void S_AddRangedLoopingSound(int entityNum, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx, int range) override
	{
		::S_AddLoopingSound(entityNum, origin, velocity, sfx, range, 0);
	}

	virtual void S_AddRealLoopingSound(int entityNum, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx) override
	{
		::S_AddLoopingSound(entityNum, origin, velocity, sfx, 0, 0);
	}

	virtual void S_StopLoopingSound(int entityNum) override
	{
		(void)entityNum;
	}

	virtual void S_StopStreamingSound(int entityNum) override
	{
		::S_StopEntStreamingSound(entityNum);
	}

	virtual void S_UpdateEntityPosition(int entityNum, const vec3_t origin) override
	{
		::S_UpdateEntityPosition(entityNum, origin);
	}

	virtual int S_GetVoiceAmplitude(int entityNum) override
	{
		return ::S_GetVoiceAmplitude(entityNum);
	}

	virtual void S_Respatialize(int entityNum, const vec3_t origin, vec3_t axis[3], int inwater) override
	{
		::S_Respatialize(entityNum, origin, axis, inwater);
	}

	virtual sfxHandle_t S_RegisterSound(const char* sample) override
	{
		return ::S_RegisterSound(sample, qfalse);
	}

	virtual void S_StartBackgroundTrack(const char* intro, const char* loop, int fadeupTime) override
	{
		::S_StartBackgroundTrack(intro, loop, fadeupTime);
	}

	virtual void S_FadeBackgroundTrack(float targetvol, int time, int num) override
	{
		::S_FadeStreamingSound(targetvol, time, num);
	}

	virtual void S_FadeAllSound(float targetvol, int time) override
	{
		::S_FadeAllSounds(targetvol, time);
	}

	virtual void S_StartStreamingSound(const char* intro, const char* loop, int entnum, int channel, int attenuation) override
	{
		::S_StartStreamingSound(intro, loop, entnum, channel, attenuation);
	}

	virtual void S_StopBackgroundTrack(void) override
	{
		::S_StopBackgroundTrack();
	}

	virtual void R_LoadWorldMap(const char* mapname) override
	{
		re.LoadWorld(mapname);
        DW_ALDR::load(mapname);
	}

	virtual qhandle_t R_RegisterModel(const char* name) override
	{
		return re.RegisterModel(name);
	}

	virtual qboolean R_GetSkinModel(qhandle_t skinid, const char* type, char* name) override
	{
		return re.GetSkinModel(skinid, type, name);
	}

	virtual qhandle_t R_GetShaderFromModel(qhandle_t modelid, int surfnum, int withlightmap) override
	{
		return re.GetShaderFromModel(modelid, surfnum, withlightmap);
	}

	virtual qhandle_t R_RegisterSkin(const char* name) override
	{
		return re.RegisterSkin(name);
	}

	virtual qhandle_t R_RegisterShader(const char* name) override
	{
		return re.RegisterShader(name);
	}

	virtual qhandle_t R_RegisterShaderNoMip(const char* name) override
	{
		return re.RegisterShaderNoMip(name);
	}

	virtual void R_RegisterFont(const char* fontName, int pointSize, fontInfo_t* font) override
	{
		re.RegisterFont(fontName, pointSize, font);
	}

	virtual void R_ClearScene(void) override
	{
		re.ClearScene();
		CL_DWBeginLightProbe();
	}

	virtual void R_AddRefEntityToScene(const refEntity_t* ent) override
	{
		re.AddRefEntityToScene(ent);
	}

	virtual void R_AddPolyToScene(qhandle_t hShader, int numVerts, const polyVert_t* verts) override
	{
		re.AddPolyToScene(hShader, numVerts, verts);
	}

	virtual void R_AddPolysToScene(qhandle_t hShader, int numVerts, const polyVert_t* verts, int numPolys) override
	{
		re.AddPolysToScene(hShader, numVerts, verts, numPolys);
	}

	virtual void RB_ZombieFXAddNewHit(int entityNum, const vec3_t hitPos, const vec3_t hitDir) override
	{
		re.ZombieFXAddNewHit(entityNum, hitPos, hitDir);
	}

	virtual void R_AddLightToScene(const vec3_t org, float intensity, float r, float g, float b, int overdraw) override
	{
		// Mode 3 is the explicit camera-fill-only control, not a production fix.
        auto& direct=DW_Direct::batch();
        if(!ulaCollected || dwLightProbeMode==3 || DW_StaticLight::tagged(overdraw))direct.nextEvent=nullptr;
		if(dwLightProbeMode==3)return;
		if(DW_StaticLight::electric(overdraw)){
            direct.nextEvent=nullptr;
            const bool enabled=ulaCollected && direct.runtimeHard;
            if(!enabled && (overdraw&0xffff0000u)==DW_StaticLight::ArcProxy)return;
            DW_Direct::Submission tag(enabled ? DW_Direct::ArcBase+DW_StaticLight::id(overdraw) : -1);
            re.AddLightToScene(org,intensity,r,g,b,0);
            return;
        }
        if(DW_StaticLight::styled(overdraw) || DW_StaticLight::mobile(overdraw)){
            direct.nextEvent=nullptr;
            const int owner=DW_StaticLight::id(overdraw);
            const int base=DW_StaticLight::mobile(overdraw)?DW_Direct::MovingBase:DW_Direct::StyleBase;
            DW_Direct::Submission tag(ulaCollected && direct.directed ? base+owner : -1);
            re.AddLightToScene(org,intensity,r,g,b,0);
            return;
        }
        if(DW_StaticLight::tagged(overdraw)){
			if(CL_DWHasStationaryLight(DW_StaticLight::id(overdraw))){
				++dwStaticSuppressed;
				return;
			}
            if (DW_Direct::batch().enabled && ulaCollected) {
                DW_Direct::Submission tag(DW_StaticLight::id(overdraw));
                re.AddLightToScene(org, intensity, r, g, b, 0);
                return;
            }
			overdraw=0; // preserve exact original submission when feature is OFF
		}
		re.AddLightToScene(org, intensity, r, g, b, overdraw);
        direct.nextEvent=nullptr; // renderer can reject without calling accepted()
	}

	virtual void R_AddCoronaToScene(const vec3_t org, float r, float g, float b, float scale, int id, int flags) override
	{
		re.AddCoronaToScene(org, r, g, b, scale, id, flags);
	}

	virtual void R_SetFog(int fogvar, int var1, int var2, float r, float g, float b, float density) override
	{
		re.SetFog(fogvar, var1, var2, r, g, b, density);
	}

	bool P03D2Read(const refdef_t* fd,DW_P03D2::Batch* out) override {
        if(!out || !fd || !Cvar_VariableIntegerValue("dw_p03Actors") ||
           (fd->rdflags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL)) ||
           !com_sv_running || !com_sv_running->integer || cls.state!=CA_ACTIVE ||
           clc.demoplaying || clc.serverAddress.type!=NA_LOOPBACK || !cl.snap.valid ||
           (cl.snap.ps.eFlags&EF_VIEWING_CAMERA) || Cvar_VariableIntegerValue("g_gametype")!=GT_SINGLE_PLAYER ||
           !Cvar_VariableIntegerValue("r_dxr") || Cvar_VariableIntegerValue("r_smp") ||
           Cvar_VariableIntegerValue("dw_p03Animated")!=3 || Cvar_VariableIntegerValue("dw_p03Identity")!=2 ||
           Cvar_VariableIntegerValue("dw_p03Offscreen")!=2 || Cvar_VariableIntegerValue("dw_p03BrushOwnership")!=1 ||
           cl.snap.numEntities<0 || cl.snap.numEntities>MAX_PARSE_ENTITIES)return false;
        bool present[MAX_GENTITIES]{},hidden[MAX_GENTITIES]{};
        const int mode=Cvar_VariableIntegerValue("dw_p03Actors");
        out->complete=mode==4;
        out->persistent=mode==3 || out->complete;
        out->adaptive=mode==2 || out->persistent;
        for(int i=0;i<cl.snap.numEntities;++i){
            const auto& state=cl.parseEntities[(cl.snap.parseEntitiesNum+i)&(MAX_PARSE_ENTITIES-1)];
            const int n=state.number;
            if(n<0 || n>=MAX_GENTITIES)continue;
            present[n]=true;
            if(!out->adaptive || state.eType!=ET_PLAYER || !(state.eFlags&EF_NODRAW))continue;
            const int proof=SV_P03D21Hidden(cl.snap.messageNum,cl.snap.serverTime,cl.snap.ps.clientNum,n);
            hidden[n]=DW_P03D2::allowHidden(proof==DW_P03D2::fresh || (out->persistent && proof==DW_P03D2::carried) ||
                (out->complete && proof==DW_P03D2::returning),
                true,state.clientNum==n,true,(state.eFlags&(EF_DEAD|EF_TAGCONNECT)) || (state.powerups&(1<<PW_INVIS)));
            if(hidden[n]){
                ++out->marked;
                if(proof==DW_P03D2::carried)++out->carried;
                if(proof==DW_P03D2::returning)++out->returning;
            }else ++out->unproven;
        }
        SV_P03D2Read(*out,present,hidden,cl.snap.ps.clientNum,fd->vieworg);
        return true;
    }
    bool P03D2Submit(const refEntity_t* part) override {return R_P03D2Submit(part);}
    void P03D2Stats(const DW_P03D2::Stats& stats) override {R_P03D2Stats(stats);}

    void ULA02Impact(int weapon,int start,int duration,const float* origin,float radius,const float* rgb,bool spawned) override {
        if(DW_ALDR::watch){
            ++DW_ALDR::impacts;
            if(weapon==WP_PANZERFAUST)++DW_ALDR::panzerHits;
            DW_ALDR::effects.add(weapon,start,duration,origin,radius,rgb,spawned);
            if(!spawned)++DW_ALDR::noLocalLight;
        }
    }
    void ULA02Rocket(int owner,int birth,const float* origin,float radius,const float* rgb) override {
        if(!DW_ALDR::watch)return;
        ++DW_ALDR::submitted;
        auto& observed=DW_ALDR::presentation.observed;
        const int before=observed.count;
        observed.add(DW_Events::Projectile,owner,birth,0,origin,radius,rgb);
        if(ulaCollected && observed.count>before)DW_Direct::batch().arm(observed.data[before]);
    }
    void ULA02Emission(DW_Events::Kind kind,int owner,int birth,int until,const float* origin,float radius,const float* rgb) override {
        auto& direct=DW_Direct::batch();
        direct.nextEvent=nullptr;
        if(ulaCollected && DW_ALDR::observing){
            auto& input=DW_ALDR::pending;
            const int before=input.count;
            input.add(kind,owner,birth,until,origin,radius,rgb);
            if(input.count>before)direct.arm(input.data[before]);
        }
    }
    virtual void R_RenderScene(const refdef_t* fd) override
	{
		const auto* ula=ULAScene(fd);
		if(dwLightProbeReady && fd && !(fd->rdflags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL))){
			// Authoritative stationary reference; moving/transient sources use
			// their original route. No PVS or snapshot capacity changes.
			for(int i=0;i<dwStaticLightCount;++i){
				const auto& light=ula ? ula->lights[i].state : dwStaticLights[i];
                DW_Direct::Submission tag(ula ? light.entity : -1);
				re.AddLightToScene(light.origin,light.radius,light.color[0],light.color[1],light.color[2],0);
			}
			static int lastLog=-1000;
			const int now=Sys_Milliseconds();
			if(QD3D12_P01Enabled() && Cvar_VariableIntegerValue("logfile") && now-lastLog>=1000){
				lastLog=now;
				Com_Printf("P02B7J3_STATIC count=%d replaced=%d mode=%d\n",dwStaticLightCount,dwStaticSuppressed,dwLightProbeMode);
			}
			dwLightProbeReady=false;
		}
        CL_P03DStageBrushes(fd);
		re.RenderScene(fd);
        if(ula && QD3D12_P01Enabled())DW_ALDR::overlay(*ula,fd);
	}

	virtual void R_SetColor(const float* rgba) override
	{
		re.SetColor(rgba);
	}

	virtual void R_DrawStretchPic(float x, float y, float w, float h, float s1, float t1, float s2, float t2, qhandle_t hShader) override
	{
		re.DrawStretchPic(x, y, w, h, s1, t1, s2, t2, hShader);
	}

	virtual void R_DrawStretchPicGradient(float x, float y, float w, float h, float s1, float t1, float s2, float t2, qhandle_t hShader, const float* gradientColor, int gradientType) override
	{
		re.DrawStretchPicGradient(x, y, w, h, s1, t1, s2, t2, hShader, gradientColor, gradientType);
	}

	virtual void R_ModelBounds(clipHandle_t model, vec3_t mins, vec3_t maxs) override
	{
		re.ModelBounds(model, mins, maxs);
	}

	virtual int R_LerpTag(orientation_t* tag, const refEntity_t* refent, const char* tagName, int startIndex) override
	{
		return re.LerpTag(tag, refent, tagName, startIndex);
	}

	virtual void R_RemapShader(const char* oldShader, const char* newShader, const char* timeOffset) override
	{
		re.RemapShader(oldShader, newShader, timeOffset);
	}

	virtual void GetGlconfig(glconfig_t* glconfig) override
	{
		::CL_GetGlconfig(glconfig);
	}

	virtual void GetGameState(gameState_t* gamestate) override
	{
		::CL_GetGameState(gamestate);
	}

	virtual void GetCurrentSnapshotNumber(int* snapshotNumber, int* serverTime) override
	{
		::CL_GetCurrentSnapshotNumber(snapshotNumber, serverTime);
	}

	virtual qboolean GetSnapshot(int snapshotNumber, snapshot_t* snapshot) override
	{
		return ::CL_GetSnapshot(snapshotNumber, snapshot);
	}

	virtual qboolean GetServerCommand(int serverCommandNumber) override
	{
		return ::CL_GetServerCommand(serverCommandNumber);
	}

	virtual int GetCurrentCmdNumber(void) override
	{
		return ::CL_GetCurrentCmdNumber();
	}

	virtual qboolean GetUserCmd(int cmdNumber, usercmd_t* ucmd) override
	{
		return ::CL_GetUserCmd(cmdNumber, ucmd);
	}

	virtual void SetUserCmdValue(int stateValue, int holdableValue, float sensitivityScale, int cld) override
	{
		::CL_SetUserCmdValue(stateValue, holdableValue, sensitivityScale, cld);
	}

	virtual void TestPrintInt(char* string, int i) override
	{
		::Com_Printf("%s%i\n", string, i);
	}

	virtual void TestPrintFloat(char* string, float f) override
	{
		::Com_Printf("%s%f\n", string, f);
	}

	virtual int MemoryRemaining(void) override
	{
		return ::Hunk_MemoryRemaining();
	}

	virtual qboolean LoadCamera(int camNum, const char* name) override
	{
		return ::loadCamera(camNum, name);
	}

	virtual void StartCamera(int camNum, int time) override
	{
		if (camNum == 0)
		{
			cl.cameraMode = qtrue;
		}
		::startCamera(camNum, time);
	}

	virtual void StopCamera(int camNum) override
	{
		if (camNum == 0)
		{
			cl.cameraMode = qfalse;
		}
	}

	virtual qboolean GetCameraInfo(int camNum, int time, vec3_t* origin, vec3_t* angles, float* fov) override
	{
		return ::getCameraInfo(camNum, time, (float *)origin, (float*)angles, fov);
	}

	virtual qboolean Key_IsDown(int keynum) override
	{
		return ::Key_IsDown(keynum);
	}

	virtual int Key_GetCatcher(void) override
	{
		return ::Key_GetCatcher();
	}

	virtual void Key_SetCatcher(int catcher) override
	{
		::Key_SetCatcher(catcher);
	}

	virtual int Key_GetKey(const char* binding) override
	{
		return ::Key_GetKey(binding);
	}

	virtual int PC_AddGlobalDefine(char* define) override
	{
		return ::botlib_export->PC_AddGlobalDefine(define);
	}

	virtual int PC_LoadSource(const char* filename) override
	{
		return ::botlib_export->PC_LoadSourceHandle(filename);
	}

	virtual int PC_FreeSource(int handle) override
	{
		return ::botlib_export->PC_FreeSourceHandle(handle);
	}

	virtual int PC_ReadToken(int handle, pc_token_t* pc_token) override
	{
		return ::botlib_export->PC_ReadTokenHandle(handle, pc_token);
	}

	virtual int PC_SourceFileAndLine(int handle, char* filename, int* line) override
	{
		return ::botlib_export->PC_SourceFileAndLine(handle, filename, line);
	}

	virtual int RealTime(qtime_t* qtime) override
	{
		return ::Com_RealTime(qtime);
	}

	virtual void SendMoveSpeedsToGame(int entnum, char* movespeeds) override
	{
		if ( !clc.demoplaying ) {
			::SV_SendMoveSpeedsToGame(entnum, movespeeds);
		}
	}

	virtual int CIN_PlayCinematic(const char* arg0, int xpos, int ypos, int width, int height, int bits) override
	{
		return ::CIN_PlayCinematic(arg0, xpos, ypos, width, height, bits);
	}

	virtual e_status CIN_StopCinematic(int handle) override
	{
		return ::CIN_StopCinematic(handle);
	}

	virtual e_status CIN_RunCinematic(int handle) override
	{
		return ::CIN_RunCinematic(handle);
	}

	virtual void CIN_DrawCinematic(int handle) override
	{
		::CIN_DrawCinematic(handle);
	}

	virtual void CIN_SetExtents(int handle, int x, int y, int w, int h) override
	{
		::CIN_SetExtents(handle, x, y, w, h);
	}

	virtual qboolean GetEntityToken(char* buffer, int bufferSize) override
	{
		return re.GetEntityToken(buffer, bufferSize);
	}

	virtual void UI_LimboChat(const char* arg0) override
	{
		if (arg0)
		{
			::CL_AddToLimboChat(arg0);
		}
	}

	virtual void UI_ClosePopup(const char* arg0) override
	{
		(void)arg0;
		uivm->KeyEvent( K_ESCAPE, qtrue);
	}

	virtual qboolean GetModelInfo(int clientNum, char* modelName, animModelInfo_t** modelInfo) override
	{
		// Standalone demos have no game VM to supply server-owned model data.
		if ( clc.demoplaying ) {
			return qfalse;
		}
		return ::SV_GetModelInfo(clientNum, modelName, modelInfo);
	}

	virtual void UI_Popup(const char* arg0)
	{
		if (arg0 && !Q_stricmp(arg0, "briefing")) {  //----(SA) added
			uivm->SetActiveMenu(UIMENU_BRIEFING);
			return;
		}

		if (cls.state == CA_ACTIVE && !clc.demoplaying) {
			// NERVE - SMF
			if (arg0 && !Q_stricmp(arg0, "UIMENU_WM_PICKTEAM")) {
				uivm->SetActiveMenu(UIMENU_WM_PICKTEAM);
			}
			else if (arg0 && !Q_stricmp(arg0, "UIMENU_WM_PICKPLAYER")) {
				uivm->SetActiveMenu(UIMENU_WM_PICKPLAYER);
			}
			else if (arg0 && !Q_stricmp(arg0, "UIMENU_WM_QUICKMESSAGE")) {
				uivm->SetActiveMenu(UIMENU_WM_QUICKMESSAGE);
			}
			else if (arg0 && !Q_stricmp(arg0, "UIMENU_WM_LIMBO")) {
				uivm->SetActiveMenu(UIMENU_WM_LIMBO);
			}
			// -NERVE - SMF
			else if (arg0 && !Q_stricmp(arg0, "hbook1")) {   //----(SA)
				uivm->SetActiveMenu(UIMENU_BOOK1);
			}
			else if (arg0 && !Q_stricmp(arg0, "hbook2")) { //----(SA)
				uivm->SetActiveMenu(UIMENU_BOOK2);
			}
			else if (arg0 && !Q_stricmp(arg0, "hbook3")) { //----(SA)
				uivm->SetActiveMenu(UIMENU_BOOK3);
			}
			else if (arg0 && !Q_stricmp(arg0, "pregame")) { //----(SA) added
				uivm->SetActiveMenu(UIMENU_PREGAME);
			}
			else {
				uivm->SetActiveMenu(UIMENU_CLIPBOARD);
			}
		}
	}
};

/*
====================
CL_UpdateLevelHunkUsage

  This updates the "hunkusage.dat" file with the current map and it's hunk usage count

  This is used for level loading, so we can show a percentage bar dependant on the amount
  of hunk memory allocated so far

  This will be slightly inaccurate if some settings like sound quality are changed, but these
  things should only account for a small variation (hopefully)
====================
*/
void CL_UpdateLevelHunkUsage( void ) {
	int handle;
	char *memlistfile = "hunkusage.dat";
	char *buf, *outbuf;
	char *buftrav, *outbuftrav;
	char *token;
	char outstr[256];
	int len, memusage;

	memusage = Cvar_VariableIntegerValue( "com_hunkused" ) + Cvar_VariableIntegerValue( "hunk_soundadjust" );

	len = FS_FOpenFileByMode( memlistfile, &handle, FS_READ );
	if ( len >= 0 ) { // the file exists, so read it in, strip out the current entry for this map, and save it out, so we can append the new value

		buf = (char *)Z_Malloc( len + 1 );
		memset( buf, 0, len + 1 );
		outbuf = (char *)Z_Malloc( len + 1 );
		memset( outbuf, 0, len + 1 );

		FS_Read( (void *)buf, len, handle );
		FS_FCloseFile( handle );

		// now parse the file, filtering out the current map
		buftrav = buf;
		outbuftrav = outbuf;
		outbuftrav[0] = '\0';
		while ( ( token = COM_Parse( &buftrav ) ) && token[0] ) {
			if ( !Q_strcasecmp( token, cl.mapname ) ) {
				// found a match
				token = COM_Parse( &buftrav );  // read the size
				if ( token && token[0] ) {
					if ( atoi( token ) == memusage ) {  // if it is the same, abort this process
						Z_Free( buf );
						Z_Free( outbuf );
						return;
					}
				}
			} else {    // send it to the outbuf
				Q_strcat( outbuftrav, len + 1, token );
				Q_strcat( outbuftrav, len + 1, " " );
				token = COM_Parse( &buftrav );  // read the size
				if ( token && token[0] ) {
					Q_strcat( outbuftrav, len + 1, token );
					Q_strcat( outbuftrav, len + 1, "\n" );
				} else {
					Com_Error( ERR_DROP, "hunkusage.dat file is corrupt\n" );
				}
			}
		}

#ifdef __MACOS__    //DAJ MacOS file typing
		{
			extern _MSL_IMP_EXP_C long _fcreator, _ftype;
			_ftype = 'WlfB';
			_fcreator = 'WlfS';
		}
#endif
		handle = FS_FOpenFileWrite( memlistfile );
		if ( handle < 0 ) {
			Com_Error( ERR_DROP, "cannot create %s\n", memlistfile );
		}
		// input file is parsed, now output to the new file
		len = strlen( outbuf );
		if ( FS_Write( (void *)outbuf, len, handle ) != len ) {
			Com_Error( ERR_DROP, "cannot write to %s\n", memlistfile );
		}
		FS_FCloseFile( handle );

		Z_Free( buf );
		Z_Free( outbuf );
	}
	// now append the current map to the current file
	FS_FOpenFileByMode( memlistfile, &handle, FS_APPEND );
	if ( handle < 0 ) {
		Com_Error( ERR_DROP, "cannot write to hunkusage.dat, check disk full\n" );
	}
	Com_sprintf( outstr, sizeof( outstr ), "%s %i\n", cl.mapname, memusage );
	FS_Write( outstr, strlen( outstr ), handle );
	FS_FCloseFile( handle );

	// now just open it and close it, so it gets copied to the pak dir
	len = FS_FOpenFileByMode( memlistfile, &handle, FS_READ );
	if ( len >= 0 ) {
		FS_FCloseFile( handle );
	}
}

/*
====================
CL_InitCGame

Should only by called by CL_StartHunkUsers
====================
*/
void CL_InitCGame( void ) {
	const char          *info;
	const char          *mapname;
	int t1, t2;
	static idCGSystemCallsLocal cgImports;

	t1 = Sys_Milliseconds();

	// put away the console
	Con_Close();

	// find the current mapname
	info = cl.gameState.stringData + cl.gameState.stringOffsets[ CS_SERVERINFO ];
	mapname = Info_ValueForKey( info, "mapname" );
	Com_sprintf( cl.mapname, sizeof( cl.mapname ), "maps/%s.bsp", mapname );

	if(DW_Provenance::pairState().phase>0 && DW_Provenance::pairState().phase<5)
        DW_Provenance::pairState()=DW_Provenance::Pair{};
    // load the dll or bytecode
	vmHandle = (dllhandle_t)Sys_LoadDll("cgame", CGAME_IMPORT_API_VERSION, &cgImports, (void**)&cgvm);
	if ( !cgvm || !vmHandle) {
		Com_Error( ERR_DROP, "VM_Create on cgame failed" );
	}
	cls.state = CA_LOADING;

	// init for this gamestate
	// use the lastExecutedServerCommand instead of the serverCommandSequence
	// otherwise server commands sent just before a gamestate are dropped
	cgvm->Init(clc.serverMessageSequence, clc.lastExecutedServerCommand );
//	VM_Call( cgvm, CG_INIT, clc.serverMessageSequence, clc.serverCommandSequence );

	// we will send a usercmd this frame, which
	// will cause the server to send us the first snapshot
	cls.state = CA_PRIMED;

	t2 = Sys_Milliseconds();

	Com_Printf( "CL_InitCGame: %5.2f seconds\n", ( t2 - t1 ) / 1000.0 );

	// have the renderer touch all its images, so they are present
	// on the card even if the driver does deferred loading
	re.EndRegistration();

	// make sure everything is paged in
	if ( !Sys_LowPhysicalMemory() ) {
		Com_TouchMemory();
	}

	// clear anything that got printed
	Con_ClearNotify();

	// Ridah, update the memory usage file
	CL_UpdateLevelHunkUsage();
}


/*
====================
CL_GameCommand

See if the current console command is claimed by the cgame
====================
*/
qboolean CL_GameCommand( void ) {
	if ( !cgvm ) {
		return qfalse;
	}

	return cgvm->ConsoleCommand();
}



/*
=====================
CL_CGameRendering
=====================
*/
void CL_CGameRendering( stereoFrame_t stereo ) {
    // Impact events can precede R_ClearScene. Count over the entire CGame call.
    const auto profile=ULAProfile();
    DW_ALDR::watch=profile.registry==2 && !DW_ALDR::active.name.empty() &&
        !clc.demoplaying && clc.serverAddress.type==NA_LOOPBACK;
    DW_ALDR::impacts=DW_ALDR::panzerHits=DW_ALDR::noLocalLight=DW_ALDR::submitted=0;
    DW_Spatial::mode()=DW_ALDR::watch?profile.cluster:0;
    DW_Spatial::recover()=DW_ALDR::watch && profile.hdr;
    DW_Spatial::snapshot().count=0;
    // RC_RAYTRACE executes later. A HUD model can clear its own scene
    // after world submission. Keep the world tags through that clear.
    const bool directProfile=DW_ALDR::watch && profile.cluster==1 && profile.hdr;
    const bool production=directProfile && !QD3D12_P01Enabled();
    int directMode=0;
    bool hard=false;
    if(directProfile){
        // Register before CGame draws Tesla or Crypt2. Keep command-line
        // overrides and leave the mode selection to the CFG in test runs.
        static cvar_t* const lighting=Cvar_Get("dw_ula05",production?"4":"0",0);
        static cvar_t* const shadows=Cvar_Get("dw_ula06b",production?"1":"0",0);
        directMode=lighting->integer;
        hard=directMode==4 && shadows->integer==1;
    }
    DW_Direct::batch().begin(directMode>=1 && directMode<=4,directMode>=2,directMode>=3,directMode==4,hard);
    if(DW_Direct::batch().runtimeHard){
        static cvar_t* controls[]={
            Cvar_Get("dw_shadowDensity",production?"2":"1",CVAR_ARCHIVE),
            Cvar_Get("dw_shadowSunStrength","1",CVAR_ARCHIVE),
            Cvar_Get("dw_shadowLampStrength","1",CVAR_ARCHIVE),
            Cvar_Get("dw_shadowFireStrength","1",CVAR_ARCHIVE),
            Cvar_Get("dw_shadowElectricStrength","1",CVAR_ARCHIVE)
        };
        DW_Direct::batch().density={controls[0]->value,controls[1]->value,
            controls[2]->value,controls[3]->value,controls[4]->value};
    }
    if(directProfile)QD3D12_P01Sample("ula05_directed_requested",directMode==4);
    if(directProfile)QD3D12_P01Sample("ula05_fire_requested",DW_Direct::batch().fire);
    if(directProfile)QD3D12_P01Sample("ula05_lamp_requested",DW_Direct::batch().lamps);
    if(directProfile)QD3D12_P01Sample("ula05_requested",DW_Direct::batch().enabled);
    DW_ALDR::presentation.begin();
    if(!DW_ALDR::watch)DW_ALDR::effects.reset();
    cgvm->DrawActiveFrame( cl.serverTime, stereo, clc.demoplaying );
    if(DW_ALDR::watch){
        QD3D12_P01Sample("ula02c_impact",DW_ALDR::impacts);
        QD3D12_P01Sample("ula02c_panzer_hit",DW_ALDR::panzerHits);
        QD3D12_P01Sample("ula02c_no_local_light",DW_ALDR::noLocalLight);
        QD3D12_P01Sample("ula02c_rocket_submit",DW_ALDR::submitted);
        const auto& audit=DW_ALDR::presentation;
        QD3D12_P01Sample("ula02c_rocket_unpaired",DW_ALDR::submitted-audit.direct-audit.bridged);
        QD3D12_P01Sample("ula02d_exact",audit.direct);
        QD3D12_P01Sample("ula02d_bridged",audit.bridged);
        QD3D12_P01Sample("ula02d_conflict",audit.conflicts);
        QD3D12_P01Sample("ula02d_stale",audit.stale);
        DW_ALDR::watch=false;
    }
}


/*
=================
CL_AdjustTimeDelta

Adjust the clients view of server time.

We attempt to have cl.serverTime exactly equal the server's view
of time plus the timeNudge, but with variable latencies over
the internet it will often need to drift a bit to match conditions.

Our ideal time would be to have the adjusted time approach, but not pass,
the very latest snapshot.

Adjustments are only made when a new snapshot arrives with a rational
latency, which keeps the adjustment process framerate independent and
prevents massive overadjustment during times of significant packet loss
or bursted delayed packets.
=================
*/

#define RESET_TIME  500

void CL_AdjustTimeDelta( void ) {
	int resetTime;
	int newDelta;
	int deltaDelta;

	cl.newSnapshots = qfalse;

	// the delta never drifts when replaying a demo
	if ( clc.demoplaying ) {
		return;
	}

	// if the current time is WAY off, just correct to the current value
	if ( com_sv_running->integer ) {
		resetTime = 100;
	} else {
		resetTime = RESET_TIME;
	}

	newDelta = cl.snap.serverTime - cls.realtime;
	deltaDelta = abs( newDelta - cl.serverTimeDelta );

	if ( deltaDelta > RESET_TIME ) {
		cl.serverTimeDelta = newDelta;
		cl.oldServerTime = cl.snap.serverTime;  // FIXME: is this a problem for cgame?
		cl.serverTime = cl.snap.serverTime;
		if ( cl_showTimeDelta->integer ) {
			Com_Printf( "<RESET> " );
		}
	} else if ( deltaDelta > 100 ) {
		// fast adjust, cut the difference in half
		if ( cl_showTimeDelta->integer ) {
			Com_Printf( "<FAST> " );
		}
		cl.serverTimeDelta = ( cl.serverTimeDelta + newDelta ) >> 1;
	} else {
		// slow drift adjust, only move 1 or 2 msec

		// if any of the frames between this and the previous snapshot
		// had to be extrapolated, nudge our sense of time back a little
		// the granularity of +1 / -2 is too high for timescale modified frametimes
		if ( com_timescale->value == 0 || com_timescale->value == 1 ) {
			if ( cl.extrapolatedSnapshot ) {
				cl.extrapolatedSnapshot = qfalse;
				cl.serverTimeDelta -= 2;
			} else {
				// otherwise, move our sense of time forward to minimize total latency
				cl.serverTimeDelta++;
			}
		}
	}

	if ( cl_showTimeDelta->integer ) {
		Com_Printf( "%i ", cl.serverTimeDelta );
	}
}


/*
==================
CL_FirstSnapshot
==================
*/
void CL_FirstSnapshot( void ) {
	// ignore snapshots that don't have entities
	if ( cl.snap.snapFlags & SNAPFLAG_NOT_ACTIVE ) {
		return;
	}
	cls.state = CA_ACTIVE;

	// set the timedelta so we are exactly on this first frame
	cl.serverTimeDelta = cl.snap.serverTime - cls.realtime;
	cl.oldServerTime = cl.snap.serverTime;

	clc.timeDemoBaseTime = cl.snap.serverTime;

	// if this is the first frame of active play,
	// execute the contents of activeAction now
	// this is to allow scripting a timedemo to start right
	// after loading
	if ( cl_activeAction->string[0] ) {
		Cbuf_AddText( cl_activeAction->string );
		Cvar_Set( "activeAction", "" );
	}

	Sys_BeginProfiling();
}

/*
==================
CL_SetCGameTime
==================
*/
void CL_SetCGameTime( void ) {
	// getting a valid frame message ends the connection process
	if ( cls.state != CA_ACTIVE ) {
		if ( cls.state != CA_PRIMED ) {
			return;
		}
		if ( clc.demoplaying ) {
			// we shouldn't get the first snapshot on the same frame
			// as the gamestate, because it causes a bad time skip
			if ( !clc.firstDemoFrameSkipped ) {
				clc.firstDemoFrameSkipped = qtrue;
				return;
			}
			CL_ReadDemoMessage();
		}
		if ( cl.newSnapshots ) {
			cl.newSnapshots = qfalse;
			CL_FirstSnapshot();
		}
		if ( cls.state != CA_ACTIVE ) {
			return;
		}
	}

	// if we have gotten to this point, cl.snap is guaranteed to be valid
	if ( !cl.snap.valid ) {
		Com_Error( ERR_DROP, "CL_SetCGameTime: !cl.snap.valid" );
	}

	// allow pause in single player
	if ( sv_paused->integer && cl_paused->integer && com_sv_running->integer ) {
		// paused
		return;
	}

	if ( cl.snap.serverTime < cl.oldFrameServerTime ) {
		// Ridah, if this is a localhost, then we are probably loading a savegame
		if ( !Q_stricmp( cls.servername, "localhost" ) ) {
			// do nothing?
			CL_FirstSnapshot();
		} else {
			Com_Error( ERR_DROP, "cl.snap.serverTime < cl.oldFrameServerTime" );
		}
	}
	cl.oldFrameServerTime = cl.snap.serverTime;


	// get our current view of time

	if ( clc.demoplaying && cl_freezeDemo->integer ) {
		// cl_freezeDemo is used to lock a demo in place for single frame advances

	} else {
		// cl_timeNudge is a user adjustable cvar that allows more
		// or less latency to be added in the interest of better
		// smoothness or better responsiveness.
		int tn;

		tn = cl_timeNudge->integer;
		if ( tn < -30 ) {
			tn = -30;
		} else if ( tn > 30 ) {
			tn = 30;
		}

		cl.serverTime = cls.realtime + cl.serverTimeDelta - tn;

		// guarantee that time will never flow backwards, even if
		// serverTimeDelta made an adjustment or cl_timeNudge was changed
		if ( cl.serverTime < cl.oldServerTime ) {
			cl.serverTime = cl.oldServerTime;
		}
		cl.oldServerTime = cl.serverTime;

		// note if we are almost past the latest frame (without timeNudge),
		// so we will try and adjust back a bit when the next snapshot arrives
		if ( cls.realtime + cl.serverTimeDelta >= cl.snap.serverTime - 5 ) {
			cl.extrapolatedSnapshot = qtrue;
		}
	}

	// if we have gotten new snapshots, drift serverTimeDelta
	// don't do this every frame, or a period of packet loss would
	// make a huge adjustment
	if ( cl.newSnapshots ) {
		CL_AdjustTimeDelta();
	}

	if ( !clc.demoplaying ) {
		return;
	}

	// if we are playing a demo back, we can just keep reading
	// messages from the demo file until the cgame definately
	// has valid snapshots to interpolate between

	// a timedemo will always use a deterministic set of time samples
	// no matter what speed machine it is run on,
	// while a normal demo may have different time samples
	// each time it is played back
	if ( cl_timedemo->integer ) {
		if ( !clc.timeDemoStart ) {
			clc.timeDemoStart = Sys_Milliseconds();
		}
		clc.timeDemoFrames++;
		cl.serverTime = clc.timeDemoBaseTime + clc.timeDemoFrames * 50;
	}

	while ( cl.serverTime >= cl.snap.serverTime ) {
		// feed another messag, which should change
		// the contents of cl.snap
		CL_ReadDemoMessage();
		if ( cls.state != CA_ACTIVE ) {
			return;     // end of demo
		}
	}

}

/*
====================
CL_GetTag
====================
*/
qboolean CL_GetTag( int clientNum, char *tagname, orientation_t *or ) {
	if ( !cgvm ) {
		return qfalse;
	}

	return cgvm->GetTag( clientNum, tagname, or );
}
