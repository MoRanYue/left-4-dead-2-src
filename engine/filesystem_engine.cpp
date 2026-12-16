//===== Copyright (c) 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
// $NoKeywords: $
//===========================================================================//

#if defined( _WIN32 ) && !defined( _X360 )
#undef PROTECTED_THINGS_ENABLE
#include <windows.h>
#endif
#include "quakedef.h" // for max_ospath
#include <stdlib.h>
#include <assert.h>
#include <malloc.h>
#include "filesystem.h"
#include "bitmap/tgawriter.h"
#include <tier2/tier2.h>
#include "filesystem_init.h"
#include "keyvalues.h"
#include "server.h"
#include "host.h"
#include "sound.h"
#include "snd_audio_source.h"
#include "client.h"
#include "server.h"
#include "fmtstr.h"
#include "matchmaking/imatchframework.h"
#include "matchmaking/left4dead/imatchext_l4d.h"

#if !defined( NO_STEAM )
#include "iworkshop.h"
#endif // !NO_STEAM

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#if !defined( NO_STEAM )

extern IWorkshop *workshop;

#endif // !NO_STEAM

#define ADDONLIST_FILENAME			"addonlist.txt"
#define ADDONS_DIRNAME				"addons"

IFileSystem *g_pFileSystem = NULL;

// This comes is in filesystem_init.cpp
extern KeyValues* ReadKeyValuesFile( const char *pFilename );

void fs_whitelist_spew_flags_changefn( IConVar *pConVar, const char *pOldValue, float flOldValue )
{
	if ( g_pFileSystem )
	{
		ConVarRef var( pConVar );
		g_pFileSystem->SetWhitelistSpewFlags( var.GetInt() );
	}
}

#if defined( _DEBUG )
ConVar fs_whitelist_spew_flags( "fs_whitelist_spew_flags", "0", 0,
	"Set whitelist spew flags to a combination of these values:\n"
	"   0x0001 - list files as they are added to the CRC tracker\n"
	"   0x0002 - show files the filesystem is telling the engine to reload\n"
	"   0x0004 - show files the filesystem is NOT telling the engine to reload",
	fs_whitelist_spew_flags_changefn );
#endif

CON_COMMAND( path, "Show the engine filesystem path." )
{
	if( g_pFileSystem )
	{
		g_pFileSystem->PrintSearchPaths();
	}
}

CON_COMMAND( fs_printopenfiles, "Show all files currently opened by the engine." )
{
	if( g_pFileSystem )
	{
		g_pFileSystem->PrintOpenedFiles();
	}
}

CON_COMMAND( fs_warning_level, "Set the filesystem warning level." )
{
	if( args.ArgC() != 2 )
	{
		Warning( "\"fs_warning_level n\" where n is one of:\n" );
		Warning( "\t0:\tFILESYSTEM_WARNING_QUIET\n" );
		Warning( "\t1:\tFILESYSTEM_WARNING_REPORTUNCLOSED\n" );
		Warning( "\t2:\tFILESYSTEM_WARNING_REPORTUSAGE\n" );
		Warning( "\t3:\tFILESYSTEM_WARNING_REPORTALLACCESSES\n" );
		Warning( "\t4:\tFILESYSTEM_WARNING_REPORTALLACCESSES_READ\n" );
		Warning( "\t5:\tFILESYSTEM_WARNING_REPORTALLACCESSES_READWRITE\n" );
		Warning( "\t6:\tFILESYSTEM_WARNING_REPORTALLACCESSES_ASYNC\n" );
		return;
	}

	int level = atoi( args[ 1 ] );
	switch( level )
	{
	case FILESYSTEM_WARNING_QUIET:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_QUIET\n" );
		break;
	case FILESYSTEM_WARNING_REPORTUNCLOSED:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTUNCLOSED\n" );
		break;
	case FILESYSTEM_WARNING_REPORTUSAGE:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTUSAGE\n" );
		break;
	case FILESYSTEM_WARNING_REPORTALLACCESSES:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTALLACCESSES\n" );
		break;
	case FILESYSTEM_WARNING_REPORTALLACCESSES_READ:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTALLACCESSES_READ\n" );
		break;
	case FILESYSTEM_WARNING_REPORTALLACCESSES_READWRITE:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTALLACCESSES_READWRITE\n" );
		break;
	case FILESYSTEM_WARNING_REPORTALLACCESSES_ASYNC:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTALLACCESSES_ASYNC\n" );
		break;

	default:
		Warning( "fs_warning_level = UNKNOWN!!!!!!!\n" );
		return;
		break;
	}
	g_pFileSystem->SetWarningLevel( ( FileWarningLevel_t )level );
}


//-----------------------------------------------------------------------------
// Purpose: Wrap Sys_LoadModule() with a filesystem GetLocalCopy() call to
//			ensure have the file to load when running Steam.
//-----------------------------------------------------------------------------
CSysModule *FileSystem_LoadModule(const char *path)
{
	if ( g_pFileSystem )
		return g_pFileSystem->LoadModule( path );
	else
		return Sys_LoadModule(path);
}

//-----------------------------------------------------------------------------
// Purpose: Provided for symmetry sake with FileSystem_LoadModule()...
//-----------------------------------------------------------------------------
void FileSystem_UnloadModule(CSysModule *pModule)
{
	Sys_UnloadModule(pModule);
}


