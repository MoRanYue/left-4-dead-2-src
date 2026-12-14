//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "mathlib/vector.h"
#include "downloadlistgenerator.h"
#include "filesystem.h"
#include "filesystem_engine.h"
#include "sys.h"
#include "cmd.h"
#include "common.h"
#include "quakedef.h"
#include "vengineserver_impl.h"
#include "tier1/strtools.h"
#include "tier0/icommandline.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <tier0/dbg.h>
#include "tier2/tier2.h"
#include "matchmaking/imatchframework.h"
#include "host.h"
#include "server.h"
#include "client.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

CDownloadListGenerator g_DownloadListGenerator;
CDownloadListGenerator &DownloadListGenerator()
{
	return g_DownloadListGenerator;
}

#define CRC_PATH	"GAME_ROOT"

ConVar	sv_logdownloadlist( "sv_logdownloadlist", "0" );
ConVar	sv_show_whitelist_msg( "sv_show_whitelist_msg", "0", FCVAR_HIDDEN );

/*-----------------------------------------------------------------------------
These files are deemed critical and should never change during game play. If a user
changes and of these files after load, they will fail a CRC check and get booted from 
every game, regardless of whitelist file settings.
-----------------------------------------------------------------------------*/
static const char* g_CriticalFileList[] = 
{
	"left4dead2/pak01_dir.vpk",
	"left4dead2/pak02_dir.vpk",
	"left4dead2_dlc1/pak01_dir.vpk",
	"left4dead2_dlc2/pak01_dir.vpk",
	"left4dead2_dlc3/pak01_dir.vpk",
	"update/pak01_dir.vpk"
};

/*-----------------------------------------------------------------------------
Hash value's aren't NULL terminated so we need to specify the length of the hash.
Returns true if the values match. To avoid any conversion errors, we'll manually check
as opposed to using V_strncmp which doesn't want to deal with unsigned chars
-----------------------------------------------------------------------------*/
bool MD5_Hash_Compare( unsigned char data[MD5_DIGEST_LENGTH], unsigned char compare[MD5_DIGEST_LENGTH] )
{
	return V_memcmp( data, compare, MD5_DIGEST_LENGTH ) == 0;
}

/*-----------------------------------------------------------------------------
Verifies the CRC value for the file provided we need to check it based on the 
game mode and flags for the file (specified in whitelist.cfg)
-----------------------------------------------------------------------------*/
void CDownloadListGenerator::CheckCRCs( const char *filename, unsigned char *userData, char *errorFilenameBuf, int errorbuffSize, bool bCoop, bool bAddon )
{
	static Color red(  200,  20,  20, 255 );
	// Let's check the bit flags for the data and see if we need to even calculate this file
	if ( (IS_CRC_ALLOW_COOP(userData[0]) && bCoop) || (IS_CRC_ALLOW_VPK(userData[0]) && bAddon) )
		return;

	if ( !IS_CRC_FORCE_EXACT(userData[0]) )
		return;

	if ( DownloadListGenerator().AlreadyVerified( filename ) && !IS_CRC_CHECK_EVERY_MAP(userData[0]) )
		return;

	ExactFileUserData *exactFileData = (ExactFileUserData *)userData;

	char szFullName[MAX_PATH];
	g_pFileSystem->RelativePathToFullPath( filename, CRC_PATH, szFullName, ARRAYSIZE(szFullName) );

	// Clear out the hash value
	unsigned char md5[MD5_DIGEST_LENGTH] = {0};

	bool error = !MD5_Hash_File( md5, szFullName, false, NULL );

	if ( error )
	{
		// It's ok to NOT have pak02_dir but if they do have it, it needs to match. This will prevent user's
		// from hacking this file since it's not required but often used...
		if ( !g_pFileSystem->FileExists( filename, CRC_PATH ) && V_stristr( filename, "pak02_dir.vpk") )
		{
			return;
		}

		ConColorMsg( red, "Can't find file %s.\n", filename );
		V_strncpy( errorFilenameBuf, filename, errorbuffSize );
	}
	else if ( !MD5_Hash_Compare( md5, exactFileData->md5 ) )
	{
		ConColorMsg( red, "Bad CRC for %s\n", filename );
		V_strncpy( errorFilenameBuf, filename, errorbuffSize );
	}
	else
	{
		DownloadListGenerator().AddVerifiedCRCData( userData[0], filename, md5 );

		if ( sv_show_whitelist_msg.GetInt() )
			Msg( "Client has successfully CRC'd file %s.\n", filename );				
	}
}

