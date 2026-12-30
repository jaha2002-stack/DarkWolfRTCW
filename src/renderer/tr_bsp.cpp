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

// tr_map.c

#include "tr_local.h"
#include "../game/dw_p02_static_light.h"
#include "../opengl/gl_d3d12profile.h"
#include "dw_p02_coplanar_contract.h"
#include "dw_p03_brush_contract.h"
#include "dw_p03c_identity_contract.h"
#include <map>
#include <tuple>
#include <string>
#include "dw_p04f2.h"
#include <cstring>

/*

Loads and prepares a map file for scene rendering.

A single entry point:

void RE_LoadWorldMap( const char *name );

*/

static world_t s_worldData;
static int s_p03BmodelCount=0;
static byte        *fileBase;

int c_subdivisions;
int c_gridVerts;

//===============================================================================

static void HSVtoRGB( float h, float s, float v, float rgb[3] ) {
	int i;
	float f;
	float p, q, t;

	h *= 5;

	i = floor( h );
	f = h - i;

	p = v * ( 1 - s );
	q = v * ( 1 - s * f );
	t = v * ( 1 - s * ( 1 - f ) );

	switch ( i )
	{
	case 0:
		rgb[0] = v;
		rgb[1] = t;
		rgb[2] = p;
		break;
	case 1:
		rgb[0] = q;
		rgb[1] = v;
		rgb[2] = p;
		break;
	case 2:
		rgb[0] = p;
		rgb[1] = v;
		rgb[2] = t;
		break;
	case 3:
		rgb[0] = p;
		rgb[1] = q;
		rgb[2] = v;
		break;
	case 4:
		rgb[0] = t;
		rgb[1] = p;
		rgb[2] = v;
		break;
	case 5:
		rgb[0] = v;
		rgb[1] = p;
		rgb[2] = q;
		break;
	}
}

/*
===============
R_ColorShiftLightingBytes

===============
*/
static void R_ColorShiftLightingBytes( byte in[4], byte out[4] ) {
	int shift, r, g, b;

	// shift the color data based on overbright range
	shift = r_mapOverBrightBits->integer - tr.overbrightBits;

	// shift the data based on overbright range
	r = in[0] << shift;
	g = in[1] << shift;
	b = in[2] << shift;

	// normalize by color instead of saturating to white
	if ( ( r | g | b ) > 255 ) {
		int max;

		max = r > g ? r : g;
		max = max > b ? max : b;
		r = r * 255 / max;
		g = g * 255 / max;
		b = b * 255 / max;
	}

	out[0] = r;
	out[1] = g;
	out[2] = b;
	out[3] = in[3];
}

/*
===============
R_LoadLightmaps

===============
*/
#define LIGHTMAP_SIZE   128
static void R_LoadLightmaps( lump_t *l ) {
	byte        *buf, *buf_p;
	int len;
	MAC_STATIC byte image[LIGHTMAP_SIZE * LIGHTMAP_SIZE * 4];
	int i, j;
	float maxIntensity = 0;
	double sumIntensity = 0;

	len = l->filelen;
	tr.p02BspLightmapCount = len / ( LIGHTMAP_SIZE * LIGHTMAP_SIZE * 3 );
	if (r_dxrTextureAudit && r_dxrTextureAudit->integer)
		ri.Printf(PRINT_ALL, "P02B_LIGHTMAP_LUMP map=%s bytes=%d realCount=%d size=%d mapOverbright=%d rendererOverbright=%d\n",
			s_worldData.name,len,tr.p02BspLightmapCount,LIGHTMAP_SIZE,r_mapOverBrightBits->integer,tr.overbrightBits);
	if ( !len ) {
		return;
	}
	buf = fileBase + l->fileofs;

	// we are about to upload textures
	R_SyncRenderThread();

	// create all the lightmaps
	tr.numLightmaps = len / ( LIGHTMAP_SIZE * LIGHTMAP_SIZE * 3 );
	if ( tr.numLightmaps == 1 ) {
		//FIXME: HACK: maps with only one lightmap turn up fullbright for some reason.
		//this avoids this, but isn't the correct solution.
		tr.numLightmaps++;
	}

	// if we are in r_vertexLight mode, we don't need the lightmaps at all
	if ( r_vertexLight->integer || glConfig.hardwareType == GLHW_PERMEDIA2 ) {
		return;
	}

	for ( i = 0 ; i < tr.numLightmaps ; i++ ) {
		// expand the 24 bit on-disk to 32 bit
		buf_p = buf + i * LIGHTMAP_SIZE * LIGHTMAP_SIZE * 3;

		if ( r_lightmap->integer == 2 ) { // color code by intensity as development tool	(FIXME: check range)
			for ( j = 0; j < LIGHTMAP_SIZE * LIGHTMAP_SIZE; j++ )
			{
				float r = buf_p[j * 3 + 0];
				float g = buf_p[j * 3 + 1];
				float b = buf_p[j * 3 + 2];
				float intensity;
				float out[3];

				intensity = 0.33f * r + 0.685f * g + 0.063f * b;

				if ( intensity > 255 ) {
					intensity = 1.0f;
				} else {
					intensity /= 255.0f;
				}

				if ( intensity > maxIntensity ) {
					maxIntensity = intensity;
				}

				HSVtoRGB( intensity, 1.00, 0.50, out );

				image[j * 4 + 0] = out[0] * 255;
				image[j * 4 + 1] = out[1] * 255;
				image[j * 4 + 2] = out[2] * 255;
				image[j * 4 + 3] = 255;

				sumIntensity += intensity;
			}
		} else {
			for ( j = 0 ; j < LIGHTMAP_SIZE * LIGHTMAP_SIZE; j++ ) {
				R_ColorShiftLightingBytes( &buf_p[j * 3], &image[j * 4] );
				image[j * 4 + 3] = 255;
			}
		}
		tr.lightmaps[i] = R_CreateImage( va( "*lightmap%d",i ), image,
										 LIGHTMAP_SIZE, LIGHTMAP_SIZE, qfalse, qfalse, GL_CLAMP );
	}

	if ( r_lightmap->integer == 2 ) {
		ri.Printf( PRINT_ALL, "Brightest lightmap value: %d\n", ( int ) ( maxIntensity * 255 ) );
	}
}


/*
=================
RE_SetWorldVisData

This is called by the clipmodel subsystem so we can share the 1.8 megs of
space in big maps...
=================
*/
void        RE_SetWorldVisData( const byte *vis ) {
	tr.externalVisData = vis;
}


/*
=================
R_LoadVisibility
=================
*/
static void R_LoadVisibility( lump_t *l ) {
	int len;
	byte    *buf;

	len = ( s_worldData.numClusters + 63 ) & ~63;
	s_worldData.novis = (byte *)ri.Hunk_Alloc( len, h_low );
	memset( s_worldData.novis, 0xff, len );

	len = l->filelen;
	if ( !len ) {
		return;
	}
	buf = fileBase + l->fileofs;

	s_worldData.numClusters = LittleLong( ( (int *)buf )[0] );
	s_worldData.clusterBytes = LittleLong( ( (int *)buf )[1] );

	// CM_Load should have given us the vis data to share, so
	// we don't need to allocate another copy
	if ( tr.externalVisData ) {
		s_worldData.vis = tr.externalVisData;
	} else {
		byte    *dest;

		dest = (byte*)ri.Hunk_Alloc( len - 8, h_low );
		memcpy( dest, buf + 8, len - 8 );
		s_worldData.vis = dest;
	}
}

//===============================================================================


/*
===============
ShaderForShaderNum
===============
*/
static shader_t *ShaderForShaderNum( int shaderNum, int lightmapNum ) {
	shader_t    *shader;
	dshader_t   *dsh;

	shaderNum = LittleLong( shaderNum );
	if ( shaderNum < 0 || shaderNum >= s_worldData.numShaders ) {
		ri.Error( ERR_DROP, "ShaderForShaderNum: bad num %i", shaderNum );
	}
	dsh = &s_worldData.shaders[ shaderNum ];

	if ( r_vertexLight->integer || glConfig.hardwareType == GLHW_PERMEDIA2 ) {
		lightmapNum = LIGHTMAP_BY_VERTEX;
	}

	if ( r_fullbright->integer ) {
		lightmapNum = LIGHTMAP_WHITEIMAGE;
	}

	shader = R_FindShader( dsh->shader, lightmapNum, qtrue );

	// if the shader had errors, just use default shader
	if ( shader->defaultShader ) {
		return tr.defaultShader;
	}

	return shader;
}

// Ridah, optimizations here
// memory block for use by surfaces
static byte *surfHunkPtr;
static int surfHunkSize;
#define SURF_HUNK_MAXSIZE 0x40000
#define LL( x ) LittleLong( x )

/*
==============
R_InitSurfMemory
==============
*/
void R_InitSurfMemory( void ) {
	// allocate a new chunk
	surfHunkPtr = (byte*)ri.Hunk_Alloc( SURF_HUNK_MAXSIZE, h_low );
	surfHunkSize = 0;
}

/*
==============
R_GetSurfMemory
==============
*/
void *R_GetSurfMemory( int size ) {
	byte *retval;

	// round to cacheline
	size = ( size + 31 ) & ~31;

	surfHunkSize += size;
	if ( surfHunkSize >= SURF_HUNK_MAXSIZE ) {
		// allocate a new chunk
		R_InitSurfMemory();
		surfHunkSize += size;   // since it just got reset
	}
	retval = surfHunkPtr;
	surfHunkPtr += size;

	return (void *)retval;
}

static qboolean R_ShouldFaceEmitRectLight(const msurface_t* surf)
{
	if (!surf || !surf->shader)
		return qfalse;

	if (surf->shader->stages[0] && surf->shader->stages[0]->bundle[0].light > 0)
		return qtrue;

	return qfalse;
}

static void TryAddRectLightFromFace(const dsurface_t* ds, msurface_t* surf, srfSurfaceFace_t* cv)
{
	if (!ds || !surf || !cv)
		return;

	if (!R_ShouldFaceEmitRectLight(surf))
		return;

	// Start simple: only support quads
	if (cv->numPoints != 4)
		return;

	// Pull out the 4 corners
	vec3_t p0, p1, p2, p3;
	VectorSet(p0, cv->points[0][0], cv->points[0][1], cv->points[0][2]);
	VectorSet(p1, cv->points[1][0], cv->points[1][1], cv->points[1][2]);
	VectorSet(p2, cv->points[2][0], cv->points[2][1], cv->points[2][2]);
	VectorSet(p3, cv->points[3][0], cv->points[3][1], cv->points[3][2]);

	// Center = average of 4 corners
	vec3_t center;
	center[0] = (p0[0] + p1[0] + p2[0] + p3[0]) * 0.25f;
	center[1] = (p0[1] + p1[1] + p2[1] + p3[1]) * 0.25f;
	center[2] = (p0[2] + p1[2] + p2[2] + p3[2]) * 0.25f;

	// Build two axes from edges
	vec3_t axisU, axisV;
	VectorSubtract(p1, p0, axisU);
	VectorSubtract(p3, p0, axisV);

	float lenU = VectorLength(axisU);
	float lenV = VectorLength(axisV);

	if (lenU <= 0.01f || lenV <= 0.01f)
		return;

	VectorScale(axisU, 1.0f / lenU, axisU);
	VectorScale(axisV, 1.0f / lenV, axisV);

	float halfWidth = lenU * 0.5f;
	float halfHeight = lenV * 0.5f;

	// Use the face plane normal you already computed
	vec3_t normal;
	VectorCopy(cv->plane.normal, normal);
	VectorNormalize(normal);

	// Push the light slightly off the face so it doesn't self-shadow immediately
	center[0] += normal[0] * 1.0f;
	center[1] += normal[1] * 1.0f;
	center[2] += normal[2] * 1.0f;

	// Very basic color/intensity guess
	// Later you can drive this from shader parms or emissive stages.
	float r = 1.0f;
	float g = 0.9f;
	float b = 0.7f;
	float intensity = surf->shader->stages[0]->bundle[0].light;

	glRaytracingLight_t light = glRaytracingLightingMakeRectLight(
		center[0], center[1], center[2],
		normal[0], normal[1], normal[2],
		axisU[0], axisU[1], axisU[2],
		axisV[0], axisV[1], axisV[2],
		halfWidth, halfHeight,
		r, g, b,
		intensity,
		4,      // samples
		0       // twoSided
	);

	// Optional: override influence radius used for falloff
	light.radius = max(lenU, lenV) * 6.0f;
	light.persistant = true;

	glRaytracingLightingAddLight(&light);
}

/*
===============
ParseFace
===============
*/
static void ParseFace( dsurface_t *ds, drawVert_t *verts, msurface_t *surf, int *indexes  ) {
	int i, j;
	srfSurfaceFace_t    *cv;
	int numPoints, numIndexes;
	int lightmapNum;
	int sfaceSize, ofsIndexes;

	lightmapNum = LittleLong( ds->lightmapNum );

	// get fog volume
	surf->fogIndex = LittleLong( ds->fogNum ) + 1;

	// get shader value
	surf->shader = ShaderForShaderNum( ds->shaderNum, lightmapNum );
	if ( r_singleShader->integer && !surf->shader->isSky ) {
		surf->shader = tr.defaultShader;
	}

	numPoints = LittleLong( ds->numVerts );
	if ( numPoints > MAX_FACE_POINTS ) {
		ri.Printf( PRINT_WARNING, "WARNING: MAX_FACE_POINTS exceeded: %i\n", numPoints );
		numPoints = MAX_FACE_POINTS;
		surf->shader = tr.defaultShader;
	}

	numIndexes = LittleLong( ds->numIndexes );

	// create the srfSurfaceFace_t
	sfaceSize = ( int ) &( (srfSurfaceFace_t *)0 )->points[numPoints];
	ofsIndexes = sfaceSize;
	sfaceSize += sizeof( int ) * numIndexes;

	//cv = ri.Hunk_Alloc( sfaceSize );
	cv = (srfSurfaceFace_t *)R_GetSurfMemory( sfaceSize );

	cv->surfaceType = SF_FACE;
	cv->numPoints = numPoints;
	cv->numIndices = numIndexes;
	cv->ofsIndices = ofsIndexes;

	verts += LittleLong( ds->firstVert );
	for ( i = 0 ; i < numPoints ; i++ ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			cv->points[i][j] = LittleFloat( verts[i].xyz[j] );
		}
		for ( j = 0 ; j < 2 ; j++ ) {
			cv->points[i][3 + j] = LittleFloat( verts[i].st[j] );
			cv->points[i][5 + j] = LittleFloat( verts[i].lightmap[j] );
		}
		R_ColorShiftLightingBytes( verts[i].color, (byte *)&cv->points[i][7] );
	}

	indexes += LittleLong( ds->firstIndex );
	for ( i = 0 ; i < numIndexes ; i++ ) {
		( ( int * )( (byte *)cv + cv->ofsIndices ) )[i] = LittleLong( indexes[ i ] );
	}

	// take the plane information from the lightmap vector
	for ( i = 0 ; i < 3 ; i++ ) {
		cv->plane.normal[i] = LittleFloat( ds->lightmapVecs[2][i] );
	}
	cv->plane.dist = DotProduct( cv->points[0], cv->plane.normal );
	SetPlaneSignbits( &cv->plane );
	cv->plane.type = PlaneTypeForNormal( cv->plane.normal );

	TryAddRectLightFromFace(ds, surf, cv);

	surf->data = (surfaceType_t *)cv;
}


