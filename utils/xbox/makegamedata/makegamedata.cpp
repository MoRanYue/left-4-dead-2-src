//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: Generates a file list based on command line wildcard spec and drives
// conversion routines based on file extension.  The conversion routines should be
// !!!elsewhere!!! in libraries that the game also uses at runtime to convert data.
// This tool as spec'd should just be file iteration.
//
//=====================================================================================//

#include "MakeGameData.h"

//-----------------------------------------------------------------------------
// The application object
//-----------------------------------------------------------------------------
class MakeGameDataApp : public CDefaultAppSystemGroup< CSteamAppSystemGroup >
{
public:
	// Methods of IApplication
	virtual bool Create();
	virtual void Destroy();
	virtual bool PreInit( );
	virtual int Main();
	virtual void PostShutdown();
};

DEFINE_CONSOLE_STEAM_APPLICATION_OBJECT( MakeGameDataApp );

char			g_szSourcePath[MAX_PATH];
char			g_targetPath[MAX_PATH];
char			g_zipPath[MAX_PATH];
bool			g_bForce;
bool			g_bTest;
bool			g_bMakeZip;
CXZipTool		g_MasterXZip;
DiskWriteMode_t	g_WriteModeForConversions;
char			g_szGamePath[MAX_PATH];
char			g_szModPath[MAX_PATH];
bool			g_bModPathIsValid;
bool			g_bQuiet;
bool			g_bMakeScenes;
bool			g_bMakeScenesPC;
bool			g_bMakeAudioCachePC;
bool			g_bUpdateAudioCachePC;
bool			g_bIsPlatformZip;
bool			g_bUseMapList;
char			g_szFileScript[MAX_PATH];
bool			g_bCompatibleZipFormat;
bool			g_bTexturesOnly;
bool			g_bNoTextures;
bool			g_bDvdDevMode;
char			g_szLogName[MAX_PATH];
bool			g_bIsUpdateZip;

IPhysicsCollision	*g_pPhysicsCollision;
CSysModule			*g_pPhysicsModule;

CUtlVector< CUtlString > g_ValidMapList;
CUtlVector< errorList_t > g_errorList;
CUtlVector< CUtlString> g_GameNames;

CUtlSymbolTable g_ExcludeFileTable( 0, 100, true );

// contains all known languages and their inclusion
#define ENABLE_LANGUAGE true
struct language_t
{
	const char *pSuffix;
	bool		bEnable;
};

// purposely using '.' otherwise getting false positives for filenames like _frenchfries
// 99% of out localized files are _<language>.extension
language_t g_Languages[] = 
{
	// suffix			enable
	{"_danish",			false},
	{"_dutch",			false},				
	{"_english",		ENABLE_LANGUAGE},
	{"_finnish",		false},
	{"_french",			ENABLE_LANGUAGE},
	{"_german",			ENABLE_LANGUAGE},
	{"_italian",		ENABLE_LANGUAGE},
	{"_japanese",		ENABLE_LANGUAGE},
	{"_korean",			ENABLE_LANGUAGE},
	{"_koreana",		false},
	{"_norwegian",		false},
	{"_polish",			ENABLE_LANGUAGE},
	{"_portuguese",		ENABLE_LANGUAGE},
	{"_russian",		ENABLE_LANGUAGE},
	{"_russian_buka",	false},
	{"_schinese",		ENABLE_LANGUAGE},
	{"_spanish",		ENABLE_LANGUAGE},
	{"_swedish",		false},
	{"_tchinese",		ENABLE_LANGUAGE},
	{"_thai",			false},
};

// Master list of files that can go into the zip
static char *s_AllowedExtensionsInZip[] = 
{
	// Explicitly lacking from this list, thus excluded from the zip
	// .ain - AINs are external to the zip
	// .bsp - BSPs are external to the zip
	// .mp3 - MP3s aren't supported

	// Extensions with conversions
	// Purposely using .360 encoding to ensure pc versions don't leak in
	".360.ani",
	".360.dat",
	".360.image",
	".360.lmp",
	".360.lst",
	".360.mdl",
	".360.nav",
	".360.pcf",
	".360.phy",
#if defined( SUPPORT_PHZ )
	".360.phz",
#endif
	".360.raw",	
	".360.vcs",
	".360.vtf",
	".dx90.360.vtx",
	".360.vvd",
	".360.wav",

	// Extensions without conversions (taken as is)
	".bns",
	".cfg",
	".ctx",
	".ekv",
	".inf",
	".lst",
	".nut",
	".rc",
	".res",
	".scr",
	".txt",
	".vbf",
	".vfe",
	".vmt",
	".vtest",
	".vscr",
};

//-----------------------------------------------------------------------------
// Purpose: Get list of files from current path that match pattern
//-----------------------------------------------------------------------------
int GetFileList( const char* pDirPath, const char* pPattern, CUtlVector< fileList_t > &fileList )
{
	char	sourcePath[MAX_PATH];
	char	fullPath[MAX_PATH];
	bool	bFindDirs;

	fileList.Purge();

	strcpy( sourcePath, pDirPath );
	int len = (int)strlen( sourcePath );
	if ( !len )
	{
		strcpy( sourcePath, ".\\" );
	}
	else if ( sourcePath[len-1] != '\\' )
	{
		sourcePath[len]   = '\\';
		sourcePath[len+1] = '\0';
	}

	strcpy( fullPath, sourcePath );
	if ( pPattern[0] == '\\' && pPattern[1] == '\0' )
	{
		// find directories only
		bFindDirs = true;
		strcat( fullPath, "*" );
	}
	else
	{
		// find files, use provided pattern
		bFindDirs = false;
		strcat( fullPath, pPattern );
	}

	struct _finddata_t findData;
	intptr_t h = _findfirst( fullPath, &findData );
	if ( h == -1 )
	{
		return 0;
	}

	do
	{
		// dos attribute complexities i.e. _A_NORMAL is 0
		if ( bFindDirs )
		{
			// skip non dirs
			if ( !( findData.attrib & _A_SUBDIR ) )
				continue;
		}
		else
		{
			// skip dirs
			if ( findData.attrib & _A_SUBDIR )
				continue;
		}

		if ( !stricmp( findData.name, "." ) )
			continue;

		if ( !stricmp( findData.name, ".." ) )
			continue;

		char fileName[MAX_PATH];
		strcpy( fileName, sourcePath );
		strcat( fileName, findData.name );

		int j = fileList.AddToTail();
		fileList[j].fileName.Set( fileName );
		fileList[j].timeWrite = findData.time_write;
	}
	while ( !_findnext( h, &findData ) );

	_findclose( h );

	return fileList.Count();
}

//-----------------------------------------------------------------------------
// Purpose: Recursively determine directory tree
//-----------------------------------------------------------------------------
void RecurseFileTree_r( const char* pDirPath, int depth, CUtlVector< CUtlString > &dirList )
{
	// recurse from source directory, get directories only
	CUtlVector< fileList_t > fileList;
	int dirCount = GetFileList( pDirPath, "\\", fileList );
	if ( !dirCount )
	{
		// add directory name to search tree
		int j = dirList.AddToTail();
		dirList[j].Set( pDirPath );
		return;
	}

	for ( int i=0; i<dirCount; i++ )
	{
		// form new path name, recurse into
		RecurseFileTree_r( fileList[i].fileName.String(), depth+1, dirList );
	}

	int j = dirList.AddToTail();
	dirList[j].Set( pDirPath );
}

