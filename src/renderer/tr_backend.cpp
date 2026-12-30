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

#include "tr_local.h"
#include "dw_p02_visual_defect_contract.h"
#include "dw_p03b_animated_contract.h"
#include "dw_p03b2_coverage_contract.h"
#include "dw_p03b3_offscreen_contract.h"
#include "dw_p03c_identity_contract.h"
#include <map>
#include "dw_p04f.h"
static unsigned RB_P04Material(shader_t* sh);
#include <cstring>
#include "../opengl/gl_d3d12profile.h"

backEndData_t   *backEndData[SMP_FRAMES];
backEndState_t backEnd;


static float s_flipMatrix[16] = {
	// convert from our coordinate system (looking down X)
	// to OpenGL's coordinate system (looking down -Z)
	0, 0, -1, 0,
	-1, 0, 0, 0,
	0, 1, 0, 0,
	0, 0, 0, 1
};


/*
** GL_Bind
*/
void GL_Bind( image_t *image ) {
	int texnum;

	if ( !image ) {
		ri.Printf( PRINT_WARNING, "GL_Bind: NULL image\n" );
		texnum = tr.defaultImage->texnum;
	} else {
		texnum = image->texnum;
	}

	if ( r_nobind->integer && tr.dlightImage ) {        // performance evaluation option
		texnum = tr.dlightImage->texnum;
	}

	if ( glState.currenttextures[glState.currenttmu] != texnum ) {
		image->frameUsed = tr.frameCount;
		glState.currenttextures[glState.currenttmu] = texnum;
		glBindTexture( GL_TEXTURE_2D, texnum );
	}
}

/*
** GL_SelectTexture
*/
void GL_SelectTexture( int unit ) {
	if ( glState.currenttmu == unit ) {
		return;
	}

	if ( unit == 0 ) {
		glActiveTextureARB( GL_TEXTURE0_ARB );
		GLimp_LogComment( "glActiveTextureARB( GL_TEXTURE0_ARB )\n" );
		glClientActiveTextureARB( GL_TEXTURE0_ARB );
		GLimp_LogComment( "glClientActiveTextureARB( GL_TEXTURE0_ARB )\n" );
	} else if ( unit == 1 )   {
		glActiveTextureARB( GL_TEXTURE1_ARB );
		GLimp_LogComment( "glActiveTextureARB( GL_TEXTURE1_ARB )\n" );
		glClientActiveTextureARB( GL_TEXTURE1_ARB );
		GLimp_LogComment( "glClientActiveTextureARB( GL_TEXTURE1_ARB )\n" );
	} else {
		ri.Error( ERR_DROP, "GL_SelectTexture: unit = %i", unit );
	}

	glState.currenttmu = unit;
}


/*
** GL_BindMultitexture
*/
void GL_BindMultitexture( image_t *image0, GLuint env0, image_t *image1, GLuint env1 ) {
	int texnum0, texnum1;

	texnum0 = image0->texnum;
	texnum1 = image1->texnum;

	if ( r_nobind->integer && tr.dlightImage ) {        // performance evaluation option
		texnum0 = texnum1 = tr.dlightImage->texnum;
	}

	if ( glState.currenttextures[1] != texnum1 ) {
		GL_SelectTexture( 1 );
		image1->frameUsed = tr.frameCount;
		glState.currenttextures[1] = texnum1;
		glBindTexture( GL_TEXTURE_2D, texnum1 );
	}
	if ( glState.currenttextures[0] != texnum0 ) {
		GL_SelectTexture( 0 );
		image0->frameUsed = tr.frameCount;
		glState.currenttextures[0] = texnum0;
		glBindTexture( GL_TEXTURE_2D, texnum0 );
	}
}


/*
** GL_Cull
*/
void GL_Cull( int cullType ) {
	if ( glState.faceCulling == cullType ) {
		return;
	}

	glState.faceCulling = cullType;

	if ( cullType == CT_TWO_SIDED ) {
		glDisable( GL_CULL_FACE );
	} else
	{
		glEnable( GL_CULL_FACE );

		if ( cullType == CT_BACK_SIDED ) {
			if ( backEnd.viewParms.isMirror ) {
				glCullFace( GL_FRONT );
			} else
			{
				glCullFace( GL_BACK );
			}
		} else
		{
			if ( backEnd.viewParms.isMirror ) {
				glCullFace( GL_BACK );
			} else
			{
				glCullFace( GL_FRONT );
			}
		}
	}
}

/*
** GL_TexEnv
*/
void GL_TexEnv( int env ) {
	if ( env == glState.texEnv[glState.currenttmu] ) {
		return;
	}

	glState.texEnv[glState.currenttmu] = env;


	switch ( env )
	{
	case GL_MODULATE:
		glTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
		break;
	case GL_REPLACE:
		glTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE );
		break;
	case GL_DECAL:
		glTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_DECAL );
		break;
	case GL_ADD:
		glTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD );
		break;
	default:
		ri.Error( ERR_DROP, "GL_TexEnv: invalid env '%d' passed\n", env );
		break;
	}
}

/*
** GL_State
**
** This routine is responsible for setting the most commonly changed state
** in Q3.
*/
void GL_State( unsigned long stateBits ) {
	unsigned long diff = stateBits ^ glState.glStateBits;

	if ( !diff ) {
		return;
	}

	//
	// check depthFunc bits
	//
	if ( diff & GLS_DEPTHFUNC_EQUAL ) {
		if ( stateBits & GLS_DEPTHFUNC_EQUAL ) {
			glDepthFunc( GL_EQUAL );
		} else
		{
			glDepthFunc( GL_LEQUAL );
		}
	}

	//
	// check blend bits
	//
	if ( diff & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS ) ) {
		GLenum srcFactor, dstFactor;

		if ( stateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS ) ) {
			switch ( stateBits & GLS_SRCBLEND_BITS )
			{
			case GLS_SRCBLEND_ZERO:
				srcFactor = GL_ZERO;
				break;
			case GLS_SRCBLEND_ONE:
				srcFactor = GL_ONE;
				break;
			case GLS_SRCBLEND_DST_COLOR:
				srcFactor = GL_DST_COLOR;
				break;
			case GLS_SRCBLEND_ONE_MINUS_DST_COLOR:
				srcFactor = GL_ONE_MINUS_DST_COLOR;
				break;
			case GLS_SRCBLEND_SRC_ALPHA:
				srcFactor = GL_SRC_ALPHA;
				break;
			case GLS_SRCBLEND_ONE_MINUS_SRC_ALPHA:
				srcFactor = GL_ONE_MINUS_SRC_ALPHA;
				break;
			case GLS_SRCBLEND_DST_ALPHA:
				srcFactor = GL_DST_ALPHA;
				break;
			case GLS_SRCBLEND_ONE_MINUS_DST_ALPHA:
				srcFactor = GL_ONE_MINUS_DST_ALPHA;
				break;
			case GLS_SRCBLEND_ALPHA_SATURATE:
				srcFactor = GL_SRC_ALPHA_SATURATE;
				break;
			default:
				srcFactor = GL_ONE;     // to get warning to shut up
				ri.Error( ERR_DROP, "GL_State: invalid src blend state bits\n" );
				break;
			}

			switch ( stateBits & GLS_DSTBLEND_BITS )
			{
			case GLS_DSTBLEND_ZERO:
				dstFactor = GL_ZERO;
				break;
			case GLS_DSTBLEND_ONE:
				dstFactor = GL_ONE;
				break;
			case GLS_DSTBLEND_SRC_COLOR:
				dstFactor = GL_SRC_COLOR;
				break;
			case GLS_DSTBLEND_ONE_MINUS_SRC_COLOR:
				dstFactor = GL_ONE_MINUS_SRC_COLOR;
				break;
			case GLS_DSTBLEND_SRC_ALPHA:
				dstFactor = GL_SRC_ALPHA;
				break;
			case GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA:
				dstFactor = GL_ONE_MINUS_SRC_ALPHA;
				break;
			case GLS_DSTBLEND_DST_ALPHA:
				dstFactor = GL_DST_ALPHA;
				break;
			case GLS_DSTBLEND_ONE_MINUS_DST_ALPHA:
				dstFactor = GL_ONE_MINUS_DST_ALPHA;
				break;
			default:
				dstFactor = GL_ONE;     // to get warning to shut up
				ri.Error( ERR_DROP, "GL_State: invalid dst blend state bits\n" );
				break;
			}

			glEnable( GL_BLEND );
			glBlendFunc( srcFactor, dstFactor );
		} else
		{
			glDisable( GL_BLEND );
		}
	}

	//
	// check depthmask
	//
	if ( diff & GLS_DEPTHMASK_TRUE ) {
		if ( stateBits & GLS_DEPTHMASK_TRUE ) {
			glDepthMask( GL_TRUE );
		} else
		{
			glDepthMask( GL_FALSE );
		}
	}

	//
	// fill/line mode
	//
	if ( diff & GLS_POLYMODE_LINE ) {
		if ( stateBits & GLS_POLYMODE_LINE ) {
			glPolygonMode( GL_FRONT_AND_BACK, GL_LINE );
		} else
		{
			glPolygonMode( GL_FRONT_AND_BACK, GL_FILL );
		}
	}

	//
	// depthtest
	//
	if ( diff & GLS_DEPTHTEST_DISABLE ) {
		if ( stateBits & GLS_DEPTHTEST_DISABLE ) {
			glDisable( GL_DEPTH_TEST );
		} else
		{
			glEnable( GL_DEPTH_TEST );
		}
	}

	//
	// alpha test
	//
	if ( diff & GLS_ATEST_BITS ) {
		switch ( stateBits & GLS_ATEST_BITS )
		{
		case 0:
			glDisable( GL_ALPHA_TEST );
			break;
		case GLS_ATEST_GT_0:
			glEnable( GL_ALPHA_TEST );
			glAlphaFunc( GL_GREATER, 0.0f );
			break;
		case GLS_ATEST_LT_80:
			glEnable( GL_ALPHA_TEST );
			glAlphaFunc( GL_LESS, 0.5f );
			break;
		case GLS_ATEST_GE_80:
			glEnable( GL_ALPHA_TEST );
			glAlphaFunc( GL_GEQUAL, 0.5f );
			break;
		default:
			assert( 0 );
			break;
		}
	}

	glState.glStateBits = stateBits;
}



/*
================
RB_Hyperspace

A player has predicted a teleport, but hasn't arrived yet
================
*/
static void RB_Hyperspace( void ) {
	float c;

	if ( !backEnd.isHyperspace ) {
		// do initialization shit
	}

	c = ( backEnd.refdef.time & 255 ) / 255.0f;
	glClearColor( c, c, c, 1 );
	glClear( GL_COLOR_BUFFER_BIT );

	backEnd.isHyperspace = qtrue;
}


static void SetViewportAndScissor( void ) {
	glMatrixMode( GL_PROJECTION );
	glLoadMatrixf( backEnd.viewParms.projectionMatrix );
	glMatrixMode( GL_MODELVIEW );

	// set the window clipping
	glViewport(    backEnd.viewParms.viewportX,
					backEnd.viewParms.viewportY,
					backEnd.viewParms.viewportWidth,
					backEnd.viewParms.viewportHeight );

// TODO: insert handling for widescreen?  (when looking through camera)
	glScissor(     backEnd.viewParms.viewportX,
					backEnd.viewParms.viewportY,
					backEnd.viewParms.viewportWidth,
					backEnd.viewParms.viewportHeight );
}

/*
=================
RB_BeginDrawingView

Any mirrored or portaled views have already been drawn, so prepare
to actually render the visible surfaces for this view
=================
*/
void RB_BeginDrawingView( void ) {
	int clearBits = 0;

	// sync with gl if needed
	if ( r_finish->integer == 1 && !glState.finishCalled ) {
		glFinish();
		glState.finishCalled = qtrue;
	}
	if ( r_finish->integer == 0 ) {
		glState.finishCalled = qtrue;
	}

	// we will need to change the projection matrix before drawing
	// 2D images again
	backEnd.projection2D = qfalse;

	//
	// set the modelview matrix for the viewer
	//
	SetViewportAndScissor();

	// ensures that depth writes are enabled for the depth clear
	GL_State( GLS_DEFAULT );


////////// (SA) modified to ensure one glclear() per frame at most

	// clear relevant buffers
	clearBits = 0;

	if ( r_measureOverdraw->integer || r_shadows->integer == 2 ) {
		clearBits |= GL_STENCIL_BUFFER_BIT;
	}

	if ( r_uiFullScreen->integer ) {
		clearBits = GL_DEPTH_BUFFER_BIT;    // (SA) always just clear depth for menus

	} else if ( skyboxportal ) {
		if ( backEnd.refdef.rdflags & RDF_SKYBOXPORTAL ) {   // portal scene, clear whatever is necessary
			clearBits |= GL_DEPTH_BUFFER_BIT;

			if ( r_fastsky->integer || backEnd.refdef.rdflags & RDF_NOWORLDMODEL ) {  // fastsky: clear color

				// try clearing first with the portal sky fog color, then the world fog color, then finally a default
				clearBits |= GL_COLOR_BUFFER_BIT;
				if ( glfogsettings[FOG_PORTALVIEW].registered ) {
					glClearColor( glfogsettings[FOG_PORTALVIEW].color[0], glfogsettings[FOG_PORTALVIEW].color[1], glfogsettings[FOG_PORTALVIEW].color[2], glfogsettings[FOG_PORTALVIEW].color[3] );
				} else if ( glfogNum > FOG_NONE && glfogsettings[FOG_CURRENT].registered )      {
					glClearColor( glfogsettings[FOG_CURRENT].color[0], glfogsettings[FOG_CURRENT].color[1], glfogsettings[FOG_CURRENT].color[2], glfogsettings[FOG_CURRENT].color[3] );
				} else {
//					glClearColor ( 1.0, 0.0, 0.0, 1.0 );	// red clear for testing portal sky clear
					glClearColor( 0.5, 0.5, 0.5, 1.0 );
				}
			} else {                                                    // rendered sky (either clear color or draw quake sky)
				if ( glfogsettings[FOG_PORTALVIEW].registered ) {
					glClearColor( glfogsettings[FOG_PORTALVIEW].color[0], glfogsettings[FOG_PORTALVIEW].color[1], glfogsettings[FOG_PORTALVIEW].color[2], glfogsettings[FOG_PORTALVIEW].color[3] );

					if ( glfogsettings[FOG_PORTALVIEW].clearscreen ) {    // portal fog requests a screen clear (distance fog rather than quake sky)
						clearBits |= GL_COLOR_BUFFER_BIT;
					}
				}

			}
		} else {                                        // world scene with portal sky, don't clear any buffers, just set the fog color if there is one

			clearBits |= GL_DEPTH_BUFFER_BIT;   // this will go when I get the portal sky rendering way out in the zbuffer (or not writing to zbuffer at all)

			if ( glfogNum > FOG_NONE && glfogsettings[FOG_CURRENT].registered ) {
				if ( backEnd.refdef.rdflags & RDF_UNDERWATER ) {
					if ( glfogsettings[FOG_CURRENT].mode == GL_LINEAR ) {
						clearBits |= GL_COLOR_BUFFER_BIT;
					}

				} else if ( !( r_portalsky->integer ) ) {    // portal skies have been manually turned off, clear bg color
					clearBits |= GL_COLOR_BUFFER_BIT;
				}

				glClearColor( glfogsettings[FOG_CURRENT].color[0], glfogsettings[FOG_CURRENT].color[1], glfogsettings[FOG_CURRENT].color[2], glfogsettings[FOG_CURRENT].color[3] );
			}
		}
	} else {                                              // world scene with no portal sky
		clearBits |= GL_DEPTH_BUFFER_BIT;

		// NERVE - SMF - we don't want to clear the buffer when no world model is specified
		if ( backEnd.refdef.rdflags & RDF_NOWORLDMODEL ) {
			clearBits &= ~GL_COLOR_BUFFER_BIT;
		}
		// -NERVE - SMF
		// (SA) well, this is silly then
		else if ( r_fastsky->integer ) {   //  || backEnd.refdef.rdflags & RDF_NOWORLDMODEL

			clearBits |= GL_COLOR_BUFFER_BIT;

			if ( glfogsettings[FOG_CURRENT].registered ) { // try to clear fastsky with current fog color
				glClearColor( glfogsettings[FOG_CURRENT].color[0], glfogsettings[FOG_CURRENT].color[1], glfogsettings[FOG_CURRENT].color[2], glfogsettings[FOG_CURRENT].color[3] );
			} else {
//				glClearColor ( 0.0, 0.0, 1.0, 1.0 );	// blue clear for testing world sky clear
				glClearColor( 0.5, 0.5, 0.5, 1.0 );
			}
		} else {        // world scene, no portal sky, not fastsky, clear color if fog says to, otherwise, just set the clearcolor
			if ( glfogsettings[FOG_CURRENT].registered ) { // try to clear fastsky with current fog color
				glClearColor( glfogsettings[FOG_CURRENT].color[0], glfogsettings[FOG_CURRENT].color[1], glfogsettings[FOG_CURRENT].color[2], glfogsettings[FOG_CURRENT].color[3] );

				if ( glfogsettings[FOG_CURRENT].clearscreen ) {   // world fog requests a screen clear (distance fog rather than quake sky)
					clearBits |= GL_COLOR_BUFFER_BIT;
				}
			}
		}
	}


	if ( clearBits ) {
		glClear( clearBits );
	}

//----(SA)	done

	if ( ( backEnd.refdef.rdflags & RDF_HYPERSPACE ) ) {
		RB_Hyperspace();
		return;
	} else
	{
		backEnd.isHyperspace = qfalse;
	}

	glState.faceCulling = -1;       // force face culling to set next time

	// we will only draw a sun if there was sky rendered in this view
	backEnd.skyRenderedThisView = qfalse;

	// clip to the plane of the portal
	if ( backEnd.viewParms.isPortal ) {
		float plane[4];
		double plane2[4];

		plane[0] = backEnd.viewParms.portalPlane.normal[0];
		plane[1] = backEnd.viewParms.portalPlane.normal[1];
		plane[2] = backEnd.viewParms.portalPlane.normal[2];
		plane[3] = backEnd.viewParms.portalPlane.dist;

		plane2[0] = DotProduct( backEnd.viewParms.or.axis[0], plane );
		plane2[1] = DotProduct( backEnd.viewParms.or.axis[1], plane );
		plane2[2] = DotProduct( backEnd.viewParms.or.axis[2], plane );
		plane2[3] = DotProduct( plane, backEnd.viewParms.or.origin ) - plane[3];

		glLoadMatrixf( s_flipMatrix );
		glClipPlane( GL_CLIP_PLANE0, plane2 );
		glEnable( GL_CLIP_PLANE0 );
	} else {
		glDisable( GL_CLIP_PLANE0 );
	}
}