/*-----------------------------------------------------------------------------
Makes sure we have access to the filesystem path we need to search for files.
This prevents filesystem from finding the same named files in different paths
-----------------------------------------------------------------------------*/
void CDownloadListGenerator::EnsureCRCFilePath()
{
	char crcPath[MAX_PATH] = {0};
	g_pFileSystem->GetSearchPath( CRC_PATH, false, crcPath, sizeof( crcPath ) );
	if ( !crcPath[0] )
	{
		g_pFileSystem->GetSearchPath( "MOD", false, crcPath, sizeof( crcPath ) );
		V_StripLastDir( crcPath, ARRAYSIZE(crcPath) );
		
		// If we don't check here we can add an empty path. This only happens on 
		// dedicated server that run in console mode...
		if ( !crcPath[0] )
			return;

		g_pFileSystem->AddSearchPath( crcPath, CRC_PATH, PATH_ADD_TO_TAIL );
		g_pFileSystem->MarkPathIDByRequestOnly( CRC_PATH, true );
	}
}

/*-----------------------------------------------------------------------------
Helper function to calculate the CRC for a file and in the case of failure try a
full path. Also displays relevant messages to it's outcome.
-----------------------------------------------------------------------------*/
bool CDownloadListGenerator::CalculateWhiteListCRC( unsigned char md5[MD5_DIGEST_LENGTH], const char *pFileName )
{
	bool bShowMsg = (sv_show_whitelist_msg.GetInt() != 0 );
	char szFullName[MAX_PATH];
	g_pFileSystem->RelativePathToFullPath( pFileName, CRC_PATH, szFullName, ARRAYSIZE(szFullName) );

	// Clear out the hash value
	memset( md5, 0, MD5_DIGEST_LENGTH );

	bool error = !MD5_Hash_File( md5, szFullName, false, NULL );
	if ( bShowMsg )
	{
		if ( error )
		{
			Msg( "Failed to CRC %s\n", pFileName );
		}
		else
		{
			Msg( "CRC'd '%s' .\n", pFileName );
		}
	}

	return !error;
}

/*-----------------------------------------------------------------------------
In coop mode we allow more content to override shipped content.
-----------------------------------------------------------------------------*/
bool CDownloadListGenerator::IsInCoopMode( void )
{
	char szGameMode[ 1024 ] = { 0 };
	if ( serverGameDLL )
	{
		serverGameDLL->GetMatchmakingTags( szGameMode, sizeof( szGameMode ) );
	}

	return V_stristr( szGameMode, "coop" ) != NULL;
	
}

/*-----------------------------------------------------------------------------
We're going to cache off critical file's and make sure they never change during
play. This should prevent people from modifiying critical files between games.
-----------------------------------------------------------------------------*/
void CDownloadListGenerator::CacheCriticalFiles( void )
{
	// If we've already cached the critical files we can early out here
	if ( m_CriticalFileWhiteList.Count() )
		return;

	EnsureCRCFilePath();
	for ( int k = 0 ; k < ARRAYSIZE(g_CriticalFileList) ; ++k )
	{
		const char *pFileName = g_CriticalFileList[k];
		// Make sure we haven't tried adding this already
		if ( m_CriticalFileWhiteList.Find( pFileName ) == m_CriticalFileWhiteList.InvalidIndex() )
		{
			CDownloadListGenerator::WhiteListFileData criticalFile;
			criticalFile.m_ucFlags |= CRC_FORCE_EXACT_BIT;

			// Even if we fail to find a critical file, we'll track that and give an empty hash value.
			// When we go to verify the file, we'll make sure it exists and error if it doesn't.
			CalculateWhiteListCRC( criticalFile.m_MD5, pFileName );
			m_CriticalFileWhiteList.AddToTail( CDownloadListGenerator::WhiteListFileData(pFileName, &criticalFile) );
		}
	}
}