void FileSystem_SetWhitelistSpewFlags()
{
#if defined( _DEBUG )
	if ( !g_pFileSystem )
	{
		Assert( !"FileSystem_InitSpewFlags - no filesystem." );
		return;
	}
	
	g_pFileSystem->SetWhitelistSpewFlags( fs_whitelist_spew_flags.GetInt() );
#endif
}

CON_COMMAND( fs_syncdvddevcache, "Force the 360 to get updated files that are in your p4 changelist(s) from the host PC when running with -dvddev." )
{
	if( g_pFileSystem )
	{
		g_pFileSystem->SyncDvdDevCache();
	}
}

//---------------------------------------------------------------------------------------------------------------------
// Loads the optional addonlist.txt file which lives in the same location as gameinfo.txt and defines additional search
// paths for content add-ons to mods.
//---------------------------------------------------------------------------------------------------------------------
bool LoadAddonListFile( const char *pDirectoryName, KeyValues *&pAddons )
{
	char addoninfoFilename[MAX_PATH];

	V_snprintf( addoninfoFilename, sizeof( addoninfoFilename), "%s%s", pDirectoryName, ADDONLIST_FILENAME );
	pAddons = ReadKeyValuesFile( addoninfoFilename );
	if ( pAddons == NULL )
		return false;

	// Add all active addons
	for ( KeyValues *pCur = pAddons->GetFirstValue(); pCur; pCur = pCur->GetNextValue() )
	{
		// If addon is not activated, skip it
		if ( !pCur->GetInt() )
			continue;

		// Get the name of this addon
		char szAddonName[MAX_PATH];
		V_strncpy( szAddonName, pCur->GetName(), sizeof( szAddonName ) );
		V_FixSlashes( szAddonName );

		// If it's not a Workshop file, then keep going
		if ( V_strnicmp( szAddonName, "workshop\\", strlen("workshop\\") ) )
			continue;

#if !defined( NO_STEAM )
		// If we have metadata about this file, we can query for its status
		if ( workshop->AddOnQueryComplete() )
		{
			UGCFileRequestStatus_t status = workshop->WorkshopManager()->GetUGCFileRequestStatusByFilename( CFmtStr( "%s%c%s", "addons", CORRECT_PATH_SEPARATOR, szAddonName  ) );
			if ( status != UGCFILEREQUEST_FINISHED )
			{
				pCur->Clear();
			}
		}
		else if ( !sv.IsDedicated() ) // Dedicated servers can't query the workshop, so don't clear this addon
		{
			// Clear us out of the keys
			pCur->Clear();
			continue;
		}
#else
		pCur->Clear();
#endif
	}

	return true;
}