/*
============
RB_ZombieFX

  This is post-tesselation filtering, made especially for the Zombie.
============
*/

extern void GlobalVectorToLocal( const vec3_t in, vec3_t out );
extern vec_t VectorLengthSquared( const vec3_t v );

#define ZOMBIEFX_MAX_VERTS              2048
#define ZOMBIEFX_FADEOUT_TIME_SEC       ( 0.001 * ZOMBIEFX_FADEOUT_TIME )
#define ZOMBIEFX_MAX_HITS               128
#define ZOMBIEFX_MAX_NEWHITS            4
#define ZOMBIEFX_HIT_OKRANGE_SQR        9   // all verts within this range will be hit
#define ZOMBIEFX_HIT_MAXRANGE_SQR       36  // each bullet that strikes the bounding box, will effect verts inside this range (allowing for projections onto the mesh)
#define ZOMBIEFX_PERHIT_TAKEALPHA       150
#define ZOMBIEFX_MAX_HITS_PER_VERT      2

static char *zombieFxFleshHitSurfaceNames[2] = {"u_body","l_legs"};

// this stores each of the flesh hits for each of the zombies in the game
typedef struct {
	qboolean isHit;
	unsigned short numHits;
	unsigned short vertHits[ZOMBIEFX_MAX_HITS]; // bit flags to represent those verts that have been hit
	int numNewHits;
	vec3_t newHitPos[ZOMBIEFX_MAX_NEWHITS];
	vec3_t newHitDir[ZOMBIEFX_MAX_NEWHITS];
} trZombieFleshHitverts_t;
//
trZombieFleshHitverts_t zombieFleshHitVerts[MAX_SP_CLIENTS][2]; // one for upper, one for lower

void RB_ZombieFXInit( void ) {
	memset( zombieFleshHitVerts, 0, sizeof( zombieFleshHitVerts ) );
}

void RB_ZombieFXAddNewHit( int entityNum, const vec3_t hitPos, const vec3_t hitDir ) {
	int part = 0;

// disabled for E3, are we still going to use this?
	return;

	if ( entityNum == -1 ) {
		// hack, reset data
		RB_ZombieFXInit();
		return;
	}

	if ( entityNum & ( 1 << 30 ) ) {
		part = 1;
		entityNum &= ~( 1 << 30 );
	}

	if ( entityNum >= MAX_SP_CLIENTS ) {
		Com_Printf( "RB_ZombieFXAddNewHit: entityNum (%i) outside allowable range (%i)\n", entityNum, MAX_SP_CLIENTS );
		return;
	}
	if ( zombieFleshHitVerts[entityNum][part].numHits + zombieFleshHitVerts[entityNum][part].numNewHits >= ZOMBIEFX_MAX_HITS ) {
		// already full of hits
		return;
	}
	if ( zombieFleshHitVerts[entityNum][part].numNewHits >= ZOMBIEFX_MAX_NEWHITS ) {
		// just ignore this hit
		return;
	}
	// add it to the list
	VectorCopy( hitPos, zombieFleshHitVerts[entityNum][part].newHitPos[zombieFleshHitVerts[entityNum][part].numNewHits] );
	VectorCopy( hitDir, zombieFleshHitVerts[entityNum][part].newHitDir[zombieFleshHitVerts[entityNum][part].numNewHits] );
	zombieFleshHitVerts[entityNum][part].numNewHits++;
}

void RB_ZombieFXProcessNewHits( trZombieFleshHitverts_t *fleshHitVerts, int oldNumVerts, int numSurfVerts ) {
	float *xyzTrav, *normTrav;
	vec3_t hitPos, hitDir, v, testDir;
	float bestHitDist, thisDist;
	qboolean foundHit;
	int i, j, bestHit;
	unsigned short *hitTrav;
	byte hitCounts[ZOMBIEFX_MAX_VERTS];     // so we can quickly tell if a particular vert has been hit enough times already

// disabled for E3, are we still going to use this?
	return;

	// first build the hitCount list
	memset( hitCounts, 0, sizeof( hitCounts ) );
	for ( i = 0, hitTrav = fleshHitVerts->vertHits; i < fleshHitVerts->numHits; i++, hitTrav++ ) {
		hitCounts[*hitTrav]++;
	}

	// for each new hit
	for ( i = 0; i < fleshHitVerts->numNewHits; i++ ) {
		// calc the local hitPos
		VectorCopy( fleshHitVerts->newHitPos[i], v );
		VectorSubtract( v, backEnd.currentEntity->e.origin, v );
		GlobalVectorToLocal( v, hitPos );
		// calc the local hitDir
		VectorCopy( fleshHitVerts->newHitDir[i], v );
		GlobalVectorToLocal( v, hitDir );

		// look for close matches
		foundHit = qfalse;

		// for each vertex
		for (   j = 0, bestHitDist = -1, xyzTrav = tess.xyz[oldNumVerts], normTrav = tess.normal[oldNumVerts];
				j < numSurfVerts;
				j++, xyzTrav += 4, normTrav += 4 ) {

			// if this vert has been hit enough times already
			if ( hitCounts[j] > ZOMBIEFX_MAX_HITS_PER_VERT ) {
				continue;
			}
			// if this normal faces the wrong way, reject it
			if ( DotProduct( normTrav, hitDir ) > 0 ) {
				continue;
			}
			// get the diff vector
			VectorSubtract( xyzTrav, hitPos, testDir );
			// check for distance within range
			thisDist = VectorLengthSquared( testDir );
			if ( thisDist < ZOMBIEFX_HIT_OKRANGE_SQR ) {
				goto hitCheckDone;
			}
			thisDist = sqrt( thisDist );
			// check for the projection being inside range
			VectorMA( hitPos, thisDist, hitDir, v );
			VectorSubtract( xyzTrav, v, testDir );
			thisDist = VectorLengthSquared( testDir );
			if ( thisDist < ZOMBIEFX_HIT_OKRANGE_SQR ) {
				goto hitCheckDone;
			}
			// if we are still struggling to find a hit, then pick the closest outside the OK range
			if ( !foundHit ) {
				if ( thisDist < ZOMBIEFX_HIT_MAXRANGE_SQR && ( bestHitDist < 0 || thisDist < bestHitDist ) ) {
					bestHitDist = thisDist;
					bestHit = j;
				}
			}

			// if it gets to here, then it failed
			continue;

hitCheckDone:

			// this vertex was hit
			foundHit = qtrue;
			// set the appropriate bit-flag
			fleshHitVerts->isHit = qtrue;
			fleshHitVerts->vertHits[fleshHitVerts->numHits++] = (unsigned short)j;
			//if (fleshHitVerts->numHits == ZOMBIEFX_MAX_HITS)
			//	break;	// only find one close match per shot
			if ( fleshHitVerts->numHits == ZOMBIEFX_MAX_HITS ) {
				break;
			}
		}

		if ( fleshHitVerts->numHits == ZOMBIEFX_MAX_HITS ) {
			break;
		}

		// if we didn't find a hit vertex, grab the closest acceptible match
		if ( !foundHit && bestHitDist >= 0 ) {
			// set the appropriate bit-flag
			fleshHitVerts->isHit = qtrue;
			fleshHitVerts->vertHits[fleshHitVerts->numHits++] = (unsigned short)bestHit;
			if ( fleshHitVerts->numHits == ZOMBIEFX_MAX_HITS ) {
				break;
			}
		}
	}

	// we've processed any new hits
	fleshHitVerts->numNewHits = 0;
}

void RB_ZombieFXShowFleshHits( trZombieFleshHitverts_t *fleshHitVerts, int oldNumVerts, int numSurfVerts ) {
	byte *vertColors;
	unsigned short *vertHits;
	int i;

// disabled for E3, are we still going to use this?
	return;

	vertColors = tess.vertexColors[oldNumVerts];
	vertHits = fleshHitVerts->vertHits;

	// for each hit entry, adjust that verts alpha component
	for ( i = 0; i < fleshHitVerts->numHits; i++, vertHits++ ) {
		if ( vertColors[( *vertHits ) * 4 + 3] < ZOMBIEFX_PERHIT_TAKEALPHA ) {
			vertColors[( *vertHits ) * 4 + 3] = 0;
		} else {
			vertColors[( *vertHits ) * 4 + 3] -= ZOMBIEFX_PERHIT_TAKEALPHA;
		}
	}
}

void RB_ZombieFXDecompose( int oldNumVerts, int numSurfVerts, float deltaTimeScale ) {
	byte *vertColors;
	float   *xyz, *norm;
	int i;
	float alpha;

// disabled for E3, are we still going to use this?
	return;

	vertColors = tess.vertexColors[oldNumVerts];
	xyz = tess.xyz[oldNumVerts];
	norm = tess.normal[oldNumVerts];

	for ( i = 0; i < numSurfVerts; i++, vertColors += 4, xyz += 4, norm += 4 ) {
		alpha = 255.0 * ( (float)( 1 + i % 3 ) / 3.0 ) * deltaTimeScale * 2;
		if ( alpha > 255.0 ) {
			alpha = 255.0;
		}
		if ( (float)vertColors[3] - alpha < 0 ) {
			vertColors[3] = 0;
		} else {
			vertColors[3] -= (byte)alpha;
		}

		// skin shrinks with age
		VectorMA( xyz, -2.0 * deltaTimeScale, norm, xyz );
	}
}

void RB_ZombieFXFullAlpha( int oldNumVerts, int numSurfVerts ) {
	byte *vertColors;
	int i;

	vertColors = tess.vertexColors[oldNumVerts];

	for ( i = 0; i < numSurfVerts; i++, vertColors += 4 ) {
		vertColors[3] = 255;
	}
}

void RB_ZombieFX( int part, drawSurf_t *drawSurf, int oldNumVerts, int oldNumIndex ) {
	int numSurfVerts;
	float deltaTime;
	char    *surfName;
	trZombieFleshHitverts_t *fleshHitVerts;

	// Central point for Zombie post-tess processing. Various effects can be added from this point

// disabled for E3, are we still going to use this?
	return;

	if ( drawSurf->surface->surfaceType == SF_MD3 ) {
		surfName = ( (md3Surface_t *)drawSurf->surface )->name;
	} else if ( drawSurf->surface->surfaceType == SF_MDC ) {
		surfName = ( (mdcSurface_t *)drawSurf->surface )->name;
	} else {
		Com_Printf( "RB_ZombieFX: unknown surface type\n" );
		return;
	}

	// ignore all surfaces starting with u_sk (skeleton)
	if ( !Q_strncmp( surfName, "u_sk", 4 ) ) {
		return;
	}
	// legs
	if ( !Q_strncmp( surfName, "l_sk", 4 ) ) {
		return;
	}
	// head
	if ( !Q_strncmp( surfName, "h_sk", 4 ) ) {
		return;
	}

	numSurfVerts = tess.numVertexes - oldNumVerts;

	if ( numSurfVerts > ZOMBIEFX_MAX_VERTS ) {
		Com_Printf( "RB_ZombieFX: exceeded ZOMBIEFX_MAX_VERTS\n" );
		return;
	}

	deltaTime = backEnd.currentEntity->e.shaderTime;
	if ( ZOMBIEFX_FADEOUT_TIME_SEC < deltaTime ) {
		// nothing to do, it's done fading out
		tess.numVertexes = oldNumVerts;
		tess.numIndexes = oldNumIndex;
		return;
	}

	fleshHitVerts = &zombieFleshHitVerts[backEnd.currentEntity->e.entityNum][part];

	// set everything to full alpha
	RB_ZombieFXFullAlpha( oldNumVerts, numSurfVerts );

	// if this is the chest surface, do flesh hits
	if ( !Q_stricmp( surfName, zombieFxFleshHitSurfaceNames[part] ) ) {

		// check for any new bullet impacts that need to be scanned for triangle collisions
		if ( fleshHitVerts->numNewHits ) {
			RB_ZombieFXProcessNewHits( fleshHitVerts, oldNumVerts, numSurfVerts );
		}

		// hide vertices marked as being torn off
		if ( fleshHitVerts->isHit ) {
			RB_ZombieFXShowFleshHits( fleshHitVerts, oldNumVerts, numSurfVerts );
		}
	}

	// decompose?
	if ( deltaTime ) {
		RB_ZombieFXDecompose( oldNumVerts, numSurfVerts, deltaTime / ZOMBIEFX_FADEOUT_TIME_SEC );
	}

}

static void RB_CopyModelMatrixToDXRTransform(const float* modelMatrix, float outTransform[12])
{
	if (!modelMatrix)
	{
		// identity 3x4 row-major
		outTransform[0] = 1.0f; outTransform[1] = 0.0f; outTransform[2] = 0.0f; outTransform[3] = 0.0f;
		outTransform[4] = 0.0f; outTransform[5] = 1.0f; outTransform[6] = 0.0f; outTransform[7] = 0.0f;
		outTransform[8] = 0.0f; outTransform[9] = 0.0f; outTransform[10] = 1.0f; outTransform[11] = 0.0f;
		return;
	}

	// OpenGL-style 4x4 column-major -> 3x4 row-major
	outTransform[0] = modelMatrix[0];
	outTransform[1] = modelMatrix[4];
	outTransform[2] = modelMatrix[8];
	outTransform[3] = modelMatrix[12];

	outTransform[4] = modelMatrix[1];
	outTransform[5] = modelMatrix[5];
	outTransform[6] = modelMatrix[9];
	outTransform[7] = modelMatrix[13];

	outTransform[8] = modelMatrix[2];
	outTransform[9] = modelMatrix[6];
	outTransform[10] = modelMatrix[10];
	outTransform[11] = modelMatrix[14];
}

void RB_UpdateDXRInstance(trDXRMesh_t* mesh, int surfaceId, uint32_t instanceID, const float* modelMatrix)
{
	trDXRSurface_t* surf = mesh ? mesh->Surface(surfaceId) : nullptr;
	if (!surf || !surf->dxrMeshHandle)
	{
		return;
	}

	glRaytracingInstanceDesc_t desc = {};
	surf->p04MaterialId=RB_P04Material(tess.shader);
    desc.meshHandle = (uint32_t)surf->dxrMeshHandle;
	desc.instanceID = instanceID;
	if (R_GetModelByHandle(backEnd.currentEntity->e.hModel)->type == MOD_BRUSH)
		desc.instanceID = GL_RAYTRACING_INSTANCE_TRANSFORMED_BRUSH;
	// The fill at the eye cannot be occluded by its own avatar.
	desc.mask = instanceID == GL_RAYTRACING_INSTANCE_PERSONAL_SHADOW ? 0x80 : 0xFF;

    // Visible body parts have canonical P03C tags. Keep their ordinary
    // instance IDs so hidden-NPC lifetime and visibility probes stay separate.
    const auto& entity=backEnd.currentEntity->e;
    const unsigned role=entity.p03IdentityTag&255u;
    if(!desc.instanceID && !(entity.renderfx&(RF_FIRST_PERSON|RF_DEPTHHACK)) &&
       role>=DW_P03_ROLE_LEGS && role<=DW_P03_ROLE_HEAD &&
       DW_P03C::valid(entity.p03IdentityTag,entity.p03Generation,entity.p03EntityNumber,MAX_GENTITIES))
        desc.mask=8;

	RB_CopyModelMatrixToDXRTransform(modelMatrix, desc.transform);

	if (!surf->dxrInstanceHandle)
	{
		surf->dxrInstanceHandle = glRaytracingCreateInstance(&desc);
	}
	else
	{
		if (!glRaytracingUpdateInstance(surf->dxrInstanceHandle, &desc))
		{
			glRaytracingDeleteInstance(surf->dxrInstanceHandle);
			surf->dxrInstanceHandle = glRaytracingCreateInstance(&desc);
		}
	}
    glRaytracingP04Instance(surf->dxrInstanceHandle,surf->p04MaterialId,backEnd.refdef.floatTime);
}

#define MAC_EVENT_PUMP_MSEC     5

void RB_BuildViewMatrixFromRefdef(const trRefdef_t* rd, Mat4 * outView)
{
	// Quake 3 stores camera axes in world space.
	// For a view matrix, use the inverse camera transform.

	const vec3_t& org = rd->vieworg;

	// Quake 3 convention:
	// viewaxis[0] = forward
	// viewaxis[1] = right
	// viewaxis[2] = up
	//
	// Depending on your renderer, you may need to negate one axis.
	// Start with this version first.

	const vec3_t& f = rd->viewaxis[0];
	const vec3_t& r = rd->viewaxis[1];
	const vec3_t& u = rd->viewaxis[2];

	// Row-major view matrix
	outView->m[0] = r[0];
	outView->m[1] = u[0];
	outView->m[2] = -f[0];
	outView->m[3] = 0.0f;

	outView->m[4] = r[1];
	outView->m[5] = u[1];
	outView->m[6] = -f[1];
	outView->m[7] = 0.0f;

	outView->m[8] = r[2];
	outView->m[9] = u[2];
	outView->m[10] = -f[2];
	outView->m[11] = 0.0f;

	outView->m[12] = -(org[0] * r[0] + org[1] * r[1] + org[2] * r[2]);
	outView->m[13] = -(org[0] * u[0] + org[1] * u[1] + org[2] * u[2]);
	outView->m[14] = (org[0] * f[0] + org[1] * f[1] + org[2] * f[2]);
	outView->m[15] = 1.0f;
}

