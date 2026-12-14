//========= Copyright © 1996-2009, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=====================================================================================//

#ifndef __MANIFEST_H
#define __MANIFEST_H

#ifdef _WIN32
#pragma once
#endif

class CManifestMap
{
public:
	CManifestMap( void );
	char		m_RelativeMapFileName[ MAX_PATH ];
	bool		m_bTopLevelMap;
};

class CManifest
{
public:
	CManifest( void );

	static ChunkFileResult_t LoadManifestMapKeyCallback( const char *szKey, const char *szValue, CManifestMap *pManifestMap );
	static ChunkFileResult_t CManifest::LoadManifestVMFCallback( CChunkFile *pFile, CManifest *pManifest );
	static ChunkFileResult_t LoadManifestMapsCallback( CChunkFile *pFile, CManifest *pManifest );

	bool			LoadSubMaps( CMapFile *pMapFile, const char *pszFileName );
	epair_t			*CreateEPair( char *pKey, char *pValue );
	bool			LoadVMFManifest( const char *pszFileName );

private:
	CUtlVector< CManifestMap * >	m_Maps;
	char							m_InstancePath[ MAX_PATH ];
};

#endif // #ifndef __MANIFEST_H
