//===== Copyright © 1996-2006, Valve Corporation, All rights reserved. ======//
//
// Purpose: sheet code for particles and other sprite functions
//
//===========================================================================//

#ifndef PARTICLES_INTERNAL_H
#define PARTICLES_INTERNAL_H

#ifdef _WIN32
#pragma once
#endif


#include "tier1/utlstringmap.h"
#include "tier1/utlbuffer.h"
#include "tier2/fileutils.h"

#define MAX_WORLD_PLANAR_CONSTRAINTS ( 26 + 5 + 10 )

#define COLLISION_MODE_PER_PARTICLE_TRACE 0
#define COLLISION_MODE_PER_FRAME_PLANESET 1
#define COLLISION_MODE_INITIAL_TRACE_DOWN 2
#define COLLISION_MODE_USE_NEAREST_TRACE 3
#define COLLISION_MODE_USE_GRIDCACHE 4
#define COLLISION_MODE_USE_GLOBAL_CACHE 5

#define PARTICLEBLEND_DEFAULT 0
#define PARTICLEBLEND_OVERLAY 1
#define PARTICLEBLEND_DARKEN 2
#define PARTICLEBLEND_LIGHTEN 3

struct CWorldCollideContextData
{
	FourVectors m_TraceStartPnt[MAX_WORLD_PLANAR_CONSTRAINTS];
	FourVectors m_TraceEndPnt[MAX_WORLD_PLANAR_CONSTRAINTS];
	FourVectors m_PointOnPlane[MAX_WORLD_PLANAR_CONSTRAINTS];
	FourVectors m_PlaneNormal[MAX_WORLD_PLANAR_CONSTRAINTS];

	int m_nActivePlanes;
	int m_nNumFixedPlanes;
	float m_flLastUpdateTime;
	Vector m_vecLastUpdateOrigin;
	bool m_bPlaneActive[MAX_WORLD_PLANAR_CONSTRAINTS];

	void *operator new( size_t nSize );
	void *operator new( size_t nSize, int nBlockUse, const char *pFileName, int nLine );
	void operator delete(void *pData);
	void operator delete( void* p, int nBlockUse, const char *pFileName, int nLine );

	void SetBaseTrace(  int nIndex, Vector const &rayStart, Vector const &traceDir, int nCollisionGroup, bool bKeepMisses, CParticleCollection *pParticles );

	void CalculatePlanes( CParticleCollection *pParticles, int nCollisionMode, int nCollisionGroupNumber,
						  int nControlPoint, Vector const *pCpOffset = NULL, float flMovementTolerance = 0.  );
};



// --------------------------------------------------------------------------------
// do not change ISectData_t casually without undertsnading the relationship between it and ISectData_ScalarView_t
//--------------------------------------------------------------------------------
struct ISectData_t
{
	fltx4 m_ISectT;											// "t" of intersection
	fltx4 m_LeftOverT;										// "left-over" amount
	FourVectors m_ISectNormal;								// normal at intersection if any
};

struct ISectData_ScalarView_t
{
	FLOAT_FIELD( m_flIsectT );								// "t" of intersection
	FLOAT_FIELD( m_flLeftOverT );							// "left-over" amount
	FLOAT_FIELD( m_flNormalX );
	FLOAT_FIELD( m_flNormalY );
	FLOAT_FIELD( m_flNormalZ );
};

#define HASHGRID_NELEMS 343

struct HashGridTraceRecord_t
{
	// each grid cell stores up to 8 collision planes. They are generated from traces in the canonical 6 directions, plus
	// two additional traces downwards
	uint16 m_nGridX;
	uint16 m_nGridY;
	uint16 m_nGridZ;
	uint16 m_nPad;											// simd align
	int m_nNumActivePlanes;									// 0,1, or 2
	float m_flLastUpdateTime;
	FourVectors m_v4PointOnPlane[2];
	FourVectors m_v4PlaneNormal[2];
};


#define HASHGRID_COORD_SHIFT 5
#define HASHGRID_CELLSIZE ( 1 << ( HASHGRID_COORD_SHIFT ) )

class CWorldCollideGridCache
{
	// world position to grid mapping. Note that these calculations can not work with particle systems that cover a ridiculous area and are dense.
	// a particle system would have to be doing collisions and cover many miles for this to hit.
public:
	FORCEINLINE uint16 GridX( float flX )
	{
		int nX = flX;
		return ( uint16 )( nX >> HASHGRID_COORD_SHIFT ) & 0x7fff;
	}
	FORCEINLINE uint16 GridY( float flY )
	{
		int nY = flY;
		return ( uint16 )( nY >> HASHGRID_COORD_SHIFT ) & 0x7fff;
	}
	FORCEINLINE uint16 GridZ( float flZ )
	{
		int nZ = flZ;
		return ( uint16 )( nZ >> HASHGRID_COORD_SHIFT ) & 0x7fff;
	}
};

struct CWorldCollideHashGridData : public CAlignedNewDelete<16, CWorldCollideGridCache >
{
	HashGridTraceRecord_t m_traceCache[HASHGRID_NELEMS];
	
	CWorldCollideHashGridData( void )
	{
		for( int i = 0; i < ARRAYSIZE( m_traceCache ); i++ )
		{
			m_traceCache[i].m_nGridX = 0xffff;					// high set can't match anything
		}
	}

	void Intersect( Vector vecStart, Vector vecEnd, int nCollisionGroup, int nMask, ISectData_ScalarView_t *pISectData, CParticleCollection *pParticles );

	void UpdateGridCell( CParticleCollection *pParticles, HashGridTraceRecord_t *pCache, Vector const &vecCellCenter, int nCollisionGroup, int nMask );



};

void InvalidateGlobalCollisionCache( void );


#endif // PARTICLES_INTERNAL_H	