/*
==================
RB_UpdateDXRMesh
==================
*/

// Only the synchronous, RT-only NPC path borrows this storage. The mesh API
// compares/copies the full vertex and index streams before returning.
struct P03NPCScratch {
    std::vector<glRaytracingVertex_t> vertices;
    std::vector<uint32_t> indices;
};
static P03NPCScratch s_p03NPCScratch;
static unsigned s_p03StableNPCSurfaces;
static unsigned s_p04WaveSurfaces=0,s_p04WaveVertices=0;
// Raster applies these stages later in RB_StageIteratorGeneric. Mirror only
// pure sine-wave cutouts into the private RT copy. Never deform tess twice.
static bool RB_P04WaveCutout(const shader_t* sh){
    if(!sh || sh->numDeforms<=0 || sh->numUnfoggedPasses!=1 || !sh->stages[0] ||
        !(sh->stages[0]->stateBits&GLS_ATEST_BITS) || sh->polygonOffset)return false;
    for(int j=0;j<sh->numDeforms;j++){
        const auto& d=sh->deforms[j];
        if(d.deformation!=DEFORM_WAVE || d.deformationWave.func!=GF_SIN ||
            !(d.deformationWave.frequency>0))return false;
    }
    return true;
}
bool RB_UpdateDXRMesh(trDXRMesh_t* mesh, int currentFrame, int surfaceId, int startVertex, int endVertex, int startIndex, int endIndex, bool comparePose = false, bool validateGeometry = false, bool npcScratch = false)
{
	trDXRSurface_t* surf = mesh ? mesh->Surface(surfaceId) : nullptr;
	if (!surf)
	{
		return false;
	}

	if (startVertex < 0)
	{
		startVertex = 0;
	}
	if (endVertex > tess.numVertexes)
	{
		endVertex = tess.numVertexes;
	}

	if (startIndex < 0)
	{
		startIndex = 0;
	}
	if (endIndex > tess.numIndexes)
	{
		endIndex = tess.numIndexes;
	}

	if (endVertex <= startVertex || endIndex <= startIndex)
	{
		return false;
	}

	const int vertexCount = endVertex - startVertex;
	const int indexCount = endIndex - startIndex;
    if(validateGeometry && !DW_P03B::validTriangles(vertexCount,indexCount)) return false;

	// Deduplicate per surface, not per brush model. The previous whole-mesh
	// shortcut dropped every surface after the first one and removed thin
	// shadow casters such as iron doors, grilles and torch brackets.
	if (!comparePose && surf->cachedFrame == currentFrame)
	{
		return surf->dxrMeshHandle != 0;
	}
	surf->cachedFrame = currentFrame;

	P03NPCScratch local;
    auto& scratch=npcScratch?s_p03NPCScratch:local;
    auto& vertices=scratch.vertices;
    auto& indices=scratch.indices;
    vertices.resize(vertexCount);
    indices.resize(indexCount);
    const bool wave=comparePose && RB_P04WaveCutout(tess.shader);
    if(wave){++s_p04WaveSurfaces;s_p04WaveVertices+=unsigned(vertexCount);}

    for (int i = 0; i < vertexCount; ++i)
	{
		const int srcVert = startVertex + i;
		vertices[i].xyz[0] = tess.xyz[srcVert][0];
		vertices[i].xyz[1] = tess.xyz[srcVert][1];
		vertices[i].xyz[2] = tess.xyz[srcVert][2];

		vertices[i].normal[0] = tess.normal[srcVert][0];
		vertices[i].normal[1] = tess.normal[srcVert][1];
		vertices[i].normal[2] = tess.normal[srcVert][2];

		vertices[i].st[0] = tess.texCoords[srcVert][0][0];
		vertices[i].st[1] = tess.texCoords[srcVert][0][1];
        if(wave){
            float* pos=vertices[i].xyz;
            for(int j=0;j<tess.shader->numDeforms;j++){
                const auto& d=tess.shader->deforms[j];
                const auto& w=d.deformationWave;
                float off=(pos[0]+pos[1]+pos[2])*d.deformationSpread;
                int sample=myftol(((w.phase+off)+tess.shaderTime*w.frequency)*FUNCTABLE_SIZE);
                float scale=w.base+tr.sinTable[sample&FUNCTABLE_MASK]*w.amplitude;
                for(int k=0;k<3;k++)pos[k]+=vertices[i].normal[k]*scale;
            }
        }
	}

	for (int i = 0; i < indexCount; ++i)
	{
		const int localIndex = tess.indexes[startIndex + i] - startVertex;
        if(validateGeometry && !DW_P03B::validIndex(localIndex,vertexCount)) return false;
		indices[i] = (localIndex >= 0 && localIndex < vertexCount) ? (uint32_t)localIndex : 0;
	}

	glRaytracingMeshDesc_t desc = {};
	desc.vertices = vertices.data();
	desc.vertexCount = (uint32_t)vertexCount;
	desc.indices = indices.data();
	desc.indexCount = (uint32_t)indexCount;
	desc.allowUpdate = qtrue;
	desc.opaque = qtrue;

	if (!surf->dxrMeshHandle)
	{
		surf->dxrMeshHandle = glRaytracingCreateMesh(&desc);
	}
	else
	{
		if (!glRaytracingUpdateMesh(surf->dxrMeshHandle, &desc, comparePose))
		{
			glRaytracingDeleteMesh(surf->dxrMeshHandle);
			surf->dxrMeshHandle = glRaytracingCreateMesh(&desc);
		}
	}

    if(surf->dxrMeshHandle && vertexCount>0 && tess.shader && r_dxrDebugMode && r_dxrDebugMode->integer==6){
        for(int j=0;j<tess.shader->numUnfoggedPasses && j<MAX_SHADER_STAGES;j++){
            auto* stage=tess.shader->stages[j];
            if(stage && (stage->alphaGen==AGEN_VERTEX || stage->alphaGen==AGEN_ONE_MINUS_VERTEX)){
                glRaytracingP04Alpha(surf->dxrMeshHandle,&tess.vertexColors[startVertex][3],sizeof(tess.vertexColors[0]),unsigned(vertexCount));
                break;
            }
        }
    }
    return surf->dxrMeshHandle != 0;
}


static bool s_p03bCandidate=false, s_p03bOpen=false, s_p03b2Coverage=false, s_p03b3Coverage=false;
static unsigned s_p03bFormats[4]{}, s_p03bFailures=0,s_p03bLate=0;

// P03C.1: explicit owner keys, not render-list ordinal. Entries and their GPU
// handles are retained until the existing fenced map reset; never recycle
// an unrelated owner's cache. No change to shader InstanceID/tag semantics.
struct P03CEntry {
    trDXRMesh_t mesh{};
    uint64_t seen=0,captured=0;
    int slot=-1,lastTime=0;
    float current[12]{},previous[12]{};
    bool historyValid=false;
};
static std::map<DW_P03C::Key,P03CEntry> s_p03cEntries;
static uint64_t s_p03cEpoch=0;
static bool s_p03cMode=false,s_p03c2Mode=false;
struct P03CStats {
    unsigned reclaimed=0,reclaimedMeshes=0,reclaimDeferred=0;
    unsigned created=0,reused=0,relocated=0,historyValid=0,historyReset=0,
        conflicts=0,capacityFallback=0,untagged=0,stableSurfaces=0;
};
static P03CStats s_p03cStats;

// Two adjacent main views only. P03 identity includes owner, role, model and
// generation. A duplicate owner key cannot transfer motion to another instance.
struct P04Transform { Mat4 mvp; int slot; };
struct P04MotionHistory {
    std::map<DW_P03C::Key,P04Transform> previous,current;
    unsigned frame=0;
    int time=0;
    void begin(unsigned next,int now){
        previous.swap(current);
        current.clear();
        if(next!=frame+1 || now<time || (unsigned(now)-unsigned(time))>250u)
            previous.clear();
        frame=next;time=now;
    }
    void select(int slot,const Mat4& projection){
        const bool world=slot==ENTITYNUM_WORLD;
        const auto& e=backEnd.currentEntity->e;
        if(!world && ((e.renderfx & RF_DEPTHHACK) ||
           !DW_P03C::valid(e.p03IdentityTag,e.p03Generation,e.p03EntityNumber,MAX_GENTITIES))){
            QD3D12_P04Motion(nullptr,true);
            return;
        }
        const DW_P03C::Key key=world?DW_P03C::Key{ENTITYNUM_WORLD,0,0,0,0,0,0}:
            DW_P03C::Key{e.p03EntityNumber,int(e.p03IdentityTag&255u),e.hModel,
                         e.customSkin,e.customShader,e.skinNum,e.p03Generation};
        auto it=current.find(key);
        if(it==current.end()){
            Mat4 modelView;
            memcpy(modelView.m,backEnd.or.modelMatrix,sizeof(modelView.m));
            it=current.emplace(key,P04Transform{Mat4::Multiply(projection,modelView),slot}).first;
        }else if(it->second.slot!=slot)it->second.slot=-1;
        auto old=previous.find(key);
        const bool valid=it->second.slot>=0 && old!=previous.end() && old->second.slot>=0;
        QD3D12_P04Motion(valid?old->second.mvp.m:nullptr,true);
    }
};
static P04MotionHistory s_p04Motion;
void R_P03CReset()
{
    s_p04Motion=P04MotionHistory{};
    s_p03NPCScratch=P03NPCScratch{};
    s_p03cEntries.clear();s_p03cEpoch=0;s_p03cMode=false;s_p03c2Mode=false;
    s_p03cStats=P03CStats{};
}
static P03CEntry* RB_P03CSelect(const float* matrix)
{
    const auto& ent=backEnd.currentEntity->e;
    const bool supplemental=DW_P03D2::tagged(ent.p03IdentityTag);
    const unsigned canonical=supplemental?(DW_P03C::magic|(ent.p03IdentityTag&255u)):ent.p03IdentityTag;
    if(!DW_P03C::valid(canonical,ent.p03Generation,ent.p03EntityNumber,MAX_GENTITIES) || (!s_p03c2Mode && (ent.p03IdentityTag&255u)>5u)){
        ++s_p03cStats.untagged;return nullptr;
    }
    const DW_P03C::Key key{ent.p03EntityNumber,int(ent.p03IdentityTag&255u)+(supplemental?256:0),
        ent.hModel,ent.customSkin,ent.customShader,ent.skinNum,ent.p03Generation};
    const int slot=int(backEnd.currentEntity-backEnd.refdef.entities);
    auto it=s_p03cEntries.find(key);
    if(it==s_p03cEntries.end()){
        if(!DW_P03C::room(unsigned(s_p03cEntries.size()))){
            ++s_p03cStats.capacityFallback;return nullptr;
        }
        it=s_p03cEntries.emplace(key,P03CEntry{}).first;
        ++s_p03cStats.created;
    }
    auto& entry=it->second;
    if(entry.seen==s_p03cEpoch){
        if(entry.slot!=slot){++s_p03cStats.conflicts;return nullptr;}
        return &entry;
    }
    const int now=backEnd.refdef.time;
    const bool valid=DW_P03C::consecutive(entry.captured,s_p03cEpoch) &&
        now>=entry.lastTime && int64_t(now)-int64_t(entry.lastTime)<=250;
    if(entry.seen){
        ++s_p03cStats.reused;
        if(entry.slot!=slot) ++s_p03cStats.relocated;
    }
    float transform[12];
    RB_CopyModelMatrixToDXRTransform(matrix,transform);
    std::memcpy(entry.previous,valid?entry.current:transform,sizeof(transform));
    std::memcpy(entry.current,transform,sizeof(transform));
    entry.historyValid=valid;
    entry.seen=s_p03cEpoch;
    entry.slot=slot;
    entry.lastTime=now;
    return &entry;
}
static void RB_P03CPublish(P03CEntry* entry)
{
    if(!entry)return;
    ++s_p03cStats.stableSurfaces;
    if(entry->captured!=s_p03cEpoch){
        if(entry->historyValid) ++s_p03cStats.historyValid;
        else ++s_p03cStats.historyReset;
        entry->captured=s_p03cEpoch;
    }
}
static void RB_P03C2Reclaim()
{
    if(!s_p03c2Mode)return;
    // Spread retirements as the identity table fills. Keep the full 900-frame
    // grace period and never wait for a fence to make room.
    const bool pressure=backEnd.refdef.p03d2Stats.complete &&
        s_p03cEntries.size()>=DW_P03C::capacity*3u/8u;
    if(s_p03cEpoch%(pressure?30u:120u)!=0)return;
    unsigned budget=pressure?1u:2u;
    for(auto it=s_p03cEntries.begin();it!=s_p03cEntries.end() && budget;){
        if(!DW_P03C::expired(it->second.seen,s_p03cEpoch)){++it;continue;}
        if(!glRaytracingP03CanReclaim()){++s_p03cStats.reclaimDeferred;break;}
        for(auto& surf:it->second.mesh.dxrSurfaces){
            if(surf.dxrMeshHandle){glRaytracingP03ReclaimMesh(surf.dxrMeshHandle);++s_p03cStats.reclaimedMeshes;}
        }
        it=s_p03cEntries.erase(it);
        --budget;++s_p03cStats.reclaimed;
    }
}
static void RB_P03CReport()
{
    if(!s_p03cMode)return;
    QD3D12_P01Sample("p03c_entries",double(s_p03cEntries.size()));
    QD3D12_P01Sample("p03c2_reclaimed",double(s_p03cStats.reclaimed));
    QD3D12_P01Sample("p03c2_reclaimed_meshes",double(s_p03cStats.reclaimedMeshes));
    QD3D12_P01Sample("p03c2_reclaim_deferred",double(s_p03cStats.reclaimDeferred));
    QD3D12_P01Sample("p03c_created",double(s_p03cStats.created));
    QD3D12_P01Sample("p03c_reused",double(s_p03cStats.reused));
    QD3D12_P01Sample("p03c_relocated",double(s_p03cStats.relocated));
    QD3D12_P01Sample("p03c_history_valid",double(s_p03cStats.historyValid));
    QD3D12_P01Sample("p03c_history_reset",double(s_p03cStats.historyReset));
    QD3D12_P01Sample("p03c_conflicts",double(s_p03cStats.conflicts));
    QD3D12_P01Sample("p03c_capacity_fallback",double(s_p03cStats.capacityFallback));
    QD3D12_P01Sample("p03c_untagged_surfaces",double(s_p03cStats.untagged));
    QD3D12_P01Sample("p03c_stable_surfaces",double(s_p03cStats.stableSurfaces));
}
static void RB_P03BFinish()
{
    if(!s_p03bOpen) return;
    glRaytracingP03EndAnimated();
    RB_P03C2Reclaim();
    RB_P03CReport();
    QD3D12_P01Sample("p03b_md3",double(s_p03bFormats[0]));
    QD3D12_P01Sample("p03b_mdc",double(s_p03bFormats[1]));
    QD3D12_P01Sample("p03b_mds",double(s_p03bFormats[2]));
    QD3D12_P01Sample("p03b_mdr",double(s_p03bFormats[3]));
    QD3D12_P01Sample("p03b_extract_failures",double(s_p03bFailures));
    if(s_p04WaveSurfaces){
        QD3D12_P01Sample("p04f2_wave_surfaces",s_p04WaveSurfaces);
        QD3D12_P01Sample("p04f2_wave_vertices",s_p04WaveVertices);
    }
    s_p04WaveSurfaces=s_p04WaveVertices=0;
    s_p03bOpen=false;
}

static void RB_UpdateDrawSurfDXR(const drawSurf_t& draw, const orientationr_t& entityMatrix,
	int startVertex, int startIndex, unsigned startBatch)
{
	if (!draw.dxrMesh)
		return;
    if(R_P03BrushOwnershipActive() && R_GetModelByHandle(backEnd.currentEntity->e.hModel)->type==MOD_BRUSH) return;

	// The raster pose also depends on interpolation, torso pose and LOD.
	const surfaceType_t type = draw.surface->surfaceType;
	const bool animated = type == SF_MD3 || type == SF_MDC || type == SF_MDS || type == SF_MDR;
    // Main opaque scene ownership only: portal and post-lighting surfaces cannot
    // republish a stale ordinary instance. Alpha/translucent RT semantics are P04.
    if(animated && s_p03bCandidate && !s_p03bOpen){++s_p03bLate;return;}
	// Single-batch surfaces start at zero if their overflow check flushed the batch.
	if (tess.batchSerial != startBatch && (animated || type == SF_FACE || type == SF_TRIANGLES))
		startVertex = startIndex = 0;
    P03CEntry* stable=animated && s_p03bOpen && s_p03cMode?RB_P03CSelect(entityMatrix.modelMatrix):nullptr;
    trDXRMesh_t* mesh=stable?&stable->mesh:draw.dxrMesh;
	const unsigned tag=backEnd.currentEntity->e.p03IdentityTag;
    const bool actor=animated && backEnd.refdef.p03d2Stats.enabled==2 && DW_P03D2::tagged(tag) &&
        (tag&255u)>=DW_P03_ROLE_LEGS;
    const bool persistentNPC=actor && backEnd.refdef.p03d2Stats.persistent;
	const bool captured=RB_UpdateDXRMesh(mesh, backEnd.currentEntity->e.frame, draw.dxrSurfaceId,
		startVertex, tess.numVertexes, startIndex, tess.numIndexes, animated,animated && s_p03bCandidate,persistentNPC);
    if(animated && s_p03bCandidate && !captured){++s_p03bFailures;return;}
    RB_UpdateDXRInstance(mesh, draw.dxrSurfaceId, actor?GL_RAYTRACING_INSTANCE_HIDDEN_NPC:0, entityMatrix.modelMatrix);
    if(animated && s_p03bOpen){
        auto* surface=mesh->Surface(draw.dxrSurfaceId);
        if(surface && glRaytracingP03TouchAnimated(surface->dxrInstanceHandle)){
            ++s_p03bFormats[type==SF_MD3?0:type==SF_MDC?1:type==SF_MDS?2:3];
            if(persistentNPC && stable && stable->historyValid)++s_p03StableNPCSurfaces;
            RB_P03CPublish(stable);
        } else ++s_p03bFailures;
    }
}