/*
===============
ParseMesh
===============
*/
static void ParseMesh( dsurface_t *ds, drawVert_t *verts, msurface_t *surf ) {
	srfGridMesh_t   *grid;
	int i, j;
	int width, height, numPoints;
	MAC_STATIC drawVert_t points[MAX_PATCH_SIZE * MAX_PATCH_SIZE];
	int lightmapNum;
	vec3_t bounds[2];
	vec3_t tmpVec;
	static surfaceType_t skipData = SF_SKIP;

	lightmapNum = LittleLong( ds->lightmapNum );

	// get fog volume
	surf->fogIndex = LittleLong( ds->fogNum ) + 1;

	// get shader value
	surf->shader = ShaderForShaderNum( ds->shaderNum, lightmapNum );
	if ( r_singleShader->integer && !surf->shader->isSky ) {
		surf->shader = tr.defaultShader;
	}

	// we may have a nodraw surface, because they might still need to
	// be around for movement clipping
	if ( s_worldData.shaders[ LittleLong( ds->shaderNum ) ].surfaceFlags & SURF_NODRAW ) {
		surf->data = &skipData;
		return;
	}

	width = LittleLong( ds->patchWidth );
	height = LittleLong( ds->patchHeight );

	verts += LittleLong( ds->firstVert );
	numPoints = width * height;
	for ( i = 0 ; i < numPoints ; i++ ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			points[i].xyz[j] = LittleFloat( verts[i].xyz[j] );
			points[i].normal[j] = LittleFloat( verts[i].normal[j] );
		}
		for ( j = 0 ; j < 2 ; j++ ) {
			points[i].st[j] = LittleFloat( verts[i].st[j] );
			points[i].lightmap[j] = LittleFloat( verts[i].lightmap[j] );
		}
		R_ColorShiftLightingBytes( verts[i].color, points[i].color );
	}

	// pre-tesseleate
	grid = R_SubdividePatchToGrid( width, height, points );
	surf->data = (surfaceType_t *)grid;

	// copy the level of detail origin, which is the center
	// of the group of all curves that must subdivide the same
	// to avoid cracking
	for ( i = 0 ; i < 3 ; i++ ) {
		bounds[0][i] = LittleFloat( ds->lightmapVecs[0][i] );
		bounds[1][i] = LittleFloat( ds->lightmapVecs[1][i] );
	}
	VectorAdd( bounds[0], bounds[1], bounds[1] );
	VectorScale( bounds[1], 0.5f, grid->lodOrigin );
	VectorSubtract( bounds[0], grid->lodOrigin, tmpVec );
	grid->lodRadius = VectorLength( tmpVec );
}

/*
===============
ParseTriSurf
===============
*/
static void ParseTriSurf( dsurface_t *ds, drawVert_t *verts, msurface_t *surf, int *indexes ) {
	srfTriangles_t  *tri;
	int i, j;
	int numVerts, numIndexes;

	// get fog volume
	surf->fogIndex = LittleLong( ds->fogNum ) + 1;

	// get shader
	surf->shader = ShaderForShaderNum( ds->shaderNum, LIGHTMAP_BY_VERTEX );
	if ( r_singleShader->integer && !surf->shader->isSky ) {
		surf->shader = tr.defaultShader;
	}

	numVerts = LittleLong( ds->numVerts );
	numIndexes = LittleLong( ds->numIndexes );

	//tri = ri.Hunk_Alloc( sizeof( *tri ) + numVerts * sizeof( tri->verts[0] )
	//	+ numIndexes * sizeof( tri->indexes[0] ) );
	tri = (srfTriangles_t *) R_GetSurfMemory( sizeof( *tri ) + numVerts * sizeof( tri->verts[0] )
						   + numIndexes * sizeof( tri->indexes[0] ) );

	tri->surfaceType = SF_TRIANGLES;
	tri->numVerts = numVerts;
	tri->numIndexes = numIndexes;
	tri->verts = ( drawVert_t * )( tri + 1 );
	tri->indexes = ( int * )( tri->verts + tri->numVerts );

	surf->data = (surfaceType_t *)tri;

	// copy vertexes
	ClearBounds( tri->bounds[0], tri->bounds[1] );
	verts += LittleLong( ds->firstVert );
	for ( i = 0 ; i < numVerts ; i++ ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			tri->verts[i].xyz[j] = LittleFloat( verts[i].xyz[j] );
			tri->verts[i].normal[j] = LittleFloat( verts[i].normal[j] );
		}
		AddPointToBounds( tri->verts[i].xyz, tri->bounds[0], tri->bounds[1] );
		for ( j = 0 ; j < 2 ; j++ ) {
			tri->verts[i].st[j] = LittleFloat( verts[i].st[j] );
			tri->verts[i].lightmap[j] = LittleFloat( verts[i].lightmap[j] );
		}

		R_ColorShiftLightingBytes( verts[i].color, tri->verts[i].color );
	}

	// copy indexes
	indexes += LittleLong( ds->firstIndex );
	for ( i = 0 ; i < numIndexes ; i++ ) {
		tri->indexes[i] = LittleLong( indexes[i] );
		if ( tri->indexes[i] < 0 || tri->indexes[i] >= numVerts ) {
			ri.Error( ERR_DROP, "Bad index in triangle surface" );
		}
	}
}

/*
===============
ParseFlare
===============
*/
static void ParseFlare( dsurface_t *ds, drawVert_t *verts, msurface_t *surf, int *indexes ) {
	srfFlare_t      *flare;
	int i;

	// get fog volume
	surf->fogIndex = LittleLong( ds->fogNum ) + 1;

	// get shader
	surf->shader = ShaderForShaderNum( ds->shaderNum, LIGHTMAP_BY_VERTEX );
	if ( r_singleShader->integer && !surf->shader->isSky ) {
		surf->shader = tr.defaultShader;
	}

	flare = (srfFlare_t *) ri.Hunk_Alloc( sizeof( *flare ), h_low );
	flare->surfaceType = SF_FLARE;

	surf->data = (surfaceType_t *)flare;

	for ( i = 0 ; i < 3 ; i++ ) {
		flare->origin[i] = LittleFloat( ds->lightmapOrigin[i] );
		flare->color[i] = LittleFloat( ds->lightmapVecs[0][i] );
		flare->normal[i] = LittleFloat( ds->lightmapVecs[2][i] );
	}
}


/*
=================
R_MergedWidthPoints

returns true if there are grid points merged on a width edge
=================
*/
int R_MergedWidthPoints( srfGridMesh_t *grid, int offset ) {
	int i, j;

	for ( i = 1; i < grid->width - 1; i++ ) {
		for ( j = i + 1; j < grid->width - 1; j++ ) {
			if ( Q_fabs( grid->verts[i + offset].xyz[0] - grid->verts[j + offset].xyz[0] ) > .1 ) {
				continue;
			}
			if ( Q_fabs( grid->verts[i + offset].xyz[1] - grid->verts[j + offset].xyz[1] ) > .1 ) {
				continue;
			}
			if ( Q_fabs( grid->verts[i + offset].xyz[2] - grid->verts[j + offset].xyz[2] ) > .1 ) {
				continue;
			}
			return qtrue;
		}
	}
	return qfalse;
}

/*
=================
R_MergedHeightPoints

returns true if there are grid points merged on a height edge
=================
*/
int R_MergedHeightPoints( srfGridMesh_t *grid, int offset ) {
	int i, j;

	for ( i = 1; i < grid->height - 1; i++ ) {
		for ( j = i + 1; j < grid->height - 1; j++ ) {
			if ( Q_fabs( grid->verts[grid->width * i + offset].xyz[0] - grid->verts[grid->width * j + offset].xyz[0] ) > .1 ) {
				continue;
			}
			if ( Q_fabs( grid->verts[grid->width * i + offset].xyz[1] - grid->verts[grid->width * j + offset].xyz[1] ) > .1 ) {
				continue;
			}
			if ( Q_fabs( grid->verts[grid->width * i + offset].xyz[2] - grid->verts[grid->width * j + offset].xyz[2] ) > .1 ) {
				continue;
			}
			return qtrue;
		}
	}
	return qfalse;
}

/*
=================
R_FixSharedVertexLodError_r

NOTE: never sync LoD through grid edges with merged points!

FIXME: write generalized version that also avoids cracks between a patch and one that meets half way?
=================
*/
void R_FixSharedVertexLodError_r( int start, srfGridMesh_t *grid1 ) {
	int j, k, l, m, n, offset1, offset2, touch;
	srfGridMesh_t *grid2;

	for ( j = start; j < s_worldData.numsurfaces; j++ ) {
		//
		grid2 = (srfGridMesh_t *) s_worldData.surfaces[j].data;
		// if this surface is not a grid
		if ( grid2->surfaceType != SF_GRID ) {
			continue;
		}
		// if the LOD errors are already fixed for this patch
		if ( grid2->lodFixed == 2 ) {
			continue;
		}
		// grids in the same LOD group should have the exact same lod radius
		if ( grid1->lodRadius != grid2->lodRadius ) {
			continue;
		}
		// grids in the same LOD group should have the exact same lod origin
		if ( grid1->lodOrigin[0] != grid2->lodOrigin[0] ) {
			continue;
		}
		if ( grid1->lodOrigin[1] != grid2->lodOrigin[1] ) {
			continue;
		}
		if ( grid1->lodOrigin[2] != grid2->lodOrigin[2] ) {
			continue;
		}
		//
		touch = qfalse;
		for ( n = 0; n < 2; n++ ) {
			//
			if ( n ) {
				offset1 = ( grid1->height - 1 ) * grid1->width;
			} else { offset1 = 0;}
			if ( R_MergedWidthPoints( grid1, offset1 ) ) {
				continue;
			}
			for ( k = 1; k < grid1->width - 1; k++ ) {
				for ( m = 0; m < 2; m++ ) {

					if ( m ) {
						offset2 = ( grid2->height - 1 ) * grid2->width;
					} else { offset2 = 0;}
					if ( R_MergedWidthPoints( grid2, offset2 ) ) {
						continue;
					}
					for ( l = 1; l < grid2->width - 1; l++ ) {
						//
						if ( Q_fabs( grid1->verts[k + offset1].xyz[0] - grid2->verts[l + offset2].xyz[0] ) > .1 ) {
							continue;
						}
						if ( Q_fabs( grid1->verts[k + offset1].xyz[1] - grid2->verts[l + offset2].xyz[1] ) > .1 ) {
							continue;
						}
						if ( Q_fabs( grid1->verts[k + offset1].xyz[2] - grid2->verts[l + offset2].xyz[2] ) > .1 ) {
							continue;
						}
						// ok the points are equal and should have the same lod error
						grid2->widthLodError[l] = grid1->widthLodError[k];
						touch = qtrue;
					}
				}
				for ( m = 0; m < 2; m++ ) {

					if ( m ) {
						offset2 = grid2->width - 1;
					} else { offset2 = 0;}
					if ( R_MergedHeightPoints( grid2, offset2 ) ) {
						continue;
					}
					for ( l = 1; l < grid2->height - 1; l++ ) {
						//
						if ( Q_fabs( grid1->verts[k + offset1].xyz[0] - grid2->verts[grid2->width * l + offset2].xyz[0] ) > .1 ) {
							continue;
						}
						if ( Q_fabs( grid1->verts[k + offset1].xyz[1] - grid2->verts[grid2->width * l + offset2].xyz[1] ) > .1 ) {
							continue;
						}
						if ( Q_fabs( grid1->verts[k + offset1].xyz[2] - grid2->verts[grid2->width * l + offset2].xyz[2] ) > .1 ) {
							continue;
						}
						// ok the points are equal and should have the same lod error
						grid2->heightLodError[l] = grid1->widthLodError[k];
						touch = qtrue;
					}
				}
			}
		}
		for ( n = 0; n < 2; n++ ) {
			//
			if ( n ) {
				offset1 = grid1->width - 1;
			} else { offset1 = 0;}
			if ( R_MergedHeightPoints( grid1, offset1 ) ) {
				continue;
			}
			for ( k = 1; k < grid1->height - 1; k++ ) {
				for ( m = 0; m < 2; m++ ) {

					if ( m ) {
						offset2 = ( grid2->height - 1 ) * grid2->width;
					} else { offset2 = 0;}
					if ( R_MergedWidthPoints( grid2, offset2 ) ) {
						continue;
					}
					for ( l = 1; l < grid2->width - 1; l++ ) {
						//
						if ( Q_fabs( grid1->verts[grid1->width * k + offset1].xyz[0] - grid2->verts[l + offset2].xyz[0] ) > .1 ) {
							continue;
						}
						if ( Q_fabs( grid1->verts[grid1->width * k + offset1].xyz[1] - grid2->verts[l + offset2].xyz[1] ) > .1 ) {
							continue;
						}
						if ( Q_fabs( grid1->verts[grid1->width * k + offset1].xyz[2] - grid2->verts[l + offset2].xyz[2] ) > .1 ) {
							continue;
						}
						// ok the points are equal and should have the same lod error
						grid2->widthLodError[l] = grid1->heightLodError[k];
						touch = qtrue;
					}
				}
				for ( m = 0; m < 2; m++ ) {

					if ( m ) {
						offset2 = grid2->width - 1;
					} else { offset2 = 0;}
					if ( R_MergedHeightPoints( grid2, offset2 ) ) {
						continue;
					}
					for ( l = 1; l < grid2->height - 1; l++ ) {
						//
						if ( Q_fabs( grid1->verts[grid1->width * k + offset1].xyz[0] - grid2->verts[grid2->width * l + offset2].xyz[0] ) > .1 ) {
							continue;
						}
						if ( Q_fabs( grid1->verts[grid1->width * k + offset1].xyz[1] - grid2->verts[grid2->width * l + offset2].xyz[1] ) > .1 ) {
							continue;
						}
						if ( Q_fabs( grid1->verts[grid1->width * k + offset1].xyz[2] - grid2->verts[grid2->width * l + offset2].xyz[2] ) > .1 ) {
							continue;
						}
						// ok the points are equal and should have the same lod error
						grid2->heightLodError[l] = grid1->heightLodError[k];
						touch = qtrue;
					}
				}
			}
		}
		if ( touch ) {
			grid2->lodFixed = 2;
			R_FixSharedVertexLodError_r( start, grid2 );
			//NOTE: this would be correct but makes things really slow
			//grid2->lodFixed = 1;
		}
	}
}