/*-----------------------------------------------------------------------------
Player's are never allowed to modify critical files after load so we'll check
to see if they have.
-----------------------------------------------------------------------------*/
void CDownloadListGenerator::VerifyCriticalFiles( char *errorbuff, int errorbuffSize )
{
	EnsureCRCFilePath();
	FOR_EACH_VEC( m_CriticalFileWhiteList, kk )
	{
		const char *pFileName = m_CriticalFileWhiteList[kk].m_szFileName;

		if ( !g_pFileSystem->FileExists( pFileName , CRC_PATH ) )
		{
			// It's ok to NOT have pak02_dir but if they do have it, it needs to match.
			// If we're on SteamBeta, we'll allow the client to not have any of the critical files (allows dev work to not be blocked).
			if ( V_stristr( pFileName, "pak02_dir.vpk") || (k_EUniverseBeta == GetSteamUniverse()) )
			{
				continue;
			}

			V_snprintf( errorbuff, errorbuffSize, "File %s was not found.\n", pFileName );
			return;
		}

		unsigned char md5[MD5_DIGEST_LENGTH] = {0};
		CalculateWhiteListCRC( md5, pFileName );

		if ( !MD5_Hash_Compare( md5, m_CriticalFileWhiteList[kk].m_MD5 ) )
		{
			V_snprintf( errorbuff, errorbuffSize, "File %s is not allowed to be modified.\n", pFileName );
			return;
		}
	}
}

/*-----------------------------------------------------------------------------
Prints out the contents of the consistency list
-----------------------------------------------------------------------------*/
void CDownloadListGenerator::PrintConsistencyList( void )
{
	FOR_EACH_VEC( m_WhiteListFiles, kk )
	{
		const char *pFileName = m_WhiteListFiles[kk].m_szFileName;
		unsigned char flags = m_WhiteListFiles[kk].m_ucFlags;
		
		Msg( "%s ", pFileName );

		if ( IS_CRC_FORCE_EXACT(flags) )
		{
			Msg( "check_crc" );
		}
		if ( IS_CRC_ALLOW_COOP(flags) )
		{
			Msg( "+allow_in_coop" );
		}
		if ( IS_CRC_ALLOW_VPK(flags) )
		{
			Msg( "+allow_in_addon" );
		}
		if ( IS_CRC_CHECK_EVERY_MAP(flags) )
		{
			Msg( "+check_every_map" );
		}

		Msg( "\n" );
	}
}

/*-----------------------------------------------------------------------------
Addon's always override any shipped content, but we need to know the specific
name of the addon file so we can put it at the head of the filesystem VPK vector.
-----------------------------------------------------------------------------*/
void CDownloadListGenerator::GetAddonVPKName( char *buff, const int len, const char *mapname )
{
	if ( !mapname || !mapname[0] )
		return;

	char szVPKCachePath[MAX_PATH];
	Q_snprintf( szVPKCachePath, sizeof( szVPKCachePath ), "maps/*.bsp" );

	Q_FixSlashes( szVPKCachePath );

	CUtlVector< CUtlString >  vpkMapFiles;
	g_pFileSystem->FindFileAbsoluteList( vpkMapFiles, szVPKCachePath, "GAME" );

	FOR_EACH_VEC( vpkMapFiles, hh )
	{
		if ( V_stristr( vpkMapFiles[hh], mapname ) )
		{
			CSplitString pathParts( vpkMapFiles[hh], ".vpk" );
			if ( pathParts.Count() > 1 )
			{
				const char *szAddonName = V_UnqualifiedFileName( pathParts[0] );
				if ( szAddonName )
				{
					V_strncpy( buff, szAddonName, len );
					return;
				}
			}
		}
	}
}

/*-----------------------------------------------------------------------------
Used to know if we're going to override a file checked based on addon mode
-----------------------------------------------------------------------------*/
bool CDownloadListGenerator::IsAddOnVPKGame( void )
{
	bool bRet = false;
	IMatchSession *pMatchSession = g_pMatchFramework->GetMatchSession();
	KeyValues *pSettings = pMatchSession ? pMatchSession->GetSessionSettings() : NULL;
	if ( pMatchSession )
	{
		bRet = ( 0 == pSettings->GetInt( "Game/MissionInfo/builtin" ) );
	}
	else
	{
		char szAddonName[MAX_PATH] = {0};
		GetAddonVPKName( szAddonName, ARRAYSIZE(szAddonName), m_mapName );
		if ( szAddonName[0] )
			bRet = true;
	}
	return bRet;
}