// P03B.2: collect eligible late animated geometry before the first ray pass.
// This is a CPU tessellation-only pass. The normal sorted raster list is untouched.
static DW_P03B3::Exclusion RB_P03B3Classify(const shader_t* sh)
{
    using E=DW_P03B3::Exclusion;
    if(sh->remappedShader) sh=sh->remappedShader;
    if(sh->isSky) return E::sky;
    if(sh->polygonOffset) return E::overlay;
    if(R_DXRIsAdditiveEffect(sh)) return E::additive;
    bool hasStage=false;
    for(int i=0;i<sh->numUnfoggedPasses;++i){
        const auto* st=sh->stages[i];
        if(!st || !st->active || st->isDetail) continue;
        hasStage=true;
        const unsigned b=st->stateBits;
        if(DW_P03B2::lateProxy((b&GLS_DEPTHMASK_TRUE)!=0,(b&GLS_ATEST_BITS)!=0,
            (b&(GLS_SRCBLEND_BITS|GLS_DSTBLEND_BITS))!=0,false)) return E::eligible;
    }
    return hasStage?E::blendOrNoDepth:E::noStage;
}
bool RB_P03D23Eligible(const shader_t* shader){
    return shader && shader!=tr.shadowShader && shader->sort!=SS_STENCIL_SHADOW &&
           RB_P03B3Classify(shader)==DW_P03B3::Exclusion::eligible;
}
static unsigned s_d2Captured,s_d2Failed,s_d2Excluded,s_d2Bodies,s_d2Objects,s_d21Owners;
static bool s_d21Captured[MAX_CLIENTS]{};
static void RB_P03B2CollectLate(const drawSurf_t* draws,int count,bool offscreen=false)
{
    if(!s_p03bOpen || !s_p03b2Coverage) return;
    unsigned late=0,eligible=0,captured=0,excluded=0,failed=0;
    unsigned reason[9]{};
    unsigned formats[4]{};
    if(tess.numIndexes || tess.numVertexes || (r_bonesDebug && r_bonesDebug->integer)){
        QD3D12_P01Sample(offscreen?"p03b3_offscreen_skipped":"p03b2_prepass_skipped",1.0);return;
    }
    QD3D12CpuTimer timer(offscreen?"cpu_p03b3_offscreen_ms":"cpu_p03b2_late_geometry_ms");
    trRefEntity_t* previous=backEnd.currentEntity;
    const float originalTime=backEnd.refdef.floatTime;
    const orientationr_t oldOrientation=backEnd.or;
    for(int i=0;i<count;++i){
        const auto& draw=draws[i];
        if(!draw.dxrMesh || draw.dxrShadowOnly || !draw.surface) continue;
        const auto type=draw.surface->surfaceType;
        if(type!=SF_MD3 && type!=SF_MDC && type!=SF_MDS && type!=SF_MDR) continue;
        shader_t* shader;int entityNum,fogNum,dlighted,atiTess;
        R_DecomposeSort(draw.sort,&entityNum,&shader,&fogNum,&dlighted,&atiTess);
        if(!shader || (!offscreen && shader->sort<=SS_OPAQUE)) continue;
        ++late;
        using E=DW_P03B3::Exclusion;
        E why=RB_P03B3Classify(shader);
        if(entityNum<0 || entityNum>=backEnd.refdef.num_entities) why=E::invalidEntity;
        else if(shader==tr.shadowShader || shader->sort==SS_STENCIL_SHADOW) why=E::legacyShadow;
        const bool d2=offscreen && entityNum>=0 && entityNum<backEnd.refdef.num_entities &&
            DW_P03D2::tagged(backEnd.refdef.entities[entityNum].e.p03IdentityTag);
        if(why!=E::eligible){if(d2)++s_d2Excluded;++excluded;++reason[int(why)];continue;}
        auto* ent=&backEnd.refdef.entities[entityNum];
        if(ent->e.reType!=RT_MODEL || (ent->e.renderfx&(RF_FIRST_PERSON|RF_DEPTHHACK|RF_THIRD_PERSON))){
            ++excluded;++reason[int(E::invalidEntity)];continue;
        }
        ++eligible;
        backEnd.currentEntity=ent;
        backEnd.refdef.floatTime=originalTime-ent->e.shaderTime;
        R_RotateForEntity(ent,&backEnd.viewParms,&backEnd.or);
        orientationr_t transform;
        R_RotateForEntity(ent,nullptr,&transform);
        RB_BeginSurface(shader,fogNum);
        const unsigned batch=tess.batchSerial;
        const unsigned before=s_p03bFormats[0]+s_p03bFormats[1]+s_p03bFormats[2]+s_p03bFormats[3];
        rb_surfaceTable[type](draw.surface);
        RB_UpdateDrawSurfDXR(draw,transform,0,0,batch);
        const unsigned after=s_p03bFormats[0]+s_p03bFormats[1]+s_p03bFormats[2]+s_p03bFormats[3];
        if(after>before){++captured;++formats[type==SF_MD3?0:type==SF_MDC?1:type==SF_MDS?2:3];}else ++failed;
        if(d2){
            if(after>before){
                ++s_d2Captured;
                unsigned role=ent->e.p03IdentityTag&255u;
                if(role==DW_P03_ROLE_LEGS || role==DW_P03_ROLE_TORSO)++s_d2Bodies;
                if(role==DW_P03_ROLE_GENERAL)++s_d2Objects;
                const int owner=ent->e.p03EntityNumber;
                if(role==DW_P03_ROLE_LEGS && owner>=0 && owner<MAX_CLIENTS && !s_d21Captured[owner]){
                    s_d21Captured[owner]=true;++s_d21Owners;
                }
            }else ++s_d2Failed;
        }
        tess.numVertexes=tess.numIndexes=0;
    }
    backEnd.currentEntity=previous;
    backEnd.refdef.floatTime=originalTime;
    backEnd.or=oldOrientation;
    QD3D12_P01Sample(offscreen?"p03b3_offscreen_total":"p03b2_late_total",double(late));
    QD3D12_P01Sample(offscreen?"p03b3_offscreen_eligible":"p03b2_late_eligible",double(eligible));
    QD3D12_P01Sample(offscreen?"p03b3_offscreen_captured":"p03b2_late_captured",double(captured));
    QD3D12_P01Sample(offscreen?"p03b3_offscreen_excluded":"p03b2_late_excluded",double(excluded));
    QD3D12_P01Sample(offscreen?"p03b3_offscreen_failed":"p03b2_late_failed",double(failed));
    static const char* names[8]={"sky","overlay","additive","blend_or_no_depth","no_stage","legacy_shadow","invalid_entity","unsupported_surface"};
    for(int i=1;i<9;++i){
        char key[96];
        snprintf(key,sizeof(key),"p03b3_%s_excl_%s",offscreen?"offscreen":"late",names[i-1]);
        QD3D12_P01Sample(key,double(reason[i]));
    }
    if(offscreen){
        QD3D12_P01Sample("p03b3_offscreen_md3",double(formats[0]));
        QD3D12_P01Sample("p03b3_offscreen_mdc",double(formats[1]));
        QD3D12_P01Sample("p03b3_offscreen_mds",double(formats[2]));
        QD3D12_P01Sample("p03b3_offscreen_mdr",double(formats[3]));
    }
}

/*
==================
RB_UpdateDrawSurfFlags
==================
*/
// Material class is independent from the low two geometry bits in FP32 position.w.
// Classification uses shader metadata and conservative asset-name hints, never RGB brightness.
enum DXRSpecularClass {
    DXR_SPEC_UNKNOWN = 1, DXR_SPEC_STONE, DXR_SPEC_BRICK, DXR_SPEC_WOOD,
    DXR_SPEC_METAL, DXR_SPEC_FABRIC, DXR_SPEC_LEATHER, DXR_SPEC_WEAPON,
    DXR_SPEC_SNOW, DXR_SPEC_VEGETATION, DXR_SPEC_GLASS, DXR_SPEC_SNOW_STONE, DXR_SPEC_BARK,
    DXR_SPEC_CUTOUT_METAL, DXR_SPEC_POLISHED_DIELECTRIC
};
static_assert(GEOMETRY_FLAG_NONE == 0 && GEOMETRY_FLAG_SKELETAL == 1 &&
              GEOMETRY_FLAG_UNLIT == 2 && GEOMETRY_FLAG_METAL == 3,
              "Geometry bits must stay independent of material class");

static int RB_DXRClassifySpecular(shader_t *shader)
{
    if (shader->dxrSpecularClass)
        return shader->dxrSpecularClass;
    char name[MAX_QPATH];
    Q_strncpyz(name, shader->name, sizeof(name));
    for (char *p = name; *p; ++p)
    {
        if (*p >= 'A' && *p <= 'Z') *p = char(*p - 'A' + 'a');
        if (*p == '\\') *p = '/';
    }
    const char *leaf = strrchr(name, '/');
    leaf = leaf ? leaf + 1 : name;
    const bool player = strstr(name, "models/players/") == name;
    const bool weapon = strstr(name, "models/weapons2/") == name || strstr(name, "models/weapons/") == name;
    int material = DXR_SPEC_UNKNOWN;
    // Explicit surface metadata takes priority. Names are fallback hints, not physical measurements.
    if (shader->surfaceFlags & SURF_METAL)
        material = DXR_SPEC_METAL;
    else if (shader->surfaceFlags & SURF_WOOD)
        material = DXR_SPEC_WOOD;
    else if (shader->surfaceFlags & SURF_CARPET)
        material = DXR_SPEC_FABRIC;
    else if (strstr(leaf, "leather") || strstr(leaf, "glove") ||
             (weapon && strstr(leaf, "hand")))
        material = DXR_SPEC_LEATHER;
    else if (strstr(leaf, "cloth") || strstr(leaf, "fabric") || strstr(leaf, "flag") ||
             strstr(leaf, "carpet") || strstr(leaf, "uniform") ||
             (weapon && (strstr(leaf, "arm") || strstr(leaf, "legs"))))
        material = DXR_SPEC_FABRIC;
    else if (strstr(leaf, "wood") || strstr(leaf, "plank") || strstr(leaf, "timber"))
        material = DXR_SPEC_WOOD;
    else if (!player && (strstr(leaf, "metal") || strstr(leaf, "mdoor") ||
             strstr(leaf, "chain") || strstr(leaf, "grate") || strstr(leaf, "grille") ||
             strstr(leaf, "cage") || strstr(leaf, "iron") || strstr(leaf, "steel") ||
             strstr(leaf, "bars") || strstr(leaf, "spipe")))
        material = DXR_SPEC_METAL;
    else if (weapon && (strstr(leaf, "knife1a") || strstr(leaf, "gun11") ||
             strstr(leaf, "luger7") || strstr(leaf, "colt") || strstr(leaf, "silncer") ||
             strstr(leaf, "sten1") || strstr(leaf, "mauser") || strstr(leaf, "machinegun") ||
             strstr(leaf, "shell")))
        material = DXR_SPEC_WEAPON;
    else if (strstr(leaf, "brick"))
        material = DXR_SPEC_BRICK;
    else if (strstr(leaf, "stone") || strstr(leaf, "rock") || strstr(leaf, "plaster") ||
             strstr(name, "textures/stone/"))
        material = DXR_SPEC_STONE;
    else if (player)
        material = DXR_SPEC_FABRIC;
    const int previousMaterial = material;
    // Extend only the previously unknown dielectric family. Preserve every
    // existing known class and its optical response. These are material labels,
    // not PBR measurements; mixed materials stay conservative.
    if (material == DXR_SPEC_UNKNOWN && !shader->isSky &&
        !Q_stricmpn(name, "textures/", 9)) {
        if (shader->surfaceFlags & SURF_GLASS)
            material = DXR_SPEC_GLASS;
        else if (!Q_stricmpn(name, "textures/snow/s_castle_", 23) ||
                 !Q_stricmpn(name, "textures/snow/s_cathedrale_", 27))
            material = DXR_SPEC_SNOW_STONE;
        else if ((shader->surfaceFlags & SURF_SNOW) ||
                 !Q_stricmp(name, "textures/terrain/mxterra13_2"))
            material = DXR_SPEC_SNOW;
        else if (!Q_stricmpn(name, "textures/tree/branch", 20) ||
                 !Q_stricmpn(name, "textures/tree/weed_", 19))
            material = DXR_SPEC_VEGETATION;
        else if (!Q_stricmpn(name, "textures/tree/pine_trunk_", 25))
            material = DXR_SPEC_BARK;
        else if ((!Q_stricmpn(name, "textures/castle_wall/castle_", 28) && !strstr(leaf, "grid")) ||
                 !Q_stricmpn(name, "textures/cathedrale_wall/", 25) ||
                 !Q_stricmpn(name, "textures/broken_castle/wall_", 28) ||
                 !Q_stricmpn(name, "textures/rock/roc_", 18) ||
                 (!Q_stricmpn(name, "textures/crypt/crypt_", 21) &&
                  (strstr(leaf,"wall_") || strstr(leaf,"arch_") || strstr(leaf,"ceiling_") ||
                   strstr(leaf,"column_") || strstr(leaf,"floor_") || strstr(leaf,"pillar_") ||
                   strstr(leaf,"curvestep_"))) ||
                 strstr(leaf, "concrete"))
            material = DXR_SPEC_STONE;
    }
    // Use finalized render stages, not a texture name or alpha channel alone.
    // Alpha-test metal is a different optical representation even when its
    // gameplay surface flag is identical to an opaque iron bar.
    bool alphaTest=false, environment=false;
    for(int i=0;i<shader->numUnfoggedPasses && i<MAX_SHADER_STAGES;++i){
        const shaderStage_t* st=shader->stages[i];
        if(!st) continue;
        alphaTest |= (st->stateBits & GLS_ATEST_BITS)!=0;
        for(int b=0;b<NUM_TEXTURE_BUNDLES;++b)
            environment |= st->bundle[b].image[0] && st->bundle[b].tcGen==TCGEN_ENVIRONMENT_MAPPED;
    }
    const bool polishedFamily=(shader->surfaceFlags & SURF_CERAMIC)!=0 ||
        (!Q_stricmpn(name,"textures/chateau/",17) && !Q_stricmpn(leaf,"marble",6));
    const bool opaqueCandidate=!shader->isSky && shader->sort==SS_OPAQUE &&
        !(shader->surfaceFlags & SURF_GLASS);
    material=int(DW_VisualDefects::refine(unsigned(material),alphaTest,environment,polishedFamily,opaqueCandidate));
    shader->dxrSpecularClass = material;
    // Once per cached shader classification, reuse the existing audit switch.
    // Surface flags include legacy gameplay/footstep hints, not measured optical properties.
    if (r_dxrTextureAudit && r_dxrTextureAudit->integer) {
        const shaderStage_t* stage = shader->stages[0];
        const image_t* image0 = stage ? stage->bundle[0].image[0] : NULL;
        const image_t* image1 = stage ? stage->bundle[1].image[0] : NULL;
        ri.Printf(PRINT_ALL, "P02A_MATERIAL_CLASS shader=%s class=%d oldClass=%d flags=0x%x metal=%d wood=%d snow=%d grass=%d glass=%d carpet=%d sky=%d explicit=%d tex0=%s tex1=%s\n",
            shader->name, material, previousMaterial, (unsigned)shader->surfaceFlags,
            !!(shader->surfaceFlags & SURF_METAL), !!(shader->surfaceFlags & SURF_WOOD),
            !!(shader->surfaceFlags & SURF_SNOW), !!(shader->surfaceFlags & SURF_GRASS),
            !!(shader->surfaceFlags & SURF_GLASS), !!(shader->surfaceFlags & SURF_CARPET),
            (int)shader->isSky, (int)shader->explicitlyDefined,
            image0 ? image0->imgName : "-", image1 ? image1->imgName : "-");
    }
    return material;
}