/*
=================
R_FixSharedVertexLodError

This function assumes that all patches in one group are nicely stitched together for the highest LoD.
If this is not the case this function will still do its job but won't fix the highest LoD cracks.
=================
*/
void R_FixSharedVertexLodError( void ) {
	int i;
	srfGridMesh_t *grid1;

	for ( i = 0; i < s_worldData.numsurfaces; i++ ) {
		//
		grid1 = (srfGridMesh_t *) s_worldData.surfaces[i].data;
		// if this surface is not a grid
		if ( grid1->surfaceType != SF_GRID ) {
			continue;
		}
		//
		if ( grid1->lodFixed ) {
			continue;
		}
		//
		grid1->lodFixed = 2;
		// recursively fix other patches in the same LOD group
		R_FixSharedVertexLodError_r( i + 1, grid1 );
	}
}


/*
===============
R_StitchPatches
===============
*/
int R_StitchPatches( int grid1num, int grid2num ) {
	int k, l, m, n, offset1, offset2, row, column;
	srfGridMesh_t *grid1, *grid2;
	float *v1, *v2;

	grid1 = (srfGridMesh_t *) s_worldData.surfaces[grid1num].data;
	grid2 = (srfGridMesh_t *) s_worldData.surfaces[grid2num].data;
	for ( n = 0; n < 2; n++ ) {
		//
		if ( n ) {
			offset1 = ( grid1->height - 1 ) * grid1->width;
		} else { offset1 = 0;}
		if ( R_MergedWidthPoints( grid1, offset1 ) ) {
			continue;
		}
		for ( k = 0; k < grid1->width - 2; k += 2 ) {

			for ( m = 0; m < 2; m++ ) {

				if ( grid2->width >= MAX_GRID_SIZE ) {
					break;
				}
				if ( m ) {
					offset2 = ( grid2->height - 1 ) * grid2->width;
				} else { offset2 = 0;}
				//if (R_MergedWidthPoints(grid2, offset2))
				//	continue;
				for ( l = 0; l < grid2->width - 1; l++ ) {
					//
					v1 = grid1->verts[k + offset1].xyz;
					v2 = grid2->verts[l + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}

					v1 = grid1->verts[k + 2 + offset1].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}
					//
					v1 = grid2->verts[l + offset2].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) < .01 &&
						 Q_fabs( v1[1] - v2[1] ) < .01 &&
						 Q_fabs( v1[2] - v2[2] ) < .01 ) {
						continue;
					}
					//
					//ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert column into grid2 right after after column l
					if ( m ) {
						row = grid2->height - 1;
					} else { row = 0;}
					grid2 = R_GridInsertColumn( grid2, l + 1, row,
												grid1->verts[k + 1 + offset1].xyz, grid1->widthLodError[k + 1] );
					grid2->lodStitched = qfalse;
					s_worldData.surfaces[grid2num].data = (surfaceType_t *) grid2;
					return qtrue;
				}
			}
			for ( m = 0; m < 2; m++ ) {

				if ( grid2->height >= MAX_GRID_SIZE ) {
					break;
				}
				if ( m ) {
					offset2 = grid2->width - 1;
				} else { offset2 = 0;}
				//if (R_MergedHeightPoints(grid2, offset2))
				//	continue;
				for ( l = 0; l < grid2->height - 1; l++ ) {
					//
					v1 = grid1->verts[k + offset1].xyz;
					v2 = grid2->verts[grid2->width * l + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}

					v1 = grid1->verts[k + 2 + offset1].xyz;
					v2 = grid2->verts[grid2->width * ( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}
					//
					v1 = grid2->verts[grid2->width * l + offset2].xyz;
					v2 = grid2->verts[grid2->width * ( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) < .01 &&
						 Q_fabs( v1[1] - v2[1] ) < .01 &&
						 Q_fabs( v1[2] - v2[2] ) < .01 ) {
						continue;
					}
					//
					//ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert row into grid2 right after after row l
					if ( m ) {
						column = grid2->width - 1;
					} else { column = 0;}
					grid2 = R_GridInsertRow( grid2, l + 1, column,
											 grid1->verts[k + 1 + offset1].xyz, grid1->widthLodError[k + 1] );
					grid2->lodStitched = qfalse;
					s_worldData.surfaces[grid2num].data = (surfaceType_t*) grid2;
					return qtrue;
				}
			}
		}
	}
	for ( n = 0; n < 2; n++ ) {
		//
		if ( n ) {
			offset1 = grid1->width - 1;
		} else { offset1 = 0;}
		if ( R_MergedHeightPoints( grid1, offset1 ) ) {
			continue;
		}
		for ( k = 0; k < grid1->height - 2; k += 2 ) {
			for ( m = 0; m < 2; m++ ) {

				if ( grid2->width >= MAX_GRID_SIZE ) {
					break;
				}
				if ( m ) {
					offset2 = ( grid2->height - 1 ) * grid2->width;
				} else { offset2 = 0;}
				//if (R_MergedWidthPoints(grid2, offset2))
				//	continue;
				for ( l = 0; l < grid2->width - 1; l++ ) {
					//
					v1 = grid1->verts[grid1->width * k + offset1].xyz;
					v2 = grid2->verts[l + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}

					v1 = grid1->verts[grid1->width * ( k + 2 ) + offset1].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}
					//
					v1 = grid2->verts[l + offset2].xyz;
					v2 = grid2->verts[( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) < .01 &&
						 Q_fabs( v1[1] - v2[1] ) < .01 &&
						 Q_fabs( v1[2] - v2[2] ) < .01 ) {
						continue;
					}
					//
					//ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert column into grid2 right after after column l
					if ( m ) {
						row = grid2->height - 1;
					} else { row = 0;}
					grid2 = R_GridInsertColumn( grid2, l + 1, row,
												grid1->verts[grid1->width * ( k + 1 ) + offset1].xyz, grid1->heightLodError[k + 1] );
					grid2->lodStitched = qfalse;
					s_worldData.surfaces[grid2num].data = (surfaceType_t*) grid2;
					return qtrue;
				}
			}
			for ( m = 0; m < 2; m++ ) {

				if ( grid2->height >= MAX_GRID_SIZE ) {
					break;
				}
				if ( m ) {
					offset2 = grid2->width - 1;
				} else { offset2 = 0;}
				//if (R_MergedHeightPoints(grid2, offset2))
				//	continue;
				for ( l = 0; l < grid2->height - 1; l++ ) {
					//
					v1 = grid1->verts[grid1->width * k + offset1].xyz;
					v2 = grid2->verts[grid2->width * l + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}

					v1 = grid1->verts[grid1->width * ( k + 2 ) + offset1].xyz;
					v2 = grid2->verts[grid2->width * ( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}
					//
					v1 = grid2->verts[grid2->width * l + offset2].xyz;
					v2 = grid2->verts[grid2->width * ( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) < .01 &&
						 Q_fabs( v1[1] - v2[1] ) < .01 &&
						 Q_fabs( v1[2] - v2[2] ) < .01 ) {
						continue;
					}
					//
					//ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert row into grid2 right after after row l
					if ( m ) {
						column = grid2->width - 1;
					} else { column = 0;}
					grid2 = R_GridInsertRow( grid2, l + 1, column,
											 grid1->verts[grid1->width * ( k + 1 ) + offset1].xyz, grid1->heightLodError[k + 1] );
					grid2->lodStitched = qfalse;
					s_worldData.surfaces[grid2num].data = (surfaceType_t*) grid2;
					return qtrue;
				}
			}
		}
	}
	for ( n = 0; n < 2; n++ ) {
		//
		if ( n ) {
			offset1 = ( grid1->height - 1 ) * grid1->width;
		} else { offset1 = 0;}
		if ( R_MergedWidthPoints( grid1, offset1 ) ) {
			continue;
		}
		for ( k = grid1->width - 1; k > 1; k -= 2 ) {

			for ( m = 0; m < 2; m++ ) {

				if ( grid2->width >= MAX_GRID_SIZE ) {
					break;
				}
				if ( m ) {
					offset2 = ( grid2->height - 1 ) * grid2->width;
				} else { offset2 = 0;}
				//if (R_MergedWidthPoints(grid2, offset2))
				//	continue;
				for ( l = 0; l < grid2->width - 1; l++ ) {
					//
					v1 = grid1->verts[k + offset1].xyz;
					v2 = grid2->verts[l + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}

					v1 = grid1->verts[k - 2 + offset1].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}
					//
					v1 = grid2->verts[l + offset2].xyz;
					v2 = grid2->verts[( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) < .01 &&
						 Q_fabs( v1[1] - v2[1] ) < .01 &&
						 Q_fabs( v1[2] - v2[2] ) < .01 ) {
						continue;
					}
					//
					//ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert column into grid2 right after after column l
					if ( m ) {
						row = grid2->height - 1;
					} else { row = 0;}
					grid2 = R_GridInsertColumn( grid2, l + 1, row,
												grid1->verts[k - 1 + offset1].xyz, grid1->widthLodError[k + 1] );
					grid2->lodStitched = qfalse;
					s_worldData.surfaces[grid2num].data = (surfaceType_t*) grid2;
					return qtrue;
				}
			}
			for ( m = 0; m < 2; m++ ) {

				if ( grid2->height >= MAX_GRID_SIZE ) {
					break;
				}
				if ( m ) {
					offset2 = grid2->width - 1;
				} else { offset2 = 0;}
				//if (R_MergedHeightPoints(grid2, offset2))
				//	continue;
				for ( l = 0; l < grid2->height - 1; l++ ) {
					//
					v1 = grid1->verts[k + offset1].xyz;
					v2 = grid2->verts[grid2->width * l + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}

					v1 = grid1->verts[k - 2 + offset1].xyz;
					v2 = grid2->verts[grid2->width * ( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}
					//
					v1 = grid2->verts[grid2->width * l + offset2].xyz;
					v2 = grid2->verts[grid2->width * ( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) < .01 &&
						 Q_fabs( v1[1] - v2[1] ) < .01 &&
						 Q_fabs( v1[2] - v2[2] ) < .01 ) {
						continue;
					}
					//
					//ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert row into grid2 right after after row l
					if ( m ) {
						column = grid2->width - 1;
					} else { column = 0;}
					grid2 = R_GridInsertRow( grid2, l + 1, column,
											 grid1->verts[k - 1 + offset1].xyz, grid1->widthLodError[k + 1] );
					if ( !grid2 ) {
						break;
					}
					grid2->lodStitched = qfalse;
					s_worldData.surfaces[grid2num].data = (surfaceType_t*) grid2;
					return qtrue;
				}
			}
		}
	}
	for ( n = 0; n < 2; n++ ) {
		//
		if ( n ) {
			offset1 = grid1->width - 1;
		} else { offset1 = 0;}
		if ( R_MergedHeightPoints( grid1, offset1 ) ) {
			continue;
		}
		for ( k = grid1->height - 1; k > 1; k -= 2 ) {
			for ( m = 0; m < 2; m++ ) {

				if ( grid2->width >= MAX_GRID_SIZE ) {
					break;
				}
				if ( m ) {
					offset2 = ( grid2->height - 1 ) * grid2->width;
				} else { offset2 = 0;}
				//if (R_MergedWidthPoints(grid2, offset2))
				//	continue;
				for ( l = 0; l < grid2->width - 1; l++ ) {
					//
					v1 = grid1->verts[grid1->width * k + offset1].xyz;
					v2 = grid2->verts[l + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}

					v1 = grid1->verts[grid1->width * ( k - 2 ) + offset1].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}
					//
					v1 = grid2->verts[l + offset2].xyz;
					v2 = grid2->verts[( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) < .01 &&
						 Q_fabs( v1[1] - v2[1] ) < .01 &&
						 Q_fabs( v1[2] - v2[2] ) < .01 ) {
						continue;
					}
					//
					//ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert column into grid2 right after after column l
					if ( m ) {
						row = grid2->height - 1;
					} else { row = 0;}
					grid2 = R_GridInsertColumn( grid2, l + 1, row,
												grid1->verts[grid1->width * ( k - 1 ) + offset1].xyz, grid1->heightLodError[k + 1] );
					grid2->lodStitched = qfalse;
					s_worldData.surfaces[grid2num].data = (surfaceType_t*) grid2;
					return qtrue;
				}
			}
			for ( m = 0; m < 2; m++ ) {

				if ( grid2->height >= MAX_GRID_SIZE ) {
					break;
				}
				if ( m ) {
					offset2 = grid2->width - 1;
				} else { offset2 = 0;}
				//if (R_MergedHeightPoints(grid2, offset2))
				//	continue;
				for ( l = 0; l < grid2->height - 1; l++ ) {
					//
					v1 = grid1->verts[grid1->width * k + offset1].xyz;
					v2 = grid2->verts[grid2->width * l + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}

					v1 = grid1->verts[grid1->width * ( k - 2 ) + offset1].xyz;
					v2 = grid2->verts[grid2->width * ( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[1] - v2[1] ) > .1 ) {
						continue;
					}
					if ( Q_fabs( v1[2] - v2[2] ) > .1 ) {
						continue;
					}
					//
					v1 = grid2->verts[grid2->width * l + offset2].xyz;
					v2 = grid2->verts[grid2->width * ( l + 1 ) + offset2].xyz;
					if ( Q_fabs( v1[0] - v2[0] ) < .01 &&
						 Q_fabs( v1[1] - v2[1] ) < .01 &&
						 Q_fabs( v1[2] - v2[2] ) < .01 ) {
						continue;
					}
					//
					//ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert row into grid2 right after after row l
					if ( m ) {
						column = grid2->width - 1;
					} else { column = 0;}
					grid2 = R_GridInsertRow( grid2, l + 1, column,
											 grid1->verts[grid1->width * ( k - 1 ) + offset1].xyz, grid1->heightLodError[k + 1] );
					grid2->lodStitched = qfalse;
					s_worldData.surfaces[grid2num].data = (surfaceType_t*) grid2;
					return qtrue;
				}
			}
		}
	}
	return qfalse;
}