//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
CDownloadListGenerator::CDownloadListGenerator()
	: m_AlreadyWrittenFileNames( 0, 0, true )
{
	m_hReslistFile = FILESYSTEM_INVALID_HANDLE;
	m_pStringTable = NULL;
	m_mapName[0] = 0;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
void CDownloadListGenerator::SetStringTable( INetworkStringTable *pStringTable )
{
	if ( IsX360() )
	{
		// not supporting
		return;
	}

	m_pStringTable = pStringTable;

	// reset the duplication list
	m_AlreadyWrittenFileNames.RemoveAll();

	// If we have any whitelist data, add it now.
	EncodeWhiteList();

	// add in the bsp file to the list, and its node graph and nav mesh
	char path[_MAX_PATH];
	Q_snprintf(path, sizeof(path), "maps\\%s.bsp", m_mapName);
	OnResourcePrecached(path);

	bool useNodeGraph = true;
	KeyValues *modinfo = new KeyValues("ModInfo");
	if ( modinfo->LoadFromFile( g_pFileSystem, "gameinfo.txt" ) )
	{
		useNodeGraph = modinfo->GetInt( "nodegraph", 1 ) != 0;
	}
	modinfo->deleteThis();

	if ( useNodeGraph )
	{
		Q_snprintf(path, sizeof(path), "maps\\graphs\\%s.ain", m_mapName);
		OnResourcePrecached(path);
	}

	Q_snprintf(path, sizeof(path), "maps\\%s.nav", m_mapName);
	OnResourcePrecached(path);

	char resfilename[MAX_OSPATH];
	KeyValues *resfilekeys = new KeyValues( "resourefiles" );

	Q_snprintf( resfilename, sizeof( resfilename), "maps/%s.res", m_mapName );
	
	if ( !resfilekeys->LoadFromFile( g_pFileSystem, resfilename, "GAME" ) )
		return; // no customized resource file found

	KeyValues *entry = resfilekeys->GetFirstSubKey();

	while ( entry )
	{
		OnResourcePrecached( entry->GetName() );

		entry = entry->GetNextKey();
	}
	resfilekeys->deleteThis();
}

//-----------------------------------------------------------------------------
// Purpose: call to mark level load/end
//-----------------------------------------------------------------------------
void CDownloadListGenerator::OnLevelLoadStart(const char *levelName)
{
	if ( IsX360() )
	{
		// not supporting
		return;
	}

	// close the previous level reslist, if any
	if (m_hReslistFile != FILESYSTEM_INVALID_HANDLE)
	{
		g_pFileSystem->Close(m_hReslistFile);
		m_hReslistFile = FILESYSTEM_INVALID_HANDLE;
	}

	// reset the duplication list
	m_AlreadyWrittenFileNames.RemoveAll();

	if ( sv_logdownloadlist.GetBool() )
	{
		// open the new level reslist
		char path[MAX_OSPATH];
		g_pFileSystem->CreateDirHierarchy( "DownloadLists", "MOD" );
		Q_snprintf(path, sizeof(path), "DownloadLists/%s.lst", levelName);
		m_hReslistFile = g_pFileSystem->Open(path, "wt", "GAME");
	}

	// add a slash to the end of com_gamedir, so we can only deal with files for this mod
	Q_snprintf( m_gameDir, sizeof(m_gameDir), "%s/", com_gamedir );
	V_FixSlashes( m_gameDir, '/' );

	// save off the map name
	Q_snprintf( m_mapName, sizeof( m_mapName ), "%s", levelName );

	// We're only going to have 1 global white list (addon white lists coming soon)
	// so there's no need for server's parse and recalculate the whitelists every map
	// Local clients will clear their list out when returning to the main menu 
	if ( !m_WhiteListFiles.Count() )
	{
		const char *pGlobalWhitelistFilename = "whitelist.cfg";

		// Load the new whitelist.
		KeyValues *kv = new KeyValues( "" );
		bool bLoaded = kv->LoadFromFile( g_pFileSystem, pGlobalWhitelistFilename, "MOD" );
		if ( bLoaded )
			bLoaded = LoadServerWhiteList( kv );

		if ( !bLoaded )
			DevWarning( "Can't load pure server whitelist in %s.\n", pGlobalWhitelistFilename );

		kv->deleteThis();
	}		
}

//-----------------------------------------------------------------------------
// Purpose: call to mark level load/end
//-----------------------------------------------------------------------------
void CDownloadListGenerator::OnLevelLoadEnd()
{
	if ( IsX360() )
	{
		// not supporting
		return;
	}

	if ( m_hReslistFile != FILESYSTEM_INVALID_HANDLE )
	{
		g_pFileSystem->Close(m_hReslistFile);
		m_hReslistFile = FILESYSTEM_INVALID_HANDLE;
	}
	m_pStringTable = NULL;
}

//-----------------------------------------------------------------------------
// Purpose: logs and handles mdl files being precaches
//-----------------------------------------------------------------------------
void CDownloadListGenerator::OnModelPrecached(const char *relativePathFileName)
{
	if ( IsX360() )
	{
		// not supporting
		return;
	}

	if (Q_strstr(relativePathFileName, ".vmt"))
	{
		// it's a materials file, make sure that it starts in the materials directory, and we get the .vtf
		char file[_MAX_PATH];

		if (!Q_strnicmp(relativePathFileName, "materials", strlen("materials")))
		{
			Q_strncpy(file, relativePathFileName, sizeof(file));
		}
		else
		{
			// prepend the materials directory
			Q_snprintf(file, sizeof(file), "materials\\%s", relativePathFileName);
		}

		OnResourcePrecached(file);

		// get the matching vtf file
		char *ext = Q_strstr(file, ".vmt");
		if (ext)
		{
			Q_strncpy(ext, ".vtf", 5);
			OnResourcePrecached(file);
		}
	}
	else
	{
		OnResourcePrecached(relativePathFileName);
	}
}

//-----------------------------------------------------------------------------
// Purpose: logs sound file access
//-----------------------------------------------------------------------------
void CDownloadListGenerator::OnSoundPrecached(const char *relativePathFileName)
{
	if ( IsX360() )
	{
		// not supporting
		return;
	}

	// skip any special characters
	if (!isalnum(relativePathFileName[0]))
	{
		++relativePathFileName;
	}

	// prepend the sound/ directory if necessary
	char file[_MAX_PATH];
	if (!Q_strnicmp(relativePathFileName, "sound", strlen("sound")))
	{
		Q_strncpy(file, relativePathFileName, sizeof(file));
	}
	else
	{
		// prepend the materials directory
		Q_snprintf(file, sizeof(file), "sound\\%s", relativePathFileName);
	}

	OnResourcePrecached(file);
}

//-----------------------------------------------------------------------------
// Purpose: logs the precache as a file access
//-----------------------------------------------------------------------------
void CDownloadListGenerator::OnResourcePrecached( const char *pRelativePathFileName )
{
	// not supporting
	if ( IsX360() )
		return;

	// ignore empty string
	if ( pRelativePathFileName[0] == 0 )
		return;

	// ignore files that start with '*' since they signify special models
	if ( pRelativePathFileName[0] == '*' )
		return;

	if ( Q_IsAbsolutePath( pRelativePathFileName ) )
	{
		Warning( "*** CDownloadListGenerator::OnResourcePrecached: Encountered full path %s!\n", pRelativePathFileName );
		return;
	}

	char pRelativePath[MAX_PATH];
	Q_strncpy( pRelativePath, pRelativePathFileName, sizeof(pRelativePath) );
	Q_FixSlashes( pRelativePath, '/' );

	// make sure the filename hasn't already been written
	UtlSymId_t filename = m_AlreadyWrittenFileNames.Find( pRelativePath );
	if ( filename != UTL_INVAL_SYMBOL )
		return;

	// record in list, so we don't write it again
	m_AlreadyWrittenFileNames.AddString( pRelativePath );

	// don't allow files for download the server doesn't have
	if ( !g_pFileSystem->FileExists( pRelativePath, "GAME" ) )
		return;	

	// add extras for mdl's
	char *pExt = const_cast< char* >( Q_GetFileExtension( pRelativePath ) );
	if ( !Q_stricmp( pExt, "mdl" ) )
	{
		Q_strncpy(pExt, "vvd", 10);
		OnResourcePrecached(pRelativePath);

		Q_strncpy(pExt, "ani", 10);
		OnResourcePrecached(pRelativePath);

		Q_strncpy(pExt, "dx90.vtx", 10);
		OnResourcePrecached(pRelativePath);

		Q_strncpy(pExt, "phy", 10);
		OnResourcePrecached(pRelativePath);

		Q_strncpy(pExt, "jpg", 10);
		OnResourcePrecached(pRelativePath);
	}

	FileHandle_t handle = m_hReslistFile;
	if ( handle != FILESYSTEM_INVALID_HANDLE )
	{
		g_pFileSystem->Write("\"", 1, handle);
		g_pFileSystem->Write( pRelativePath, Q_strlen(pRelativePath), handle );
		g_pFileSystem->Write("\"\n", 2, handle);
	}
	if ( m_pStringTable )
	{
		m_pStringTable->AddString( true, pRelativePath );
	}
}


//-----------------------------------------------------------------------------
// Purpose: marks a precached file as needing a specific CRC on the client
//-----------------------------------------------------------------------------
void CDownloadListGenerator::ForceExactFile( const char *relativePathFileName, ConsistencyType consistency )
{
	if ( IsX360() )
	{
		// not supporting
		return;
	}

	if ( !m_pStringTable )
		return;

	if ( consistency != CONSISTENCY_EXACT && consistency != CONSISTENCY_SIMPLE_MATERIAL )
	{
		consistency = CONSISTENCY_EXACT;
	}

	unsigned char md5[MD5_DIGEST_LENGTH];
	bool error = true;
	char file[_MAX_PATH];
	const char *filePtr = relativePathFileName;

	if (Q_strstr(relativePathFileName, ".vmt") || Q_strstr(relativePathFileName, ".vtf"))
	{
		// it's a materials file, make sure that it starts in the materials directory, and we get the .vtf
		if (!Q_strnicmp(relativePathFileName, "materials", strlen("materials")))
		{
			Q_strncpy(file, relativePathFileName, sizeof(file));
		}
		else
		{
			// prepend the materials directory
			Q_snprintf(file, sizeof(file), "materials\\%s", relativePathFileName);
		}
		error = !MD5_Hash_File( md5, file, false, NULL );
		filePtr = file;
	}
	else
	{
		error = !MD5_Hash_File( md5, relativePathFileName, false, NULL );
	}

	if ( error )
	{
		DevWarning( "Failed to CRC %s\n", relativePathFileName );
	}
	else
	{
		char relativeFileName[_MAX_PATH];
		Q_strncpy( relativeFileName, filePtr, sizeof( relativeFileName ) );
		V_FixSlashes( relativeFileName, '/' );

		ExactFileUserData userData;
		userData.consistencyType = consistency;
		
		memcpy( userData.md5, md5, ARRAYSIZE(userData.md5) );

		int index = m_pStringTable->FindStringIndex( relativeFileName );
		if ( index != INVALID_STRING_INDEX )
		{
			m_pStringTable->SetStringUserData( index, sizeof( ExactFileUserData ), &userData );
		}
		else
		{
			m_pStringTable->AddString( true, relativeFileName, sizeof( ExactFileUserData ), &userData );
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: marks a precached model as having a maximum size on the client
//-----------------------------------------------------------------------------
void CDownloadListGenerator::ForceModelBounds( const char *relativePathFileName, const Vector &mins, const Vector &maxs )
{
	if ( IsX360() )
	{
		// not supporting
		return;
	}

	if ( !m_pStringTable )
		return;

	if ( !relativePathFileName )
		relativePathFileName = "";

	if (!Q_stristr(relativePathFileName, ".mdl"))
	{
		DevWarning( "Warning - trying to enforce model bounds on %s\n", relativePathFileName );
		return;
	}

	char relativeFileName[_MAX_PATH];
	Q_strncpy( relativeFileName, relativePathFileName, sizeof( relativeFileName ) );
	V_FixSlashes( relativeFileName, '/' );

	ModelBoundsUserData userData;
	userData.consistencyType = CONSISTENCY_BOUNDS;
	userData.mins = mins;
	userData.maxs = maxs;

	int index = m_pStringTable->FindStringIndex( relativeFileName );
	if ( index != INVALID_STRING_INDEX )
	{
		m_pStringTable->SetStringUserData( index, sizeof( ModelBoundsUserData ), &userData );
	}
	else
	{
		m_pStringTable->AddString( true, relativeFileName, sizeof( ModelBoundsUserData ), &userData );
	}
}

/*-----------------------------------------------------------------------------
Helper function used to know if we have already verified a file or not.
-----------------------------------------------------------------------------*/
bool CDownloadListGenerator::AlreadyVerified( const char *filename )
{
	int index = m_WhiteListFiles.Find( filename );
	return index != m_WhiteListFiles.InvalidIndex();
}

/*-----------------------------------------------------------------------------
Adds client verified data so that we they don't need to verify every map, UNLESS
the check_ever_map bit is set, then client's won't even add it.
-----------------------------------------------------------------------------*/
void CDownloadListGenerator::AddVerifiedCRCData( unsigned char flags, const char *fileName, unsigned char md5[MD5_DIGEST_LENGTH] )
{
	CDownloadListGenerator::WhiteListFileData fileData;
	fileData.m_ucFlags = flags;
	memcpy( fileData.m_MD5, md5, ARRAYSIZE(fileData.m_MD5) );
	if ( m_WhiteListFiles.Find( fileName ) == m_WhiteListFiles.InvalidIndex() )
	{
		m_WhiteListFiles.AddToTail( CDownloadListGenerator::WhiteListFileData(fileName, &fileData) );
	}
}

/*-----------------------------------------------------------------------------
When a client disconnects from a game we need to update their VPK ordering so that
any previously removed VKP's will be re-added which is necessary for the VPK's to 
show up in the campaign selection UI. Also clears out their whitelist.
-----------------------------------------------------------------------------*/
void CDownloadListGenerator::Disconnect( bool bShowMainMenu )
{
	if ( bShowMainMenu )
	{
		m_WhiteListFiles.Purge();

		// Restore all custom content addons when exiting the game.
		FileSystem_ManageAddonsForActiveSession( false, NULL, NULL );
	}
}

/*-----------------------------------------------------------------------------
Parses the KeyValue and creates the whitelist vector containing the relevant data.
-----------------------------------------------------------------------------*/
bool CDownloadListGenerator::LoadServerWhiteList( KeyValues *kv )
{
	EnsureCRCFilePath();
	int numElements = m_WhiteListFiles.Count();
	for ( KeyValues *pCurItem = kv->GetFirstValue(); pCurItem; pCurItem = pCurItem->GetNextValue() )
	{
		const char *pKeyValue = pCurItem->GetName();
		const char *pModifiers = pCurItem->GetString();
		if ( !pKeyValue || !pModifiers )
			continue;

		unsigned char val = CRC_WHITE_LIST_BIT;
		CSplitString mods( pModifiers, "+" );
		for ( int i=0; i < mods.Count(); i++ )
		{
			if ( V_stricmp( mods[i], "allow_in_coop" ) == 0 )
			{
				val |= CRC_ALLOW_COOP_BIT;
			}
			else if ( V_stricmp( mods[i], "allow_in_addon" ) == 0 )
			{
				val |= CRC_ALLOW_VPK_BIT;
			}
			else if ( V_stricmp( mods[i], "check_crc" ) == 0 )
			{
				val |= CRC_FORCE_EXACT_BIT;
			}
			else if ( V_stricmp( mods[i], "check_every_map" ) == 0 )
			{
				val |= CRC_CHECK_EVERY_MAP_BIT;
			}
			else
				Warning( "Unknown modifier in whitelist file: %s.\n", mods[i] );
		}

		// Setup a new CCommand to hold this command.
		CDownloadListGenerator::WhiteListFileData whitelistData;
		whitelistData.m_ucFlags = val;

		// Figure out if they're referencing a file, a recursive directory, or a nonrecursive directory.		
		CSplitString extents( pKeyValue, "+" );
		char filePath[MAX_PATH];
		V_strncpy( filePath, pKeyValue, ARRAYSIZE(filePath) );
		V_FixSlashes( filePath );

		const char *recDir = V_stristr( extents[0], "..." );
		const char *nonRecDir = V_stristr( extents[0], "*.*" );

		// Possibly a single file, or a dir with no extensions
		if ( !recDir && !nonRecDir )
		{
			AddFileToWhiteList( filePath, &whitelistData );
		}
		else
		{
			V_StripLastDir( filePath, ARRAYSIZE(filePath) );
			AddMatchingFiles( filePath, extents.Count() == 1 ? NULL : extents[1], &whitelistData, recDir != NULL );
		}
	}	
	
	return numElements != m_WhiteListFiles.Count();
}

// Adds all files that based on the filepath, ext and recursiveness to the whitelist.
bool CDownloadListGenerator::AddMatchingFiles( const char *filePath, const char *ext, CDownloadListGenerator::WhiteListFileData *pCommand, bool bRecursive )
{
	int numElements = m_WhiteListFiles.Count();

	char pathDirectory[MAX_PATH];
	V_strncpy( pathDirectory, filePath, sizeof( pathDirectory ) );
	V_AppendSlash( pathDirectory, ARRAYSIZE(pathDirectory) );

	// Get the path we're searching in.
	char searchStr[MAX_PATH];
	V_snprintf( searchStr, ARRAYSIZE(searchStr), "%s*%s", pathDirectory, ext ? ext : ".*" );

	FileFindHandle_t findHandle;
	const char *pFileName = g_pFullFileSystem->FindFirstEx( searchStr, CRC_PATH, &findHandle );
	while ( pFileName )
	{
		if ( pFileName[0] != '.' )
		{
			char relativeName[MAX_PATH];
			V_ComposeFileName( pathDirectory, pFileName, relativeName, sizeof( relativeName ) );

			if ( g_pFullFileSystem->FindIsDirectory( findHandle ) )
			{
				if ( bRecursive )
					AddMatchingFiles( relativeName, ext, pCommand, bRecursive );
			}
			else if ( !g_pFullFileSystem->IsDirectory( relativeName ) )
			{
				if ( !ext || V_stristr( relativeName, ext ) )
				{
					AddFileToWhiteList( relativeName, pCommand );
				}
			}
		}

		pFileName = g_pFullFileSystem->FindNext( findHandle );
	}
	g_pFullFileSystem->FindClose( findHandle );

	return numElements != m_WhiteListFiles.Count();
}

void CDownloadListGenerator::AddFileToWhiteList( const char *pFileName, CDownloadListGenerator::WhiteListFileData *pWhiteFile )
{
	if ( m_WhiteListFiles.Find( pFileName ) == m_WhiteListFiles.InvalidIndex() )
	{
		if ( CalculateWhiteListCRC( pWhiteFile->m_MD5, pFileName ) )
		{
			m_WhiteListFiles.AddToTail( CDownloadListGenerator::WhiteListFileData(pFileName, pWhiteFile) );
		}
	}
	else if ( sv_show_whitelist_msg.GetInt() )
	{
		Msg( "Whitelist entry '%s' is a duplicate.\n", pFileName );
	}
}

void CDownloadListGenerator::EncodeWhiteList()
{
	if ( !m_pStringTable )
		return;

	bool bIsCoop = IsInCoopMode();
	bool bIsAddon = IsAddOnVPKGame();

	FOR_EACH_VEC( m_WhiteListFiles, hh )
	{
		WhiteListFileData *pWhiteFile = &m_WhiteListFiles[hh];

		// If we didn't specify the crc check we don't need to do anything
		if ( !IS_CRC_FORCE_EXACT(pWhiteFile->m_ucFlags) )
			continue;

		// If the game mode is overriding the check we don't need to do anything
		if ( (IS_CRC_ALLOW_COOP(pWhiteFile->m_ucFlags) && bIsCoop) || 
			 (IS_CRC_ALLOW_VPK(pWhiteFile->m_ucFlags) && bIsAddon) )
			continue;
		
		ExactFileUserData userData;
		userData.consistencyType = pWhiteFile->m_ucFlags;
		memcpy( userData.md5, pWhiteFile->m_MD5, ARRAYSIZE(userData.md5) );

		int index = m_pStringTable->FindStringIndex( pWhiteFile->m_szFileName );
		if ( index != INVALID_STRING_INDEX )
		{
			m_pStringTable->SetStringUserData( index, sizeof( ExactFileUserData ), &userData );
		}
		else
		{
			m_pStringTable->AddString( true, pWhiteFile->m_szFileName, sizeof( ExactFileUserData ), &userData );
		}
	}


	// If we're playing a specific VPK, then we should CRC that, least we'll have people hacking addon's :(
	char addonName[MAX_PATH] = {0};
	GetAddonVPKName( addonName, ARRAYSIZE(addonName), m_mapName );

	if ( addonName[0] )
	{
		char addonNameRelative[MAX_PATH];
		V_snprintf( addonNameRelative, ARRAYSIZE(addonNameRelative), "addons/%s.vpk", addonName );
		V_FixSlashes( addonNameRelative );
		ExactFileUserData userData;
		userData.consistencyType = CRC_WHITE_LIST_BIT | CRC_ALLOW_COOP_BIT | CRC_FORCE_EXACT_BIT;
		if ( CalculateWhiteListCRC( userData.md5, addonNameRelative ) )
		{
			int index = m_pStringTable->FindStringIndex( addonNameRelative );
			if ( index != INVALID_STRING_INDEX )
			{
				m_pStringTable->SetStringUserData( index, sizeof( ExactFileUserData ), &userData );
			}
			else
			{
				m_pStringTable->AddString( true, addonNameRelative, sizeof( ExactFileUserData ), &userData );
			}
		}
	}
}

	