static_assert(MAX_SHADERS<=2048,"P04B shader slot width");
static unsigned RB_P04Material(shader_t* sh){
    using namespace DW_P04B;
    if(!sh || unsigned(sh->index)>=MAX_SHADERS || tr.shaders[sh->index]!=sh)return 0;
    unsigned id=unsigned(sh->index)+1;
    if(sh->p04Class)return id;
    const unsigned optical=RB_DXRClassifySpecular(sh);
    unsigned bits=sh->isSky?unsigned(Sky):0u;
    Signature sig;
    sig.path(sh->name);sig.word(sh->surfaceFlags);sig.word(sh->contentFlags);
    sig.word(sh->numUnfoggedPasses);
    const char* base=nullptr;unsigned firstBlend=0;int lightHint=0;
    for(int i=0;i<sh->numUnfoggedPasses && i<MAX_SHADER_STAGES;i++){
        const auto* s=sh->stages[i];
        if(!s){sig.word(~0u);continue;}
        sig.word(s->stateBits);sig.word(s->rgbGen);sig.word(s->alphaGen);
        if(s->stateBits&GLS_ATEST_BITS)bits|=Cutout;
        if(s->stateBits&(GLS_SRCBLEND_BITS|GLS_DSTBLEND_BITS))bits|=Blend;
        if((s->stateBits&(GLS_SRCBLEND_BITS|GLS_DSTBLEND_BITS))==(GLS_SRCBLEND_ONE|GLS_DSTBLEND_ONE))bits|=Add;
        if(s->rgbGen==CGEN_VERTEX||s->rgbGen==CGEN_EXACT_VERTEX)bits|=Vertex;
        if(s->rgbGen==CGEN_WAVEFORM)bits|=Pulsed;
        for(int j=0;j<NUM_TEXTURE_BUNDLES;j++){
            const auto& b=s->bundle[j];
            if(!b.image[0]){sig.word(0);continue;}
            sig.word(1);sig.word(b.tcGen);sig.word(b.numTexMods);sig.word(b.numImageAnimations);
            sig.word(b.light);sig.word(b.isVideoMap);
            if(b.light>0){bits|=Emission;if(b.light>lightHint)lightHint=b.light;}
            if(b.isVideoMap)bits|=Video;
            if(b.tcGen==TCGEN_ENVIRONMENT_MAPPED)bits|=Environment;
            if(b.numTexMods)bits|=Transformed;
            if(b.numImageAnimations>1)bits|=Animated;
            if(b.isLightmap){bits|=Baked;sig.path("$lightmap");continue;}
            if(!base && b.tcGen!=TCGEN_ENVIRONMENT_MAPPED && b.image[0]->imgName[0]!='*'){
                base=b.image[0]->imgName;
                firstBlend=s->stateBits&(GLS_SRCBLEND_BITS|GLS_DSTBLEND_BITS);
            }
            for(int k=0;k<MAX_IMAGE_ANIMATIONS && (!k||k<b.numImageAnimations);k++)
                sig.path(b.image[k]?b.image[k]->imgName:"");
        }
    }
    unsigned f=sh->surfaceFlags;
    unsigned explicitClass=(f&SURF_GLASS)?11u:(f&SURF_METAL)?5u:(f&SURF_WOOD)?4u:
        (f&SURF_CARPET)?6u:(f&SURF_GRASS)?10u:(f&SURF_SNOW)&&optical!=12?9u:0u;
    sh->p04Class=classify(optical,explicitClass,bits,sh->name,base?base:"");
    const bool plus=firstBlend==(GLS_SRCBLEND_ONE|GLS_DSTBLEND_ONE) ||
        firstBlend==(GLS_SRCBLEND_SRC_ALPHA|GLS_DSTBLEND_ONE);
    const bool blended=firstBlend && firstBlend!=(GLS_SRCBLEND_ONE|GLS_DSTBLEND_ZERO) &&
        !((bits&Baked) && (firstBlend==(GLS_SRCBLEND_DST_COLOR|GLS_DSTBLEND_ZERO) ||
                           firstBlend==(GLS_SRCBLEND_ZERO|GLS_DSTBLEND_SRC_COLOR)));
    sh->p04Channels=DW_P04F::describe(sh->p04Class,bits,(sh->contentFlags&CONTENTS_WATER)!=0,
        sh->polygonOffset!=0,blended,plus,sh->name,base?base:"");
    sh->p04Signature=sig.value;sh->p04Features=bits;
    if(QD3D12_P01Enabled() && ri.Cvar_Get("dw_p04Audit","0",0)->integer)
        ri.Printf(PRINT_ALL,"P04B_MAT id=%u key=%08x%08x class=%u optical=%u features=%x flags=%x lm=%d passes=%d channels=%08x blend=%x lightHint=%d shader=%s base=%s\n",
            id,unsigned(sig.value>>32),unsigned(sig.value),sh->p04Class,optical,bits,f,sh->lightmapIndex,
            sh->numUnfoggedPasses,sh->p04Channels,firstBlend,lightHint,sh->name,base?base:"-");
    return id;
}

void RB_UpdateDrawSurfFlags(drawSurf_t* surf, shader_t *shader, bool firstPersonViewModel)
{
	GeometryFlag_t flag = surf->geoFlag;
	if (shader->stages[0] && shader->stages[0]->bundle[0].light > 0)
		flag = GEOMETRY_FLAG_UNLIT;
	else if (flag == GEOMETRY_FLAG_NONE && r_dxrMetalSpecular && r_dxrMetalSpecular->integer &&
		(shader->surfaceFlags & SURF_METAL))
		flag = GEOMETRY_FLAG_METAL;
	const int geometryBits = int(flag);
	const bool materialAware = r_dxrMaterialSpecular && r_dxrMaterialSpecular->integer != 0;
	const int material = materialAware && flag != GEOMETRY_FLAG_UNLIT ? RB_DXRClassifySpecular(shader) : 0;
	// The optical response remains the accepted P04A.1 policy. Use the
    // resolved shader from RB_BeginSurface for the new semantic record.
    unsigned flags=DW_VisualDefects::pack(unsigned(geometryBits),unsigned(material),firstPersonViewModel);
    unsigned id=RB_P04Material(tess.shader);
    unsigned semantic=id?tess.shader->p04Class:0;
    if(id)QD3D12_P04Bind(id,semantic,tess.shader->p04Channels);
    glGeometryFlagf(float(id?DW_P04B::draw(flags,id-1,semantic):flags));
}

void QD3D12_P01Fallback(const char* reason);

static qboolean RB_DXRShouldRenderLighting(void)
{
	if (r_dxr && !r_dxr->integer)
	{
		QD3D12_P01Fallback("disabled");
		return qfalse;
	}

	if (!glRaytracingLightingIsInitialized())
	{
		QD3D12_P01Fallback("lighting_not_initialized");
		return qfalse;
	}

	if (glRaytracingHasDeviceLost())
	{
		QD3D12_P01Fallback("device_lost");
		return qfalse;
	}

	return qtrue;
}

static glRaytracingLight_t RB_MakeDXRFill(bool ambient)
{
	const float radius = (r_dxrFallbackLightRadius && r_dxrFallbackLightRadius->value > 1.0f)
		? r_dxrFallbackLightRadius->value
		: 900.0f;
	const float intensity = (r_dxrFallbackLightIntensity && r_dxrFallbackLightIntensity->value > 0.0f)
		? r_dxrFallbackLightIntensity->value
		: 6.0f;

	if (ambient)
	{
		glRaytracingLight_t fill = {};
		fill.type = GL_RAYTRACING_LIGHT_TYPE_AMBIENT_FILL;
		fill.color = {1.00f, 0.96f, 0.90f};
		fill.intensity = intensity * 0.20f;
		fill.skipLegacyShadow = 1.0f;
		return fill;
	}

	const auto& origin = backEnd.refdef.dxrFillOrigin;
	glRaytracingLight_t light = glRaytracingLightingMakePointLight(
		origin[0], origin[1], origin[2],
		radius,
		1.00f, 0.96f, 0.90f,
		intensity);
	light.skipLegacyShadow = 1.0f;
	return light;
}

static glRaytracingEffectsOptions_t RB_BuildDXREffectsOptions(void)
{
	static uint32_t s_dxrEffectsFrameIndex = 0;
	glRaytracingEffectsOptions_t o = {};

	o.shadowsEnabled = r_dxrShadows ? (uint32_t)(r_dxrShadows->integer != 0) : 1u;
	o.shadowStrength = r_dxrShadowStrength ? r_dxrShadowStrength->value : 1.0f;
	o.shadowSamples = r_dxrShadowSamples ? (uint32_t)r_dxrShadowSamples->integer : 2u;
	o.shadowSoftness = r_dxrShadowSoftness ? r_dxrShadowSoftness->value : 0.75f;
	o.shadowMaxDistance = r_dxrShadowMaxDistance ? r_dxrShadowMaxDistance->value : 4096.0f;
	o.shadowCullMode = r_dxrShadowCullMode ? (uint32_t)r_dxrShadowCullMode->integer : 0u;
	o.contactShadows = r_dxrContactShadows ? (uint32_t)(r_dxrContactShadows->integer != 0) : 1u;
	o.contactShadowLength = r_dxrContactShadowLength ? r_dxrContactShadowLength->value : 96.0f;

	o.sunEnabled = r_dxrSun ? (uint32_t)(r_dxrSun->integer != 0) : 0u;
	o.sunIntensity = r_dxrSunIntensity ? r_dxrSunIntensity->value : 1.25f;
	o.sunAngularRadius = r_dxrSunAngularRadius ? r_dxrSunAngularRadius->value : 0.35f;
	o.sunSamples = r_dxrSunShadowSamples ? (uint32_t)r_dxrSunShadowSamples->integer : 2u;
	o.sunDirection[0] = r_dxrSunDirX ? r_dxrSunDirX->value : -0.45f;
	o.sunDirection[1] = r_dxrSunDirY ? r_dxrSunDirY->value : 0.25f;
	o.sunDirection[2] = r_dxrSunDirZ ? r_dxrSunDirZ->value : 0.86f;
	o.sunDirection[3] = 0.0f;
	o.sunColor[0] = r_dxrSunColorR ? r_dxrSunColorR->value : 1.0f;
	o.sunColor[1] = r_dxrSunColorG ? r_dxrSunColorG->value : 0.93f;
	o.sunColor[2] = r_dxrSunColorB ? r_dxrSunColorB->value : 0.82f;
	o.sunColor[3] = 1.0f;

	o.dynamicLightsEnabled = r_dxrDynamicLights ? (uint32_t)(r_dxrDynamicLights->integer != 0) : 1u;
	o.dynamicLightShadows = r_dxrDynamicLightShadows ? (uint32_t)(r_dxrDynamicLightShadows->integer != 0) : 1u;
	o.maxLights = r_dxrMaxLights ? (uint32_t)r_dxrMaxLights->integer : 16u;
	o.dynamicLightIntensityScale = r_dxrDynamicLightIntensityScale ? r_dxrDynamicLightIntensityScale->value : 1.0f;
	o.dynamicLightRadiusScale = r_dxrDynamicLightRadiusScale ? r_dxrDynamicLightRadiusScale->value : 1.0f;

	o.aoEnabled = r_dxrAO ? (uint32_t)(r_dxrAO->integer != 0) : 0u;
	o.aoSamples = r_dxrAOSamples ? (uint32_t)r_dxrAOSamples->integer : 4u;
	o.aoRadius = r_dxrAORadius ? r_dxrAORadius->value : 24.0f;
	o.aoStrength = r_dxrAOStrength ? r_dxrAOStrength->value : 0.45f;

	o.reflectionsEnabled = r_dxrReflections ? (uint32_t)(r_dxrReflections->integer != 0) : 0u;
	o.reflectionSamples = r_dxrReflectionSamples ? (uint32_t)r_dxrReflectionSamples->integer : 1u;
	o.reflectionStrength = r_dxrReflectionStrength ? r_dxrReflectionStrength->value : 0.18f;
	o.reflectionMaxDistance = r_dxrReflectionMaxDistance ? r_dxrReflectionMaxDistance->value : 1536.0f;
	o.reflectionRoughness = r_dxrReflectionRoughness ? r_dxrReflectionRoughness->value : 0.35f;

	o.giEnabled = r_dxrGI ? (uint32_t)(r_dxrGI->integer != 0) : 0u;
	o.giSamples = r_dxrGISamples ? (uint32_t)r_dxrGISamples->integer : 1u;
	o.giStrength = r_dxrGIStrength ? r_dxrGIStrength->value : 0.12f;
	o.giMaxDistance = r_dxrGIMaxDistance ? r_dxrGIMaxDistance->value : 256.0f;

	o.denoiserEnabled = r_dxrDenoiser ? (uint32_t)(r_dxrDenoiser->integer != 0) : 0u;
	o.denoiserRadius = r_dxrDenoiserRadius ? (uint32_t)r_dxrDenoiserRadius->integer : 1u;
	o.denoiserStrength = r_dxrDenoiserStrength ? r_dxrDenoiserStrength->value : 0.55f;
	o.denoiserDepthSigma = r_dxrDenoiserDepthSigma ? r_dxrDenoiserDepthSigma->value : 160.0f;
	o.denoiserNormalSigma = r_dxrDenoiserNormalSigma ? r_dxrDenoiserNormalSigma->value : 24.0f;

	o.temporalEnabled = r_dxrTemporal ? (uint32_t)(r_dxrTemporal->integer != 0) : 0u;
	o.temporalWeight = r_dxrTemporalWeight ? r_dxrTemporalWeight->value : 0.72f;
	o.temporalClamp = r_dxrTemporalClamp ? r_dxrTemporalClamp->value : 0.12f;
	o.temporalResetThreshold = r_dxrTemporalResetThreshold ? r_dxrTemporalResetThreshold->value : 0.02f;

	o.skyEnabled = r_dxrSky ? (uint32_t)(r_dxrSky->integer != 0) : 0u;
	o.skyStrength = r_dxrSkyStrength ? r_dxrSkyStrength->value : 0.45f;
	o.skySamples = r_dxrSkySamples ? (uint32_t)r_dxrSkySamples->integer : 2u;
	o.skyMaxDistance = r_dxrSkyMaxDistance ? r_dxrSkyMaxDistance->value : 8192.0f;

	o.specularEnabled = r_dxrSpecular ? (uint32_t)(r_dxrSpecular->integer != 0) : 1u;
	o.specularStrength = r_dxrSpecularStrength ? r_dxrSpecularStrength->value : 1.0f;
	o.specularPower = r_dxrSpecularPower ? r_dxrSpecularPower->value : 48.0f;
	o.shadowMinVisibility = r_dxrShadowMinVisibility ? r_dxrShadowMinVisibility->value : 0.04f;

	o.tonemapMode = r_dxrTonemap ? (uint32_t)r_dxrTonemap->integer : 0u;
	o.hdrWhitePoint = r_dxrHDRWhitePoint ? r_dxrHDRWhitePoint->value : 2.0f;
	o.bloomStrength = (r_dxrBloom && r_dxrBloom->integer && r_dxrBloomStrength)
		? r_dxrBloomStrength->value : 0.0f;
	o.bloomThreshold = r_dxrBloomThreshold ? r_dxrBloomThreshold->value : 1.1f;
	o.saturation = r_dxrSaturation ? r_dxrSaturation->value : 1.0f;
	o.contrast = r_dxrContrast ? r_dxrContrast->value : 1.0f;
	o.outputGamma = r_dxrOutputGamma ? r_dxrOutputGamma->value : 1.0f;
	o.frameIndex = s_dxrEffectsFrameIndex++;
	o.debugEffect = r_dxrDebugEffect ? (uint32_t)r_dxrDebugEffect->integer : 0u;
	return o;
}

static void RB_RunRaytracedLightingPass(void)
{
	static int s_lastDXRDebugPrintTime = 0;
    RB_P03BFinish(); // publish membership before any consuming ray dispatch

	if (backEnd.raytraceRendered || (backEnd.refdef.rdflags & RDF_SKYBOXPORTAL))
	{
		return;
	}

	backEnd.raytraceRendered = qtrue;
	if (!RB_DXRShouldRenderLighting())
	{
		// Keep persistent map lights. Frame lights expire even when no rays are traced.
		glRaytracingLightingClearLights(false);
		return;
	}

	glRaytracingSetCleanVisualSafetyOptions(
		r_dxrSafeMode ? r_dxrSafeMode->integer : 1,
		r_dxrErrorLimit ? r_dxrErrorLimit->integer : 2,
		r_dxrFenceWaitMs ? r_dxrFenceWaitMs->integer : 2500);

	if (r_dxrHistoryReset && r_dxrHistoryReset->integer)
	{
		glRaytracingLightingResetHistory();
		ri.Cvar_Set("r_dxrHistoryReset", "0");
	}

	const glRaytracingEffectsOptions_t effectsOptions = RB_BuildDXREffectsOptions();
	glRaytracingLightingSetEffectsOptions(&effectsOptions);
	glP02IndependentAlbedoui(r_dwP02IndependentAlbedo && (r_dwP02IndependentAlbedo->integer>=1 && r_dwP02IndependentAlbedo->integer<=3) ? (GLuint)r_dwP02IndependentAlbedo->integer : 0u);

	if (r_dxrShadowBias)
	{
		glRaytracingLightingSetShadowBias(r_dxrShadowBias->value);
	}

	if (r_dxrAmbientIntensity)
	{
		glRaytracingLightingSetAmbient(0.14f, 0.14f, 0.16f, r_dxrAmbientIntensity->value);
	}
	else
	{
		glRaytracingLightingSetAmbient(0.14f, 0.14f, 0.16f, 1.35f);
	}

	if (r_dxrExposure)
	{
		glRaytracingLightingSetExposure(r_dxrExposure->value);
	}
	else
	{
		glRaytracingLightingSetExposure(1.15f);
	}

	if (r_dxrLegacyBlend)
	{
		glRaytracingLightingSetLegacyBlend(r_dxrLegacyBlend->value);
	}
	else
	{
		glRaytracingLightingSetLegacyBlend(0.65f);
	}

	if (r_dxrDebugMode)
	{
		glRaytracingLightingSetDebugMode((uint32_t)r_dxrDebugMode->integer);
	}
	else
	{
		glRaytracingLightingSetDebugMode(0);
	}

	if (r_dxrFallbackLight && r_dxrFallbackLight->integer)
		glRaytracingLightingSetCameraFill(RB_MakeDXRFill(r_dxrFallbackLight->integer == 2));
	const bool localLightSelection = r_dxrLocalLightSelection && r_dxrLocalLightSelection->integer;
	glRaytracingLightingSetLocalLightSelection(localLightSelection);
	const float sceneLightGain = r_dxrSceneLightGain ? r_dxrSceneLightGain->value : 1.0f;
	glRaytracingLightingSetSceneLightGain(sceneLightGain);
	glRaytracingLightingSetCameraSpecular(r_dxrCameraSpecular ? r_dxrCameraSpecular->value : 1.0f,
		r_dxrCameraSpecularPower ? r_dxrCameraSpecularPower->value : 0.0f,
		r_dxrMaterialSpecular && r_dxrMaterialSpecular->integer != 0);
	// The experimental fill split is only supported by the current unshadowed profile.
	const bool allowIndependent = r_dxrFallbackLight && r_dxrFallbackLight->integer == 1 &&
		r_dxrShadows && !r_dxrShadows->integer &&
		r_dxrDynamicLightShadows && !r_dxrDynamicLightShadows->integer &&
		r_dxrContactShadows && !r_dxrContactShadows->integer &&
		!backEnd.refdef.p02LightCapture;
	const int requestedIndependent = r_dxrIndependentLighting ? r_dxrIndependentLighting->integer : 0;
	const uint32_t independent = allowIndependent && requestedIndependent >= 1 && requestedIndependent <= 4 ?
		(uint32_t)requestedIndependent : 0u;
	glRaytracingLightingSetIndependentMode(independent);
	static int lastIndependent = -1;
	if (lastIndependent != (int)independent)
	{
		if (QD3D12_P01Enabled()) ri.Printf(PRINT_ALL, "P02A_INDEPENDENT_LIGHT mode=%u sceneGain=%.2f\n", independent, sceneLightGain);
		lastIndependent = (int)independent;
	}

	if (r_dxrDebug && r_dxrDebug->integer)
	{
		const int now = ri.Milliseconds();
		if (now - s_lastDXRDebugPrintTime > 1000)
		{
			s_lastDXRDebugPrintTime = now;
			ri.Printf(PRINT_ALL,
				"DXR: meshes=%u instances=%u lights=%u fallback=%d radius=%.1f intensity=%.2f bias=%.4f ambient=%.2f legacy=%.2f exposure=%.2f debugMode=%d\n",
				glRaytracingGetMeshCount(),
				glRaytracingGetInstanceCount(),
				glRaytracingLightingGetLightCount(),
				r_dxrFallbackLight ? r_dxrFallbackLight->integer : 0,
				r_dxrFallbackLightRadius ? r_dxrFallbackLightRadius->value : 0.0f,
				r_dxrFallbackLightIntensity ? r_dxrFallbackLightIntensity->value : 0.0f,
				r_dxrShadowBias ? r_dxrShadowBias->value : 0.0f,
				r_dxrAmbientIntensity ? r_dxrAmbientIntensity->value : 0.0f,
				r_dxrLegacyBlend ? r_dxrLegacyBlend->value : 0.0f,
				r_dxrExposure ? r_dxrExposure->value : 0.0f,
				r_dxrDebugMode ? r_dxrDebugMode->integer : 0);
			ri.Printf(PRINT_ALL,
				"DXR LAB: shadows=%u samples=%u cull=%u contact=%u sun=%u dyn=%u maxLights=%u AO=%u refl=%u GI=%u denoise=%u temporal=%u debugEffect=%u\n",
				effectsOptions.shadowsEnabled,
				effectsOptions.shadowSamples,
				effectsOptions.shadowCullMode,
				effectsOptions.contactShadows,
				effectsOptions.sunEnabled,
				effectsOptions.dynamicLightsEnabled,
				effectsOptions.maxLights,
				effectsOptions.aoEnabled,
				effectsOptions.reflectionsEnabled,
				effectsOptions.giEnabled,
				effectsOptions.denoiserEnabled,
				effectsOptions.temporalEnabled,
				effectsOptions.debugEffect);
		}
	}

	glRaytracingSetCleanVisualPerformanceOptions(
		r_dxrAsyncSubmit ? r_dxrAsyncSubmit->integer : 1,
		r_dxrBuildInterval ? r_dxrBuildInterval->integer : 2,
		r_dxrDispatchInterval ? r_dxrDispatchInterval->integer : 1);

	// QD3D12_FlushQueuedBatches() in glLightScene submits prior raster work on
	// the same queue. A global glFinish here forces a full GPU idle every frame.
	if (r_dxrCpuSync && r_dxrCpuSync->integer)
		glFinish();
	if (backEnd.refdef.p02LightCapture && !backEnd.viewParms.isPortal)
	{
		const auto& scene = backEnd.refdef;
		const uint64_t frame = QD3D12_CurrentProfileStamp().frame;
		ri.Printf(PRINT_ALL,
			"P02_CAPTURE_VIEW frame=%llu time=%d origin=%.4f,%.4f,%.4f forward=%.5f,%.5f,%.5f up=%.5f,%.5f,%.5f fov=%.3f,%.3f\n",
			frame, scene.time, scene.vieworg[0], scene.vieworg[1], scene.vieworg[2],
			scene.viewaxis[0][0], scene.viewaxis[0][1], scene.viewaxis[0][2],
			scene.viewaxis[2][0], scene.viewaxis[2][1], scene.viewaxis[2][2], scene.fov_x, scene.fov_y);
		const auto ambient = RB_MakeDXRFill(true);
		glP02LightCapture_t capture = localLightSelection
			? glP02LightCapture_t{{{"prefix", ambient, false}, {"local", ambient, true}}}
			: glP02LightCapture_t{{{"point", RB_MakeDXRFill(false), false}, {"ambient", ambient, false}}};
		if (localLightSelection && sceneLightGain > 1.0f)
			capture = {{{"local", ambient, true}, {"boosted", ambient, true, sceneLightGain}}};
		glLightScene(&capture);
	}
	else
	{
		glLightScene();
	}
	glRaytracingLightingClearLights(false);
}