/*
===============
R_TryStitchPatch

This function will try to stitch patches in the same LoD group together for the highest LoD.

Only single missing vertice cracks will be fixed.

Vertices will be joined at the patch side a crack is first found, at the other side
of the patch (on the same row or column) the vertices will not be joined and cracks
might still appear at that side.
===============
*/
int R_TryStitchingPatch( int grid1num ) {
	int j, numstitches;
	srfGridMesh_t *grid1, *grid2;

	numstitches = 0;
	grid1 = (srfGridMesh_t *) s_worldData.surfaces[grid1num].data;
	for ( j = 0; j < s_worldData.numsurfaces; j++ ) {
		//
		grid2 = (srfGridMesh_t *) s_worldData.surfaces[j].data;
		// if this surface is not a grid
		if ( grid2->surfaceType != SF_GRID ) {
			continue;
		}
		// grids in the same LOD group should have the exact same lod radius
		if ( grid1->lodRadius != grid2->lodRadius ) {
			continue;
		}
		// grids in the same LOD group should have the exact same lod origin
		if ( grid1->lodOrigin[0] != grid2->lodOrigin[0] ) {
			continue;
		}
		if ( grid1->lodOrigin[1] != grid2->lodOrigin[1] ) {
			continue;
		}
		if ( grid1->lodOrigin[2] != grid2->lodOrigin[2] ) {
			continue;
		}
		//
		while ( R_StitchPatches( grid1num, j ) )
		{
			numstitches++;
		}
	}
	return numstitches;
}

/*
===============
R_StitchAllPatches
===============
*/
void R_StitchAllPatches( void ) {
	int i, stitched, numstitches;
	srfGridMesh_t *grid1;

	numstitches = 0;
	do
	{
		stitched = qfalse;
		for ( i = 0; i < s_worldData.numsurfaces; i++ ) {
			//
			grid1 = (srfGridMesh_t *) s_worldData.surfaces[i].data;
			// if this surface is not a grid
			if ( grid1->surfaceType != SF_GRID ) {
				continue;
			}
			//
			if ( grid1->lodStitched ) {
				continue;
			}
			//
			grid1->lodStitched = qtrue;
			stitched = qtrue;
			//
			numstitches += R_TryStitchingPatch( i );
		}
	}
	while ( stitched );
	ri.Printf( PRINT_ALL, "stitched %d LoD cracks\n", numstitches );
}

/*
===============
R_MovePatchSurfacesToHunk
===============
*/
void R_MovePatchSurfacesToHunk( void ) {
	int i, size;
	srfGridMesh_t *grid, *hunkgrid;

	for ( i = 0; i < s_worldData.numsurfaces; i++ ) {
		//
		grid = (srfGridMesh_t *) s_worldData.surfaces[i].data;
		// if this surface is not a grid
		if ( grid->surfaceType != SF_GRID ) {
			continue;
		}
		//
		size = ( grid->width * grid->height - 1 ) * sizeof( drawVert_t ) + sizeof( *grid );
		hunkgrid = (srfGridMesh_t*) ri.Hunk_Alloc( size, h_low );
		Com_Memcpy( hunkgrid, grid, size );

		hunkgrid->widthLodError = (float *)ri.Hunk_Alloc( grid->width * 4, h_low );
		Com_Memcpy( hunkgrid->widthLodError, grid->widthLodError, grid->width * 4 );

		hunkgrid->heightLodError = (float*)ri.Hunk_Alloc( grid->height * 4, h_low );
		Com_Memcpy( grid->heightLodError, grid->heightLodError, grid->height * 4 );

		R_FreeSurfaceGridMesh( grid );

		s_worldData.surfaces[i].data = (surfaceType_t *) hunkgrid;
	}
}