//-----------------------------------------------------------------------------
// Purpose: Generate a list of file matching mask
//-----------------------------------------------------------------------------
int FindFiles( const char* pFileMask, bool bRecurse, CUtlVector<fileList_t> &fileList )
{
	char	dirPath[MAX_PATH];
	char	pattern[MAX_PATH];
	char	extension[MAX_PATH];

	// get path only
	strcpy( dirPath, pFileMask );
	V_StripFilename( dirPath );

	// get pattern only
	V_FileBase( pFileMask, pattern, sizeof( pattern ) );
	V_ExtractFileExtension( pFileMask, extension, sizeof( extension ) );
	if ( extension[0] )
	{
		strcat( pattern, "." );
		strcat( pattern, extension );
	}

	CUtlVector< fileList_t > tempList;

	if ( !bRecurse )
	{
		GetFileList( dirPath, pattern, tempList );

		int start = fileList.AddMultipleToTail( tempList.Count() );
		for ( int j=0; j<tempList.Count(); j++ )
		{
			fileList[start+j] = tempList[j];
		}
	}
	else
	{
		// recurse and get the tree
		CUtlVector< CUtlString > dirList;
		RecurseFileTree_r( dirPath, 0, dirList );
		for ( int i=0; i<dirList.Count(); i++ )
		{
			// iterate each directory found
			tempList.Purge();
			tempList.EnsureCapacity( dirList.Count() );

			GetFileList( dirList[i].String(), pattern, tempList );

			int start = fileList.AddMultipleToTail( tempList.Count() );
			for ( int j=0; j<tempList.Count(); j++ )
			{
				fileList[start+j] = tempList[j];
			}
		}	
	}

	return fileList.Count();
}

//-----------------------------------------------------------------------------
// Purpose: Restrict file processing to optional script.
// Optional script has quoted paths, can contain wildcards, will recurse.
//-----------------------------------------------------------------------------
int FindFilesFromScript( const char *pFileScript, CUtlVector<fileList_t> &fileList )
{
	CUtlSymbolTable	symbolTable( 0, 32, true );

	characterset_t breakSet;
	CharacterSetBuild( &breakSet, "" );

	char szToken[MAX_PATH];
	CUtlBuffer buffer;
	if ( ReadFileToBuffer( pFileScript, buffer, true, true ) )
	{
		for ( ;; )
		{
			int nTokenSize = buffer.ParseToken( &breakSet, szToken, sizeof( szToken ) );
			if ( nTokenSize <= 0 )
			{
				break;
			}

			V_FixSlashes( szToken );
			UtlSymId_t symbol = symbolTable.Find( szToken );
			if ( symbol == UTL_INVAL_SYMBOL )
			{
				symbolTable.AddString( szToken );
			}
		}

		for ( int i = 0; i < symbolTable.GetNumStrings(); i++ )
		{
			FindFiles( symbolTable.String( i ), g_bDvdDevMode == false, fileList );
		}
	}

	return fileList.Count();
}

//-----------------------------------------------------------------------------
// Determine game path
//-----------------------------------------------------------------------------
void GetGamePath()
{
	GetCurrentDirectory( sizeof( g_szGamePath ), g_szGamePath );

	char szFullPath[MAX_PATH];
	if ( _fullpath( szFullPath, g_szGamePath, sizeof( szFullPath ) ) )
	{
		strcpy( g_szGamePath, szFullPath );
	}
	V_AppendSlash( g_szGamePath, sizeof( g_szGamePath ) );

	char *pGameDir = V_stristr( g_szGamePath, "game\\" );
	if ( !pGameDir )
	{
		Warning( "ERROR: Failed to determine game directory from current path. Expecting 'game' in current path." );
		exit( 1 );
	}

	// kill any trailing dirs
	pGameDir[4] = '\0';
}

//-----------------------------------------------------------------------------
// Determine mod path
//-----------------------------------------------------------------------------
bool GetModPath()
{
	char	szDirectory[MAX_PATH];
	char	szLastDirectory[MAX_PATH];

	// non destructively determine the mod directory
	bool bFound = false;
	szLastDirectory[0] = '\0';
	GetCurrentDirectory( sizeof( szDirectory ), szDirectory );
	while ( 1 )
	{
		V_ComposeFileName( szDirectory, "gameinfo.txt", g_szModPath, sizeof( g_szModPath ) );
		struct _stat statBuf;
		if ( _stat( g_szModPath, &statBuf ) != -1 )
		{
			bFound = true;
			V_strncpy( g_szModPath, szDirectory, sizeof( g_szModPath ) );
			break;
		}

		// previous dir
		V_ComposeFileName( szDirectory, "..", g_szModPath, sizeof( g_szModPath ) );

		char fullPath[MAX_PATH];
		if ( _fullpath( fullPath, g_szModPath, sizeof( fullPath ) ) )
		{
			strcpy( szDirectory, fullPath );
		}

		if ( !V_stricmp( szDirectory, szLastDirectory ) )
		{
			// can back up no further
			break;
		}
		strcpy( szLastDirectory, szDirectory );
	}

	if ( !bFound )
	{
		// use current directory instead
		GetCurrentDirectory( sizeof( g_szModPath ), g_szModPath );
	}

	return bFound;
}

//-----------------------------------------------------------------------------
// Setup File system and search paths
//-----------------------------------------------------------------------------
bool SetupFileSystem()
{
	// determine /game and current mod paths
	GetGamePath();
	g_bModPathIsValid = GetModPath();

	if ( g_bModPathIsValid )
	{
		CFSSteamSetupInfo steamInfo;
		steamInfo.m_pDirectoryName = g_szModPath;
		steamInfo.m_bOnlyUseDirectoryName = true;
		steamInfo.m_bToolsMode = true;
		steamInfo.m_bSetSteamDLLPath = true;
		steamInfo.m_bSteam = false;
		if ( FileSystem_SetupSteamEnvironment( steamInfo ) != FS_OK )
			return false;

		CFSMountContentInfo fsInfo;
		fsInfo.m_pFileSystem = g_pFullFileSystem;
		fsInfo.m_bToolsMode = true;
		fsInfo.m_pDirectoryName = steamInfo.m_GameInfoPath;
		if ( FileSystem_MountContent( fsInfo ) != FS_OK )
			return false;

		// Finally, load the search paths for the "GAME" path.
		CFSSearchPathsInit searchPathsInit;
		searchPathsInit.m_pDirectoryName = steamInfo.m_GameInfoPath;
		searchPathsInit.m_pFileSystem = fsInfo.m_pFileSystem;
		if ( FileSystem_LoadSearchPaths( searchPathsInit ) != FS_OK )
			return false;

		char platform[MAX_PATH];
		Q_strncpy( platform, steamInfo.m_GameInfoPath, MAX_PATH );
		Q_StripTrailingSlash( platform );
		Q_strncat( platform, "/../platform", MAX_PATH, MAX_PATH );
		fsInfo.m_pFileSystem->AddSearchPath( platform, "PLATFORM" );

		// peel search paths to determine list of known games
		char searchPaths[32*MAX_PATH];
		fsInfo.m_pFileSystem->GetSearchPath( "GAME", false, searchPaths, sizeof( searchPaths ) );
		for ( char *pPath = strtok( searchPaths, ";" ); pPath; pPath = strtok( NULL, ";" ) )
		{
			char szBaseName[MAX_PATH];
			int len = strlen( pPath );
			if ( len >= 1 && pPath[len-1] == CORRECT_PATH_SEPARATOR )
			{
				pPath[len-1] = '\0';
			}
			V_FileBase( pPath, szBaseName, sizeof( szBaseName ) );
			g_GameNames.AddToTail( szBaseName );
		}
	}

	// always add non-game platform
	g_GameNames.AddToTail( "platform" );

	Msg( "Game Names:\n" );
	for ( int i = 0; i < g_GameNames.Count(); i++ )
	{
		Msg( "Game: %s\n",  g_GameNames[i].String() );
	}

	return true;
}