static void RB_UpdatePersonalShadows(const drawSurf_t* drawSurfs, int count)
{
	if (!r_dxr || !r_dxr->integer ||
		(backEnd.refdef.rdflags & (RDF_NOWORLDMODEL | RDF_SKYBOXPORTAL)))
		return;

	trRefEntity_t* previousEntity = backEnd.currentEntity;
	glRaytracingBeginPersonalShadows();
	backEnd.dxrPersonalShadow = true;
	for (int i = 0; i < count; ++i)
	{
		const drawSurf_t& draw = drawSurfs[i];
		if (!draw.dxrShadowOnly || !draw.dxrMesh)
			continue;

		shader_t* shader;
		int entityNum, fogNum, dlighted, atiTess;
		R_DecomposeSort(draw.sort, &entityNum, &shader, &fogNum, &dlighted, &atiTess);
		backEnd.currentEntity = &backEnd.refdef.entities[entityNum];
		orientationr_t worldTransform;
		R_RotateForEntity(backEnd.currentEntity, nullptr, &worldTransform);
		RB_BeginSurface(shader, fogNum);
		rb_surfaceTable[draw.surface->surfaceType](draw.surface);
		if (tess.numVertexes && tess.numIndexes)
		{
			RB_UpdateDXRMesh(draw.dxrMesh, backEnd.currentEntity->e.frame, draw.dxrSurfaceId,
				0, tess.numVertexes, 0, tess.numIndexes, true);
			RB_UpdateDXRInstance(draw.dxrMesh, draw.dxrSurfaceId,
				GL_RAYTRACING_INSTANCE_PERSONAL_SHADOW, worldTransform.modelMatrix);
		}
		tess.numVertexes = tess.numIndexes = 0;
	}
	backEnd.dxrPersonalShadow = false;
	glRaytracingEndPersonalShadows();
	backEnd.currentEntity = previousEntity;
}

/*
==================
RB_RenderDrawSurfList
==================
*/
// Ordinal zero is the original lookup. Additional, independently transformed
// colour layers are requested only for water in the F4 capture.
// Do not silently interpret an unsupported coordinate generator as mesh UV.
static P04DImage RB_P04Image(unsigned id,float time,unsigned ordinal){
    P04DImage out{};out.affine[0]=out.affine[4]=1.f;
    if(!id || id>unsigned(tr.numShaders) || id>MAX_SHADERS)return out;
    auto* sh=tr.shaders[id-1];
    if(!sh || unsigned(sh->index)+1!=id)return out;
    if(!sh->p04Class)RB_P04Material(sh);
    out.channels=sh->p04Channels;
    time-=sh->timeOffset;
    if(sh->clampTime && time>sh->clampTime)time=sh->clampTime;
    char path[MAX_QPATH]{};
    for(unsigned j=0;j+1<sizeof(path) && sh->name[j];++j){
        char c=sh->name[j];
        path[j]=c=='\\'?'/':(c>='A' && c<='Z'?char(c+32):c);
    }
    if(sh->polygonOffset || strstr(path,"decals/"))out.flags|=8;
    if(strstr(path,"models/players/"))out.flags|=1u<<20;
    // Observation groups only. No name-based change to intersection policy.
    if(strstr(path,"furniture/") || strstr(path,"chair"))out.flags|=1u<<21;
    if(strstr(path,"tree/") || strstr(path,"plants/") || strstr(path,"foliage"))out.flags|=1u<<28;
    if(strstr(path,"fence") || strstr(path,"mesh_") || strstr(path,"grate") || strstr(path,"grill"))out.flags|=1u<<22;
    if(strstr(path,"weapons") || strstr(path,"/weapon/"))out.flags|=128;
    if(sh->numDeforms)out.flags|=256;
    const bool water=(sh->contentFlags&CONTENTS_WATER)!=0;
    if(water)out.flags|=0x40000000u;
    unsigned layer=0;
    for(int i=0;i<sh->numUnfoggedPasses && i<MAX_SHADER_STAGES;++i){
        const auto* stage=sh->stages[i];if(!stage || !stage->active)continue;
        for(const auto& bundle:stage->bundle){
            if(bundle.isLightmap || !bundle.image[0])continue;
            if(bundle.tcGen==TCGEN_ENVIRONMENT_MAPPED){
                if(water){out.flags|=64;return out;}
                continue;
            }
            if(layer++!=ordinal)continue;
            if(ordinal){
                unsigned blend=stage->stateBits&(GLS_SRCBLEND_BITS|GLS_DSTBLEND_BITS);
                if(!water || ordinal>2 || blend!=(GLS_SRCBLEND_DST_COLOR|GLS_DSTBLEND_ONE) ||
                   stage->rgbGen!=CGEN_IDENTITY || (stage->stateBits&GLS_ATEST_BITS) ||
                   bundle.tcGen!=TCGEN_TEXTURE){
                    out.flags|=64;return out;
                }
            }
            // Unsupported water passes must never be presented as a complete lookup.
            if(water && (bundle.tcGen!=TCGEN_TEXTURE || stage->rgbGen!=CGEN_IDENTITY)){
                out.flags|=64;return out;
            }
            const unsigned test=(stage->stateBits&GLS_ATEST_BITS)>>28;
            if(test){
                out.flags|=16u|(test<<16);
                switch(stage->alphaGen){
                case AGEN_VERTEX:out.flags|=1u<<25;break;
                case AGEN_ONE_MINUS_VERTEX:out.flags|=(1u<<25)|(1u<<26);break;
                case AGEN_CONST:out.flags|=1u<<27;out.constantAlpha=stage->constantColor[3]/255.f;break;
                case AGEN_IDENTITY:case AGEN_SKIP:break;
                default:out.flags|=1u<<23;break;
                }
            }
            if(stage->stateBits&GLS_DEPTHMASK_TRUE)out.flags|=1u<<19;
            if(stage->stateBits&(GLS_SRCBLEND_BITS|GLS_DSTBLEND_BITS))out.flags|=32;
            if(bundle.tcGen==TCGEN_VECTOR){
                memcpy(out.vectors,bundle.tcGenVectors,sizeof(out.vectors));out.flags|=1u<<29;
            }
            if(bundle.isVideoMap || (bundle.tcGen!=TCGEN_TEXTURE && bundle.tcGen!=TCGEN_VECTOR) || bundle.numImageAnimations>MAX_IMAGE_ANIMATIONS){
                out.flags|=64;return out;
            }
            int index=0;
            if(bundle.numImageAnimations>1){
                index=myftol(time*bundle.imageAnimationSpeed*FUNCTABLE_SIZE);
                index>>=FUNCTABLE_SIZE2;
                index=(index<0?0:index)%bundle.numImageAnimations;
                out.flags|=512;
            }
            const auto* image=bundle.image[index];
            if(!image || image==tr.defaultImage || image->imgName[0]=='*'){
                out.flags|=1u<<24;return out;
            }
            float coords[3][2]={{0,0},{1,0},{0,1}};
            for(int j=0;j<bundle.numTexMods;j++){
                const auto& m=bundle.texMods[j];if(m.type==TMOD_NONE)break;
                for(auto& q:coords){
                    float x=q[0],y=q[1];
                    switch(m.type){
                    case TMOD_SCROLL:
                        for(int k=0;k<2;k++){float v=time*m.scroll[k];q[k]+=v-floorf(v);}break;
                    case TMOD_STRETCH:{
                        const auto& wave=m.wave;
                        const float* table=nullptr;
                        switch(wave.func){
                        case GF_SIN:table=tr.sinTable;break;
                        case GF_SQUARE:table=tr.squareTable;break;
                        case GF_TRIANGLE:table=tr.triangleTable;break;
                        case GF_SAWTOOTH:table=tr.sawToothTable;break;
                        case GF_INVERSE_SAWTOOTH:table=tr.inverseSawToothTable;break;
                        default:out.flags|=64;return out;
                        }
                        int idx=myftol((wave.phase+time*wave.frequency)*FUNCTABLE_SIZE)&FUNCTABLE_MASK;
                        if(!DW_P04E2::stretch(q,wave.base+table[idx]*wave.amplitude)){out.flags|=64;return out;}
                        out.flags|=0x80000000u;
                        break;
                    }
                    case TMOD_ROTATE:{
                        const int a=int(-m.rotateSpeed*time*(FUNCTABLE_SIZE/360.f));
                        const float sn=tr.sinTable[a&FUNCTABLE_MASK],cs=tr.sinTable[(a+FUNCTABLE_SIZE/4)&FUNCTABLE_MASK];
                        q[0]=(x-.5f)*cs-(y-.5f)*sn+.5f;
                        q[1]=(x-.5f)*sn+(y-.5f)*cs+.5f;break;
                    }
                    case TMOD_SCALE:q[0]*=m.scale[0];q[1]*=m.scale[1];break;
                    case TMOD_TRANSFORM:
                        for(int k=0;k<2;k++)q[k]=x*m.matrix[0][k]+y*m.matrix[1][k]+m.translate[k];break;
                    default:out.flags|=64;return out;
                    }
                }
            }
            for(int k=0;k<2;k++){
                out.affine[k*3]=coords[1][k]-coords[0][k];
                out.affine[k*3+1]=coords[2][k]-coords[0][k];
                out.affine[k*3+2]=coords[0][k];
            }
            out.texture=image->texnum;
            return out;
        }
    }
    return out;
}
void RB_RenderDrawSurfList( drawSurf_t *drawSurfs, int numDrawSurfs ) {
    glRaytracingSetCombatPerfMode(unsigned(ri.Cvar_Get("dw_p02CombatPerf", "0", 0)->integer));
    glRaytracingSetFramePacingMode(unsigned(ri.Cvar_Get("dw_p02FramePacing", "0", 0)->integer));
	shader_t        *shader, *oldShader;
	int fogNum, oldFogNum;
	int entityNum, oldEntityNum;
	int dlighted, oldDlighted;
	qboolean depthRange, oldDepthRange;
	int i;
	drawSurf_t      *drawSurf;
	int oldSort;
	int oldGeoFlag = -1;
	bool oldFirstPersonViewModel = false;
	const bool materialAware = r_dxrMaterialSpecular && r_dxrMaterialSpecular->integer != 0;
	float originalTime;
	int oldNumVerts, oldNumIndex;
//GR - tessellation flag
	int atiTess = 0, oldAtiTess;
#ifdef __MACOS__
	int macEventTime;

	Sys_PumpEvents();       // crutch up the mac's limited buffer queue size

	// we don't want to pump the event loop too often and waste time, so
	// we are going to check every shader change
	macEventTime = ri.Milliseconds() + MAC_EVENT_PUMP_MSEC;
#endif

	Mat4 view, proj, viewProj, invViewProj;

	RB_BuildViewMatrixFromRefdef(&backEnd.refdef, &view);
	memcpy(proj.m, backEnd.viewParms.projectionMatrix, sizeof(float) * 16);
	Mat4 invViewMatrix;	
	Mat4::Invert(&view, &invViewMatrix);
	viewProj = Mat4::Multiply(proj, view);
	Mat4::Invert(&viewProj, &invViewProj);

	glRaytracingLightingSetInvViewMatrix(invViewMatrix.m);
	glRaytracingLightingSetInvViewProjMatrix(invViewProj.m);
	glRaytracingLightingSetCameraPosition(
		backEnd.refdef.vieworg[0],
		backEnd.refdef.vieworg[1],
		backEnd.refdef.vieworg[2]);

	// Main-view camera motion evidence, in the existing diagnostic telemetry.
	// Exclude portal and skybox views, which have unrelated camera origins.
	if(QD3D12_P01Enabled() && !backEnd.viewParms.isPortal &&
		!(backEnd.refdef.rdflags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL))){
		const auto& scene=backEnd.refdef;
		const auto& fog=glfogsettings[FOG_CURRENT];
		QD3D12_P01Sample("p02b7g2_zfar",double(backEnd.viewParms.zFar));
		QD3D12_P01Sample("p02b7g2_drawsurfs",double(numDrawSurfs));
		QD3D12_P01Sample("p02b7g2_fog_active",double(r_wolffog->integer && glfogNum>FOG_NONE && fog.registered));
		QD3D12_P01Sample("p02b7g2_fog_end",double(fog.end));
		QD3D12_P01Sample("p02b7b_view_x",double(scene.vieworg[0]));
		QD3D12_P01Sample("p02b7b_view_y",double(scene.vieworg[1]));
		QD3D12_P01Sample("p02b7b_view_z",double(scene.vieworg[2]));
		QD3D12_P01Sample("p02b7b_view_fx",double(scene.viewaxis[0][0]));
		QD3D12_P01Sample("p02b7b_view_fy",double(scene.viewaxis[0][1]));
		QD3D12_P01Sample("p02b7b_view_fz",double(scene.viewaxis[0][2]));
	}
	// Capture-only camera and projection evidence for stationary shimmer.
	if(QD3D12_IsFinalCaptureRequested() && !backEnd.viewParms.isPortal){
		const auto& scene=backEnd.refdef;
		ri.Printf(PRINT_ALL,"P02B7_VIEW frame=%llu time=%d origin=%.6f,%.6f,%.6f forward=%.7f,%.7f,%.7f up=%.7f,%.7f,%.7f fov=%.4f,%.4f zfar=%g proj8=%g proj9=%g proj10=%g proj14=%g\n",
			(unsigned long long)QD3D12_CurrentProfileStamp().frame,scene.time,scene.vieworg[0],scene.vieworg[1],scene.vieworg[2],
			scene.viewaxis[0][0],scene.viewaxis[0][1],scene.viewaxis[0][2],scene.viewaxis[2][0],scene.viewaxis[2][1],scene.viewaxis[2][2],
			scene.fov_x,scene.fov_y,backEnd.viewParms.zFar,proj.m[8],proj.m[9],proj.m[10],proj.m[14]);
	}
	if(QD3D12_IsFinalCaptureRequested() && !backEnd.viewParms.isPortal){
		const auto& fog=glfogsettings[FOG_CURRENT];
		ri.Printf(PRINT_ALL,"P02B7G2_VIEW frame=%llu mode=%d registered=%d near=%g far=%g density=%g rgb=%g,%g,%g zfar=%g portalSky=%d drawsky=%d clear=%d draws=%d\n",
			(unsigned long long)QD3D12_CurrentProfileStamp().frame,int(fog.mode),int(fog.registered),
			fog.start,fog.end,fog.density,fog.color[0],fog.color[1],fog.color[2],backEnd.viewParms.zFar,
			int(skyboxportal),int(fog.drawsky),int(fog.clearscreen),numDrawSurfs);
	}
	// save original time for entity shader offsets
	originalTime = backEnd.refdef.floatTime;

	// clear the z buffer, set the modelview, etc
	RB_BeginDrawingView();
	RB_UpdatePersonalShadows(drawSurfs, numDrawSurfs);
    RB_P03BFinish();
    const int p03bMode=ri.Cvar_Get("dw_p03Animated","0",0)->integer;
    s_p03bCandidate=(p03bMode>=1 && p03bMode<=3) && !glConfig.smpActive;
    s_p03b2Coverage=s_p03bCandidate && p03bMode>=2;
    s_p03b3Coverage=s_p03bCandidate && p03bMode==3;
    s_p03cMode=false;s_p03c2Mode=false;
    s_p03bLate=s_p03bFailures=0;
    for(auto& count:s_p03bFormats) count=0;
    const bool mainGeometryView=!(backEnd.refdef.rdflags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL)) && !backEnd.viewParms.isPortal;
    // glClear in RB_BeginDrawingView can open the frame. Bind the probe
    // afterwards, using the same modelview as the raster world draw.
    if(mainGeometryView) s_p04Motion.begin(backEnd.viewParms.frameCount,backEnd.refdef.time);
    if(QD3D12_P01Enabled()){
        const bool audit=mainGeometryView && ri.Cvar_Get("dw_p04Audit","0",0)->integer==1;
        Mat4 rasterView;
        memcpy(rasterView.m,backEnd.viewParms.world.modelMatrix,sizeof(rasterView.m));
        const Mat4 rasterVP=Mat4::Multiply(proj,rasterView);
        QD3D12_P04View(rasterVP.m,audit,r_dxrDebugMode && r_dxrDebugMode->integer==6);
        if(audit && r_dxrDebugMode && r_dxrDebugMode->integer==6){
            const auto& vp=backEnd.viewParms;
            glRaytracingP04ViewData(RB_P04Image,originalTime,&backEnd.refdef.viewaxis[0][0],
                2.0f/(fabsf(proj.m[0])*vp.viewportWidth),2.0f/(fabsf(proj.m[5])*vp.viewportHeight));
        }
        if(audit)QD3D12_P01Sample("p04a_debug",r_dxrDebugMode?double(r_dxrDebugMode->integer):0.0);
    }
    if(mainGeometryView && r_dxr && r_dxr->integer){
        QD3D12_P01Sample("p03b_mode",s_p03bCandidate?1.0:0.0);
        QD3D12_P01Sample("p03b2_mode",s_p03b2Coverage?1.0:0.0);
        QD3D12_P01Sample("p03b3_mode",s_p03b3Coverage?1.0:0.0);
        QD3D12_P01Sample("p03a_mode",R_P03BrushOwnershipActive()?1.0:0.0);
        QD3D12_P01Sample("p03b_debug",r_dxrDebugEffect?double(r_dxrDebugEffect->integer):0.0);
        const int identityMode=ri.Cvar_Get("dw_p03Identity","0",0)->integer;
        s_p03cMode=s_p03b3Coverage && (identityMode==1 || identityMode==2);
        s_p03c2Mode=s_p03cMode && identityMode==2;
        QD3D12_P01Sample("p03c2_mode",s_p03c2Mode?1.0:0.0);
        QD3D12_P01Sample("p03c_mode",s_p03cMode?1.0:0.0);
        if(s_p03cMode){++s_p03cEpoch;s_p03cStats=P03CStats{};}
        if(s_p03bCandidate){glRaytracingP03BeginAnimated();s_p03bOpen=true;}
        s_d2Captured=s_d2Failed=s_d2Excluded=s_d2Bodies=s_d2Objects=s_d21Owners=s_p03StableNPCSurfaces=0;
        memset(s_d21Captured,0,sizeof(s_d21Captured));
        if(s_p03b2Coverage) RB_P03B2CollectLate(drawSurfs,numDrawSurfs);
        if(s_p03b3Coverage){
            QD3D12_P01Sample("p03b3_offscreen_queued",double(backEnd.viewParms.p03b3Count));
            QD3D12_P01Sample("p03b3_offscreen_dropped",double(backEnd.viewParms.p03b3Dropped));
            if(backEnd.viewParms.p03b3Count>0 && backEnd.viewParms.p03b3Offscreen)
                RB_P03B2CollectLate(backEnd.viewParms.p03b3Offscreen,backEnd.viewParms.p03b3Count,true);
            const auto& stats=backEnd.refdef.p03d2Stats;
            QD3D12_P01Sample("p03d2_enabled",double(stats.enabled));
            QD3D12_P01Sample("p03d21_body_owners",double(s_d21Owners));
            QD3D12_P01Sample("p03d22_persistent",double(stats.persistent));
            QD3D12_P01Sample("p03d23_complete",double(stats.complete));
            QD3D12_P01Sample("p03d23_returning",double(stats.returning));
            QD3D12_P01Sample("p03d23_filtered",double(backEnd.viewParms.p03Filtered));
            QD3D12_P01Sample("p03d23_replaced",double(backEnd.viewParms.p03Replaced));
            QD3D12_P01Sample("p03d23_body_lost",double(backEnd.viewParms.p03BodyLost));
            QD3D12_P01Sample("p03d23_rejected_body",double(stats.rejectedBody));
            QD3D12_P01Sample("p03d23_rejected_object",double(stats.rejectedObject));
            QD3D12_P01Sample("p03d23_rejected_extra",double(stats.rejectedExtra));
            QD3D12_P01Sample("p03d22_carried",double(stats.carried));
            QD3D12_P01Sample("p03d22_continued",double(stats.continued));
            QD3D12_P01Sample("p03d22_restarted",double(stats.restarted));
            QD3D12_P01Sample("p03d22_history_surfaces",double(s_p03StableNPCSurfaces));
            QD3D12_P01Sample("p03d21_marked",double(stats.marked));
            QD3D12_P01Sample("p03d21_unproven",double(stats.unproven));
            QD3D12_P01Sample("p03d21_blocked",double(stats.blocked));
            QD3D12_P01Sample("p03d21_hiddeneligible",double(stats.hiddenEligible));
            QD3D12_P01Sample("p03d21_hiddensubmitted",double(stats.hiddenSubmitted));
            QD3D12_P01Sample("p03d21_deferred",double(stats.deferred));
            QD3D12_P01Sample("p03d2_eligible",double(stats.eligible));
            QD3D12_P01Sample("p03d2_selected",double(stats.selected));
            QD3D12_P01Sample("p03d2_dropped",double(stats.dropped));
            QD3D12_P01Sample("p03d2_invalid",double(stats.invalid));
            QD3D12_P01Sample("p03d2_duplicate",double(stats.duplicate));
            QD3D12_P01Sample("p03d2_unresolved",double(stats.unresolved));
            QD3D12_P01Sample("p03d2_npc",double(stats.npc));
            QD3D12_P01Sample("p03d2_objectssent",double(stats.objectsSent));
            QD3D12_P01Sample("p03d2_submitted",double(stats.submitted));
            QD3D12_P01Sample("p03d2_rejected",double(stats.rejected));
            QD3D12_P01Sample("p03d2_partlimit",double(stats.partLimit));
            QD3D12_P01Sample("p03d2_captured_surfaces",double(s_d2Captured));
            QD3D12_P01Sample("p03d2_failed_surfaces",double(s_d2Failed));
            QD3D12_P01Sample("p03d2_excluded_surfaces",double(s_d2Excluded));
            QD3D12_P01Sample("p03d2_bodies_surfaces",double(s_d2Bodies));
            QD3D12_P01Sample("p03d2_objects_surfaces",double(s_d2Objects));
        }
    }
    if(r_dxr && r_dxr->integer && !glConfig.smpActive && !backEnd.viewParms.isPortal && !(backEnd.refdef.rdflags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL)))
        R_P03SyncBrushInstances(backEnd.refdef);

	// draw everything
	oldEntityNum = -1;
	backEnd.currentEntity = &tr.worldEntity;
	oldShader = NULL;
	oldFogNum = -1;
	oldDepthRange = qfalse;
	oldDlighted = qfalse;
	oldSort = -1;
	depthRange = qfalse;