//---------------------------------------------------------------------------------------------------------------------
// Copies any addons staged under <STEAMDIR>\steamapps\SourceMods\addons\<APPID> to the addons directory
//---------------------------------------------------------------------------------------------------------------------
static void CopyStagedAddons( IFileSystem *pFileSystem, const char *pModPath )
{
#if (defined( WIN32 ) && !defined( _X360 )  ) || defined( OSX )

#ifdef IS_WINDOWS_PC
	HKEY hKey;

	// Find the Steam installation path in the registry
	if ( ERROR_SUCCESS == RegOpenKeyEx( HKEY_CURRENT_USER, "Software\\Valve\\Steam", 0, KEY_READ, &hKey) )
	{
		DWORD nReadLength = MAX_PATH;
		char szAddonInstallPath[MAX_PATH];

		if ( ERROR_SUCCESS == RegQueryValueEx( hKey, "SourceModInstallPath", NULL, NULL, (LPBYTE)szAddonInstallPath,  &nReadLength ) )
		{
#else
	{
		{
			char szAddonInstallPath[MAX_PATH];
			char *pszHomeDir = getenv("HOME");
			V_snprintf( szAddonInstallPath, sizeof(szAddonInstallPath), "%s/Library/Application Support/Steam/SteamApps/sourcemods", pszHomeDir );			
#endif
			char szAddonsWildcard[MAX_PATH];
			FileFindHandle_t findHandleDir;
			
			//
			// Loop through the .vpk files in the staged location 
			//
			CUtlVector< CUtlString > vecAddonVPKs;
			V_snprintf( szAddonsWildcard, sizeof( szAddonsWildcard ), "%s%c%s%c%i%c%s", szAddonInstallPath, CORRECT_PATH_SEPARATOR, ADDONS_DIRNAME, 
						CORRECT_PATH_SEPARATOR, GetSteamAppID(), CORRECT_PATH_SEPARATOR, "*.vpk" );
			const char *pFileName = pFileSystem->FindFirst( szAddonsWildcard, &findHandleDir );

			while ( pFileName )
			{	
				char szSrcVPKPath[MAX_PATH];

				V_snprintf( szSrcVPKPath, sizeof( szSrcVPKPath), "%s%c%s%c%i%c%s", szAddonInstallPath, CORRECT_PATH_SEPARATOR, ADDONS_DIRNAME, 
							CORRECT_PATH_SEPARATOR, GetSteamAppID(), CORRECT_PATH_SEPARATOR, pFileName);
				vecAddonVPKs.AddToTail( CUtlString( szSrcVPKPath ) );
				pFileName = pFileSystem->FindNext( findHandleDir );
			}

			pFileSystem->FindClose( findHandleDir );

			//
			// Copy each of the VPKs to the addons directory
			//
			FOR_EACH_VEC( vecAddonVPKs, i )
			{
				char szDestPath[MAX_PATH];

				V_snprintf( szDestPath, sizeof( szDestPath ),"%s%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, V_UnqualifiedFileName( vecAddonVPKs[i] ) );
				pFileSystem->RemoveFile( szDestPath );
				pFileSystem->RenameFile( vecAddonVPKs[i], szDestPath );
			}
		}

#ifdef IS_WINDOWS_PC
		RegCloseKey( hKey );
#endif
	}
#endif
}

#define WORKSHOP_PATH	"workshop"

//---------------------------------------------------------------------------------------------------------------------
// Deletes old workshop VPKs and JPGs from the disk if the user is no longer subscribed to them
//---------------------------------------------------------------------------------------------------------------------
static void RemoveOldWorkshopFiles( IFileSystem *pFileSystem, const char *pModPath )
{
#if !defined( NO_STEAM )
	// We need valid metadata before we can deal with these files
	if ( workshop->AddOnQueryComplete() == false )
		return;

	// Find all files in the Workshop directory and account for their existence
	char addonsWildcard[MAX_PATH];
	V_snprintf( addonsWildcard, sizeof( addonsWildcard ), "%s%s%c%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, WORKSHOP_PATH, CORRECT_PATH_SEPARATOR, "*.*" );

	FileFindHandle_t findHandleDir;
	const char *pFileName = pFileSystem->FindFirst( addonsWildcard, &findHandleDir );

	CUtlVector< CUtlString > vecFilesFound;
	while ( pFileName )
	{	
		// Ignore subdirectories, if present
		if ( pFileSystem->FindIsDirectory( findHandleDir ) || ( pFileName[0] == '.' ) )
		{
			pFileName = pFileSystem->FindNext( findHandleDir );
			continue;
		}

		// We only delete VPKs and JPGs -- we don't want to accidentally clear out something the user put there by mistake
		const char *lpszExt = V_GetFileExtension( pFileName );
		if ( lpszExt == NULL || ( V_stricmp( lpszExt, "JPG" ) && V_stricmp( lpszExt, "VPK" ) ) )
		{
			pFileName = pFileSystem->FindNext( findHandleDir );
			continue;
		}

		vecFilesFound.AddToTail( CUtlString( pFileName ) );
		pFileName = pFileSystem->FindNext( findHandleDir );
	}

	// Now delete unknown files
	char szFilename[MAX_PATH];
	for ( int i = 0; i < vecFilesFound.Count(); i++ )
	{
		V_snprintf( szFilename, sizeof( szFilename ), "%s%c%s%c%s", ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, WORKSHOP_PATH, CORRECT_PATH_SEPARATOR, vecFilesFound[i].String() );	
		UGCHandle_t hFile = workshop->WorkshopManager()->GetUGCFileHandleByFilename( szFilename );
		if ( hFile == k_UGCHandleInvalid )
		{
			Msg("Deleting file %s\n", szFilename );
			pFileSystem->RemoveFile( CFmtStr( "%s%s", pModPath, szFilename ) );
		}
	}
#endif
}

//---------------------------------------------------------------------------------------------------------------------
// Reconciles the contents of the addonlist.txt file with the addon folders located under <MODPATH>/addons. If the 
// contains directory names that no longer exist they are removed. If there are directories present that are not in
// the file they are added. Added directories default to the disabled state in the file.
//---------------------------------------------------------------------------------------------------------------------
static void ReconcileAddonListFile( IFileSystem *pFileSystem, const char *pModPath )
{
	KeyValues *pAddonList;

	// Load the existing addonlist.txt file 
	LoadAddonListFile( pModPath, pAddonList );

	// If there is no addonlist.txt then create an empty KeyValues
	if ( !pAddonList )
	{
		pAddonList = new KeyValues( "AddonList" );
	}

	// Get the list of subdirectories of addons
	char addonsWildcard[MAX_PATH];

	FileFindHandle_t findHandleDir;

	//
	// Loop through the .vpk files
	//
	CUtlVector< CUtlString > vecAddonVPKs;
	V_snprintf( addonsWildcard, sizeof( addonsWildcard ), "%s%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, "*.vpk" );
	const char *pFileName = pFileSystem->FindFirst( addonsWildcard, &findHandleDir );
	char szFixedFilename[MAX_PATH];
	
	while ( pFileName )
	{	
		// NOTE: We must force the backslash here regardless of platform because keyvalues interprets forward slashes in the key as a key->subkey directive -- jdw
		V_strncpy( szFixedFilename, pFileName, sizeof(szFixedFilename) );
		V_FixSlashes( szFixedFilename, '\\' );
		vecAddonVPKs.AddToTail( CUtlString( szFixedFilename ) );
		pFileName = pFileSystem->FindNext( findHandleDir );
	}

	pFileSystem->FindClose( findHandleDir );

	//
	// Loop through the loose directories
	//
	CUtlVector< CUtlString > vecAddonDirs;
	V_snprintf( addonsWildcard, sizeof( addonsWildcard ), "%s%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, "*.*" );
	pFileName = pFileSystem->FindFirst( addonsWildcard, &findHandleDir );

	while ( pFileName )
	{	
		// We only want directories that is not already represented by a .vpk and that contains a valid addoninfo.txt
		if ( pFileSystem->FindIsDirectory( findHandleDir ) && ( pFileName[0] != '.' ) )
		{
#if !defined( NO_STEAM ) 

			// Don't kick out Workshop directories
			if ( !V_stricmp( pFileName, WORKSHOP_PATH ) )
			{
				pFileName = pFileSystem->FindNext( findHandleDir );
				continue;
			}

#endif // !NO_STEAM

			char szVPKized[MAX_PATH];
			V_snprintf( szVPKized, sizeof( szVPKized ), "%s.vpk", pFileName );

			if ( !vecAddonVPKs.IsValidIndex( vecAddonVPKs.Find( CUtlString( szVPKized ) ) ) )
			{
				char addonsInfoFile[MAX_PATH];
				FileFindHandle_t findHandleConfig;

				// NOTE: We must force the backslash here regardless of platform because keyvalues interprets forward slashes in the key as a key->subkey directive -- jdw
				V_snprintf( addonsInfoFile, sizeof( addonsInfoFile ), "%s%s\\%s\\%s", pModPath, ADDONS_DIRNAME, pFileName, "addoninfo.txt" );

				if ( pFileSystem->FindFirst( addonsInfoFile, &findHandleConfig ) )
				{
					vecAddonDirs.AddToTail( CUtlString( pFileName ) ); 
				}

				pFileSystem->FindClose( findHandleConfig );
			}
		}
		pFileName = pFileSystem->FindNext( findHandleDir );
	}

	pFileSystem->FindClose( findHandleDir );

#if !defined( NO_STEAM ) 

	// Add Workshop files
	bool bWorkshopFileReady = ( workshop && workshop->AddOnQueryComplete() );
	if ( bWorkshopFileReady )
	{
		int numWorkshopAddOns = workshop->GetNumAddOnFiles();
		for ( int i = 0; i < numWorkshopAddOns; i++ )
		{
			PublishedFileId_t unFileID = workshop->GetAddOnByIndex( i );
			const PublishedFileInfo_t *pFileInfo = workshop->GetPublishedFileInfoByID( unFileID );
			if ( pFileInfo != NULL )
			{
				// If the file is done and downloaded, add it in
				if ( workshop->WorkshopManager()->GetUGCFileRequestStatus( pFileInfo->m_hFile ) == UGCFILEREQUEST_FINISHED )
				{
					// Add the filename into our list
					char szTargetFilename[MAX_PATH];
					// NOTE: We must force the backslash here regardless of platform because keyvalues interprets forward slashes in the key as a key->subkey directive -- jdw
					V_snprintf( szTargetFilename, sizeof(szTargetFilename), "workshop\\%llu.vpk", pFileInfo->m_nPublishedFileId );
					vecAddonVPKs.AddToTail( szTargetFilename );
				}
			}
		}
	}
	else if ( sv.IsDedicated() )
	{
		//
		// Loop through the .vpk files in the workshop directory
		//
		FileFindHandle_t hWorkshopFile;
		char workshopWildcard[MAX_PATH];
		V_snprintf( workshopWildcard, sizeof( workshopWildcard ), "%s%s%c%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, WORKSHOP_PATH, CORRECT_PATH_SEPARATOR, "*.vpk" );
		const char *pFileName = pFileSystem->FindFirst( workshopWildcard, &hWorkshopFile );

		while ( pFileName )
		{	
			// NOTE: We must force the backslash here regardless of platform because keyvalues interprets forward slashes in the key as a key->subkey directive -- jdw
			char szFixedFilename[MAX_PATH];
			V_snprintf( szFixedFilename, ARRAYSIZE( szFixedFilename ), "%s\\%s", WORKSHOP_PATH, pFileName );
			vecAddonVPKs.AddToTail( CUtlString( szFixedFilename ) );
			pFileName = pFileSystem->FindNext( hWorkshopFile );
		}

		pFileSystem->FindClose( hWorkshopFile );
	}

#endif // !NO_STEAM

	// Add missing, existing directories to the KeyValues
	FOR_EACH_VEC( vecAddonDirs, i )
	{
		// We found a directory that wasn't included in the file - add it
		if ( !pAddonList->FindKey( vecAddonDirs[i] ) )
		{
			// Newly discovered addons start disabled (see the contract above). Enabling
			// every installed workshop item by default made the sandbox mount hundreds
			// of conflicting mods as soon as update_addon_paths ran.
			pAddonList->SetInt( vecAddonDirs[i], 0 );
		}
	}

	// Add missing, existing VPKs to the KeyValues
	FOR_EACH_VEC( vecAddonVPKs, i )
	{
		// We found a VPK that wasn't included in the file - add it
		if ( !pAddonList->FindKey( vecAddonVPKs[i] ) )
		{
			pAddonList->SetInt( vecAddonVPKs[i], 0 );
		}
	}

#if !defined( NO_STEAM ) 
	char szWorkshopPath[MAX_PATH];
	V_snprintf( szWorkshopPath, sizeof(szWorkshopPath), "%s%c", WORKSHOP_PATH, CORRECT_PATH_SEPARATOR );
	int nDirectoryLength = V_strlen( szWorkshopPath );
#endif // !NO_STEAM

	// Remove any non-existent directories from the KeyValues
	CUtlVector<KeyValues*> vecDoomedSubkeys;	

	KeyValues* pIter = pAddonList->GetFirstSubKey();
	while( pIter )
	{
		if ( !vecAddonDirs.IsValidIndex( vecAddonDirs.Find( CUtlString( pIter->GetName() ) ) ) && 
			!vecAddonVPKs.IsValidIndex( vecAddonVPKs.Find( CUtlString( pIter->GetName() ) ) ) )
		{			
#if !defined( NO_STEAM ) 
			// Fix up our slashes
			char szAddonName[MAX_PATH];
			V_strncpy( szAddonName, pIter->GetName(), sizeof(szAddonName) );
			V_FixSlashes( szAddonName );
			
			// Determine what to do with a Workshop file at this point (depending on the state of our data)
			if ( V_strnicmp( szAddonName, szWorkshopPath, nDirectoryLength ) == 0 )
			{
				// If we have meta data, we can assess the state of the file
				if ( bWorkshopFileReady )
				{
					PublishedFileId_t nFileID;
					const char *lpszIDStart = szAddonName + nDirectoryLength;
					sscanf( lpszIDStart, "%llu.vpk", &nFileID );
					const PublishedFileInfo_t *pFileInfo = workshop->GetPublishedFileInfoByID( nFileID );
					if ( pFileInfo == NULL )
					{
						// We have no record, nuke it
						vecDoomedSubkeys.AddToTail( pIter );
					}
				}
				else if ( sv.IsDedicated() )
				{
					// Dedicated servers can't query the workshop, just nuke it
					vecDoomedSubkeys.AddToTail( pIter );
				}
			}
			else
#endif // !NO_STEAM
			{
				vecDoomedSubkeys.AddToTail( pIter );
			}
		}

		pIter = pIter->GetNextKey();
	} 

	// Now actually delete the missing directories
	FOR_EACH_VEC( vecDoomedSubkeys, j )
	{
		pAddonList->RemoveSubKey( vecDoomedSubkeys[j] );
		vecDoomedSubkeys[j]->deleteThis();
	}

	// Persist and dispose
	char addoninfoFilename[MAX_PATH];

	V_snprintf( addoninfoFilename, sizeof( addoninfoFilename), "%s%s", pModPath, ADDONLIST_FILENAME );

	if ( pAddonList->GetFirstSubKey() )
	{
		pAddonList->SaveToFile( pFileSystem, addoninfoFilename );	
	}
	else
	{
		if ( pFileSystem->FileExists( addoninfoFilename ) )
		{
			pFileSystem->RemoveFile( addoninfoFilename );
		}
	}

	pAddonList->deleteThis();
}

// Helper function to copy any addons downloaded but not in the "addons" folder
static void FileSystem_CopyStagedAddons( const char *pModPath )
{
	if ( !g_pFileSystem )
		return;

	// Copy over any addons that were staged by the addon installer
	CopyStagedAddons( g_pFileSystem, pModPath );

	// Reconcile the addons file and add any newly added ones to the list
	ReconcileAddonListFile( g_pFileSystem, pModPath );

	// Clean up old Workshop files we're no longer subscribed to
	RemoveOldWorkshopFiles( g_pFileSystem, pModPath );
}

//-----------------------------------------------------------------------------
// Purpose: A simple meta data object that can be used to know if the addon is a
//			pure content addon or one that contains a campaign (uses the missioninfo.txt)
//			If we want to add further addon filtering we can extend this object.
//-----------------------------------------------------------------------------
#define ADDON_CONTENT_OTHER		0
#define ADDON_CONTENT_CAMPAIGN	0x01
#define ADDON_CONTENT_MODE		0x02

struct SAddOnMetaData
{
	SAddOnMetaData( const char *pszName, const char *pszContentName = NULL, const uint iContentType = ADDON_CONTENT_OTHER ) : m_iContentType(iContentType)
	{
		m_AddOnName[0] = NULL;
		m_ContentName[0] = NULL;

		if ( pszName )
		{
			V_strncpy( m_AddOnName, pszName, ARRAYSIZE(m_AddOnName) );
		}

		if ( pszContentName )
		{
			V_strncpy( m_ContentName, pszContentName, ARRAYSIZE(m_ContentName) );
		}

		m_iContentType = iContentType;
	}

	SAddOnMetaData& operator=(const SAddOnMetaData &rhs)	
	{
		V_strncpy( m_AddOnName, rhs.m_AddOnName, ARRAYSIZE(m_AddOnName) );
		V_strncpy( m_ContentName, rhs.m_ContentName, ARRAYSIZE(m_ContentName) );
		m_iContentType = rhs.m_iContentType;
		return *this;
	}

	SAddOnMetaData( const SAddOnMetaData &rhs )
	{
		*this = rhs;
	}

	bool operator==(const SAddOnMetaData &rhs ) const
	{
		// Only compare content type and content name if rhs has those set.
		return	( rhs.m_iContentType != ADDON_CONTENT_OTHER ? m_iContentType == rhs.m_iContentType : true ) &&
				( rhs.m_ContentName[0] ? !V_strncmp( m_ContentName, rhs.m_ContentName, ARRAYSIZE(m_ContentName) ) : true ) &&
				( !V_strncmp( m_AddOnName, rhs.m_AddOnName, ARRAYSIZE(m_AddOnName) ) );
	}

	// Data members

	char	m_AddOnName[128];
	char	m_ContentName[128];
	uint	m_iContentType;
};

// The vector of the available (active, not "de-selected") mission, mode, and content addons
static CUtlVector< SAddOnMetaData >  s_vecAddonMetadata;

//-----------------------------------------------------------------------------
// Purpose: Add all addon vpks and search paths to the filesystem
//-----------------------------------------------------------------------------
static void FileSystem_MountAllAddonSearchPaths( const char *pModPath )
{
	KeyValues *pAddonList;
	if ( !LoadAddonListFile( pModPath, pAddonList ) )
		return;

	// Add all active addons
	for ( KeyValues *pCur = pAddonList->GetFirstValue(); pCur; pCur = pCur->GetNextValue() )
	{
		// If addon is not activated, skip it
		if ( !pCur->GetInt() )
			continue;

		const char *pszAddonName = pCur->GetName();
		char addOnPath[MAX_PATH];

		V_snprintf( addOnPath, sizeof( addOnPath ), "%s%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, pszAddonName );

		if ( V_stristr( pszAddonName, ".vpk" ) )
		{
			g_pFileSystem->AddVPKFile( addOnPath, PATH_ADD_TO_TAIL );
		}
		else
		{
			g_pFileSystem->AddSearchPath( addOnPath, "GAME", PATH_ADD_TO_HEAD );
		}
	}

	pAddonList->deleteThis();
}

//-----------------------------------------------------------------------------
// Purpose: Remove all addon vpks and search paths
//-----------------------------------------------------------------------------
static void FileSystem_RemoveAllAddonSearchPaths( const char *pModPath )
{
	char gameSearchPath[10*MAX_PATH];
	char addonSearchString[MAX_PATH];
	CUtlStringList gameSearchPathList;

	// Construct the search string for determining whether the search path component is an add-on
	V_snprintf( addonSearchString, sizeof( addonSearchString ), "%s%s", pModPath, ADDONS_DIRNAME );

	g_pFileSystem->GetSearchPath( "GAME", false, gameSearchPath, sizeof( gameSearchPath ) );
	V_SplitString(gameSearchPath, ";", gameSearchPathList );

	FOR_EACH_VEC( gameSearchPathList, i )
	{
		if ( V_stristr( gameSearchPathList[i], addonSearchString ) )
		{
			g_pFileSystem->RemoveSearchPath( gameSearchPathList[i], "GAME" );
		}
	}

	CUtlVector< CUtlString > loadedVPKs;
	g_pFileSystem->GetVPKFileNames( loadedVPKs );

	FOR_EACH_VEC( loadedVPKs, i )
	{
		if ( V_stristr( loadedVPKs[i], addonSearchString ) )
		{
			g_pFileSystem->RemoveVPKFile( loadedVPKs[i] );
		}
	}
}

//-----------------------------------------------------------------------------
static void CollectAddonsOfType( const char *pSearchPattern, const uint eType )
{
	// Now we're going to gather addons of the particular type
	char szVPKCachePath[MAX_PATH];
	Q_snprintf( szVPKCachePath, sizeof( szVPKCachePath ), pSearchPattern );
	Q_FixSlashes( szVPKCachePath );

	CUtlVector< CUtlString >  vpkMapFiles;
	g_pFileSystem->FindFileAbsoluteList( vpkMapFiles, szVPKCachePath, "GAME" );

	FOR_EACH_VEC_BACK( vpkMapFiles, hh )
	{
		// Only want to track the addon files and not the base game ones
		if ( V_stristr( vpkMapFiles[hh], "addons" ) )
		{	
			// We want the file path to end with .vpk so we'll strip the last dir and trailing slash
			char szAddonPath[MAX_PATH];
			V_strncpy( szAddonPath, vpkMapFiles[hh], ARRAYSIZE(szAddonPath) );
			V_StripLastDir( szAddonPath, ARRAYSIZE(szAddonPath) ); // rip off the file extension
			V_StripLastDir( szAddonPath, ARRAYSIZE(szAddonPath) ); // rip off the directory
			V_StripTrailingSlash( szAddonPath );

			char szContentName[MAX_PATH];
			V_FileBase( vpkMapFiles[hh], szContentName, sizeof(szContentName) );

			SAddOnMetaData addonData( szAddonPath, szContentName, eType );
			int elemIdx = s_vecAddonMetadata.Find(addonData);
			if ( elemIdx == s_vecAddonMetadata.InvalidIndex() )
			{
				s_vecAddonMetadata.AddToTail( addonData );
			}
		}
	}
}

struct ResourceLocker 
{
	ResourceLocker()
	{
		g_pFileSystem->AsyncFinishAll();
		g_pFileSystem->AsyncSuspend();

		// Need to temporarily disable queued material system, then lock it
		m_QMS = Host_AllowQueuedMaterialSystem( false );
		m_MatLock = g_pMaterialSystem->Lock();
	}

	~ResourceLocker()
	{
		// Restore QMS
		materials->Unlock( m_MatLock );
		Host_AllowQueuedMaterialSystem( m_QMS );

		g_pFileSystem->AsyncResume();
	}

	bool			m_QMS;
	MaterialLock_t	m_MatLock;
};

// Based on the game type and mode, we need to change the ordering of the addon VPK files.
// In general, custom content comes first, then base game content, then custom campaigns.
// If we're playing a custom campaign, that gets moved before the base content and after the custom content.
// If this is a vanilla server, then all custom content is removed. Custom campaigns are still valid.
void FileSystem_ManageAddonsForActiveSession( bool bIsVanilla, const char *pMissionName, const char *pGameMode )
{
	if ( IsX360() || !g_pFileSystem )
		return;

	// If we don't have any active addons, then we can exit out now
	if ( s_vecAddonMetadata.Count() == 0 )
		return;

	// Arrange the addons into the correct search path order:
	// [ Custom content ]
	// [ Active custom mode ]
	// [ Active custom mission ]
	// [ Base Content ]
	// [ Inactive mission(s) ]
	// [ Inactive mode(s) ]

	// Excptions:
	// - On vanilla servers, custom content is removed.
	// - On clients, the inactive missions and modes are removed. (On dedicated servers, inactive missions and modes 
	// need to stay mounted for advertising purposes - tests show it may be reasonable to keep inactive content active on 
	// clients as well, but that would be a significant change from shipped behavior and currently the only advantage 
	// that offers is allowing a server operator to do a manual changelevel to a custom mission.)

	// TODO: Compare vpk order before/after to determine if anything actually changed. May save a few seconds of load time.
	bool bVpkLoadOrderChanged = true;

	ResourceLocker crashPreventer;
	CUtlSymbolTable activeAddons;

	bool bActiveGame = pGameMode || pMissionName;

	bool bKeepActiveMissionAddon = pMissionName != NULL;
	bool bKeepActiveModeAddon = pGameMode != NULL;

	if ( bIsVanilla )
	{
		// Check if the campaign or mode are trying to override the built-in ones. That's not allowed on vanilla servers.
		if ( char const *szMissionIdx = StringAfterPrefix( pMissionName, L4D2_OFFICIAL_MISSION_SUBSTR ) )
		{
			const int idx = atoi( szMissionIdx );
			if ( idx >= L4D2_FIRST_OFFICIAL_MISSION_IDX && idx <= L4D2_LAST_OFFICIAL_MISSION_IDX )
			{
				bKeepActiveMissionAddon = false;
			}
		}

		KeyValues *pGameSettings = g_pMatchFramework->GetMatchNetworkMsgController()->GetActiveServerGameDetails( NULL );
		KeyValues::AutoDelete autodelete_pGameSettings( pGameSettings );
		if ( pGameSettings )
		{
			bool bAddon = pGameSettings->GetBool( "Game/ModeInfo/addon", false );
			if ( !bAddon )
			{
				bKeepActiveModeAddon = false;
			}
		}
	}

	if ( bActiveGame && ( bKeepActiveMissionAddon || bKeepActiveModeAddon ) )
	{
		// Find the vpk(s) that contain the active mission and mode and record their names
		FOR_EACH_VEC( s_vecAddonMetadata, metaIdx )
		{
			SAddOnMetaData &metaData = s_vecAddonMetadata[metaIdx];

			if ( bKeepActiveMissionAddon && metaData.m_iContentType == ADDON_CONTENT_CAMPAIGN )
			{
				if ( !V_stricmp( pMissionName, metaData.m_ContentName ) )
				{
					activeAddons.AddString( metaData.m_AddOnName );
				}
			}
			else if ( bKeepActiveModeAddon && metaData.m_iContentType == ADDON_CONTENT_MODE )
			{
				if ( !V_stricmp( pGameMode, metaData.m_ContentName ) )
				{
					activeAddons.AddString( metaData.m_AddOnName );
				}
			}
		}
	}

	// addon metadata is stored in the following order: campaigns, modes, content.
	FOR_EACH_VEC( s_vecAddonMetadata, metaIdx )
	{
		SAddOnMetaData &metaData = s_vecAddonMetadata[metaIdx];

		// Handle custom content
		if ( metaData.m_iContentType == ADDON_CONTENT_OTHER )
		{
			// Undone: Some users have developed content-only vpk's that are meant to run on dedicated servers, so allow them.
			if ( /*sv.IsDedicated() ||*/ bIsVanilla )
			{
				// No custom content on dedicated or vanilla servers
				g_pFileSystem->RemoveVPKFile( metaData.m_AddOnName );
			}
			else
			{
				g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_HEAD );
			}
		}
		else
		{
			if ( bActiveGame ) // We're loading into a game...
			{
				if ( activeAddons.Find( metaData.m_AddOnName ).IsValid() )
				{
					// This vpk contains the custom mode or mission that we're playing, so move it to the head
					g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_HEAD );
				}
				else
				{
					if ( sv.IsDedicated() )
					{
						// On dedicated servers we just move inactive missions and modes to the end of the search path.
						g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_TAIL );
					}
					else
					{
						// On clients, remove inactive missions and modes entirely
						g_pFileSystem->RemoveVPKFile( metaData.m_AddOnName );
					}
				}
			}
			else // We're loading the main menu
			{
				if ( metaData.m_iContentType == ADDON_CONTENT_CAMPAIGN )
				{
					// Undone: Move all custom campaigns to the end
					// Some campaign vpk's also contain custom menu layouts to expose new options.
					g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_HEAD );
				}
				else if ( metaData.m_iContentType == ADDON_CONTENT_MODE )
				{
					// Move modes ahead of base when game isn't active. Some mode packs include
					// custom menu skins to access the modes is various ways. This allows those
					// custom skins to appear correctly. 
					g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_HEAD );
				}
			}
		}
	}

	if ( bVpkLoadOrderChanged )
	{
		// none of the below is needed on dedicated servers
#if !defined( SWDS )
		if ( host_initialized )
		{
			GetBaseLocalClient().ClearSounds();
		}

		wavedatacache->Flush();
		S_ReloadAudioCaches();

		// Depending on the game mode we need to reload the rosetta
		extern IVEngineClient *engineClient;
		if ( engineClient )
		{
			engineClient->ClientCmd_Unrestricted( "cl_engine_reload_rosetta" );
			engineClient->ClientCmd_Unrestricted( "hud_reloadscheme" );		
		}

		// Let the clients reload their particle definitions
		extern IBaseClientDLL *g_ClientDLL;
		if ( g_ClientDLL )
		{
			g_ClientDLL->ReloadClientParticleDefinitions();
		}
#endif

		// Reload the materials and models..
		g_pMaterialSystem->UncacheAllMaterials();
		modelloader->Studio_ReloadModels( IModelLoader::RELOAD_EVERYTHING );
	}
}

//-----------------------------------------------------------------------------
// Purpose: Unloads all addons, copies over any addons that have been downloaded
//			but aren't yet in the addons directory, then mounts all addons
//			in the correct order based on their contents
//-----------------------------------------------------------------------------
static void FileSystem_UpdateAddonSearchPaths( void )
{
	if ( !g_pFileSystem )
		return;

	s_vecAddonMetadata.Purge();

	// Get the path to the mod dir
	char modPath[MAX_PATH];
	g_pFileSystem->GetSearchPath( "MOD", false, modPath, sizeof( modPath ) );

	// It's possible that we have multiple MOD directories if there is DLC installed. If that's the case get the last one
	// in the semi-colon delimited list
	char *pSemi = V_strrchr( modPath, ';');
	if ( pSemi )
	{
		V_strncpy( modPath, ++pSemi, MAX_PATH );
	}

	FileSystem_RemoveAllAddonSearchPaths( modPath );
	FileSystem_CopyStagedAddons( modPath );
	FileSystem_MountAllAddonSearchPaths( modPath );

	// Collect all addons which contain missions and modes
	CollectAddonsOfType( "missions/*.txt", ADDON_CONTENT_CAMPAIGN );
	CollectAddonsOfType( "modes/*.txt", ADDON_CONTENT_MODE );

	CUtlVector<CUtlString> loadedVPKs;
	g_pFileSystem->GetVPKFileNames( loadedVPKs );

	// Construct the search string for determining whether the search path component is an add-on
	char addonSearchString[MAX_PATH];
	V_snprintf( addonSearchString, sizeof( addonSearchString ), "%s%s", modPath, ADDONS_DIRNAME );

	// Collect remaining content-only addons
	FOR_EACH_VEC_BACK( loadedVPKs, i )
	{
		const char *pszAddonFullPath = loadedVPKs[i];
		if ( V_stristr( pszAddonFullPath, addonSearchString ) )
		{
			SAddOnMetaData addonData( pszAddonFullPath );
			if ( s_vecAddonMetadata.Find( addonData ) == s_vecAddonMetadata.InvalidIndex() )
			{
				s_vecAddonMetadata.AddToTail( addonData );
			}
		}
	}

	FileSystem_ManageAddonsForActiveSession( false, NULL, NULL );
}

// Need to prevent players from running this command while connected to a game. They could cheat and change the order of the addons
// which can allow hacked content to be accessed.
CON_COMMAND_F( update_addon_paths, "Reloads the search paths for game addons.", 0 )
{
#ifndef DEDICATED
	if ( GetBaseLocalClient().IsConnected() )
		return;
#endif
	FileSystem_UpdateAddonSearchPaths();
}

CON_COMMAND_F( unload_all_addons, "Unloads all addons and addon search paths.", 0 )
{
#ifndef DEDICATED
	if ( GetBaseLocalClient().IsConnected() )
		return;
#endif

	// Get the path to the mod dir
	char modPath[MAX_PATH];
	g_pFileSystem->GetSearchPath( "MOD", false, modPath, sizeof( modPath ) );

	// It's possible that we have multiple MOD directories if there is DLC installed. If that's the case get the last one
	// in the semi-colon delimited list
	char *pSemi = V_strrchr( modPath, ';');
	if ( pSemi )
	{
		V_strncpy( modPath, ++pSemi, MAX_PATH );
	}

	FileSystem_RemoveAllAddonSearchPaths( modPath );
}

//-----------------------------------------------------------------------------
// Purpose: Displays the name of all loaded addons and the order they were loaded.
//-----------------------------------------------------------------------------
CON_COMMAND_F( show_addon_load_order, "Display's the load order for custom addon files.", FCVAR_RELEASE )
{
	CUtlVector<CUtlString> loadedVPKs;
	g_pFileSystem->GetVPKFileNames( loadedVPKs );

	if ( !loadedVPKs.Count() )
	{
		Msg( "No custom addon files are loaded!\n" );
	}

	FOR_EACH_VEC( loadedVPKs, hh )
	{
		Msg( "%s\n", loadedVPKs[hh].String() );
	}
}

//-----------------------------------------------------------------------------
// Purpose: Displays a list of missions, modes, and content and the addon in which each is contained.
//-----------------------------------------------------------------------------
CON_COMMAND_F( show_addon_metadata, "Display's the collected metadata for custom addon files.", FCVAR_RELEASE )
{
	if ( !s_vecAddonMetadata.Count() )
	{
		Msg( "No custom addon files are loaded!\n" );
	}

	FOR_EACH_VEC( s_vecAddonMetadata, i )
	{
		SAddOnMetaData &metadata = s_vecAddonMetadata[i];
		switch( metadata.m_iContentType )
		{
		case ADDON_CONTENT_OTHER:	
			Msg( "CONTENT: (%s)\n", metadata.m_AddOnName );	
			break;
		case ADDON_CONTENT_CAMPAIGN:	
			Msg( "MISSION: %s \t(%s)\n", metadata.m_ContentName, metadata.m_AddOnName ); 
			break;
		case ADDON_CONTENT_MODE:	
			Msg( "MODE: %s \t(%s)\n", metadata.m_ContentName, metadata.m_AddOnName ); 
			break;
		default: 
			break;
		}
	}
}