/*
===============
R_LoadSurfaces
===============
*/
static void R_LoadSurfaces( lump_t *surfs, lump_t *verts, lump_t *indexLump ) {
	dsurface_t  *in;
	msurface_t  *out;
	drawVert_t  *dv;
	int         *indexes;
	int count;
	int numFaces, numMeshes, numTriSurfs, numFlares;
	int i;

	numFaces = 0;
	numMeshes = 0;
	numTriSurfs = 0;
	numFlares = 0;

	in = ( dsurface_t * )( fileBase + surfs->fileofs );
	if ( surfs->filelen % sizeof( *in ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}
	count = surfs->filelen / sizeof( *in );

	dv = ( drawVert_t * )( fileBase + verts->fileofs );
	if ( verts->filelen % sizeof( *dv ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}

	indexes = ( int * )( fileBase + indexLump->fileofs );
	if ( indexLump->filelen % sizeof( *indexes ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}

	out = (msurface_t *)ri.Hunk_Alloc( count * sizeof( *out ), h_low );

	s_worldData.surfaces = out;
	s_worldData.numsurfaces = count;

	// Ridah, init the surface memory. This is optimization, so we don't have to
	// look for memory for each surface, we allocate a big block and just chew it up
	// as we go
	R_InitSurfMemory();

	for ( i = 0 ; i < count ; i++, in++, out++ ) {
		out->p02OpaquePeer=nullptr;
		out->p02SubmittedView=-1;
		out->p02SubmittedIndex=-1;
		switch ( LittleLong( in->surfaceType ) ) {
		case MST_PATCH:
			ParseMesh( in, dv, out );
			numMeshes++;
			break;
		case MST_TRIANGLE_SOUP:
			ParseTriSurf( in, dv, out, indexes );
			numTriSurfs++;
			break;
		case MST_PLANAR:
			ParseFace( in, dv, out, indexes );
			numFaces++;
			break;
		case MST_FLARE:
			ParseFlare( in, dv, out, indexes );
			numFlares++;
			break;
		default:
			ri.Error( ERR_DROP, "Bad surfaceType" );
		}
	}

#ifdef PATCH_STITCHING
	R_StitchAllPatches();
#endif

	R_FixSharedVertexLodError();

#ifdef PATCH_STITCHING
	R_MovePatchSurfacesToHunk();
#endif

	ri.Printf( PRINT_ALL, "...loaded %d faces, %i meshes, %i trisurfs, %i flares\n",
			   numFaces, numMeshes, numTriSurfs, numFlares );
}



/*
=================
R_LoadSubmodels
=================
*/

static bool R_P02CoplanarStaticShader(const shader_t* sh){
    return sh && !sh->defaultShader && !sh->isSky && !sh->polygonOffset &&
        !sh->numDeforms && !sh->numStates && !sh->remappedShader &&
        sh->numUnfoggedPasses>=1 && sh->numUnfoggedPasses<=2 && sh->stages[0];
}
static bool R_P02CoplanarCutout(const shader_t* sh){
    if(!R_P02CoplanarStaticShader(sh)||sh->cullType!=CT_TWO_SIDED||
        (sh->sort!=SS_SEE_THROUGH && sh->sort!=SS_OPAQUE))return false;
    const auto* st=sh->stages[0];const unsigned bits=st->stateBits;
    return (bits&GLS_ATEST_BITS)==GLS_ATEST_GE_80 &&
        (bits&GLS_DEPTHMASK_TRUE) && !(bits&(GLS_SRCBLEND_BITS|GLS_DSTBLEND_BITS|GLS_DEPTHTEST_DISABLE|GLS_DEPTHFUNC_EQUAL)) &&
        st->bundle[0].image[0] && !st->bundle[0].isLightmap && !st->bundle[0].isVideoMap &&
        st->bundle[0].numImageAnimations<=1 && st->bundle[0].tcGen==TCGEN_TEXTURE;
}
static bool R_P02CoplanarOpaque(const shader_t* sh){
    if(!R_P02CoplanarStaticShader(sh)||sh->cullType!=CT_FRONT_SIDED||sh->sort!=SS_OPAQUE)return false;
    const unsigned bits=sh->stages[0]->stateBits;
    return (bits&GLS_DEPTHMASK_TRUE) && !(bits&(GLS_ATEST_BITS|GLS_SRCBLEND_BITS|GLS_DSTBLEND_BITS|GLS_DEPTHTEST_DISABLE|GLS_DEPTHFUNC_EQUAL));
}
static DW_Coplanar::Point R_P02FaceNormal(const srfSurfaceFace_t* f){
    return {f->plane.normal[0],f->plane.normal[1],f->plane.normal[2]};
}
static bool R_P02FaceBoundary(const srfSurfaceFace_t* f,DW_Coplanar::Boundary& boundary){
    if(f->numPoints<3||f->numPoints>256||f->numIndices<3||f->numIndices>3072)return false;
    std::vector<DW_Coplanar::Point> points;points.reserve(f->numPoints);
    for(int i=0;i<f->numPoints;++i)points.push_back({f->points[i][0],f->points[i][1],f->points[i][2]});
    const auto* idx=reinterpret_cast<const int*>(reinterpret_cast<const byte*>(f)+f->ofsIndices);
    return DW_Coplanar::build(points,std::vector<int>(idx,idx+f->numIndices),R_P02FaceNormal(f),boundary);
}
// Only the immutable world model. No changes to BSP, collision, RTAS or materials.
// Resolve proven partial duplicates before either raster or BLAS consumes
// the world. Never touch collision, brush submodels, decals or cutouts.
static void R_P04F2ResolveDepth(){
    using namespace DW_P04F2;
    auto& world=s_worldData;
    if(!world.bmodels || !world.bmodels[0].firstSurface)return;
    auto& model=world.bmodels[0];
    struct Item {msurface_t* surf; srfSurfaceFace_t* face; Rect rect;};
    using Key=std::tuple<std::string,int,float,float,float,float>;
    std::map<Key,std::vector<int>> groups;
    std::vector<Item> items;
    for(int i=0;i<model.numSurfaces;i++){
        auto* s=model.firstSurface+i;
        if(!s->data || *s->data!=SF_FACE || !R_P02CoplanarOpaque(s->shader) ||
            s->shader->lightmapIndex<0 || s->shader->numUnfoggedPasses!=1 ||
            (s->shader->surfaceFlags&SURF_NODRAW))continue;
        auto* face=(srfSurfaceFace_t*)s->data;
        Rect q{};
        auto* idx=(const int*)((const byte*)face+face->ofsIndices);
        if(!rectangle(q,face->plane.normal,face->points,face->numPoints,idx,face->numIndices))continue;
        int index=int(items.size());
        items.push_back({s,face,q});
        for(int k=0;k<2;k++)groups[Key(s->shader->name,q.axis*2+k,face->plane.normal[q.axis],
            q.plane,q.lo[k],q.hi[k])].push_back(index);
    }
    struct Pair {int strip,wall,corners[4];};
    std::vector<Pair> pairs;
    std::vector<int> use(items.size());
    for(const auto& group:groups){
        if(group.second.size()<2 || group.second.size()>64)continue;
        for(int i:group.second)for(int j:group.second){
            if(i==j || items[i].surf->fogIndex!=items[j].surf->fogIndex)continue;
            Pair pair{i,j,{}};
            if(!trim(items[i].rect,items[j].rect,1-std::get<1>(group.first)%2,pair.corners))continue;
            ++use[i];++use[j];pairs.push_back(pair);
        }
    }
    unsigned fixed=0,linked=0;
    for(const auto& pair:pairs){
        if(use[pair.strip]!=1 || use[pair.wall]!=1)continue;
        const auto& a=items[pair.strip];const auto& b=items[pair.wall];
        // Both pieces must be co-visible in a leaf. Preserve visibility
        // when only the smaller piece would be submitted from another leaf.
        bool shared=false;
        std::vector<mnode_t*> extra;
        for(int i=world.numDecisionNodes;i<world.numnodes;i++){
            auto* leaf=world.nodes+i;bool strip=false,wall=false;
            for(int j=0;j<leaf->nummarksurfaces;j++){
                strip|=leaf->firstmarksurface[j]==a.surf;
                wall|=leaf->firstmarksurface[j]==b.surf;
            }
            if(strip && wall)shared=true;
            if(strip && !wall)extra.push_back(leaf);
        }
        if(!shared || extra.size()>16)continue;
        for(auto* leaf:extra){
            int n=leaf->nummarksurfaces;
            auto** marks=(msurface_t**)ri.Hunk_Alloc(int(sizeof(msurface_t*)*(n+1)),h_low);
            memcpy(marks,leaf->firstmarksurface,n*sizeof(msurface_t*));marks[n]=b.surf;
            leaf->firstmarksurface=marks;leaf->nummarksurfaces=n+1;++linked;
        }
        auto* face=a.face;
        float kept[4][VERTEXSIZE];
        for(int k=0;k<4;k++)memcpy(kept[k],face->points[pair.corners[k]],sizeof(kept[k]));
        const int triangles[6]={0,1,2,0,2,3};
        memcpy(face->points,kept,sizeof(kept));
        memcpy((byte*)face+face->ofsIndices,triangles,sizeof(triangles));
        face->numPoints=4;face->numIndices=6;++fixed;
        if(QD3D12_P01Enabled())ri.Printf(PRINT_ALL,"P04F2_DEPTH strip=%d wall=%d shader=%s lm=%d/%d axis=%d plane=%.3f\n",
            int(a.surf-world.surfaces),int(b.surf-world.surfaces),a.surf->shader->name,
            a.surf->shader->lightmapIndex,b.surf->shader->lightmapIndex,a.rect.axis,a.rect.plane);
    }
    if(QD3D12_P01Enabled())ri.Printf(PRINT_ALL,"P04F2_MAP name=%s candidates=%u fixed=%u links=%u\n",
        world.name,unsigned(pairs.size()),fixed,linked);
}

static void R_P02FindCoplanarOppositeFaces(){
    const auto& world=s_worldData.bmodels[0];
    std::map<DW_Coplanar::Boundary,std::vector<msurface_t*>> candidates;
    for(int i=0;i<world.numSurfaces;++i){
        auto* s=world.firstSurface+i;
        if(!s->data||*s->data!=SF_FACE||!R_P02CoplanarCutout(s->shader))continue;
        DW_Coplanar::Boundary boundary;
        if(R_P02FaceBoundary(reinterpret_cast<const srfSurfaceFace_t*>(s->data),boundary))
            candidates[std::move(boundary)].push_back(s);
    }
    int paired=0;
    // Ambiguous groups never get suppressed. Count every qualifying opaque peer.
    std::map<msurface_t*,int> matches;
    if(!candidates.empty())for(int i=0;i<world.numSurfaces;++i){
        auto* s=world.firstSurface+i;
        if(!s->data||*s->data!=SF_FACE||!R_P02CoplanarOpaque(s->shader))continue;
        DW_Coplanar::Boundary boundary;
        const auto* opaque=reinterpret_cast<const srfSurfaceFace_t*>(s->data);
        if(!R_P02FaceBoundary(opaque,boundary))continue;
        const auto found=candidates.find(boundary);if(found==candidates.end())continue;
        for(auto* cut:found->second){
            const auto* face=reinterpret_cast<const srfSurfaceFace_t*>(cut->data);
            if(cut->fogIndex!=s->fogIndex||!DW_Coplanar::opposite(R_P02FaceNormal(face),R_P02FaceNormal(opaque)))continue;
            ++matches[cut];cut->p02OpaquePeer=s;
        }
    }
    for(const auto& m:matches){
        auto* cut=m.first;
        if(m.second!=1){cut->p02OpaquePeer=nullptr;continue;}
        ++paired;
        if (QD3D12_P01Enabled()) ri.Printf(PRINT_ALL,"P02B7C_PAIR cut=%d peer=%d cutShader=%s peerShader=%s fog=%d\n",
            int(cut-s_worldData.surfaces),int(cut->p02OpaquePeer-s_worldData.surfaces),
            cut->shader->name,cut->p02OpaquePeer->shader->name,cut->fogIndex);
    }
    if (QD3D12_P01Enabled()) ri.Printf(PRINT_ALL,"P02B7C_MAP map=%s boundaryGroups=%u paired=%d\n",s_worldData.name,(unsigned)candidates.size(),paired);
}

static void R_LoadSubmodels( lump_t *l ) {
	dmodel_t    *in;
	bmodel_t    *out;
	int i, j, count;

	in = ( dmodel_t * )( fileBase + l->fileofs );
	if ( l->filelen % sizeof( *in ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}
	count = l->filelen / sizeof( *in );

	s_worldData.bmodels = out = (bmodel_t *)ri.Hunk_Alloc( count * sizeof( *out ), h_low );
	s_p03BmodelCount=count;

	for ( i = 0 ; i < count ; i++, in++, out++ ) {
		model_t *model;

		model = R_AllocModel();

		assert( model != NULL );            // this should never happen

		model->type = MOD_BRUSH;
		model->bmodel = out;
		Com_sprintf( model->name, sizeof( model->name ), "*%d", i );

		for ( j = 0 ; j < 3 ; j++ ) {
			out->bounds[0][j] = LittleFloat( in->mins[j] );
			out->bounds[1][j] = LittleFloat( in->maxs[j] );
		}

		out->firstSurface = s_worldData.surfaces + LittleLong( in->firstSurface );
		out->numSurfaces = LittleLong( in->numSurfaces );
		out->dxrMesh.cachedFrame = -1;
		for ( j = 0; j < MAX_DXR_SURFACES; ++j ) {
			out->dxrMesh.dxrSurfaces[j].cachedFrame = -1;
		}
		if (i != 0 && out->numSurfaces > MAX_DXR_SURFACES) {
			const int extraCount = out->numSurfaces - MAX_DXR_SURFACES;
			out->dxrMesh.extraBrushSurfaces = static_cast<trDXRSurface_t*>(
				ri.Hunk_Alloc(extraCount * sizeof(trDXRSurface_t), h_low));
			out->dxrMesh.extraBrushSurfaceCount = extraCount;
			for (j = 0; j < extraCount; ++j)
				out->dxrMesh.extraBrushSurfaces[j] = trDXRSurface_t{};
		}
	}
}



//==================================================================

/*
=================
R_SetParent
=================
*/
static void R_SetParent( mnode_t *node, mnode_t *parent ) {
	node->parent = parent;
	if ( node->contents != -1 ) {
		return;
	}
	R_SetParent( node->children[0], node );
	R_SetParent( node->children[1], node );
}

/*
=================
R_LoadNodesAndLeafs
=================
*/
static void R_LoadNodesAndLeafs( lump_t *nodeLump, lump_t *leafLump ) {
	int i, j, p;
	dnode_t     *in;
	dleaf_t     *inLeaf;
	mnode_t     *out;
	int numNodes, numLeafs;

	in = ( dnode_t * )( fileBase + nodeLump->fileofs );
	if ( nodeLump->filelen % sizeof( dnode_t ) ||
		 leafLump->filelen % sizeof( dleaf_t ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}
	numNodes = nodeLump->filelen / sizeof( dnode_t );
	numLeafs = leafLump->filelen / sizeof( dleaf_t );

	out = (mnode_t *)ri.Hunk_Alloc( ( numNodes + numLeafs ) * sizeof( *out ), h_low );

	s_worldData.nodes = out;
	s_worldData.numnodes = numNodes + numLeafs;
	s_worldData.numDecisionNodes = numNodes;

	// load nodes
	for ( i = 0 ; i < numNodes; i++, in++, out++ )
	{
		for ( j = 0 ; j < 3 ; j++ )
		{
			out->mins[j] = LittleLong( in->mins[j] );
			out->maxs[j] = LittleLong( in->maxs[j] );
		}

		p = LittleLong( in->planeNum );
		out->plane = s_worldData.planes + p;

		out->contents = CONTENTS_NODE;  // differentiate from leafs

		for ( j = 0 ; j < 2 ; j++ )
		{
			p = LittleLong( in->children[j] );
			if ( p >= 0 ) {
				out->children[j] = s_worldData.nodes + p;
			} else {
				out->children[j] = s_worldData.nodes + numNodes + ( -1 - p );
			}
		}
	}

	// load leafs
	inLeaf = ( dleaf_t * )( fileBase + leafLump->fileofs );
	for ( i = 0 ; i < numLeafs ; i++, inLeaf++, out++ )
	{
		for ( j = 0 ; j < 3 ; j++ )
		{
			out->mins[j] = LittleLong( inLeaf->mins[j] );
			out->maxs[j] = LittleLong( inLeaf->maxs[j] );
		}

		out->cluster = LittleLong( inLeaf->cluster );
		out->area = LittleLong( inLeaf->area );

		if ( out->cluster >= s_worldData.numClusters ) {
			s_worldData.numClusters = out->cluster + 1;
		}

		out->firstmarksurface = s_worldData.marksurfaces +
								LittleLong( inLeaf->firstLeafSurface );
		out->nummarksurfaces = LittleLong( inLeaf->numLeafSurfaces );
	}

	// chain decendants
	R_SetParent( s_worldData.nodes, NULL );
}

//=============================================================================

/*
=================
R_LoadShaders
=================
*/
static void R_LoadShaders( lump_t *l ) {
	int i, count;
	dshader_t   *in, *out;

	in = ( dshader_t * )( fileBase + l->fileofs );
	if ( l->filelen % sizeof( *in ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}
	count = l->filelen / sizeof( *in );
	out = (dshader_t*)ri.Hunk_Alloc( count * sizeof( *out ), h_low );

	s_worldData.shaders = out;
	s_worldData.numShaders = count;

	memcpy( out, in, count * sizeof( *out ) );

	for ( i = 0 ; i < count ; i++ ) {
		out[i].surfaceFlags = LittleLong( out[i].surfaceFlags );
		out[i].contentFlags = LittleLong( out[i].contentFlags );
	}
}


/*
=================
R_LoadMarksurfaces
=================
*/
static void R_LoadMarksurfaces( lump_t *l ) {
	int i, j, count;
	int     *in;
	msurface_t **out;

	in = ( int * )( fileBase + l->fileofs );
	if ( l->filelen % sizeof( *in ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}
	count = l->filelen / sizeof( *in );
	out = (msurface_t **) ri.Hunk_Alloc( count * sizeof( *out ), h_low );

	s_worldData.marksurfaces = out;
	s_worldData.nummarksurfaces = count;

	for ( i = 0 ; i < count ; i++ )
	{
		j = LittleLong( in[i] );
		out[i] = s_worldData.surfaces + j;
	}
}


/*
=================
R_LoadPlanes
=================
*/
static void R_LoadPlanes( lump_t *l ) {
	int i, j;
	cplane_t    *out;
	dplane_t    *in;
	int count;
	int bits;

	in = ( dplane_t * )( fileBase + l->fileofs );
	if ( l->filelen % sizeof( *in ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}
	count = l->filelen / sizeof( *in );
	out = (cplane_t *)ri.Hunk_Alloc( count * 2 * sizeof( *out ), h_low );

	s_worldData.planes = out;
	s_worldData.numplanes = count;

	for ( i = 0 ; i < count ; i++, in++, out++ ) {
		bits = 0;
		for ( j = 0 ; j < 3 ; j++ ) {
			out->normal[j] = LittleFloat( in->normal[j] );
			if ( out->normal[j] < 0 ) {
				bits |= 1 << j;
			}
		}

		out->dist = LittleFloat( in->dist );
		out->type = PlaneTypeForNormal( out->normal );
		out->signbits = bits;
	}
}

/*
=================
R_LoadFogs

=================
*/
static void R_LoadFogs( lump_t *l, lump_t *brushesLump, lump_t *sidesLump ) {
	int i;
	fog_t       *out;
	dfog_t      *fogs;
	dbrush_t    *brushes, *brush;
	dbrushside_t    *sides;
	int count, brushesCount, sidesCount;
	int sideNum;
	int planeNum;
	shader_t    *shader;
	float d;
	int firstSide;

	fogs = ( dfog_t * )( fileBase + l->fileofs );
	if ( l->filelen % sizeof( *fogs ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}
	count = l->filelen / sizeof( *fogs );

	// create fog strucutres for them
	s_worldData.numfogs = count + 1;
	s_worldData.fogs = (fog_t *)ri.Hunk_Alloc( s_worldData.numfogs * sizeof( *out ), h_low );
	out = s_worldData.fogs + 1;

	if ( !count ) {
		return;
	}

	brushes = (dbrush_t* )( fileBase + brushesLump->fileofs );
	if ( brushesLump->filelen % sizeof( *brushes ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}
	brushesCount = brushesLump->filelen / sizeof( *brushes );

	sides = (dbrushside_t* )( fileBase + sidesLump->fileofs );
	if ( sidesLump->filelen % sizeof( *sides ) ) {
		ri.Error( ERR_DROP, "LoadMap: funny lump size in %s",s_worldData.name );
	}
	sidesCount = sidesLump->filelen / sizeof( *sides );

	for ( i = 0 ; i < count ; i++, fogs++ ) {
		out->originalBrushNumber = LittleLong( fogs->brushNum );

		if ( (unsigned)out->originalBrushNumber >= brushesCount ) {
			ri.Error( ERR_DROP, "fog brushNumber out of range" );
		}
		brush = brushes + out->originalBrushNumber;

		firstSide = LittleLong( brush->firstSide );

		if ( (unsigned)firstSide > sidesCount - 6 ) {
			ri.Error( ERR_DROP, "fog brush sideNumber out of range" );
		}

		// brushes are always sorted with the axial sides first
		sideNum = firstSide + 0;
		planeNum = LittleLong( sides[ sideNum ].planeNum );
		out->bounds[0][0] = -s_worldData.planes[ planeNum ].dist;

		sideNum = firstSide + 1;
		planeNum = LittleLong( sides[ sideNum ].planeNum );
		out->bounds[1][0] = s_worldData.planes[ planeNum ].dist;

		sideNum = firstSide + 2;
		planeNum = LittleLong( sides[ sideNum ].planeNum );
		out->bounds[0][1] = -s_worldData.planes[ planeNum ].dist;

		sideNum = firstSide + 3;
		planeNum = LittleLong( sides[ sideNum ].planeNum );
		out->bounds[1][1] = s_worldData.planes[ planeNum ].dist;

		sideNum = firstSide + 4;
		planeNum = LittleLong( sides[ sideNum ].planeNum );
		out->bounds[0][2] = -s_worldData.planes[ planeNum ].dist;

		sideNum = firstSide + 5;
		planeNum = LittleLong( sides[ sideNum ].planeNum );
		out->bounds[1][2] = s_worldData.planes[ planeNum ].dist;

		// get information from the shader for fog parameters
		shader = R_FindShader( fogs->shader, LIGHTMAP_NONE, qtrue );

		out->parms = shader->fogParms;

		out->colorInt = ColorBytes4( shader->fogParms.color[0] * tr.identityLight,
									 shader->fogParms.color[1] * tr.identityLight,
									 shader->fogParms.color[2] * tr.identityLight, 1.0 );

		d = shader->fogParms.depthForOpaque < 1 ? 1 : shader->fogParms.depthForOpaque;
		out->tcScale = 1.0f / ( d * 8 );

		// set the gradient vector
		sideNum = LittleLong( fogs->visibleSide );

		if ( sideNum == -1 ) {
			out->hasSurface = qfalse;
		} else {
			out->hasSurface = qtrue;
			planeNum = LittleLong( sides[ firstSide + sideNum ].planeNum );
			VectorSubtract( vec3_origin, s_worldData.planes[ planeNum ].normal, out->surface );
			out->surface[3] = -s_worldData.planes[ planeNum ].dist;
		}

		out++;
	}

}


/*
==============
R_FindLightGridBounds
==============
*/
void R_FindLightGridBounds( vec3_t mins, vec3_t maxs ) {
	world_t *w;
	msurface_t  *surf;
	srfSurfaceFace_t *surfFace;
//	cplane_t	*plane;
	struct shader_s     *shd;

	qboolean foundGridBrushes = qfalse;
	int i,j;

	w = &s_worldData;

//----(SA)	temp - disable this whole thing for now
	VectorCopy( w->bmodels[0].bounds[0], mins );
	VectorCopy( w->bmodels[0].bounds[1], maxs );
	return;
//----(SA)	temp




	ClearBounds( mins, maxs );

// wrong!
	for ( i = 0; i < w->bmodels[0].numSurfaces; i++ ) {
		surf = w->bmodels[0].firstSurface + i;
		shd = surf->shader;

		if ( !( *surf->data == SF_FACE ) ) {
			continue;
		}

		if ( !( shd->contentFlags & CONTENTS_LIGHTGRID ) ) {
			continue;
		}

		foundGridBrushes = qtrue;
	}


// wrong!
	for ( i = 0; i < w->numsurfaces; i++ ) {
		surf = &w->surfaces[i];
		shd = surf->shader;
		if ( !( *surf->data == SF_FACE ) ) {
			continue;
		}

		if ( !( shd->contentFlags & CONTENTS_LIGHTGRID ) ) {
			continue;
		}

		foundGridBrushes = qtrue;

		surfFace = ( srfSurfaceFace_t * )surf->data;

		for ( j = 0; j < surfFace->numPoints; j++ ) {
			AddPointToBounds( surfFace->points[j], mins, maxs );
		}

	}

	// go through brushes looking for lightgrid
//	for ( i = 0 ; i < numbrushes ; i++ ) {
//		db = &dbrushes[i];
//
//		if (!(dshaders[db->shaderNum].contentFlags & CONTENTS_LIGHTGRID)) {
//			continue;
//		}
//
//		foundGridBrushes = qtrue;
//
//		// go through light grid surfaces for bounds
//		for ( j = 0 ; j < db->numSides ; j++ ) {
//			s = &dbrushsides[ db->firstSide + j ];
//
//			surfmin[0] = -dplanes[ dbrushsides[ db->firstSide + 0 ].planeNum ].dist - 1;
//			surfmin[1] = -dplanes[ dbrushsides[ db->firstSide + 2 ].planeNum ].dist - 1;
//			surfmin[2] = -dplanes[ dbrushsides[ db->firstSide + 4 ].planeNum ].dist - 1;
//			surfmax[0] = dplanes[ dbrushsides[ db->firstSide + 1 ].planeNum ].dist + 1;
//			surfmax[1] = dplanes[ dbrushsides[ db->firstSide + 3 ].planeNum ].dist + 1;
//			surfmax[2] = dplanes[ dbrushsides[ db->firstSide + 5 ].planeNum ].dist + 1;
//			AddPointToBounds (surfmin, mins, maxs);
//			AddPointToBounds (surfmax, mins, maxs);
//		}
//	}


//----(SA)	temp
	foundGridBrushes = qfalse;  // disable this whole thing for now
//----(SA)	temp

	if ( !foundGridBrushes ) {
		VectorCopy( w->bmodels[0].bounds[0], mins );
		VectorCopy( w->bmodels[0].bounds[1], maxs );
	}
}

/*
================
R_LoadLightGrid

================
*/
void R_LoadLightGrid( lump_t *l ) {
	int i;
	vec3_t maxs;
	int numGridPoints;
	world_t *w;
//	float	*wMins, *wMaxs;
	vec3_t wMins, wMaxs;

	w = &s_worldData;

	w->lightGridInverseSize[0] = 1.0 / w->lightGridSize[0];
	w->lightGridInverseSize[1] = 1.0 / w->lightGridSize[1];
	w->lightGridInverseSize[2] = 1.0 / w->lightGridSize[2];

//----(SA)	modified
	R_FindLightGridBounds( wMins, wMaxs );
//	wMins = w->bmodels[0].bounds[0];
//	wMaxs = w->bmodels[0].bounds[1];
//----(SA)	end

	for ( i = 0 ; i < 3 ; i++ ) {
		w->lightGridOrigin[i] = w->lightGridSize[i] * ceil( wMins[i] / w->lightGridSize[i] );
		maxs[i] = w->lightGridSize[i] * floor( wMaxs[i] / w->lightGridSize[i] );
		w->lightGridBounds[i] = ( maxs[i] - w->lightGridOrigin[i] ) / w->lightGridSize[i] + 1;
	}

	numGridPoints = w->lightGridBounds[0] * w->lightGridBounds[1] * w->lightGridBounds[2];

	if ( l->filelen != numGridPoints * 8 ) {
		ri.Printf( PRINT_WARNING, "WARNING: light grid mismatch\n" );
		w->lightGridData = NULL;
		return;
	}

	w->lightGridData = (byte *)ri.Hunk_Alloc( l->filelen, h_low );
	memcpy( w->lightGridData, ( void * )( fileBase + l->fileofs ), l->filelen );

	// deal with overbright bits
	for ( i = 0 ; i < numGridPoints ; i++ ) {
		R_ColorShiftLightingBytes( &w->lightGridData[i * 8], &w->lightGridData[i * 8] );
		R_ColorShiftLightingBytes( &w->lightGridData[i * 8 + 3], &w->lightGridData[i * 8 + 3] );
	}
}

/*
================
R_LoadEntities
================
*/
static DW_DoorProbe::Models s_ulaDoors;
static void R_IndexShadowDoors(char* cursor){
    s_ulaDoors={};
    DW_DoorProbe::motion()={};
    DW_DoorProbe::Models parsed{};
    while(cursor){
        const char* token=COM_ParseExt(&cursor,qtrue);
        if(!*token)break;
        if(std::strcmp(token,"{"))return;
        int model=0;
        bool door=false;
        for(;;){
            token=COM_ParseExt(&cursor,qtrue);
            if(!*token)return;
            if(!std::strcmp(token,"}"))break;
            const bool isClass=!Q_stricmp(token,"classname");
            const bool isModel=!Q_stricmp(token,"model");
            token=COM_ParseExt(&cursor,qtrue);
            if(!cursor)return;
            if(isClass)door=!Q_stricmp(token,"func_door") || !Q_stricmp(token,"func_door_rotating");
            if(isModel)model=DW_DoorProbe::Models::index(token);
        }
        parsed.record(model,door);
    }
    s_ulaDoors=parsed;
}
void R_LoadEntities( lump_t *l ) {
	char *p, *token, *s;
	char keyname[MAX_TOKEN_CHARS];
	char value[MAX_TOKEN_CHARS];
	world_t *w;

	w = &s_worldData;
	w->lightGridSize[0] = 64;
	w->lightGridSize[1] = 64;
	w->lightGridSize[2] = 128;

	p = ( char * )( fileBase + l->fileofs );

	// store for reference by the cgame
	w->entityString = (char *)ri.Hunk_Alloc( l->filelen + 1, h_low );
	strcpy( w->entityString, p );
	w->entityParsePoint = w->entityString;
    R_IndexShadowDoors(w->entityString);

	token = COM_ParseExt( &p, qtrue );
	if ( !*token || *token != '{' ) {
		return;
	}

	// only parse the world spawn
	while ( 1 ) {
		// parse key
		token = COM_ParseExt( &p, qtrue );

		if ( !*token || *token == '}' ) {
			break;
		}
		Q_strncpyz( keyname, token, sizeof( keyname ) );

		// parse value
		token = COM_ParseExt( &p, qtrue );

		if ( !*token || *token == '}' ) {
			break;
		}
		Q_strncpyz( value, token, sizeof( value ) );

		// check for remapping of shaders for vertex lighting
		s = "vertexremapshader";
		if ( !Q_strncmp( keyname, s, strlen( s ) ) ) {
			s = strchr( value, ';' );
			if ( !s ) {
				ri.Printf( PRINT_WARNING, "WARNING: no semi colon in vertexshaderremap '%s'\n", value );
				break;
			}
			*s++ = 0;
			if ( r_vertexLight->integer ) {
				R_RemapShader( value, s, "0" );
			}
			continue;
		}
		// check for remapping of shaders
		s = "remapshader";
		if ( !Q_strncmp( keyname, s, strlen( s ) ) ) {
			s = strchr( value, ';' );
			if ( !s ) {
				ri.Printf( PRINT_WARNING, "WARNING: no semi colon in shaderremap '%s'\n", value );
				break;
			}
			*s++ = 0;
			R_RemapShader( value, s, "0" );
			continue;
		}
		// check for a different grid size
		if ( !Q_stricmp( keyname, "gridsize" ) ) {
			sscanf( value, "%f %f %f", &w->lightGridSize[0], &w->lightGridSize[1], &w->lightGridSize[2] );
			continue;
		}
	}
}

/*
=================
R_GetEntityToken
=================
*/
qboolean R_GetEntityToken( char *buffer, int size ) {
	const char  *s;

	s = COM_Parse( &s_worldData.entityParsePoint );
	Q_strncpyz( buffer, s, size );
	if ( !s_worldData.entityParsePoint || !s[0] ) {
		s_worldData.entityParsePoint = s_worldData.entityString;
		return qfalse;
	} else {
		return qtrue;
	}
}

// -----------------------------------------------------------------------------
// Ray tracing BSP mesh storage
// -----------------------------------------------------------------------------

typedef struct bspRaytracingMesh_s
{
    // Retain the source shader for live remaps, indexed by the original surface.
    shader_t* sourceShader;
    unsigned materialId() const {
        const auto* sh=sourceShader && sourceShader->remappedShader?sourceShader->remappedShader:sourceShader;
        return sh?unsigned(sh->index)+1:0;
    }
	glRaytracingMeshHandle_t handle;
	int                      surfaceIndex;
} bspRaytracingMesh_t;

static bspRaytracingMesh_t* s_bspRtMeshes = NULL;
static int                  s_numBspRtMeshes = 0;
unsigned r_p04RemapRevision=0;
static unsigned s_p04Synced=0;

// P03A: one immutable BSP mesh per eligible surface, one RT instance per
// submitted brush occurrence. Occurrence is a frame-local pairing, not a
// persistent gameplay entity ID. Inactive slots are retained, not ray-visible.
struct P03BrushSlot {
    std::vector<glRaytracingInstanceHandle_t> instances;
    float transform[12]{};
    bool active=false;
    bool touched=false;
    uint64_t lastSeen=0;
    float previous[12]{};
    bool historyValid=false;
    bool complete=false; // optimized supplemental slot only
};
struct P03BrushModel {
    std::vector<glRaytracingMeshHandle_t> eligibleMeshes;
    std::vector<P03BrushSlot> slots;
    std::map<DW_P03C::Key,P03BrushSlot> stableSlots;
    unsigned submitted=0;
};
static bool s_p03BrushMode=false;
static uint64_t s_p03cBrushEpoch=0;
static std::vector<glRaytracingMeshHandle_t> s_p03SurfaceMeshes;
static std::vector<P03BrushModel> s_p03BrushModels;

bool R_P03BrushOwnershipActive() { return s_p03BrushMode && tr.world==&s_worldData; }

void R_P03SyncBrushInstances(const trRefdef_t& scene) {
    if(tr.world==&s_worldData && s_p04Synced!=r_p04RemapRevision){
        for(int i=0;i<s_numBspRtMeshes;++i){
            const auto& m=s_bspRtMeshes[i];
            glRaytracingP04Bsp(m.handle,m.materialId());
        }
        s_p04Synced=r_p04RemapRevision;
        QD3D12_P01Sample("p04c_remap_revision",s_p04Synced);
    }
    if(!R_P03BrushOwnershipActive()) return;
    const bool identity=ri.Cvar_Get("dw_p03Identity","0",0)->integer==2;
    ++s_p03cBrushEpoch;
    unsigned stableCount=0,conflicts=0,brushReclaimed=0,stableReused=0;
    for(auto& model:s_p03BrushModels){model.submitted=0;for(auto& kv:model.stableSlots)kv.second.touched=false;}
    unsigned submitted=0, surfaces=0, failures=0, retired=0, updates=0;
    unsigned supplemental=0,supplementalSurfaces=0,duplicates=0,supplementalFailures=0,surfaceBudgetDropped=0;
    unsigned emptyModels=0,invalidBudget=0,unchangedReused=0;
    uint64_t admittedBspSurfaces=0;
    int surfaceBudgetUsed=0;
    const int mode=identity?ri.Cvar_Get("dw_p03Offscreen","0",0)->integer:0;
    const bool offscreen=DW_P03D::enabledMode(mode);
    const bool optimized=mode==2;
    const int extra=offscreen && scene.p03dBrushes.count>=0 && scene.p03dBrushes.count<=DW_P03D::capacity?scene.p03dBrushes.count:0;
    // A conservative model-index gate also covers untagged raster submissions
    // and the older cgame snapshot during interpolation. Never duplicate a brush.
    std::vector<unsigned char> present;
    if(extra)present.resize(s_p03BmodelCount,0);
    for(int i=0;i<scene.num_entities+extra;++i) {
        const bool supplement=i>=scene.num_entities;
        const trRefEntity_t* ent=nullptr;
        int modelIndex=0;
        float transform[12];
        DW_P03C::Key key{};
        bool keyed=false;
        if(!supplement){
            ent=&scene.entities[i];
            if(ent->e.reType!=RT_MODEL || (ent->e.renderfx&(RF_FIRST_PERSON|RF_DEPTHHACK|RF_THIRD_PERSON)))continue;
            const auto* model=R_GetModelByHandle(ent->e.hModel);
            if(!model || model->type!=MOD_BRUSH || !model->bmodel)continue;
            modelIndex=int(model->bmodel-s_worldData.bmodels);
            if(!DW_P03D::validModel(modelIndex,s_p03BmodelCount))continue;
            if(extra)present[modelIndex]=1;
            orientationr_t orientation{};
            R_RotateForEntity(ent,nullptr,&orientation);
            DW_P03::transform(orientation.modelMatrix,transform);
            const auto& e=ent->e;
            keyed=identity && DW_P03C::valid(e.p03IdentityTag,e.p03Generation,e.p03EntityNumber,MAX_GENTITIES);
            if(keyed)key=DW_P03C::Key{e.p03EntityNumber,int(e.p03IdentityTag&255u),e.hModel,e.customSkin,e.customShader,e.skinNum,e.p03Generation};
        }else{
            const auto& record=scene.p03dBrushes.records[i-scene.num_entities];
            modelIndex=record.model;
            if(!DW_P03D::validModel(modelIndex,s_p03BmodelCount)){++supplementalFailures;continue;}
            if(present[modelIndex]){++duplicates;continue;}
            // Use authoritative collision transform; no cgame animation or effects.
            float axis[3][3];
            AnglesToAxis(record.angles,axis);
            for(int r=0;r<3;++r){for(int c=0;c<3;++c)transform[r*4+c]=axis[c][r];transform[r*4+3]=record.origin[r];}
            // Separate namespace; never claim temporal continuity across the snapshot handoff.
            keyed=true;
            key=DW_P03C::Key{record.number,optimized?161:160,modelIndex,0,0,0,1};
        }
        if(!DW_P03::validTransform(transform)){if(supplement)++supplementalFailures;else ++failures;continue;}
        const auto* bm=&s_worldData.bmodels[modelIndex];
        auto& state=s_p03BrushModels[modelIndex];
        const bool compact=supplement && optimized;
        const int eligibleCount=int(state.eligibleMeshes.size());
        const int surfaceCount=compact?eligibleCount:bm->numSurfaces;
        if(supplement){
            if(!eligibleCount)++emptyModels;
            if(compact){
                const auto decision=DW_P03D::classifySurfaces(surfaceBudgetUsed,eligibleCount);
                if(decision==DW_P03D::SurfaceDecision::empty)continue;
                if(decision==DW_P03D::SurfaceDecision::invalid){++invalidBudget;++supplementalFailures;continue;}
                if(decision==DW_P03D::SurfaceDecision::limit){++surfaceBudgetDropped;continue;}
            }else if(!DW_P03D::surfaceRoom(surfaceBudgetUsed,bm->numSurfaces)){++surfaceBudgetDropped;continue;}
        }
        P03BrushSlot* chosen=nullptr;
        if(keyed){
            auto it=state.stableSlots.find(key);
            if(it!=state.stableSlots.end()){
                if(!it->second.touched){chosen=&it->second;++stableReused;}
                else ++conflicts;
            } else if(state.stableSlots.size()<DW_P03C::capacity){
                chosen=&state.stableSlots.emplace(key,P03BrushSlot{}).first->second;
            }
            if(chosen){++stableCount;chosen->touched=true;}
        }
        if(!chosen && supplement){++supplementalFailures;continue;}
        if(!chosen){
            const unsigned ordinal=state.submitted++;
            if(ordinal>=state.slots.size()) state.slots.resize(ordinal+1);
            chosen=&state.slots[ordinal];
        }
        ++submitted;
        if(supplement){++supplemental;surfaceBudgetUsed+=surfaceCount;admittedBspSurfaces+=bm->numSurfaces;}
        auto& slot=*chosen;
        slot.historyValid=!supplement && DW_P03C::consecutive(slot.lastSeen,s_p03cBrushEpoch);
        std::memcpy(slot.previous,slot.historyValid?slot.transform:transform,sizeof(transform));
        slot.lastSeen=s_p03cBrushEpoch;
        if(slot.instances.empty()) slot.instances.resize(surfaceCount,0);
        const bool changed=std::memcmp(slot.transform,transform,sizeof(transform))!=0;
        const bool door=s_ulaDoors.door(modelIndex);
        if(door && changed && slot.active && QD3D12_P01Enabled()){
            const auto stamp=QD3D12_CurrentProfileStamp();
            auto& motion=DW_DoorProbe::motion();
            if(!motion.active(stamp.frame)){
                motion={stamp.frame,modelIndex};
                QD3D12_P01Sample("ula06b_door_model",modelIndex);
                QD3D12_P01Sample("ula06b_door_x",transform[3]);
                QD3D12_P01Sample("ula06b_door_y",transform[7]);
                QD3D12_P01Sample("ula06b_door_z",transform[11]);
                QD3D12_P01Sample("ula06b_door_axis_x",transform[0]);
                QD3D12_P01Sample("ula06b_door_axis_y",transform[4]);
            }
        }
        if(compact && DW_P03D::reuseComplete(slot.active,slot.complete,changed)){
            surfaces+=surfaceCount;supplementalSurfaces+=surfaceCount;++unchangedReused;
            continue;
        }
        const bool retry=compact && !slot.complete;
        unsigned completeCount=0;
        const int first=int(bm->firstSurface-s_worldData.surfaces);
        for(int j=0;j<surfaceCount;++j) {
            glRaytracingMeshHandle_t mesh=0;
            if(compact)mesh=state.eligibleMeshes[j];
            else{
                const int surface=first+j;
                if(surface<0 || surface>=int(s_p03SurfaceMeshes.size())) {++failures;if(supplement)++supplementalFailures;continue;}
                mesh=s_p03SurfaceMeshes[surface];
                if(!mesh) continue; // original BSP eligibility; alpha is P04.
            }
            auto& handle=slot.instances[j];
            glRaytracingInstanceDesc_t desc{};
            desc.meshHandle=mesh;
            desc.instanceID=compact?GL_RAYTRACING_INSTANCE_OFFSCREEN_BRUSH:GL_RAYTRACING_INSTANCE_TRANSFORMED_BRUSH;
            desc.mask=door?4u:0xFFu;
            std::memcpy(desc.transform,transform,sizeof(transform));
            if(!handle) {handle=glRaytracingCreateInstance(&desc);++updates;}
            else {
                if((changed || retry) && !glRaytracingUpdateInstance(handle,&desc)) {++failures;if(supplement)++supplementalFailures;continue;}
                if((!slot.active || retry) && !glRaytracingSetP03InstanceActive(handle,true)){++failures;if(supplement)++supplementalFailures;continue;}
                if(changed || retry) ++updates;
            }
            if(handle){++surfaces;++completeCount;if(supplement)++supplementalSurfaces;}
            else {++failures;if(supplement)++supplementalFailures;}
        }
        if(compact)slot.complete=completeCount==unsigned(surfaceCount);
        std::memcpy(slot.transform,transform,sizeof(transform));
        slot.active=true;
    }
    for(auto& state:s_p03BrushModels) for(unsigned j=0;j<state.slots.size();++j) {
        auto& slot=state.slots[j];
        if(DW_P03::retainSlot(j,state.submitted) || !slot.active) continue;
        for(auto handle:slot.instances) if(handle) {
            if(glRaytracingSetP03InstanceActive(handle,false)) ++retired; else ++failures;
        }
        slot.active=false;
    }
    for(auto& state:s_p03BrushModels) for(auto it=state.stableSlots.begin();it!=state.stableSlots.end();){
        auto& slot=it->second;
        if(!slot.touched && slot.active){
            bool deactivated=true;
            for(auto handle:slot.instances) if(handle){
                if(glRaytracingSetP03InstanceActive(handle,false)) ++retired;
                else {++failures;deactivated=false;if(it->first.role==161)++supplementalFailures;}
            }
            if(it->first.role==161 && !deactivated)slot.complete=false;
            else slot.active=false;
        }
        if(identity && !slot.active && DW_P03C::expired(slot.lastSeen,s_p03cBrushEpoch) && brushReclaimed<2){
            for(auto handle:slot.instances) if(handle)glRaytracingDeleteInstance(handle);
            it=state.stableSlots.erase(it);++brushReclaimed;
        }else ++it;
    }
    QD3D12_P01Sample("p03d_mode",offscreen?double(mode):0.0);
    QD3D12_P01Sample("p03d_no_rt_geometry",double(emptyModels));
    QD3D12_P01Sample("p03d_invalid_budget",double(invalidBudget));
    QD3D12_P01Sample("p03d_admitted_bsp_surfaces",double(admittedBspSurfaces));
    QD3D12_P01Sample("p03d_unchanged_reused",double(unchangedReused));
    QD3D12_P01Sample("p03d_eligible",double(scene.p03dBrushes.eligible));
    QD3D12_P01Sample("p03d_selected",double(extra));
    QD3D12_P01Sample("p03d_budget_dropped",double(scene.p03dBrushes.dropped));
    QD3D12_P01Sample("p03d_surface_budget_used",double(surfaceBudgetUsed));
    QD3D12_P01Sample("p03d_surface_budget_dropped",double(surfaceBudgetDropped));
    QD3D12_P01Sample("p03d_invalid_source",double(scene.p03dBrushes.invalid));
    QD3D12_P01Sample("p03d_duplicate_skipped",double(duplicates));
    QD3D12_P01Sample("p03d_supplemental_brushes",double(supplemental));
    QD3D12_P01Sample("p03d_supplemental_surfaces",double(supplementalSurfaces));
    QD3D12_P01Sample("p03d_supplemental_failures",double(supplementalFailures));
    QD3D12_P01Sample("p03c2_brush_stable",double(stableCount));
    QD3D12_P01Sample("p03c2_brush_reused",double(stableReused));
    QD3D12_P01Sample("p03c2_brush_conflicts",double(conflicts));
    QD3D12_P01Sample("p03c2_brush_reclaimed",double(brushReclaimed));
    QD3D12_P01Sample("p03a_brush_occurrences",double(submitted));
    QD3D12_P01Sample("p03a_brush_surfaces",double(surfaces));
    QD3D12_P01Sample("p03a_brush_updates",double(updates));
    QD3D12_P01Sample("p03a_brush_retired",double(retired));
    QD3D12_P01Sample("p03a_brush_failures",double(failures));
    if(ri.Cvar_Get("logfile","0",0)->integer) {
        static int last=-1000;
        const int now=ri.Milliseconds();
        if(now-last>=1000 || now<last) {
            last=now;
            ri.Printf(PRINT_ALL,"P03A_BRUSH occurrences=%u surfaces=%u updates=%u retired=%u failures=%u\n",submitted,surfaces,updates,retired,failures);
        }
    }
}



// -----------------------------------------------------------------------------
// Helper: build a ray tracing mesh from an SF_FACE
// -----------------------------------------------------------------------------
static glRaytracingMeshHandle_t R_CreateRaytracingMeshFromFace(const srfSurfaceFace_t* face) {
	if (!face || face->numPoints < 3 || face->numIndices < 3) {
		return 0;
	}

	glRaytracingVertex_t* rtVerts =
		(glRaytracingVertex_t*)ri.Hunk_AllocateTempMemory(sizeof(glRaytracingVertex_t) * face->numPoints);

	uint32_t* rtIndices =
		(uint32_t*)ri.Hunk_AllocateTempMemory(sizeof(uint32_t) * face->numIndices);

	if (!rtVerts || !rtIndices) {
		if (rtVerts) {
			ri.Hunk_FreeTempMemory(rtVerts);
		}
		if (rtIndices) {
			ri.Hunk_FreeTempMemory(rtIndices);
		}
		return 0;
	}

	for (int i = 0; i < face->numPoints; ++i) {
		rtVerts[i].xyz[0] = face->points[i][0];
		rtVerts[i].xyz[1] = face->points[i][1];
		rtVerts[i].xyz[2] = face->points[i][2];
        memcpy(rtVerts[i].normal,face->plane.normal,sizeof(rtVerts[i].normal));
        memcpy(rtVerts[i].st,&face->points[i][3],sizeof(rtVerts[i].st));
	}

	const int* indices = (const int*)((const byte*)face + face->ofsIndices);
	for (int i = 0; i < face->numIndices; ++i) {
		rtIndices[i] = (uint32_t)indices[i];
	}

	glRaytracingMeshDesc_t desc;
	memset(&desc, 0, sizeof(desc));
	desc.vertices = rtVerts;
	desc.vertexCount = (uint32_t)face->numPoints;
	desc.indices = rtIndices;
	desc.indexCount = (uint32_t)face->numIndices;
	desc.allowUpdate = qfalse;
	desc.opaque = qtrue;

	glRaytracingMeshHandle_t mesh = glRaytracingCreateMesh(&desc);
    if(mesh && desc.vertexCount)glRaytracingP04Alpha(mesh,reinterpret_cast<const byte*>(&face->points[0][7])+3,sizeof(face->points[0]),desc.vertexCount);

	ri.Hunk_FreeTempMemory(rtIndices);
	ri.Hunk_FreeTempMemory(rtVerts);

	return mesh;
}


// -----------------------------------------------------------------------------
// Helper: build a ray tracing mesh from an SF_TRIANGLES
// -----------------------------------------------------------------------------
static glRaytracingMeshHandle_t R_CreateRaytracingMeshFromTriSurf(const srfTriangles_t* tri) {
	if (!tri || tri->numVerts < 3 || tri->numIndexes < 3) {
		return 0;
	}

	glRaytracingVertex_t* rtVerts =
		(glRaytracingVertex_t*)ri.Hunk_AllocateTempMemory(sizeof(glRaytracingVertex_t) * tri->numVerts);

	uint32_t* rtIndices =
		(uint32_t*)ri.Hunk_AllocateTempMemory(sizeof(uint32_t) * tri->numIndexes);

	if (!rtVerts || !rtIndices) {
		if (rtVerts) {
			ri.Hunk_FreeTempMemory(rtVerts);
		}
		if (rtIndices) {
			ri.Hunk_FreeTempMemory(rtIndices);
		}
		return 0;
	}

	for (int i = 0; i < tri->numVerts; ++i) {
		rtVerts[i].xyz[0] = tri->verts[i].xyz[0];
		rtVerts[i].xyz[1] = tri->verts[i].xyz[1];
		rtVerts[i].xyz[2] = tri->verts[i].xyz[2];
        memcpy(rtVerts[i].normal,tri->verts[i].normal,sizeof(rtVerts[i].normal));
        memcpy(rtVerts[i].st,tri->verts[i].st,sizeof(rtVerts[i].st));
	}

	for (int i = 0; i < tri->numIndexes; ++i) {
		rtIndices[i] = (uint32_t)tri->indexes[i];
	}

	glRaytracingMeshDesc_t desc;
	memset(&desc, 0, sizeof(desc));
	desc.vertices = rtVerts;
	desc.vertexCount = (uint32_t)tri->numVerts;
	desc.indices = rtIndices;
	desc.indexCount = (uint32_t)tri->numIndexes;
	desc.allowUpdate = qfalse;
	desc.opaque = qtrue;

	glRaytracingMeshHandle_t mesh = glRaytracingCreateMesh(&desc);
    if(mesh && desc.vertexCount)glRaytracingP04Alpha(mesh,tri->verts[0].color+3,sizeof(tri->verts[0]),desc.vertexCount);

	ri.Hunk_FreeTempMemory(rtIndices);
	ri.Hunk_FreeTempMemory(rtVerts);

	return mesh;
}


// -----------------------------------------------------------------------------
// Optional: build a ray tracing mesh from an SF_GRID
// Triangulates the tessellated patch grid.
// -----------------------------------------------------------------------------
static glRaytracingMeshHandle_t R_CreateRaytracingMeshFromGrid(const srfGridMesh_t* grid) {
	if (!grid || grid->width < 2 || grid->height < 2) {
		return 0;
	}

	const int numVerts = grid->width * grid->height;
	const int numQuads = (grid->width - 1) * (grid->height - 1);
	const int numIndices = numQuads * 6;

	glRaytracingVertex_t* rtVerts =
		(glRaytracingVertex_t*)ri.Hunk_AllocateTempMemory(sizeof(glRaytracingVertex_t) * numVerts);

	uint32_t* rtIndices =
		(uint32_t*)ri.Hunk_AllocateTempMemory(sizeof(uint32_t) * numIndices);

	if (!rtVerts || !rtIndices) {
		if (rtVerts) {
			ri.Hunk_FreeTempMemory(rtVerts);
		}
		if (rtIndices) {
			ri.Hunk_FreeTempMemory(rtIndices);
		}
		return 0;
	}

	for (int y = 0; y < grid->height; ++y) {
		for (int x = 0; x < grid->width; ++x) {
			const int v = y * grid->width + x;
			rtVerts[v].xyz[0] = grid->verts[v].xyz[0];
			rtVerts[v].xyz[1] = grid->verts[v].xyz[1];
			rtVerts[v].xyz[2] = grid->verts[v].xyz[2];
        memcpy(rtVerts[v].normal,grid->verts[v].normal,sizeof(rtVerts[v].normal));
        memcpy(rtVerts[v].st,grid->verts[v].st,sizeof(rtVerts[v].st));
		}
	}

	int idx = 0;
	for (int y = 0; y < grid->height - 1; ++y) {
		for (int x = 0; x < grid->width - 1; ++x) {
			const uint32_t i0 = (uint32_t)(y * grid->width + x);
			const uint32_t i1 = (uint32_t)(y * grid->width + x + 1);
			const uint32_t i2 = (uint32_t)((y + 1) * grid->width + x);
			const uint32_t i3 = (uint32_t)((y + 1) * grid->width + x + 1);

			rtIndices[idx++] = i0;
			rtIndices[idx++] = i2;
			rtIndices[idx++] = i1;

			rtIndices[idx++] = i1;
			rtIndices[idx++] = i2;
			rtIndices[idx++] = i3;
		}
	}

	glRaytracingMeshDesc_t desc;
	memset(&desc, 0, sizeof(desc));
	desc.vertices = rtVerts;
	desc.vertexCount = (uint32_t)numVerts;
	desc.indices = rtIndices;
	desc.indexCount = (uint32_t)numIndices;
	desc.allowUpdate = qfalse;
	desc.opaque = qtrue;

	glRaytracingMeshHandle_t mesh = glRaytracingCreateMesh(&desc);
    if(mesh && desc.vertexCount)glRaytracingP04Alpha(mesh,grid->verts[0].color+3,sizeof(grid->verts[0]),desc.vertexCount);

	ri.Hunk_FreeTempMemory(rtIndices);
	ri.Hunk_FreeTempMemory(rtVerts);

	return mesh;
}


// -----------------------------------------------------------------------------
// Build ray tracing meshes for the loaded BSP world
// -----------------------------------------------------------------------------
static void R_CreateRaytracingWorldMeshes(void) {
	int i;
	int count = 0;
	int additiveEffects = 0;
    s_p03BrushMode=ri.Cvar_Get("dw_p03BrushOwnership","0",0)->integer==1 && !ri.Cvar_Get("r_smp","0",0)->integer;
    s_p03SurfaceMeshes.clear();
    s_p03BrushModels.clear();s_p03cBrushEpoch=0;
    if(s_p03BrushMode) {
        s_p03SurfaceMeshes.resize(s_worldData.numsurfaces,0);
        s_p03BrushModels.resize(s_p03BmodelCount);
    }
    unsigned worldInstances=0, submodelMeshes=0, failedInstances=0, propMeshes=0, bars=0, furniture=0;

	if (!s_worldData.surfaces || s_worldData.numsurfaces <= 0) {
		return;
	}

	// worst case: one RT mesh per surface
	s_bspRtMeshes = (bspRaytracingMesh_t*)ri.Hunk_Alloc(
		sizeof(bspRaytracingMesh_t) * s_worldData.numsurfaces, h_low);

	memset(s_bspRtMeshes, 0, sizeof(bspRaytracingMesh_t) * s_worldData.numsurfaces);

	const bmodel_t& worldModel = s_worldData.bmodels[0];
	const msurface_t* worldSurfaceEnd = worldModel.firstSurface + worldModel.numSurfaces;
	for (i = 0; i < s_worldData.numsurfaces; ++i) {
		msurface_t* surf = &s_worldData.surfaces[i];
		surfaceType_t* data = s_worldData.surfaces[i].data;
		glRaytracingMeshHandle_t mesh = 0;

		if (!data) {
			continue;
		}

		// Skip nodraw surfaces entirely so they never get added to DXR.
		// This catches planar faces / triangle soups, while ParseMesh already
		// converts nodraw patches to SF_SKIP earlier.
		if (surf->shader && (surf->shader->surfaceFlags & SURF_NODRAW)) {
			continue;
		}

		if (surf->shader && (surf->shader->surfaceFlags & SURF_ALPHASHADOW)) {
			continue;
		}

		if (surf->shader && surf->shader->isSky) {
			continue;
		}

		if (surf->shader && (surf->shader->contentFlags & CONTENTS_FOG)) {
			continue;
		}

		if (surf->shader && R_DXRIsAdditiveEffect(surf->shader)) {
			++additiveEffects;
			continue;
		}

		switch (*data) {
		case SF_FACE:
			mesh = R_CreateRaytracingMeshFromFace((const srfSurfaceFace_t*)data);
			break;

		case SF_TRIANGLES:
			mesh = R_CreateRaytracingMeshFromTriSurf((const srfTriangles_t*)data);
			break;

		case SF_GRID:
			mesh = R_CreateRaytracingMeshFromGrid((const srfGridMesh_t*)data);
			break;

		default:
			break;
		}

		if (mesh) {

			glRaytracingInstanceDesc_t instDesc = {};
			instDesc.meshHandle = mesh;
			instDesc.instanceID = (surf < worldModel.firstSurface || surf >= worldSurfaceEnd)
				? GL_RAYTRACING_INSTANCE_BAKED_SUBMODEL : 0;
			// Keep bit 1 for every static query. Distinguish opaque prop skins
            // from structural occluders only in the local baked visibility path.
            const auto* sh=surf->shader;
            const bool opaque=!instDesc.instanceID && sh && sh->sort==SS_OPAQUE;
            bool bar=false;
            if(opaque && *data==SF_FACE && !Q_stricmpn(sh->name,"textures/metal",14)){
                const auto* face=(const srfSurfaceFace_t*)data;
                vec3_t lo,hi;
                ClearBounds(lo,hi);
                for(int k=0;k<face->numPoints;++k)AddPointToBounds(face->points[k],lo,hi);
                bar=DW_StaticLight::uprightBar(hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]);
            }
            const bool object=opaque && (!Q_stricmpn(sh->name,"models/furniture/",17) ||
                !Q_stricmpn(sh->name,"textures/crypt/crypt_sarcoph_",29) ||
                !Q_stricmpn(sh->name,"textures/furniture/",19));
            const bool prop=object || bar || (opaque && (!Q_stricmpn(sh->name,"models/mapobjects/",18) ||
                !Q_stricmpn(sh->name,"textures/props/",15)));
            bars+=bar;furniture+=object;
            instDesc.mask=prop?17u:33u;
            propMeshes+=prop;

			instDesc.transform[0] = 1.0f; instDesc.transform[1] = 0.0f; instDesc.transform[2] = 0.0f; instDesc.transform[3] = 0.0f;
			instDesc.transform[4] = 0.0f; instDesc.transform[5] = 1.0f; instDesc.transform[6] = 0.0f; instDesc.transform[7] = 0.0f;
			instDesc.transform[8] = 0.0f; instDesc.transform[9] = 0.0f; instDesc.transform[10] = 1.0f; instDesc.transform[11] = 0.0f;

			if(s_p03BrushMode) {
                s_p03SurfaceMeshes[i]=mesh;
                const bool world=DW_P03::worldOwns(i,int(worldModel.firstSurface-s_worldData.surfaces),worldModel.numSurfaces);
                if(DW_P03::identityInstance(true,world)) {
                    if(glRaytracingCreateInstance(&instDesc)) ++worldInstances; else ++failedInstances;
                } else ++submodelMeshes;
            } else glRaytracingCreateInstance(&instDesc);

			s_bspRtMeshes[count].handle = mesh;
			s_bspRtMeshes[count].surfaceIndex = i;
            s_bspRtMeshes[count].sourceShader=surf->shader;
            glRaytracingP04Bsp(mesh,s_bspRtMeshes[count].materialId());
			++count;
		}
	}

	s_numBspRtMeshes = count;
    if(QD3D12_P01Enabled())ri.Printf(PRINT_ALL,"ULA06B_OPAQUE barFaces=%u furnitureFaces=%u\n",bars,furniture);
    ri.Printf(PRINT_ALL,"ULA06B_BSP meshes=%d opaqueProps=%u failed=%u\n",count,propMeshes,failedInstances);
    if(ri.Cvar_Get("dw_p04Audit","0",0)->integer){
        unsigned mapped=0,unique=0;
        bool seen[MAX_SHADERS]={};
        for(int n=0;n<count;n++){
            const unsigned id=s_bspRtMeshes[n].materialId();
            if(!id || id>MAX_SHADERS)continue;
            ++mapped;
            if(!seen[id-1]){seen[id-1]=true;++unique;}
        }
        ri.Printf(PRINT_ALL,"P04B_BSP map=%s meshes=%d mapped=%u unique=%u\n",s_worldData.name,count,mapped,unique);
    }

    // Immutable, compact list: only successfully created RT meshes cost budget.
    // Built after BSP eligibility and mesh creation, discarded with the map.
    if(s_p03BrushMode){
        for(int modelIndex=1;modelIndex<s_p03BmodelCount;++modelIndex){
            const auto& bm=s_worldData.bmodels[modelIndex];
            const int first=int(bm.firstSurface-s_worldData.surfaces);
            if(first<0 || first>int(s_p03SurfaceMeshes.size()) || bm.numSurfaces<0 ||
                bm.numSurfaces>int(s_p03SurfaceMeshes.size())-first)continue;
            auto& eligible=s_p03BrushModels[modelIndex].eligibleMeshes;
            for(int j=0;j<bm.numSurfaces;++j)
                if(s_p03SurfaceMeshes[first+j])eligible.push_back(s_p03SurfaceMeshes[first+j]);
        }
    }

	ri.Printf(PRINT_ALL, "...created %d ray tracing meshes from BSP world, skipped %d additive effects\n",
		s_numBspRtMeshes, additiveEffects);
    if(s_p03BrushMode) ri.Printf(PRINT_ALL,"P03A_MAP worldInstances=%u submodelMeshes=%u bakedSubmodelInstances=0 failures=%u\n",worldInstances,submodelMeshes,failedInstances);
}

/*
=================
RE_LoadWorldMap

Called directly from cgame
=================
*/
void RE_LoadWorldMap( const char *name ) {
	int i;
	dheader_t   *header;
	byte        *buffer;
	byte        *startMarker;

	skyboxportal = 0;

	if ( tr.worldMapLoaded ) {
		ri.Error( ERR_DROP, "ERROR: attempted to redundantly load world map\n" );
	}

	// set default sun direction to be used if it isn't
	// overridden by a shader
	tr.sunDirection[0] = 0.45;
	tr.sunDirection[1] = 0.3;
	tr.sunDirection[2] = 0.9;

	tr.sunShader = 0;   // clear sunshader so it's not there if the level doesn't specify it

	// invalidate fogs (likely to be re-initialized to new values by the current map)
	// TODO:(SA)this is sort of silly.  I'm going to do a general cleanup on fog stuff
	//			now that I can see how it's been used.  (functionality can narrow since
	//			it's not used as much as it's designed for.)
	R_SetFog( FOG_SKY,       0, 0, 0, 0, 0, 0 );
	R_SetFog( FOG_PORTALVIEW,0, 0, 0, 0, 0, 0 );
	R_SetFog( FOG_HUD,       0, 0, 0, 0, 0, 0 );
	R_SetFog( FOG_MAP,       0, 0, 0, 0, 0, 0 );
	R_SetFog( FOG_CURRENT,   0, 0, 0, 0, 0, 0 );
	R_SetFog( FOG_TARGET,    0, 0, 0, 0, 0, 0 );
	R_SetFog( FOG_WATER,     0, 0, 0, 0, 0, 0 );
	R_SetFog( FOG_SERVER,    0, 0, 0, 0, 0, 0 );

	VectorNormalize( tr.sunDirection );

	tr.worldMapLoaded = qtrue;

	// load it
	ri.FS_ReadFile( name, (void **)&buffer );
	if ( !buffer ) {
		ri.Error( ERR_DROP, "RE_LoadWorldMap: %s not found", name );
	}

	// clear tr.world so if the level fails to load, the next
	// try will not look at the partially loaded version
	tr.world = NULL;

	memset( &s_worldData, 0, sizeof( s_worldData ) );
	Q_strncpyz( s_worldData.name, name, sizeof( s_worldData.name ) );

	Q_strncpyz( s_worldData.baseName, COM_SkipPath( s_worldData.name ), sizeof( s_worldData.name ) );
	COM_StripExtension( s_worldData.baseName, s_worldData.baseName );

	startMarker = (byte *)ri.Hunk_Alloc( 0, h_low );
	c_gridVerts = 0;

	header = (dheader_t *)buffer;
	fileBase = (byte *)header;

	i = LittleLong( header->version );
#ifndef _SKIP_BSP_CHECK
	if ( i != BSP_VERSION ) {
		ri.Error( ERR_DROP, "RE_LoadWorldMap: %s has wrong version number (%i should be %i)",
				  name, i, BSP_VERSION );
	}
#endif

	// swap all the lumps
	for ( i = 0 ; i < sizeof( dheader_t ) / 4 ; i++ ) {
		( (int *)header )[i] = LittleLong( ( (int *)header )[i] );
	}

	glRaytracingLightingClearLights(true);
	R_ResetDXRFillTransition();

	// load into heap
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadShaders( &header->lumps[LUMP_SHADERS] );
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadLightmaps( &header->lumps[LUMP_LIGHTMAPS] );
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadPlanes( &header->lumps[LUMP_PLANES] );
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadFogs( &header->lumps[LUMP_FOGS], &header->lumps[LUMP_BRUSHES], &header->lumps[LUMP_BRUSHSIDES] );
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadSurfaces( &header->lumps[LUMP_SURFACES], &header->lumps[LUMP_DRAWVERTS], &header->lumps[LUMP_DRAWINDEXES] );
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadMarksurfaces( &header->lumps[LUMP_LEAFSURFACES] );
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadNodesAndLeafs( &header->lumps[LUMP_NODES], &header->lumps[LUMP_LEAFS] );
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadSubmodels( &header->lumps[LUMP_MODELS] );
	R_P02FindCoplanarOppositeFaces();
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadVisibility( &header->lumps[LUMP_VISIBILITY] );
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadEntities( &header->lumps[LUMP_ENTITIES] );
    R_P04F2ResolveDepth();
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );
	R_LoadLightGrid( &header->lumps[LUMP_LIGHTGRID] );
	ri.Cmd_ExecuteText( EXEC_NOW, "updatescreen\n" );

	glRaytracingClear();
    s_numBspRtMeshes=0;s_bspRtMeshes=nullptr;s_p04Synced=r_p04RemapRevision;
    R_P03CReset();
	R_CreateRaytracingWorldMeshes();
	glRaytracingBuildScene();

	s_worldData.dataSize = (byte *)ri.Hunk_Alloc( 0, h_low ) - startMarker;

	// only set tr.world now that we know the entire level has loaded properly
	tr.world = &s_worldData;

	// reset fog to world fog (if present)
//	R_SetFog(FOG_CMD_SWITCHFOG, FOG_MAP,20,0,0,0,0);

//----(SA)	set the sun shader if there is one
	if ( tr.sunShaderName ) {
		tr.sunShader = R_FindShader( tr.sunShaderName, LIGHTMAP_NONE, qtrue );
	}

//----(SA)	end
	ri.FS_FreeFile( buffer );
}