// GR - tessellation also forces to draw everything
	oldAtiTess = -1;

	backEnd.pc.c_surfaces += numDrawSurfs;

	orientationr_t entityMatrix;
	for ( i = 0, drawSurf = drawSurfs ; i < numDrawSurfs ; i++, drawSurf++ ) {
		if (drawSurf->dxrShadowOnly)
			continue;

		if ( drawSurf->sort == oldSort && (!materialAware || int(drawSurf->geoFlag) == oldGeoFlag) ) {
			// fast path, same as previous sort
			oldNumVerts = tess.numVertexes;
			oldNumIndex = tess.numIndexes;
			const unsigned startBatch = tess.batchSerial;

			rb_surfaceTable[ drawSurf->surface->surfaceType ]( drawSurf->surface );
		
			RB_UpdateDrawSurfDXR(*drawSurf, entityMatrix, oldNumVerts, oldNumIndex, startBatch);
/*
			// RF, convert the newly created vertexes into dust particles, and overwrite
			if (backEnd.currentEntity->e.reFlags & REFLAG_ZOMBIEFX) {
				RB_ZombieFX( 0, drawSurf, oldNumVerts, oldNumIndex );
			}
			else if (backEnd.currentEntity->e.reFlags & REFLAG_ZOMBIEFX2) {
				RB_ZombieFX( 1, drawSurf, oldNumVerts, oldNumIndex );
			}
*/
			continue;
		}
		oldSort = drawSurf->sort;
// GR - also extract tesselation flag
		R_DecomposeSort( drawSurf->sort, &entityNum, &shader, &fogNum, &dlighted, &atiTess );
		const bool firstPersonViewModel = entityNum != ENTITYNUM_WORLD &&
			(backEnd.refdef.entities[entityNum].e.renderfx & (RF_FIRST_PERSON | RF_DEPTHHACK)) ==
			(RF_FIRST_PERSON | RF_DEPTHHACK);

		//
		// change the tess parameters if needed
		// a "entityMergable" shader is a shader that can have surfaces from seperate
		// entities merged into a single batch, like smoke and blood puff sprites
		if ( shader != oldShader || fogNum != oldFogNum || dlighted != oldDlighted
			 || (materialAware && int(drawSurf->geoFlag) != oldGeoFlag)
			 || (firstPersonViewModel != oldFirstPersonViewModel)
// GR - force draw on tessellation flag change
			 || ( atiTess != oldAtiTess )
			 || ( entityNum != oldEntityNum && !shader->entityMergable ) ) {
			if ( oldShader != NULL ) {
#ifdef __MACOS__    // crutch up the mac's limited buffer queue size
				int t;

				t = ri.Milliseconds();
				if ( t > macEventTime ) {
					macEventTime = t + MAC_EVENT_PUMP_MSEC;
					Sys_PumpEvents();
				}
#endif
// GR - pass tessellation flag to the shader command
//		make sure to use oldAtiTess!!!
				tess.ATI_tess = ( oldAtiTess == ATI_TESS_TRUFORM );
				
				RB_EndSurface();
			}
			RB_BeginSurface( shader, fogNum );
			RB_UpdateDrawSurfFlags(drawSurf, shader, firstPersonViewModel);
			oldGeoFlag = int(drawSurf->geoFlag);
			oldFirstPersonViewModel = firstPersonViewModel;

			oldShader = shader;
			oldFogNum = fogNum;
			oldDlighted = dlighted;
// GR - update old tessellation flag
			oldAtiTess = atiTess;
		}

// jmarshall - in non skyportal passes we want to render raytracing, but just before the first blending passes.
		if (shader->sort > SS_OPAQUE) {
			RB_RunRaytracedLightingPass();
		}
// jmarshall end
		//
		// change the modelview matrix if needed
		//
		if ( entityNum != oldEntityNum ) {
			depthRange = qfalse;

			if ( entityNum != ENTITYNUM_WORLD ) {
				backEnd.currentEntity = &backEnd.refdef.entities[entityNum];
				backEnd.refdef.floatTime = originalTime - backEnd.currentEntity->e.shaderTime;

				// we have to reset the shaderTime as well otherwise image animations start
				// from the wrong frame
//				tess.shaderTime = backEnd.refdef.floatTime - tess.shader->timeOffset;

				// set up the transformation matrix
				R_RotateForEntity( backEnd.currentEntity, &backEnd.viewParms, &backEnd.or );

				// set up the dynamic lighting if needed
				if ( backEnd.currentEntity->needDlights ) {
					R_TransformDlights( backEnd.refdef.num_dlights, backEnd.refdef.dlights, &backEnd.or );
				}

				if ( backEnd.currentEntity->e.renderfx & RF_DEPTHHACK ) {
					// hack the depth range to prevent view model from poking into walls
					depthRange = qtrue;
				}

				R_RotateForEntity(backEnd.currentEntity, NULL, &entityMatrix);
			} else {
				backEnd.currentEntity = &tr.worldEntity;
				backEnd.refdef.floatTime = originalTime;
				backEnd.or = backEnd.viewParms.world;

				// we have to reset the shaderTime as well otherwise image animations on
				// the world (like water) continue with the wrong frame
//				tess.shaderTime = backEnd.refdef.floatTime - tess.shader->timeOffset;
				R_RotateForEntity(NULL, NULL, &entityMatrix);
				R_TransformDlights( backEnd.refdef.num_dlights, backEnd.refdef.dlights, &backEnd.or );
			}

			glLoadMatrixf( backEnd.or.modelMatrix );
			glLoadModelMatrixf(entityMatrix.modelMatrix);
            if(mainGeometryView) s_p04Motion.select(entityNum,proj);

			//
			// change depthrange if needed
			//
			if ( oldDepthRange != depthRange ) {
				if ( depthRange ) {
					glDepthRange( 0, 0.3 );
				} else {
					glDepthRange( 0, 1 );
				}
				oldDepthRange = depthRange;
			}

			oldEntityNum = entityNum;
		}

		// RF, ZOMBIEFX, store the tess indexes, so we can grab the calculated
		// vertex positions and normals, and convert them into dust particles
		oldNumVerts = tess.numVertexes;
		oldNumIndex = tess.numIndexes;
		const unsigned startBatch = tess.batchSerial;

		// add the triangles for this surface
		rb_surfaceTable[ drawSurf->surface->surfaceType]( drawSurf->surface );

		RB_UpdateDrawSurfDXR(*drawSurf, entityMatrix, oldNumVerts, oldNumIndex, startBatch);

		// RF, convert the newly created vertexes into dust particles, and overwrite
		if ( backEnd.currentEntity->e.reFlags & REFLAG_ZOMBIEFX ) {
			RB_ZombieFX( 0, drawSurf, oldNumVerts, oldNumIndex );
		} else if ( backEnd.currentEntity->e.reFlags & REFLAG_ZOMBIEFX2 )     {
			RB_ZombieFX( 1, drawSurf, oldNumVerts, oldNumIndex );
		}
	}

	// draw the contents of the last shader batch
	if ( oldShader != NULL ) {
// GR - pass tessellation flag to the shader command
//		make sure to use oldAtiTess!!!
		tess.ATI_tess = ( oldAtiTess == ATI_TESS_TRUFORM );

		RB_EndSurface();
		glGeometryFlagf(GEOMETRY_FLAG_NONE);
		glLoadModelMatrixf(NULL);
	}

	QD3D12_P04Motion(nullptr,false);
    // go back to the world modelview matrix
	backEnd.currentEntity = &tr.worldEntity;
	backEnd.refdef.floatTime = originalTime;
	backEnd.or = backEnd.viewParms.world;
	R_TransformDlights( backEnd.refdef.num_dlights, backEnd.refdef.dlights, &backEnd.or );

	glLoadMatrixf( backEnd.viewParms.world.modelMatrix );
	if ( depthRange ) {
		glDepthRange( 0, 1 );
	}

	// (SA) draw sun
	RB_DrawSun();


	// darken down any stencil shadows
	RB_ShadowFinish();

	// add light flares on lights that aren't obscured
	RB_RenderFlares();

	if(mainGeometryView && s_p03bCandidate) QD3D12_P01Sample("p03b_late_animated",double(s_p03bLate));
	// Some RTCW views have no transparent batch.  In that case the shader-sort
	// hook above never fires, so execute DXR before 2D UI commands.
	RB_RunRaytracedLightingPass();
    if(mainGeometryView && QD3D12_P01Enabled()) QD3D12_P04Finish();

#ifdef __MACOS__
	Sys_PumpEvents();       // crutch up the mac's limited buffer queue size
#endif
}


/*
============================================================================

RENDER BACK END THREAD FUNCTIONS

============================================================================
*/

/*
================
RB_SetGL2D

================
*/
void    RB_SetGL2D( void ) {
	backEnd.projection2D = qtrue;

	// set 2D virtual screen size
	glViewport( 0, 0, glConfig.vidWidth, glConfig.vidHeight );
	glScissor( 0, 0, glConfig.vidWidth, glConfig.vidHeight );
	glMatrixMode( GL_PROJECTION );
	glLoadIdentity();
	glOrtho( 0, glConfig.vidWidth, glConfig.vidHeight, 0, 0, 1 );
	glMatrixMode( GL_MODELVIEW );
	glLoadIdentity();

	GL_State( GLS_DEPTHTEST_DISABLE |
			  GLS_SRCBLEND_SRC_ALPHA |
			  GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA );

	R_FogOff(); // Keep renderer fog cache and GL wrapper synchronized.

	glDisable( GL_CULL_FACE );
	glDisable( GL_CLIP_PLANE0 );

	// set time for 2D shaders
	backEnd.refdef.time = ri.Milliseconds();
	backEnd.refdef.floatTime = backEnd.refdef.time * 0.001f;
}


