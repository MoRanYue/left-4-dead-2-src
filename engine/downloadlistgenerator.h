//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#ifndef DOWNLOADLISTGENERATOR_H
#define DOWNLOADLISTGENERATOR_H
#ifdef _WIN32
#pragma once
#endif

#include "filesystem.h"
#include "utlvector.h"
#include "utlsymbol.h"
#include "checksum_engine.h"
#include "networkstringtable.h"

#define DOWNLOADABLE_FILE_TABLENAME	"downloadables"
#define MAX_DOWNLOADABLE_FILES 8192

enum ConsistencyType
{
	CONSISTENCY_NONE,
	CONSISTENCY_EXACT,
	CONSISTENCY_SIMPLE_MATERIAL,	// uses ExactFileUserData
	CONSISTENCY_BOUNDS,
	CONSISTENCY_ALLOW_IN_COOP,
	CONSISTENCY_ALLOW_IN_VPK,
	CONSISTENCY_CHECK_EVERY_MAP,

	CONSISTENCY_WHITE_LIST,
};

#define CRC_FORCE_EXACT_BIT		(1<<CONSISTENCY_EXACT)
#define CRC_SIMPLE_MATERIAL_BIT	(1<<CONSISTENCY_SIMPLE_MATERIAL)
#define CRC_BOUNDS_BIT			(1<<CONSISTENCY_BOUNDS)
#define CRC_ALLOW_COOP_BIT		(1<<CONSISTENCY_ALLOW_IN_COOP)
#define CRC_ALLOW_VPK_BIT		(1<<CONSISTENCY_ALLOW_IN_VPK)
#define CRC_CHECK_EVERY_MAP_BIT	(1<<CONSISTENCY_CHECK_EVERY_MAP)
#define CRC_WHITE_LIST_BIT		(1<<CONSISTENCY_WHITE_LIST)


#define IS_CRC_FORCE_EXACT(val)			(( val & CRC_FORCE_EXACT_BIT ) != 0)
#define IS_CRC_SIMPLE_MATERIAL(val)		(( val & CRC_SIMPLE_MATERIAL_BIT ) != 0)
#define IS_CRC_BOUNDS(val)				(( val & CRC_BOUNDS_BIT ) != 0)
#define IS_CRC_ALLOW_COOP(val)		(( val & CRC_ALLOW_COOP_BIT ) != 0)
#define IS_CRC_ALLOW_VPK(val)		(( val & CRC_ALLOW_VPK_BIT ) != 0)
#define IS_CRC_CHECK_EVERY_MAP(val)	(( val & CRC_CHECK_EVERY_MAP_BIT ) != 0)
#define IS_CRC_WHITE_LIST(val)		(( val & CRC_WHITE_LIST_BIT ) != 0)

struct ExactFileUserData
{
	unsigned char consistencyType;
	unsigned char md5[MD5_DIGEST_LENGTH];
};

struct ModelBoundsUserData
{
	unsigned char consistencyType;
	Vector mins;
	Vector maxs;
};

//-----------------------------------------------------------------------------
// Purpose: Handles collating lists of resources on level load
//			Used to generate reslists for in-game downloads
//-----------------------------------------------------------------------------
class CDownloadListGenerator
{
public:
	CDownloadListGenerator();

	void SetStringTable( INetworkStringTable *pStringTable );

	// call to mark level load/end
	void OnLevelLoadStart(const char *levelName);
	void OnLevelLoadEnd();

	// call to mark resources as being precached
	void OnResourcePrecached(const char *relativePathFileName);
	void OnModelPrecached(const char *relativePathFileName);
	void OnSoundPrecached(const char *relativePathFileName);

	void ForceExactFile( const char *relativePathFileName, ConsistencyType consistency );
	void ForceModelBounds( const char *relativePathFileName, const Vector &mins, const Vector &maxs );

	void EnsureCRCFilePath();
	void CheckCRCs( const char *filename, unsigned char *userdata, char *errorbuff, int errorbuffSize, bool bCoop, bool bAddon );
	void Disconnect( bool bShowMainMenu );
	bool IsAddOnVPKGame();
	bool IsInCoopMode();
	void CacheCriticalFiles();
	void VerifyCriticalFiles( char *errorbuff, int errorbuffSize );
	void PrintConsistencyList();

private:
	char m_gameDir[256];
	char m_mapName[64];
	FileHandle_t m_hReslistFile;
	CUtlSymbolTable m_AlreadyWrittenFileNames;
	INetworkStringTable *m_pStringTable;

	struct WhiteListFileData
	{
		WhiteListFileData( const char *pszFileName = NULL, WhiteListFileData *pFileData = NULL )
		{
			m_ucFlags = 0;			
			
			if ( pFileData )
			{
				m_ucFlags = pFileData->m_ucFlags;
				memcpy( &m_MD5, &pFileData->m_MD5, ARRAYSIZE(m_MD5) );
			}
			else
			{
				memset( &m_MD5, 0, ARRAYSIZE(m_MD5) );
			}

			if ( pszFileName )
			{
				V_strncpy( m_szFileName, pszFileName, ARRAYSIZE(m_szFileName) );
			}
			else
			{
				m_szFileName[0] = 0;
			}
		}

		char				m_szFileName[MAX_PATH];
		unsigned char 		m_MD5[MD5_DIGEST_LENGTH];
		unsigned char		m_ucFlags;

		bool operator==( const WhiteListFileData &src ) const
		{
			return	V_strncmp( m_szFileName, src.m_szFileName, V_strlen( m_szFileName ) ) == 0;
		}
	};

	CUtlVector<WhiteListFileData> m_WhiteListFiles;
	CUtlVector<WhiteListFileData> m_CriticalFileWhiteList;
	
	bool CalculateWhiteListCRC( unsigned char data[MD5_DIGEST_LENGTH], const char *pFileName );
	bool AlreadyVerified( const char *filename );
	void AddVerifiedCRCData( unsigned char flags, const char *fileName, unsigned char data[MD5_DIGEST_LENGTH] );
	bool LoadServerWhiteList( KeyValues *kv );
	bool AddMatchingFiles( const char *filePath, const char *ext, CDownloadListGenerator::WhiteListFileData *pCommand, bool bRecursive = false );
	void AddFileToWhiteList( const char *pFileName, CDownloadListGenerator::WhiteListFileData *pCommand );
	void EncodeWhiteList();
	void GetAddonVPKName( char *buff, const int len, const char *mapname );
};

// singleton accessor
CDownloadListGenerator &DownloadListGenerator();


#endif // DOWNLOADLISTGENERATOR_H