//-----------------------------------------------------------------------------
// Existence check
//-----------------------------------------------------------------------------
bool DoesFileExist( const char *pFilename )
{
	int handle = _open( pFilename, _O_RDONLY|_O_BINARY );
	if ( handle == -1 )
	{
		return false;
	}

	close( handle );
	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Helper utility, read file into buffer
//-----------------------------------------------------------------------------
bool ReadFileToBuffer( const char *pSourceName, CUtlBuffer &buffer, bool bText, bool bNoOpenFailureWarning )
{
	bool bSuccess = true;

	int handle = _open( pSourceName, _O_RDONLY|_O_BINARY );
	if ( handle == -1 )
	{
		if ( !bNoOpenFailureWarning )
		{
			Warning( "ReadFileToBuffer(): Error opening %s: %s\n", pSourceName, strerror( errno ) );
		}
		return false;
	}

	_lseek( handle, 0, SEEK_END );
	int length = _tell( handle );
	_lseek( handle, 0, SEEK_SET );

	buffer.EnsureCapacity( length );
	buffer.SeekPut( CUtlBuffer::SEEK_CURRENT, length );

	int status = _read( handle, buffer.Base(), length );
	if ( status != length )
	{
		Warning( "ReadFileToBuffer(): read failure %d, errno=%d\n", status, errno );
		bSuccess = false;
	}

	if ( bText )
	{
		// force it into text mode
		buffer.SetBufferType( true, true );
	}
	else
	{
		buffer.SetBufferType( false, false );
	}

	close( handle );

	return bSuccess;
}

//-----------------------------------------------------------------------------
// Purpose: Helper utility, Write buffer to file
//-----------------------------------------------------------------------------
bool WriteBufferToFile( const char *pTargetName, CUtlBuffer &buffer, bool bWriteToZip, DiskWriteMode_t writeMode )
{
	char*	ptr;
	char	dirPath[MAX_PATH];

	if ( g_bTest )
	{
		// testing only, no output
		return true;
	}

	bool bSuccess = true;
	bool bZipSuccess = true;

	// create path
	// prime and skip to first seperator
	strcpy( dirPath, pTargetName );
	ptr = strchr( dirPath, '\\' );
	while ( ptr )
	{		
		ptr = strchr( ptr+1, '\\' );
		if ( ptr )
		{
			*ptr = '\0';
			mkdir( dirPath );
			*ptr = '\\';
		}
	}

	bool bDoWrite = false;
	if ( writeMode == WRITE_TO_DISK_ALWAYS )
	{
		bDoWrite = true;
	}
	else if ( writeMode == WRITE_TO_DISK_UPDATE )
	{
		if ( DoesFileExist( pTargetName ) )
		{
			bDoWrite = true;
		}
	}

	if ( bDoWrite )
	{
		int handle = _open( pTargetName, _O_RDWR|_O_BINARY|_O_CREAT|_O_TRUNC, 0666 );
		if ( handle == -1 )
		{
			Warning( "WriteBufferToFile(): Error opening %s: %s\n", pTargetName, strerror( errno ) );
			return false;
		}

		int status = _write( handle, buffer.Base(), buffer.TellMaxPut() );
		if ( status != buffer.TellMaxPut() )
		{
			Warning( "WriteBufferToFile(): write failure %d, errno=%d\n", status, errno );
			bSuccess = false;
		}

		close( handle );
	}

	if ( g_bMakeZip && !g_bTest && bWriteToZip )
	{
		if ( !g_MasterXZip.AddBuffer( pTargetName, buffer, true ) )
		{
			Warning( "WriteBufferToFile(): Error adding file %s\n", pTargetName );
			bZipSuccess = false;
		}
	}

	return bSuccess && bZipSuccess;
}

//-----------------------------------------------------------------------------
// Compress data
//-----------------------------------------------------------------------------
bool CompressCallback( CUtlBuffer &inputBuffer, CUtlBuffer &outputBuffer )
{
	if ( !inputBuffer.TellPut() )
	{
		// nothing to do
		return false;
	}

	unsigned int compressedSize;
	unsigned char *pCompressedOutput = LZMA_Compress( (unsigned char *)inputBuffer.Base() + inputBuffer.TellGet(), inputBuffer.TellPut() - inputBuffer.TellGet(), &compressedSize );
	if ( pCompressedOutput )
	{
		outputBuffer.EnsureCapacity( compressedSize );
		outputBuffer.Put( pCompressedOutput, compressedSize );
		free( pCompressedOutput );
		return true;
	}

	return false;
}

//-----------------------------------------------------------------------------
// Returns -1, 0, or 1.
//-----------------------------------------------------------------------------
int CompareFileTime( const char *pFilenameA, const char *pFilenameB )
{
	int timeA = FileTime( (char *)pFilenameA );
	int timeB = FileTime( (char *)pFilenameB );

	if ( timeA == -1)
	{
		// file a not exist
		timeA = 0;
	}
	if ( timeB == -1 )
	{
		// file b not exist
		timeB = 0;
	}

	if ( (unsigned int)timeA < (unsigned int)timeB )
	{
		return -1;
	}
	else if ( (unsigned int)timeA > (unsigned int)timeB )
	{
		return 1;
	}

	return 0;
}

//-----------------------------------------------------------------------------
// Make a temporary filename
//-----------------------------------------------------------------------------
char *MakeTemporaryFilename( char *pPath, int pathSize )
{
	char *pBuffer = _tempnam( g_szModPath, "mgd_" );
	if ( pBuffer[0] == '\\' )
	{
		pBuffer++;
	}
	if ( pBuffer[strlen( pBuffer )-1] == '.' )
	{
		pBuffer[strlen( pBuffer )-1] = '\0';
	}
	V_snprintf( pPath, pathSize, "%s.tmp", pBuffer );

	free( pBuffer );

	return pPath;
}

//-----------------------------------------------------------------------------
// Delete temporary files
//-----------------------------------------------------------------------------
void DeleteTemporaryFiles( const char *pFileMask )
{
	const char *pEnv = getenv( "temp" );
	if ( !pEnv )
	{
		pEnv = getenv( "tmp" );
	}

	if ( pEnv )
	{
		char tempPath[MAX_PATH];
		strcpy( tempPath, pEnv );
		V_AppendSlash( tempPath, sizeof( tempPath ) );
		strcat( tempPath, pFileMask );

		CUtlVector<fileList_t> fileList;
		FindFiles( tempPath, false, fileList );
		for ( int i=0; i<fileList.Count(); i++ )
		{
			_unlink( fileList[i].fileName.String() );
		}
	}
}

//-----------------------------------------------------------------------------
// Some converters need to run a final pass.
//-----------------------------------------------------------------------------
void DoPostProcessingFunctions( bool bWriteToZip )
{
	if ( g_bDvdDevMode )
	{
		return;
	}

	if ( !g_bTexturesOnly )
	{
		if ( g_bMakeScenes || g_bMakeScenesPC )
		{
			// scenes are converted and aggregated into one image
			CreateSceneImageFile( g_szModPath, bWriteToZip, g_bMakeScenesPC, g_bQuiet, g_WriteModeForConversions );
		}

		if ( g_bMakeAudioCachePC )
		{
			CreateAudioCacheFile( g_szModPath, g_bQuiet );
		}

		if ( g_bUpdateAudioCachePC )
		{
			UpdateAudioCacheFile( g_szModPath, g_bQuiet );
		}

		ProcessDXSupportConfig( bWriteToZip );
	}
	
	if ( g_bMakeZip )
	{
		WriteCompiledKVPool( bWriteToZip );
	}
}

//-----------------------------------------------------------------------------
// Startup any conversion modules.
//-----------------------------------------------------------------------------
bool InitConversionModules()
{
	return true;
}

//-----------------------------------------------------------------------------
// Shutdown and cleanup any conversion modules.
//-----------------------------------------------------------------------------
void ShutdownConversionModules()
{
}

//-----------------------------------------------------------------------------
// Purpose: Distribute to worker function
//-----------------------------------------------------------------------------
bool CreateTargetFile( const char *pSourceName, const char *pTargetName, fileType_e fileType, bool bWriteToZip )
{
	// resolve relative source to absolute path
	// same workers use subdir name to determine conversion parameters
	char fullSourcePath[MAX_PATH];
	if ( _fullpath( fullSourcePath, pSourceName, sizeof( fullSourcePath ) ) )
	{
		// all target conversion methods must get an absolute source path and a relative target (for zip)
		pSourceName = fullSourcePath;
	}

	// distribute to actual worker
	// workers can expect exact final decorated filenames
	bool bSuccess = false;
	switch ( fileType )
	{
		case FILETYPE_UNKNOWN:
			break;

		case FILETYPE_VTF:
			bSuccess = CreateTargetFile_VTF( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_WAV:
			bSuccess = CreateTargetFile_WAV( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_MDL:
		case FILETYPE_ANI:
		case FILETYPE_VTX:
		case FILETYPE_VVD:
		case FILETYPE_PHY:
		case FILETYPE_PHZ:
			bSuccess = CreateTargetFile_Model( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_BSP:
			bSuccess = CreateTargetFile_BSP( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_AIN:
			bSuccess = CreateTargetFile_AIN( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_CCDAT:
			bSuccess = CreateTargetFile_CCDAT( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_MP3:
			bSuccess = CreateTargetFile_MP3( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_RESLST:
			bSuccess = CreateTargetFile_RESLST( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_PCF:
			bSuccess = CreateTargetFile_PCF( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_NAV:
			bSuccess = CreateTargetFile_NAV( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_RAW:
			bSuccess = CreateTargetFile_RAW( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_LMP:
			bSuccess = CreateTargetFile_LMP( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_LOCALIZED_TXT:
			bSuccess = CreateTargetFile_LocalizedTXT( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_VMT:
			bSuccess = CreateTargetFile_VMT( pSourceName, pTargetName, bWriteToZip );
			break;

		case FILETYPE_KV_TXT:
			bSuccess = CreateTargetFile_CompiledKV_TXT( pSourceName, pTargetName, bWriteToZip );
			break;
	}

	return bSuccess;
}

char *CleanExcludeFilename( const char *pFilename, char *pCleanName, int cleanNameSize )
{
	V_strncpy( pCleanName, pFilename, cleanNameSize );
	V_strlower( pCleanName );
	V_RemoveDotSlashes( pCleanName, CORRECT_PATH_SEPARATOR );
	return pCleanName;
}

bool FindOrAddExcludeFilename( const char *pFilename, bool bAdd )
{
	if ( !bAdd && !g_ExcludeFileTable.GetNumStrings() )
	{
		// empty table, not found
		return false;
	}

	char szCleanName[MAX_PATH];
	CleanExcludeFilename( pFilename, szCleanName, sizeof( szCleanName ) );

	// add unique names only
	if ( UTL_INVAL_SYMBOL == g_ExcludeFileTable.Find( szCleanName ) )
	{
		if ( bAdd )
		{
			g_ExcludeFileTable.AddString( szCleanName );
		}

		// not found
		return false;
	}

	// found
	return true;
}

void BuildExcludeFileList()
{
	// exclude scripts remain PRIVATE to that mod dir, they need to exactly spec which files are excluded from the image
	// for that mod dir ONLY, they cannot "fallthrough" to another mod dir.
	char excludeScript[MAX_PATH];
	FindScriptFile( "scripts/exclude_xbox.xsc", excludeScript, sizeof( excludeScript ), false );

	// parse reslist file contents
	CUtlBuffer buffer;	
	if ( !ReadFileToBuffer( excludeScript, buffer, true, true ) )
	{
		Warning( "Missing exclude script file '%s'\n", excludeScript );
		return;
	}

	// parse exclude list
	char szToken[MAX_PATH];
	while ( buffer.IsValid() )
	{
		// get entire line due to possible spaces in filename (quotes notenforced)
		buffer.EatWhiteSpace();
		buffer.EatCPPComment();
		buffer.GetLine( szToken, sizeof( szToken ) );

		// list may have empty lines and mangled CR-LF
		// kill terminal CR-LF
		char *pCR = V_stristr( szToken, "\r" );
		if ( pCR )
		{
			*pCR = '\0';
		}
		char *pLF = V_stristr( szToken, "\n" );
		if ( pLF )
		{
			*pLF = '\0';
		}
		if ( !strlen( szToken ) )
		{
			continue;
		}

		// remove possible surrounding quotes
		if ( szToken[0] == '\"' )
		{
			int len = strlen( szToken );
			memcpy( szToken, szToken + 1, len );
			len--;
			if ( len >= 1 && szToken[len-1] == '\"' )
			{
				szToken[len-1] = '\0';
			}
		}

		// script will have the mod dir in it, prepend the /game
		char szFullName[MAX_PATH];
		V_ComposeFileName( g_szGamePath, szToken, szFullName, sizeof( szFullName ) );
		FindOrAddExcludeFilename( szFullName, true );
	}
}

//-----------------------------------------------------------------------------
// Purpose: Determine file type based on source extension.  Generate .360.xxx
// target name.
//-----------------------------------------------------------------------------
fileType_e ResolveFileType( const char *pSourceName, char *pTargetName, int targetNameSize )
{
	char szFullSourcePath[MAX_PATH];
	_fullpath( szFullSourcePath, pSourceName, sizeof( szFullSourcePath ) );

	char sourceExtension[MAX_PATH];
	V_ExtractFileExtension( pSourceName, sourceExtension, sizeof( sourceExtension ) );

	// default unrecognized
	fileType_e fileType = FILETYPE_UNKNOWN;

	// check exclusion list
	if ( FindOrAddExcludeFilename( szFullSourcePath, false ) )
	{
		return FILETYPE_IGNORE;
	}

	if ( !V_stricmp( sourceExtension, "wav" ) )
	{
		 fileType = FILETYPE_WAV;
	}
	else if ( !V_stricmp( sourceExtension, "vtf" ) )
	{
		if ( V_stristr( pSourceName, ".pwl" ) )
		{
			// ignore .pwl.vtf version
			fileType = FILETYPE_IGNORE;
		}
		else
		{
			// only want non PWL version
			fileType = FILETYPE_VTF;
		}
	}
	else if ( !V_stricmp( sourceExtension, "mdl" ) )
	{
		fileType = FILETYPE_MDL;
	}
	else if ( !V_stricmp( sourceExtension, "ani" ) )
	{
		fileType = FILETYPE_ANI;
	}
	else if ( !V_stricmp( sourceExtension, "vvd" ) )
	{
		fileType = FILETYPE_VVD;
	}
	else if ( !V_stricmp( sourceExtension, "phy" ) )
	{
		fileType = FILETYPE_PHY;
	}
#if defined( SUPPORT_PHZ )
	else if ( !V_stricmp( sourceExtension, "phz" ) )
	{
		fileType = FILETYPE_PHZ;
	}
#endif
	else if ( !V_stricmp( sourceExtension, "bsp" ) )
	{
		fileType = FILETYPE_BSP;
	}
	else if ( !V_stricmp( sourceExtension, "ain" ) )
	{
		fileType = FILETYPE_AIN;
	}
	else if ( !V_stricmp( sourceExtension, "lmp" ) )
	{
		if ( V_stristr( szFullSourcePath, "maps\\" ) )
		{
			fileType = FILETYPE_LMP;
		}
	}
	else if ( !V_stricmp( sourceExtension, "dat" ) )
	{
		if ( V_stristr( pSourceName, "closecaption_" ) || V_stristr( pSourceName, "subtitles_" ) )
		{
			// only convert closecaption dat files, ignore all others
			fileType = FILETYPE_CCDAT;
		}
		else
		{
			fileType = FILETYPE_IGNORE;
		}
	}
	else if ( !V_stricmp( sourceExtension, "vtx" ) )
	{
		if ( V_stristr( pSourceName, ".dx90" ) )
		{
			// only want dx90 version, ignore all others
			fileType = FILETYPE_VTX;
		}
		else
		{
			fileType = FILETYPE_IGNORE;
		}
	}
	else if ( !V_stricmp( sourceExtension, "mp3" ) )
	{
		// mp3's are converted into .360.wav
		// slam the expected name here to simplify the external logic which will do the right thing
		V_StripExtension( pSourceName, pTargetName, targetNameSize );
		V_strcat( pTargetName, ".360.wav", targetNameSize );
		return FILETYPE_MP3;
	}
	else if ( !V_stricmp( sourceExtension, "lst" ) )
	{
		if ( V_stristr( szFullSourcePath, "reslists_xbox\\" ) )
		{
			// map reslists need special processing, all others are taken as-is
			fileType = FILETYPE_RESLST;
		}
	}
	else if ( !V_stricmp( sourceExtension, "pcf" ) )
	{
		fileType = FILETYPE_PCF;
	}
	else if ( !V_stricmp( sourceExtension, "image" ) )
	{
		if ( V_stristr( szFullSourcePath, "scenes\\" ) )
		{
			// only want scene image, ignore all others
			fileType = FILETYPE_SCENEIMAGE;
		}
		else
		{
			fileType = FILETYPE_IGNORE;
		}
	}
	else if ( !V_stricmp( sourceExtension, "nav" ) )
	{
		fileType = FILETYPE_NAV;
	}
	else if ( !V_stricmp( sourceExtension, "raw" ) )
	{
		if ( V_stristr( pSourceName, ".pwl" ) )
		{
			fileType = FILETYPE_IGNORE;
		}
		else
		{
			// only want non PWL version
			fileType = FILETYPE_RAW;
		}
	}
	else if ( !V_stricmp( sourceExtension, "txt" ) )
	{
		if ( g_bMakeZip &&
			IsLocalizedFile( pSourceName ) && 
			IsLocalizedFileEnabled( pSourceName ) && 
			!V_stristr( pSourceName, "closecaption_" ) &&
			!V_stristr( pSourceName, "subtitles_" ) &&
			IsLocalizationFile( szFullSourcePath ) )
		{
			// this special conversion process only occurs as part of zipping
			// no intermediate target gets written
			V_strncpy( pTargetName, pSourceName, targetNameSize );
			return FILETYPE_LOCALIZED_TXT;
		}

#if 0
		if ( g_bMakeZip	&& V_stristr( pSourceName, "game_sounds" ) )
		{
			// this special conversion process only occurs as part of zipping
			// no intermediate target gets written
			V_strncpy( pTargetName, pSourceName, targetNameSize );
			return FILETYPE_KV_TXT;
		}
#endif
	}
	else if ( !V_stricmp( sourceExtension, "vmt" ) )
	{
		if ( g_bMakeZip )
		{
			// this special conversion process only occurs as part of zipping
			// no intermediate target gets written
			V_strncpy( pTargetName, pSourceName, targetNameSize );
			return FILETYPE_VMT;
		}
	}

	if ( fileType != FILETYPE_IGNORE && fileType != FILETYPE_UNKNOWN && !V_stristr( pSourceName, ".360." ) )
	{
		char targetExtension[MAX_PATH];
		sprintf( targetExtension, ".360.%s", sourceExtension );

		V_StripExtension( pSourceName, pTargetName, targetNameSize );
		V_strcat( pTargetName, targetExtension, targetNameSize );
	}
	else
	{
		// unknown or already converted, target is same as input
		V_strncpy( pTargetName, pSourceName, targetNameSize );
	}

	return fileType;
}

//-----------------------------------------------------------------------------
// Purpose: Returns TRUE if file is a known localized file.
//-----------------------------------------------------------------------------
bool IsLocalizedFile( const char *pFileName )
{
	for ( int i = 0; i<ARRAYSIZE( g_Languages ); i++ )
	{
		const char *pPrefix = V_stristr( pFileName, g_Languages[i].pSuffix );
		if ( pPrefix )
		{
			pPrefix += strlen( g_Languages[i].pSuffix );
			if ( pPrefix[0] && pPrefix[0] == '.' )
			{
				// a localized file
				return true;
			}
		}
	}

	// not a known localized file
	return false;
}

bool IsLocalizedPath( const char *pFileName )
{
	for ( int i = 0; i<ARRAYSIZE( g_Languages ); i++ )
	{
		const char *pPrefix = V_stristr( pFileName, g_Languages[i].pSuffix );
		if ( pPrefix )
		{
			pPrefix += strlen( g_Languages[i].pSuffix );
			if ( pPrefix[0] && ( pPrefix[0] == '\\' || pPrefix[0] == '/' ) )
			{
				// a localized path
				return true;
			}
		}
	}

	// not a known localized path
	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Returns TRUE if file is a supported localization.
//-----------------------------------------------------------------------------
bool IsLocalizedFileEnabled( const char *pFileName, const char *pLanguageSuffix )
{
	// file is a localized version
	if ( pLanguageSuffix )
	{
		if ( V_stristr( pFileName, pLanguageSuffix ) )
		{
			// allow it
			return true;
		}

		return false;
	}

	// must match the target supported languages
	for ( int i = 0; i < ARRAYSIZE( g_Languages ); i++  )
	{
		if ( g_Languages[i].bEnable )
		{
			const char *pPrefix = V_stristr( pFileName, g_Languages[i].pSuffix );
			if ( pPrefix )
			{
				pPrefix += strlen( g_Languages[i].pSuffix );
				if ( pPrefix[0] && pPrefix[0] == '.' )
				{
					// allow it
					return true;
				}
			}
		}
	}
	
	// does not match a enabled language, not allowed
	return false;
}

//-----------------------------------------------------------------------------
// Is this a Valve localization file?
//-----------------------------------------------------------------------------
bool IsLocalizationFile( const char *pFilename )
{
	int handle = _open( pFilename, _O_RDONLY|_O_BINARY );
	if ( handle == -1 )
	{
		return false;
	}

	_lseek( handle, 0, SEEK_END );
	int length = _tell( handle );
	_lseek( handle, 0, SEEK_SET );

	// all we want is the initial part of the file
	unsigned char filedata[256];
	length = min( length, sizeof( filedata ) - 2 );

	int status = _read( handle, filedata, length );
	close( handle );

	if ( status != length )
	{
		Warning( "IsLocalizationFile(): read failure %d, errno=%d\n", status, errno );
		return false;
	}

	((unsigned short*)filedata)[length/2] = 0;

	if ( ((unsigned short*)filedata)[0] != 0xFEFF )
	{
		return false;
	}

	// skip past signature
	wchar_t *pData = (wchar_t *)filedata;
	pData++;

	while ( 1 )
	{
		// read the key and the value
		wchar_t unicodeToken[128];
		bool bQuoted;
		pData = ReadUnicodeToken( pData, unicodeToken, ARRAYSIZE( unicodeToken ), bQuoted );
		if ( !unicodeToken[0] )
			break;

		// convert the token to a string
		char ansiToken[128];
		V_UnicodeToUTF8( unicodeToken, ansiToken, sizeof( ansiToken ) );

		// if we have a C++ style comment, read to end of line and continue
		if ( !strnicmp( ansiToken, "//", 2 ) )
		{
			pData = ReadToEndOfLine( pData );
			continue;
		}

		if ( !V_stricmp( ansiToken, "lang" ) )
		{
			return true;
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Check against a list of allowed filetypes for inclusion in the zip
//-----------------------------------------------------------------------------
bool IncludeInZip( const char *pSourceName )
{
	if ( g_bIsPlatformZip )
	{
		// only allow known valid platform directories
		if ( !V_stristr( pSourceName, "materials\\" ) &&
			 !V_stristr( pSourceName, "resource\\" ) &&
			 !V_stristr( pSourceName, "vgui\\" ) )
		{
			// exclude it
			return false;
		}
	}

	for ( int i = 0; i < ARRAYSIZE( s_AllowedExtensionsInZip ); ++i )
	{
		const char *pAllowedExtension = s_AllowedExtensionsInZip[i];
		if ( !V_stristr( pSourceName, pAllowedExtension ) )
		{
			continue;
		}

		if ( !V_stricmp( pAllowedExtension, ".lst" ) )
		{
			// only want ???_exclude.lst files
			if  ( V_stristr( pSourceName, "_exclude" ) )
			{
				return true;
			}
			return false;
		}

		if ( !V_stricmp( pAllowedExtension, ".txt" ) || !V_stricmp( pAllowedExtension, ".360.dat" ) )
		{
			if ( IsLocalizedFile( pSourceName ) && !IsLocalizedFileEnabled( pSourceName ) )
			{
				// exclude unsupported languages
				return false;
			}

			if ( !V_stricmp( pAllowedExtension, ".txt" ) && ( V_stristr( pSourceName, "closecaption_" ) || V_stristr( pSourceName, "subtitles_" ) ) )
			{
				// exclude all the closecaption_<language>.txt files
				// exclude all the subtitles_<language>.txt files
				return false;
			}
		}

		return true;
	}

	// exclude it
	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Returns true if map is in list, otherwise false
//-----------------------------------------------------------------------------
bool IsMapNameInList( const char *pMapName, CUtlVector< CUtlString > &mapList )
{
	char szBaseName[MAX_PATH];

	V_FileBase( pMapName, szBaseName, sizeof( szBaseName ) );
	V_strlower( szBaseName );

	if ( mapList.Find( szBaseName ) != mapList.InvalidIndex() )
	{
		// found
		return true;
	}

	// not found
	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Get the list of valid BSPs
//-----------------------------------------------------------------------------
void BuildValidMapList( CUtlVector< CUtlString > &mapList )
{
	char szFilename[MAX_PATH];
	V_ComposeFileName( g_szModPath, "maplist.txt", szFilename, sizeof( szFilename ) );

	CUtlBuffer buffer;
	if ( !ReadFileToBuffer( szFilename, buffer, true, true ) )
	{
		return;
	}

	characterset_t breakSet;
	CharacterSetBuild( &breakSet, "" );

	char szToken[MAX_PATH];
	char szMapName[MAX_PATH];
	for ( ;; )
	{
		int nTokenSize = buffer.ParseToken( &breakSet, szToken, sizeof( szToken ) );
		if ( nTokenSize <= 0 )
		{
			break;
		}

		// reslists are pc built, filenames can be sloppy
		V_FileBase( szToken, szMapName, sizeof( szMapName ) );
		V_strlower( szMapName );

		mapList.AddToTail( szMapName );
	}
}

#define DO_UPDATE	0x01
#define DO_ZIP		0x02
#define DO_DVDDEV	0x04

//-----------------------------------------------------------------------------
// Purpose: drive the file creation
//-----------------------------------------------------------------------------
bool GenerateTargetFiles( CUtlVector<fileList_t> &fileList )
{
	char			sourcePath[MAX_PATH];
	char			sourceFile[MAX_PATH];
	char			targetFile[MAX_PATH];
	struct _stat	sourceStatBuf;
	struct _stat	targetStatBuf;

	strcpy( sourcePath, g_szSourcePath );
	V_StripFilename( sourcePath );
	if ( !sourcePath[0] )
		strcpy( sourcePath, "." );
	V_AppendSlash( sourcePath, sizeof( sourcePath ) );

	// default is to update and zip
	CUtlVector< int > updateList;
	updateList.AddMultipleToTail( fileList.Count() );
	for ( int i=0; i<fileList.Count(); i++ )
	{	
		updateList[i] = DO_UPDATE|DO_ZIP;
	}

	// build update list
	for ( int i=0; i<fileList.Count(); i++ )
	{
		if ( fileList[i].fileName.IsEmpty() )
		{
			// ignore entries that have been culled
			updateList[i] = 0;
			continue;
		}

		const char *ptr = fileList[i].fileName.String();
		if ( !strnicmp( ptr, ".\\", 2 ) )
			ptr += 2;
		else if ( !strnicmp( ptr, sourcePath, strlen( sourcePath ) ) )
			ptr += strlen( sourcePath );

		strcpy( sourceFile, sourcePath );
		strcat( sourceFile, ptr );
		strcpy( targetFile, g_targetPath );
		strcat( targetFile, ptr );

		fileType_e fileType = ResolveFileType( sourceFile, targetFile, sizeof( targetFile ) );

		if ( fileType == FILETYPE_IGNORE )
		{
			// cull completely
			updateList[i] = 0;
			continue;
		}

		// check the target name for inclusion due to extension modifications
		if ( !IncludeInZip( targetFile ) )
		{
			// exclude from zip
			updateList[i] &= ~DO_ZIP;
		}

		if ( g_bMakeZip && ( g_bTexturesOnly || g_bNoTextures ) )
		{
			// allow textures through, all other files get ignored
			bool bIsTexture = V_stristr( targetFile, ".vmt" ) || V_stristr( targetFile, ".vtf" );
			if ( ( g_bTexturesOnly && !bIsTexture ) || ( g_bNoTextures && bIsTexture ) )
			{
				// cull completely
				updateList[i] = 0;
				continue;
			}
		}

		if ( fileType == FILETYPE_UNKNOWN )
		{
			// filetype has no conversion, taken as is
			updateList[i] &= ~DO_UPDATE;
			continue;
		}
		else
		{
			// known filetype, which has a conversion
			// the wildcard match may catch existing converted files, which need to be rejected
			// cull exisiting conversions from the work list 
			// the non-converted filename is part of the same wildcard match, gets caught and resolved
			// the non-converted filename will then go through the proper conversion path
			if ( V_stristr( sourceFile, ".360." ) )
			{
				// cull completely
				updateList[i] = 0;
				continue;
			}
		}

		if ( fileType == FILETYPE_BSP || fileType == FILETYPE_AIN || fileType == FILETYPE_RESLST || fileType == FILETYPE_NAV )
		{
			if ( g_ValidMapList.Count() && !IsMapNameInList( sourceFile, g_ValidMapList ) )
			{
				// cull completely
				updateList[i] = 0;
				continue;
			}
		}

		int retVal = _stat( sourceFile, &sourceStatBuf );
		if ( retVal != 0 )
		{
			// couldn't get source, skip update or zip
			updateList[i] = 0;
			continue;
		}

		if ( fileType == FILETYPE_MDL || 
			fileType == FILETYPE_ANI || 
			fileType == FILETYPE_VTX || 
			fileType == FILETYPE_VVD || 
			fileType == FILETYPE_PHY || 
			fileType == FILETYPE_PHZ )
		{
			// models are converted in a pre-pass
			// let the update logic run and catch the conversions for zipping
			continue;
		}
	
		if ( !V_stricmp( sourceFile, targetFile ) )
		{
			// A filetype with matching source and targets identifies a
			// conversion that happens only as part of a zip process, i.e.
			// no disk target is desired, only a zip target. These
			// always need to update.
			continue;
		}

		retVal = _stat( targetFile, &targetStatBuf );
		if ( retVal != 0 )
		{
			// target doesn't exit, update is required
			continue;
		}

		if ( !g_bForce )
		{
			if ( difftime( sourceStatBuf.st_mtime, targetStatBuf.st_mtime ) <= 0 )
			{
				// target is same or older, no update
				updateList[i] &= ~DO_UPDATE;
				if ( g_bDvdDevMode )
				{
					// any file that would be processed has to be tracked
					updateList[i] |= DO_DVDDEV;
				}
			}
		}
	}
	
	// cleanse and determine totals, makes succeeding logic simpler
	int numWorkItems = 0;
	int numFilesToUpdate = 0;
	int numFilesToZip = 0;
	for ( int i=0; i<fileList.Count(); i++ )
	{
		if ( g_bDvdDevMode && updateList[i] )
		{
			// any file that would be processed (i.e. converted and/or zipped) has to be tracked
			// all others are rejected and not tracked
			updateList[i] |= DO_DVDDEV;
		}

		if ( updateList[i] & DO_UPDATE )
		{
			numFilesToUpdate++;
		}

		if ( g_bMakeZip && ( updateList[i] & DO_ZIP ) )
		{
			numFilesToZip++;
		}
		else
		{
			updateList[i] &= ~DO_ZIP;
		}

		if ( updateList[i] )
		{
			numWorkItems++;
		}
	}

	Msg( "\n" );
	Msg( "Creating or Updating %d files.\n", numFilesToUpdate );
	if ( g_bMakeZip )
	{
		Msg( "Zipping %d files.\n", numFilesToZip );
	}

	InitConversionModules();

	if ( numFilesToZip && !g_bTest )
	{
		Msg( "Creating Zip: %s\n", g_zipPath );
		if ( !g_MasterXZip.Begin( g_zipPath, XBOX_DVD_SECTORSIZE ) )
		{
			Warning( "ERROR: Failed to open \"%s\" for writing.\n", g_zipPath );
			return false;
		}
		
		SetupCriticalPreloadScript();
	}

	// iterate work list
	CUtlBuffer workLogBuffer( 0, 0, CUtlBuffer::TEXT_BUFFER );
	int progress = 0;
	for ( int i=0; i<fileList.Count(); i++ )
	{
		if ( !updateList[i] )
		{
			// no update or zip needed, skip
			continue;
		}
	
		const char *ptr = fileList[i].fileName.String();
		if ( !strnicmp( ptr, ".\\", 2 ) )
			ptr += 2;
		else if ( !strnicmp( ptr, sourcePath, strlen( sourcePath ) ) )
			ptr += strlen( sourcePath );

		strcpy( sourceFile, sourcePath );
		strcat( sourceFile, ptr );
		strcpy( targetFile, g_targetPath );
		strcat( targetFile, ptr );

		fileType_e fileType = ResolveFileType( sourceFile, targetFile, sizeof( targetFile ) );

		Msg( "%d/%d:%s -> %s\n", progress+1, numWorkItems, sourceFile, targetFile );

		bool bSuccess = true;
		if ( updateList[i] & DO_UPDATE )
		{
			// generate target file (and optionally zip output)
			bSuccess = CreateTargetFile( sourceFile, targetFile, fileType, (updateList[i] & DO_ZIP) != 0 );
			if ( !bSuccess )
			{
				// add to error list
				int error = g_errorList.AddToTail();
				g_errorList[error].result = MODELPROCESS_UNDEFINED_ERROR;
				g_errorList[error].fileName.Set( sourceFile );
			}
		}
		else if ( updateList[i] & DO_ZIP )
		{
			// existing target file is zipped
			CUtlBuffer targetBuffer;
			bSuccess = ReadFileToBuffer( targetFile, targetBuffer );
			if ( bSuccess )
			{
				if ( !g_bTest )
				{
					bSuccess = g_MasterXZip.AddBuffer( targetFile, targetBuffer, true );
				}
			}
			if ( !bSuccess )
			{
				// add to error list
				int error = g_errorList.AddToTail();
				g_errorList[error].result = MODELPROCESS_READFILE_ERROR;
				g_errorList[error].fileName.Set( targetFile );
			}
		}

		if ( bSuccess && ( updateList[i] & DO_DVDDEV ) )
		{
			// log work
			const char *pTargetFile = targetFile;
			if ( !V_strnicmp( pTargetFile, ".\\", 2 ) )
			{
				pTargetFile += 2;
			}
			workLogBuffer.PutString( CFmtStr( "\"%s\"\n", pTargetFile ) );
		}

		progress++;
	}

	if ( workLogBuffer.TellPut() && g_szLogName[0] )
	{
		FILE *fp = fopen( g_szLogName, "wt" );
		if ( fp )
		{
			fwrite( workLogBuffer.Base(), 1, workLogBuffer.TellPut(), fp );
			fclose( fp );
		}
	}

	DoPostProcessingFunctions( !g_bTest );

	ShutdownConversionModules();

	if ( numFilesToZip && !g_bTest )
	{
		g_MasterXZip.End();
	}

	FILE *errorLog = NULL;
	if ( g_errorList.Count() && g_szLogName[0] )
	{
		errorLog = fopen( "makegamedata.err", "wt" );
	}

	// iterate error list
	Msg( "\n" );
	for ( int i = 0; i < g_errorList.Count(); i++ )
	{
		Warning( "%s: Could not process %s\n", s_pErrorStrings[g_errorList[i].result], g_errorList[i].fileName.String() );
		if ( errorLog )
		{
			fprintf( errorLog, "%s\n", g_errorList[i].fileName.String() );
		}
	}

	if ( errorLog )
	{
		fclose( errorLog );
	}

	return true;
}


//-----------------------------------------------------------------------------
// Purpose: Spew Usage
//-----------------------------------------------------------------------------
void Usage()
{
	Msg( "usage: MakeGameData [filemask] [options]\n" );
	Msg( "options:\n" );
	Msg( "[-v]                    Version\n" );
	Msg( "[-q]                    Quiet (critical spew only)\n" );
	Msg( "[-h] [-help] [-?]       Help\n" );
	Msg( "[-t targetPath]         Alternate output path, will generate output at target\n" );
	Msg( "[-r] [-recurse]         Recurse into source directory\n" );
	Msg( "[-f] [-force]           Force update, otherwise checks timestamps\n" );
	Msg( "[-test]                 Skip writing to disk\n" );
	Msg( "[-z <zipname>]          Generate zip file AND create or update stale conversions\n" );
	Msg( "[-preloadinfo]          Spew contents of preload section in zip\n" );
	Msg( "[-kvinfo]               Spew contents of kvpool in zip\n" );
	Msg( "[-xmaquality <quality>] XMA Encoding quality override, [0-100]\n" );
	Msg( "[-scenes]               Make Xbox 360 scene image cache.\n" );
	Msg( "[-pcscenes]             Make PC scene image cache.\n" );
	Msg( "[-usemaplist]           For BSP related conversions, restricts to maplist.txt.\n" );
	Msg( "[-files <script>]       Restricts processing to files specified in script.\n" );
	Msg( "[-zipformat]            Compatible zip format (Allows WinZip viewing)\n" );
	Msg( "[-audiocache]           Make PC audio _master.cache file.\n" );
	Msg( "[-updateaudiocache]     Update PC audio _master.cache file w/ new or changed .wav files.\n" );
	Msg( "[-language <name>]      Build _master_name.cache language specific cache file.\n" );

	exit( 1 );
}


class CMGDLoggingListener : public ILoggingListener
{
public:
	CMGDLoggingListener( bool bQuietPrintf = false ) : 
		m_bQuietPrintf( bQuietPrintf )
		{
		}

	virtual void Log( const LoggingContext_t *pContext, const tchar *pMessage )
	{
		// only suppress benign mesages
		if ( !m_bQuietPrintf || pContext->m_Severity != LS_MESSAGE )
		{
			_tprintf( _T("%s"), pMessage );
		}

		if ( Plat_IsInDebugSession() )
		{
			Plat_DebugString( pMessage );
		}
	}

	bool m_bQuietPrintf;
};
static CMGDLoggingListener s_MGDLoggingListener;

//-----------------------------------------------------------------------------
// The application object
//-----------------------------------------------------------------------------
bool MakeGameDataApp::Create()
{
	LoggingSystem_PushLoggingState();
	LoggingSystem_RegisterLoggingListener( &s_MGDLoggingListener );

	AppSystemInfo_t appSystems[] = 
	{
		{ "mdllib.dll",	MDLLIB_INTERFACE_VERSION },
		{ "", "" }	// Required to terminate the list
	};

	AddSystem( g_pDataModel, VDATAMODEL_INTERFACE_VERSION );
	AddSystem( g_pDmSerializers, DMSERIALIZERS_INTERFACE_VERSION );

	// Load vphysics.dll
	if ( !Sys_LoadInterface( "vphysics.dll", VPHYSICS_COLLISION_INTERFACE_VERSION, &g_pPhysicsModule, (void**)&g_pPhysicsCollision ) )
	{
		Warning( "Failed to load vphysics interface\n" );
		return false;
	}

	bool bOk = AddSystems( appSystems );
	if ( !bOk )
		return false;

	return true;
}

void MakeGameDataApp::Destroy()
{
	LoggingSystem_PopLoggingState();
}

bool MakeGameDataApp::PreInit()
{
	CreateInterfaceFn factory = GetFactory();

	ConnectTier1Libraries( &factory, 1 );
	ConnectTier2Libraries( &factory, 1 );

	if ( !g_pFullFileSystem || !g_pDataModel || !g_pPhysicsCollision || !mdllib )
	{
		Warning( "MakeGameData is missing a required interface!\n" );
		return false;
	}

	return true;
}

void MakeGameDataApp::PostShutdown()
{
	if ( g_pPhysicsModule )
	{
		Sys_UnloadModule( g_pPhysicsModule );
		g_pPhysicsModule = NULL;
		g_pPhysicsCollision = NULL;
	}
	
	DisconnectTier2Libraries();
	DisconnectTier1Libraries();
}

//-----------------------------------------------------------------------------
//	main
//
//-----------------------------------------------------------------------------
int MakeGameDataApp::Main()
{
	int			argnum;
	CUtlVector<fileList_t> fileList;

	Msg( "\nMAKEGAMEDATA - Valve Xbox 360 Game Data Compiler (Build: %s %s)\n", __DATE__, __TIME__ );
	Msg( "(C) Copyright 1996-2007, Valve Corporation, All rights reserved.\n\n" );

	if ( CommandLine()->FindParm( "-v" ) || CommandLine()->FindParm( "-version" ) )
	{
		// spew just the version, used by batches for logging
		goto lExit;
	}

	if ( CommandLine()->ParmCount() < 2 || CommandLine()->FindParm( "?" ) || CommandLine()->FindParm( "-h" ) || CommandLine()->FindParm( "-help" ) )
	{
		Usage();
	}

	bool bHasFileMask = false;

	const char *pFirstArg = CommandLine()->GetParm( 1 );
	if ( pFirstArg[0] == '-' )
	{
		// first arg is an option, assume *.*
		strcpy( g_szSourcePath, "*.*" );
	}
	else
	{
		strcpy( g_szSourcePath, pFirstArg );
		bHasFileMask = true;
	}

	bool bRecurse = CommandLine()->FindParm( "-recurse" ) || CommandLine()->FindParm( "-r" );
	g_bForce = CommandLine()->FindParm( "-force" ) || CommandLine()->FindParm( "-f" );
	g_bTest = CommandLine()->FindParm( "-test" ) != 0;
	g_bQuiet = CommandLine()->FindParm( "-quiet" ) || CommandLine()->FindParm( "-q" );
	g_bMakeScenes = CommandLine()->FindParm( "-scenes" ) != 0;
	g_bMakeScenesPC = CommandLine()->FindParm( "-pcscenes" ) != 0;
	g_bUseMapList = CommandLine()->FindParm( "-usemaplist" ) != 0;
	g_bCompatibleZipFormat = CommandLine()->FindParm( "-zipformat" ) != 0;
	g_bTexturesOnly = CommandLine()->FindParm( "-texturesonly" ) != 0;
	g_bNoTextures = CommandLine()->FindParm( "-notextures" ) != 0;
	g_bMakeAudioCachePC = CommandLine()->FindParm( "-audiocache" ) != 0;
	g_bUpdateAudioCachePC = CommandLine()->FindParm( "-updateaudiocache" ) != 0;
	g_bDvdDevMode = CommandLine()->FindParm( "-dvddev" ) != 0;

	s_MGDLoggingListener.m_bQuietPrintf = g_bQuiet;

	argnum = CommandLine()->FindParm( "-files" );
	if ( argnum )
	{
		strcpy( g_szFileScript, CommandLine()->GetParm( argnum + 1 ) );
	}

	argnum = CommandLine()->FindParm( "-log" );
	if ( argnum )
	{
		strcpy( g_szLogName, CommandLine()->GetParm( argnum + 1 ) );
	}

	// Set up zip file options
	g_WriteModeForConversions = WRITE_TO_DISK_ALWAYS;
	argnum = CommandLine()->FindParm( "-z" );
	if ( argnum )
	{
		if ( !bHasFileMask )
		{
			strcpy( g_szSourcePath, "*.*" );
		}
		g_bMakeZip = true;
		g_bMakeScenes = true;
		bRecurse = true;
	}
	
	if ( g_bMakeZip )
	{
		strcat( g_zipPath, CommandLine()->GetParm( argnum + 1 ) );
	}

	// default target path is source
	strcpy( g_targetPath, g_szSourcePath );
	V_StripFilename( g_targetPath );
	if ( !g_targetPath[0] )
	{
		strcpy( g_targetPath, "." );
	}

	// override via command line
	argnum = CommandLine()->FindParm( "-t" );
	if ( argnum )
	{
		strcpy( g_targetPath, CommandLine()->GetParm( argnum + 1 ) );
	}
	V_AppendSlash( g_targetPath, sizeof( g_targetPath ) );

	if ( CommandLine()->FindParm( "-preloadinfo" ) )
	{
		g_MasterXZip.SpewPreloadInfo( g_szSourcePath );
		goto lExit;
	}

	// determine paths necessary for proper filesystem setup
	if ( !SetupFileSystem() )
	{
		Warning( "ERROR: Failed to setup file system.\n" );
		exit( 1 );
	}

	// data model initialization
	g_pDataModel->SetUndoEnabled( false );
	g_pDataModel->OnlyCreateUntypedElements( true );
	g_pDataModel->SetDefaultElementFactory( NULL );

	g_bIsPlatformZip = g_bMakeZip && ( V_stristr( g_szModPath, "\\platform" ) != NULL );

	g_bIsUpdateZip = g_bMakeZip && 
					( ( V_stristr( g_szModPath, "\\update" ) != NULL ) ||
					( V_stristr( g_szModPath, "\\xlsppatch" ) != NULL ) );

	// cleanup any zombie temp files left from a possible prior abort or error 
	DeleteTemporaryFiles( "mgd_*.tmp" );

	if ( g_bMakeZip || g_bUseMapList )
	{
		// zips use the map list to narrow the bsp conversion to actual shipping maps
		BuildValidMapList( g_ValidMapList );
	}

	// parse the PWL texture script
	BuildPWLTextureList();

	// parse the audio conversion script
	BuildAudioConversionRules();

	if ( g_szFileScript[0] )
	{
		// files comes script
		FindFilesFromScript( g_szFileScript, fileList );
	}
	else if ( bHasFileMask || g_bMakeZip )
	{
		// files come from specified mask
		FindFiles( g_szSourcePath, bRecurse, fileList );
	}

	if ( g_bMakeZip )
	{
		BuildExcludeFileList();
	}

	// model conversions require seperate pre-processing to achieve grouping
	if ( !g_bTexturesOnly && !PreprocessModelFiles( fileList ) )
	{
		goto lExit;
	}

	if ( !GenerateTargetFiles( fileList ) )
	{
		// serious fatal error
		exit( 1 );
	}

lExit:
	return 0;
}