/*
=============
RE_StretchRaw

FIXME: not exactly backend
Stretches a raw 32 bit power of 2 bitmap image over the given screen rectangle.
Used for cinematics.
=============
*/
void RE_StretchRaw( int x, int y, int w, int h, int cols, int rows, const byte *data, int client, qboolean dirty ) {
	int i, j;
	int start, end;

	if ( !tr.registered ) {
		return;
	}
	R_SyncRenderThread();

	start = end = 0;
	if ( r_speeds->integer ) {
		start = ri.Milliseconds();
	}

	// make sure rows and cols are powers of 2
	for ( i = 0 ; ( 1 << i ) < cols ; i++ ) {
	}
	for ( j = 0 ; ( 1 << j ) < rows ; j++ ) {
	}
	if ( ( 1 << i ) != cols || ( 1 << j ) != rows ) {
		ri.Error( ERR_DROP, "Draw_StretchRaw: size not a power of 2: %i by %i", cols, rows );
	}

	GL_Bind( tr.scratchImage[client] );

	// if the scratchImage isn't in the format we want, specify it as a new texture
	if ( cols != tr.scratchImage[client]->width || rows != tr.scratchImage[client]->height ) {
		tr.scratchImage[client]->width = tr.scratchImage[client]->uploadWidth = cols;
		tr.scratchImage[client]->height = tr.scratchImage[client]->uploadHeight = rows;
		glTexImage2D( GL_TEXTURE_2D, 0, 3, cols, rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, data );
		glTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
		glTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		glTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP );
		glTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP );
	} else {
		if ( dirty ) {
			// otherwise, just subimage upload it so that drivers can tell we are going to be changing
			// it and don't try and do a texture compression
			glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, cols, rows, GL_RGBA, GL_UNSIGNED_BYTE, data );
		}
	}

	if ( r_speeds->integer ) {
		end = ri.Milliseconds();
		ri.Printf( PRINT_ALL, "glTexSubImage2D %i, %i: %i msec\n", cols, rows, end - start );
	}

	RB_SetGL2D();

	glColor3f( tr.identityLight, tr.identityLight, tr.identityLight );

	glBegin( GL_QUADS );
	glTexCoord2f( 0.5f / cols,  0.5f / rows );
	glVertex2f( x, y );
	glTexCoord2f( ( cols - 0.5f ) / cols,  0.5f / rows );
	glVertex2f( x + w, y );
	glTexCoord2f( ( cols - 0.5f ) / cols, ( rows - 0.5f ) / rows );
	glVertex2f( x + w, y + h );
	glTexCoord2f( 0.5f / cols, ( rows - 0.5f ) / rows );
	glVertex2f( x, y + h );
	glEnd();
}


void RE_UploadCinematic( int w, int h, int cols, int rows, const byte *data, int client, qboolean dirty ) {

	GL_Bind( tr.scratchImage[client] );

	// if the scratchImage isn't in the format we want, specify it as a new texture
	if ( cols != tr.scratchImage[client]->width || rows != tr.scratchImage[client]->height ) {
		tr.scratchImage[client]->width = tr.scratchImage[client]->uploadWidth = cols;
		tr.scratchImage[client]->height = tr.scratchImage[client]->uploadHeight = rows;
		glTexImage2D( GL_TEXTURE_2D, 0, 3, cols, rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, data );
		glTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
		glTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		glTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP );
		glTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP );
	} else {
		if ( dirty ) {
			// otherwise, just subimage upload it so that drivers can tell we are going to be changing
			// it and don't try and do a texture compression
			glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, cols, rows, GL_RGBA, GL_UNSIGNED_BYTE, data );
		}
	}
}
/*
=============
RB_Raytrace
=============
*/
const void* RB_Raytrace(const void* data) {
	const raytraceRenderCommand_t* cmd;
	cmd = (const raytraceRenderCommand_t*)data;

	RB_RunRaytracedLightingPass();

	return (const void*)(cmd + 1);
}

/*
=============
RB_SetColor

=============
*/
const void  *RB_SetColor( const void *data ) {
	const setColorCommand_t *cmd;

	cmd = (const setColorCommand_t *)data;

	backEnd.color2D[0] = cmd->color[0] * 255;
	backEnd.color2D[1] = cmd->color[1] * 255;
	backEnd.color2D[2] = cmd->color[2] * 255;
	backEnd.color2D[3] = cmd->color[3] * 255;

	return (const void *)( cmd + 1 );
}

/*
=============
RB_StretchPic
=============
*/
const void *RB_StretchPic( const void *data ) {
	const stretchPicCommand_t   *cmd;
	shader_t *shader;
	int numVerts, numIndexes;

	cmd = (const stretchPicCommand_t *)data;

	if ( !backEnd.projection2D ) {
		RB_SetGL2D();
	}

	shader = cmd->shader;
	if ( shader != tess.shader ) {
		if ( tess.numIndexes ) {
			RB_EndSurface();
		}
		backEnd.currentEntity = &backEnd.entity2D;
		RB_BeginSurface( shader, 0 );
	}

	RB_CHECKOVERFLOW( 4, 6 );
	numVerts = tess.numVertexes;
	numIndexes = tess.numIndexes;

	tess.numVertexes += 4;
	tess.numIndexes += 6;

	tess.indexes[ numIndexes ] = numVerts + 3;
	tess.indexes[ numIndexes + 1 ] = numVerts + 0;
	tess.indexes[ numIndexes + 2 ] = numVerts + 2;
	tess.indexes[ numIndexes + 3 ] = numVerts + 2;
	tess.indexes[ numIndexes + 4 ] = numVerts + 0;
	tess.indexes[ numIndexes + 5 ] = numVerts + 1;

	*(int *)tess.vertexColors[ numVerts ] =
		*(int *)tess.vertexColors[ numVerts + 1 ] =
			*(int *)tess.vertexColors[ numVerts + 2 ] =
				*(int *)tess.vertexColors[ numVerts + 3 ] = *(int *)backEnd.color2D;

	tess.xyz[ numVerts ][0] = cmd->x;
	tess.xyz[ numVerts ][1] = cmd->y;
	tess.xyz[ numVerts ][2] = 0;

	tess.texCoords[ numVerts ][0][0] = cmd->s1;
	tess.texCoords[ numVerts ][0][1] = cmd->t1;

	tess.xyz[ numVerts + 1 ][0] = cmd->x + cmd->w;
	tess.xyz[ numVerts + 1 ][1] = cmd->y;
	tess.xyz[ numVerts + 1 ][2] = 0;

	tess.texCoords[ numVerts + 1 ][0][0] = cmd->s2;
	tess.texCoords[ numVerts + 1 ][0][1] = cmd->t1;

	tess.xyz[ numVerts + 2 ][0] = cmd->x + cmd->w;
	tess.xyz[ numVerts + 2 ][1] = cmd->y + cmd->h;
	tess.xyz[ numVerts + 2 ][2] = 0;

	tess.texCoords[ numVerts + 2 ][0][0] = cmd->s2;
	tess.texCoords[ numVerts + 2 ][0][1] = cmd->t2;

	tess.xyz[ numVerts + 3 ][0] = cmd->x;
	tess.xyz[ numVerts + 3 ][1] = cmd->y + cmd->h;
	tess.xyz[ numVerts + 3 ][2] = 0;

	tess.texCoords[ numVerts + 3 ][0][0] = cmd->s1;
	tess.texCoords[ numVerts + 3 ][0][1] = cmd->t2;

	return (const void *)( cmd + 1 );
}


/*
==============
RB_StretchPicGradient
==============
*/
const void *RB_StretchPicGradient( const void *data ) {
	const stretchPicCommand_t   *cmd;
	shader_t *shader;
	int numVerts, numIndexes;

	cmd = (const stretchPicCommand_t *)data;

	if ( !backEnd.projection2D ) {
		RB_SetGL2D();
	}

	shader = cmd->shader;
	if ( shader != tess.shader ) {
		if ( tess.numIndexes ) {
			RB_EndSurface();
		}
		backEnd.currentEntity = &backEnd.entity2D;
		RB_BeginSurface( shader, 0 );
	}

	RB_CHECKOVERFLOW( 4, 6 );
	numVerts = tess.numVertexes;
	numIndexes = tess.numIndexes;

	tess.numVertexes += 4;
	tess.numIndexes += 6;

	tess.indexes[ numIndexes ] = numVerts + 3;
	tess.indexes[ numIndexes + 1 ] = numVerts + 0;
	tess.indexes[ numIndexes + 2 ] = numVerts + 2;
	tess.indexes[ numIndexes + 3 ] = numVerts + 2;
	tess.indexes[ numIndexes + 4 ] = numVerts + 0;
	tess.indexes[ numIndexes + 5 ] = numVerts + 1;

//	*(int *)tess.vertexColors[ numVerts ] =
//		*(int *)tess.vertexColors[ numVerts + 1 ] =
//		*(int *)tess.vertexColors[ numVerts + 2 ] =
//		*(int *)tess.vertexColors[ numVerts + 3 ] = *(int *)backEnd.color2D;

	*(int *)tess.vertexColors[ numVerts ] =
		*(int *)tess.vertexColors[ numVerts + 1 ] = *(int *)backEnd.color2D;

	*(int *)tess.vertexColors[ numVerts + 2 ] =
		*(int *)tess.vertexColors[ numVerts + 3 ] = *(int *)cmd->gradientColor;

	tess.xyz[ numVerts ][0] = cmd->x;
	tess.xyz[ numVerts ][1] = cmd->y;
	tess.xyz[ numVerts ][2] = 0;

	tess.texCoords[ numVerts ][0][0] = cmd->s1;
	tess.texCoords[ numVerts ][0][1] = cmd->t1;

	tess.xyz[ numVerts + 1 ][0] = cmd->x + cmd->w;
	tess.xyz[ numVerts + 1 ][1] = cmd->y;
	tess.xyz[ numVerts + 1 ][2] = 0;

	tess.texCoords[ numVerts + 1 ][0][0] = cmd->s2;
	tess.texCoords[ numVerts + 1 ][0][1] = cmd->t1;

	tess.xyz[ numVerts + 2 ][0] = cmd->x + cmd->w;
	tess.xyz[ numVerts + 2 ][1] = cmd->y + cmd->h;
	tess.xyz[ numVerts + 2 ][2] = 0;

	tess.texCoords[ numVerts + 2 ][0][0] = cmd->s2;
	tess.texCoords[ numVerts + 2 ][0][1] = cmd->t2;

	tess.xyz[ numVerts + 3 ][0] = cmd->x;
	tess.xyz[ numVerts + 3 ][1] = cmd->y + cmd->h;
	tess.xyz[ numVerts + 3 ][2] = 0;

	tess.texCoords[ numVerts + 3 ][0][0] = cmd->s1;
	tess.texCoords[ numVerts + 3 ][0][1] = cmd->t2;

	return (const void *)( cmd + 1 );
}


/*
=============
RB_DrawSurfs

=============
*/
const void  *RB_DrawSurfs( const void *data ) {
	const drawSurfsCommand_t    *cmd;

	// finish any 2D drawing if needed
	if ( tess.numIndexes ) {
		RB_EndSurface();
	}

	cmd = (const drawSurfsCommand_t *)data;

	backEnd.refdef = cmd->refdef;
	backEnd.viewParms = cmd->viewParms;

	RB_RenderDrawSurfList( cmd->drawSurfs, cmd->numDrawSurfs );

	return (const void *)( cmd + 1 );
}


/*
=============
RB_DrawBuffer

=============
*/
const void  *RB_DrawBuffer( const void *data ) {
	const drawBufferCommand_t   *cmd;

	cmd = (const drawBufferCommand_t *)data;

	glDrawBuffer( cmd->buffer );

	// clear screen for debugging
	if ( r_clear->integer ) {
		glClearColor( 1, 0, 0.5, 1 );
		glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
	}

	return (const void *)( cmd + 1 );
}

/*
===============
RB_ShowImages

Draw all the images to the screen, on top of whatever
was there.  This is used to test for texture thrashing.

Also called by RE_EndRegistration
===============
*/
void RB_ShowImages( void ) {
	int i;
	image_t *image;
	float x, y, w, h;
	int start, end;

	if ( !backEnd.projection2D ) {
		RB_SetGL2D();
	}

	glClear( GL_COLOR_BUFFER_BIT );

	start = ri.Milliseconds();

	for ( i = 0 ; i < tr.numImages ; i++ ) {
		image = tr.images[i];

		w = glConfig.vidWidth / 40;
		h = glConfig.vidHeight / 30;

		x = i % 40 * w;
		y = i / 30 * h;

		// show in proportional size in mode 2
		if ( r_showImages->integer == 2 ) {
			w *= image->uploadWidth / 512.0f;
			h *= image->uploadHeight / 512.0f;
		}

		GL_Bind( image );
		glBegin( GL_QUADS );
		glTexCoord2f( 0, 0 );
		glVertex2f( x, y );
		glTexCoord2f( 1, 0 );
		glVertex2f( x + w, y );
		glTexCoord2f( 1, 1 );
		glVertex2f( x + w, y + h );
		glTexCoord2f( 0, 1 );
		glVertex2f( x, y + h );
		glEnd();
	}

	end = ri.Milliseconds();
	ri.Printf( PRINT_ALL, "%i msec to draw all images\n", end - start );

}


/*
=============
RB_SwapBuffers

=============
*/
const void  *RB_SwapBuffers( const void *data ) {
	const swapBuffersCommand_t  *cmd;

	// finish any 2D drawing if needed
	if ( tess.numIndexes ) {
		RB_EndSurface();
	}

	// texture swapping test
	if ( r_showImages->integer ) {
		RB_ShowImages();
	}

	cmd = (const swapBuffersCommand_t *)data;

	// we measure overdraw by reading back the stencil buffer and
	// counting up the number of increments that have happened
	if ( r_measureOverdraw->integer ) {
		int i;
		long sum = 0;
		unsigned char *stencilReadback;

		stencilReadback = (unsigned char *)ri.Hunk_AllocateTempMemory( glConfig.vidWidth * glConfig.vidHeight );
		glReadPixels( 0, 0, glConfig.vidWidth, glConfig.vidHeight, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, stencilReadback );

		for ( i = 0; i < glConfig.vidWidth * glConfig.vidHeight; i++ ) {
			sum += stencilReadback[i];
		}

		backEnd.pc.c_overDraw += sum;
		ri.Hunk_FreeTempMemory( stencilReadback );
	}

	GLimp_LogComment( "***************** RB_SwapBuffers *****************\n\n\n" );

	GLimp_EndFrame();

	backEnd.projection2D = qfalse;

	return (const void *)( cmd + 1 );
}

/*
====================
RB_ExecuteRenderCommands

This function will be called syncronously if running without
smp extensions, or asyncronously by another thread.
====================
*/
void RB_ExecuteRenderCommands( const void *data ) {
	int t1, t2;

	t1 = ri.Milliseconds();

	if ( !r_smp->integer || data == backEndData[0]->commands.cmds ) {
		backEnd.smpFrame = 0;
	} else {
		backEnd.smpFrame = 1;
	}

	backEnd.raytraceRendered = qfalse;
	glTextureAnisotropyui(r_dxrTextureAnisotropy && r_dxrTextureAnisotropy->integer > 0 ?
		(GLuint)r_dxrTextureAnisotropy->integer : 0u);
	glTextureSamplingModeui(r_dxrTextureUVMode && r_dxrTextureUVMode->integer > 0 ? (GLuint)r_dxrTextureUVMode->integer : 0u,
		r_dxrTextureAudit && r_dxrTextureAudit->integer ? GL_TRUE : GL_FALSE);
	glTextureLODModeui(r_dxrTextureLODMode && r_dxrTextureLODMode->integer > 0 ? (GLuint)r_dxrTextureLODMode->integer : 0u);
	glNativeEdgeAAModeui(r_dxrNativeEdgeAA && r_dxrNativeEdgeAA->integer > 0 &&
		(!r_dxrDebugMode || !r_dxrDebugMode->integer) && (!r_dxrDebugEffect || !r_dxrDebugEffect->integer) ?
		(GLuint)r_dxrNativeEdgeAA->integer : 0u);
	glNativeEdgeAABenchmarkPhaseui(r_dxrAABenchPhase && r_dxrAABenchPhase->integer > 0 ? (GLuint)r_dxrAABenchPhase->integer : 0u);
	glP02BLightmapAuditModeui(r_dwP02BLightmap && r_dwP02BLightmap->integer == 1 ? 1u : 0u);

	while ( 1 ) {
		switch ( *(const int *)data ) {
		case RC_RAYTRACE:
			data = RB_Raytrace(data);
			break;
		case RC_SET_COLOR:
			data = RB_SetColor( data );
			break;
		case RC_STRETCH_PIC:
			data = RB_StretchPic( data );
			break;
		case RC_STRETCH_PIC_GRADIENT:
			data = RB_StretchPicGradient( data );
			break;
		case RC_DRAW_SURFS:
			data = RB_DrawSurfs( data );
			break;
		case RC_DRAW_BUFFER:
			data = RB_DrawBuffer( data );
			break;
		case RC_SWAP_BUFFERS:
			data = RB_SwapBuffers( data );
			break;

		case RC_END_OF_LIST:
		default:
			// stop rendering on this thread
			t2 = ri.Milliseconds();
			backEnd.pc.msec = t2 - t1;
			return;
		}
	}

}


/*
================
RB_RenderThread
================
*/
void RB_RenderThread( void ) {
	const void  *data;

	// wait for either a rendering command or a quit command
	while ( 1 ) {
		// sleep until we have work to do
		data = GLimp_RendererSleep();

		if ( !data ) {
			return; // all done, renderer is shutting down
		}

		renderThreadActive = qtrue;

		RB_ExecuteRenderCommands( data );

		renderThreadActive = qfalse;
	}
}

