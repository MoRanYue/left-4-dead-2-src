//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
//	SYNC_FILES.CPP
//
//	Sync Files Routines.
//=====================================================================================//
#include "vxconsole.h"

IP4							*g_p4;
CUtlVector< CUtlString >	g_GameDirTable;
fileNode_t					*g_pTargetFileDetails;

//-----------------------------------------------------------------------------
//	Privately log the dvddev operations, needed to debug frequent bad users
//	configs or screwy paths, etc.
//-----------------------------------------------------------------------------
static void DvdDevLog( LPCTSTR strFormat, ... )
{
	int       dwStrLen;
	char      strTemp[MAX_QUEUEDSTRINGLEN];
	va_list   arglist;

	if ( !g_bDvdDevLog )
	{
		return;
	}
	
	// Get our string to print
	va_start( arglist, strFormat );
	dwStrLen = _vsnprintf( strTemp, sizeof( strTemp ), strFormat, arglist );
	va_end( arglist );

	ConsoleWindowPrintf( XBX_CLR_DEFAULT, strTemp );

	char szLogPath[MAX_PATH];
	V_ComposeFileName( g_localPath, "dvddev.log", szLogPath, sizeof( szLogPath ) );
	FILE *fp = fopen( szLogPath, "at+" );
	if ( fp )
	{
		fprintf( fp, strTemp );
		fclose( fp );
	}
}

//-----------------------------------------------------------------------------
//	Invoke makegamedata as a hidden process, generates a work log used to
//	push files to the target.
//-----------------------------------------------------------------------------
static bool DoConversionProcess( const char *pszModDir, const char *pszScriptName, const char *pszLogName, bool bForce )
{
	// esnure no stale process log file
	char szLogPath[MAX_PATH];
	V_ComposeFileName( pszModDir, pszLogName, szLogPath, sizeof( szLogPath ) );
	DeleteFile( szLogPath );

	// not trusting user's path, use config
	char szMGDPath[MAX_PATH];
	V_ComposeFileName( g_localPath, "bin\\makegamedata.exe", szMGDPath, sizeof( szMGDPath ) );

	// form a proper command line for the new process
	char szCommandLine[MAX_PATH*4];
	V_snprintf( szCommandLine, sizeof( szCommandLine ), "\"%s\" -allowdebug -files %s -dvddev -log %s %s", szMGDPath, pszScriptName, pszLogName, bForce ? "-f" : "" );

	DvdDevLog( "Process Directory: %s\n", pszModDir );
	DvdDevLog( "Process: %s\n", szCommandLine );

	STARTUPINFO si;
	PROCESS_INFORMATION pi;
	memset( &si, 0, sizeof( si ) );
	memset( &pi, 0, sizeof( pi ) );
	si.cb = sizeof( si );

	if ( !CreateProcess( NULL, szCommandLine, NULL, NULL, FALSE, CREATE_DEFAULT_ERROR_MODE|CREATE_NO_WINDOW, NULL, pszModDir, &si, &pi ) )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "DVDDEV: Failed to launch: %s\n", szCommandLine );
		return false;
	}
	else
	{
		WaitForSingleObject( pi.hProcess, INFINITE ); 
	}

	return true;
}

//-----------------------------------------------------------------------------
// Force the filename portion to be no-longer than 42 characters. Makes a naive
// good-enough attempt at uniquely truncating the name.
//-----------------------------------------------------------------------------
static bool FixupFATXFilename( const char *pFilename, char *pOutFilename, int nOutSize )
{
	// back up to isolate the filename
	const char *pFilenameStart = V_UnqualifiedFileName( pFilename );
	int nFilenameLen = strlen( pFilenameStart );
	if ( nFilenameLen <= 42 )
	{
		// already compliant
		return false;
	}

	// deterministically generate a unique suffix
	// this is the same operation that vxconsole does before pushing the files
	// good enough to ensure similar excessive filenames in the same dir won't collide
	char szFixedFilename[MAX_PATH];
	V_strncpy( szFixedFilename, pFilenameStart, sizeof( szFixedFilename ) );
	strlwr( szFixedFilename );
	CRC32_t	crc32 = CRC32_ProcessSingleBuffer( szFixedFilename, nFilenameLen );
	crc32 %= 10000;
	char szUnique[32];
	sprintf( szUnique, "~%d", crc32 );
	szFixedFilename[42 - strlen( szUnique )] = '\0';
	V_strncat( szFixedFilename, szUnique, sizeof( szFixedFilename ) );

	if ( pFilenameStart != pFilename )
	{
		// get the initial path (and the slash)
		V_strncpy( pOutFilename, pFilename, min( nOutSize, pFilenameStart - pFilename + 1 ) );
	}
	// tack on the fixed filename
	V_strncat( pOutFilename, szFixedFilename, nOutSize );

	return true;
}

//-----------------------------------------------------------------------------
//	Generate scripts of files to be processed by makegamedata. Uses active
//	p4 changelists to determine candidate files. Files are bucketed by their
//	gamedir and processed per gamedir.
//-----------------------------------------------------------------------------
static bool BuildCandidateScripts( bool bForce )
{
	if ( !g_p4 || !g_p4->IsConnectedToServer() )
	{
		return false;
	}

	// get perforce opened files
	CUtlVector< P4File_t > fileList;
	g_p4->GetOpenedFileList( fileList, false );

	// prep to generate a candidate list, one per root gameridr
	CUtlVector< CUtlVector< CUtlString > > candidates;
	candidates.EnsureCount( g_GameDirTable.Count() );

	// candidates may generate conversions or stay unmodified
	// there is not a 1:1 mapping
	// some input files are not valid candidates and are culled by MakeGameData during the conversion stage
	// the conversion stage will emit a log of the correct files to push to the xbox
	struct outFile_t
	{
		CUtlString	m_sName;
		CUtlString	m_sFixedName;
		bool		m_bFixed;
	};
	CUtlVector< CUtlVector< outFile_t > > outputFiles;
	outputFiles.EnsureCount( g_GameDirTable.Count() );

	DvdDevLog( "\nPerforce Files:\n" );

	for ( int i = 0; i < fileList.Count(); i++ )
	{
		const char *pLocalFile = g_p4->String( fileList[i].m_sLocalFile );

		DvdDevLog( " %s%s\n", pLocalFile, fileList[i].m_bDeleted ? " (DELETED)" : "" );

		if ( fileList[i].m_bDeleted )
		{
			// deleted files are not updated and will get removed from the target cache
			// these files do still get marked for exclusion
			continue;
		}

		// cull files that are not part of a known gamedir
		// each file gets classified based on its root gamedir
		for ( int j = 0; j < g_GameDirTable.Count(); j++ )
		{
			const char *pString = StringAfterPrefix( pLocalFile, g_GameDirTable[j].String() );
			if ( pString )
			{
				if ( pString[0] == '\\' )
				{
					pString++;
				}

				candidates[j].AddToTail( pString );
				break;
			}
		}
	}

	// emit each candidate script
	CUtlBuffer	script( 0, 0, CUtlBuffer::TEXT_BUFFER );
	for ( int i = 0; i < candidates.Count(); i++ )
	{
		DvdDevLog( "\nGameDir: %s\n", g_GameDirTable[i].String() );

		// there is a unique candidate script per gamedir
		script.Purge();
		for ( int j = 0; j < candidates[i].Count(); j++ )
		{
			const char *pFilename = candidates[i].Element( j ).String();
			DvdDevLog( "  %s\n", pFilename );
			script.PutString( CFmtStr( "\"%s\"\n", pFilename ) );
		}
		if ( !script.TellPut() )
		{
			// nothing for this gamedir
			DvdDevLog( "  (Empty)\n" );
			continue;
		}

		char szScriptPath[MAX_PATH];
		V_ComposeFileName( g_GameDirTable[i].String(), "dvddev.tmp", szScriptPath, sizeof( szScriptPath ) );
		if ( Sys_SaveFile( szScriptPath, script.Base(), script.TellPut(), true ) )
		{
			DvdDevLog( "Created: %s\n", szScriptPath );
		}
		else
		{
			ConsoleWindowPrintf( XBX_CLR_RED, "DVDDEV: Failed to create: %s\n", szScriptPath );
			continue;
		}
		
		if ( DoConversionProcess( g_GameDirTable[i].String(), "dvddev.tmp", "makegamedata.log", bForce ) )
		{
			// get results
			char szLogPath[MAX_PATH];
			V_ComposeFileName( g_GameDirTable[i].String(), "makegamedata.log", szLogPath, sizeof( szLogPath ) );
			DvdDevLog( "Results: %s\n", szLogPath );

			char *pResults;
			int nFileSize = Sys_LoadFile( szLogPath, (void**)&pResults, true );
			if ( nFileSize > 0 )
			{
				CUtlBuffer results;
				results.SetExternalBuffer( pResults, nFileSize, nFileSize, CUtlBuffer::TEXT_BUFFER );
				
				characterset_t breakSet;
				CharacterSetBuild( &breakSet, "" );

				// parse each log, which identifies the true target set
				char szToken[MAX_PATH];
				for ( ;; )
				{
					int nTokenSize = results.ParseToken( &breakSet, szToken, sizeof( szToken ) );
					if ( nTokenSize <= 0 )
					{
						break;
					}
					DvdDevLog( "  %s\n", szToken );

					char szFixedName[MAX_PATH];
					bool bFixed = FixupFATXFilename( szToken, szFixedName, sizeof( szFixedName ) );

					outFile_t outFile;
					outFile.m_sName = szToken;
					outFile.m_sFixedName = bFixed ? szFixedName : szToken;
					outFile.m_bFixed = bFixed;
					outputFiles[i].AddToTail( outFile );
				}
			}
			else
			{
				DvdDevLog( "  (Empty)\n" );
			}
		}
	}

	// can now match the targetlist and the mgd outputfiles
	// sync the target according to results (copy or delete)

	char szDvdDevPath[MAX_PATH];
	V_ComposeFileName( g_targetPath, "dvddev", szDvdDevPath, sizeof( szDvdDevPath ) );

	// delete all files in target cache that do not exist in the conversion output list
	fileNode_t*	pFileNode;
	for ( pFileNode = g_pTargetFileDetails; pFileNode; pFileNode = pFileNode->nextPtr )
	{
		const char *pDvdDevFile = StringAfterPrefix( pFileNode->filename, szDvdDevPath );
		if ( ( pFileNode->attributes & FA_DIRECTORY ) || !pDvdDevFile )
		{
			// only want files within the dvddev cache
			continue;
		}

		bool bFound = false;
		for ( int i = 0; !bFound && i < g_GameDirTable.Count(); i++ )
		{
			// determine the correct gamedir
			const char *pGameDir = StringAfterPrefix( g_GameDirTable[i].String(), g_localPath );
			if ( !pGameDir )
			{
				continue;
			}
			const char *pTargetFilename = StringAfterPrefix( pDvdDevFile, pGameDir );
			if ( !pTargetFilename )
			{
				continue;
			}
			if ( pTargetFilename[0] == '\\' )
			{
				pTargetFilename++;
			}

			for ( int j = 0; !bFound && j < outputFiles[i].Count(); j++ )
			{
				const char *pFilename = outputFiles[i].Element( j ).m_sFixedName.String();
				bFound = ( V_stricmp( pFilename, pTargetFilename ) == 0 );
			}
		}

		if ( !bFound )
		{
			DvdDevLog( "Deleting: %s\n", pFileNode->filename );
			DmDeleteFile( pFileNode->filename, false );
		}
	}

	// transfer all newer or non-existant files to target cache
	CUtlBuffer excludeBuffer( 0, 0, CUtlBuffer::TEXT_BUFFER );
	DvdDevLog( "\n" );
	for ( int i = 0; i < g_GameDirTable.Count(); i++ )
	{
		const char *pGameDir = StringAfterPrefix( g_GameDirTable[i].String(), g_localPath );
		if ( !pGameDir )
		{
			// uh-oh, not expected, table has been incorrectly formed
			continue;
		}
		if ( pGameDir[0] == '\\' )
		{
			pGameDir++;
		}

		char szLocalPath[MAX_PATH];
		char szTargetPath[MAX_PATH];
		for ( int j = 0; j < outputFiles[i].Count(); j++ )
		{
			// form local path
			const char *pFilename = outputFiles[i].Element( j ).m_sName.String();
			V_ComposeFileName( g_GameDirTable[i].String(), pFilename, szLocalPath, sizeof( szLocalPath ) );

			// form target path
			const char *pFixedFilename = outputFiles[i].Element( j ).m_sFixedName.String();
			V_ComposeFileName( g_targetPath, "dvddev", szTargetPath, sizeof( szTargetPath ) );
			V_ComposeFileName( szTargetPath, pGameDir, szTargetPath, sizeof( szTargetPath ) );
			V_ComposeFileName( szTargetPath, pFixedFilename, szTargetPath, sizeof( szTargetPath ) );

			int result = FileSyncEx( szLocalPath, szTargetPath, bForce ? FSYNC_ALWAYS : FSYNC_IFNEWER, g_bDvdDevLog, false );
			if ( result == -1 )
			{
				if ( !g_bDvdDevLog )
				{
					ConsoleWindowPrintf( XBX_CLR_RED, "DVDDEV ERROR: Cannot copy '%s' to '%s'\n", szLocalPath, szTargetPath );
				}
				else
				{
					DvdDevLog( "Error: %s -> %s\n", szLocalPath, szTargetPath );
				}
			}
			else if ( result == 0 )
			{
				DvdDevLog( "No Update: %s -> %s\n", szLocalPath, szTargetPath );
			}
			else if ( result == 1 )
			{
				if ( !g_bDvdDevLog )
				{
					// minimal terse stats for most dvddev users
					ConsoleWindowPrintf( XBX_CLR_DEFAULT, "DVDDEV: Update %s\n", szTargetPath );
				}
				else
				{
					DvdDevLog( "Copy: %s -> %s\n", szLocalPath, szTargetPath );
				}
			}

			if ( result >= 0 )
			{
				char szExcludeFile[MAX_PATH];
				V_ComposeFileName( pGameDir, pFilename, szExcludeFile, sizeof( szExcludeFile ) );
				excludeBuffer.PutString( CFmtStr( "\"%s\"\n", szExcludeFile ) );
			}
		}
	}

	if ( excludeBuffer.TellPut() )
	{
		char szLocalExcludeFile[MAX_PATH];
		V_ComposeFileName( g_localPath, "xbox_exclude_paths.txt", szLocalExcludeFile, sizeof( szLocalExcludeFile ) );
		char szTargetExcludeFile[MAX_PATH];
		V_ComposeFileName( g_targetPath, "dvddev/xbox_exclude_paths.txt", szTargetExcludeFile, sizeof( szTargetExcludeFile ) );

		FILE *fp = fopen( szLocalExcludeFile, "wt" );
		if ( fp )
		{
			fwrite( excludeBuffer.Base(), 1, excludeBuffer.TellPut(), fp );
			fclose( fp );
			FileSyncEx( szLocalExcludeFile, szTargetExcludeFile, FSYNC_ALWAYS, g_bDvdDevLog, false );
		}
	}

	return true;
}

//-----------------------------------------------------------------------------
// Get all the files attributes at the xbox target
//-----------------------------------------------------------------------------
bool GetTargetDetails()
{
	char szLogPath[MAX_PATH];
	V_ComposeFileName( g_localPath, "dvddev.log", szLogPath, sizeof( szLogPath ) );
	DeleteFile( szLogPath );

	DvdDevLog( "\nTarget: %s\n", g_targetPath );

	// get all the directories at the target image
	// these are the root game directories that can contain dvddev files
	if ( !GetTargetFileList_r( g_targetPath, true, FA_NORMAL|FA_DIRECTORY|FA_READONLY, 0, &g_pTargetFileDetails ) )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "DVDDEV: No files at target: %s\n", g_targetPath );
		return false;
	}

	fileNode_t*	pFileNode;
	for ( pFileNode = g_pTargetFileDetails; pFileNode; pFileNode = pFileNode->nextPtr )
	{
		DvdDevLog( "  %s\n", pFileNode->filename );

		if ( pFileNode->level != 0 || !( pFileNode->attributes & FA_DIRECTORY ) )
		{
			/// only want root dirs
			continue;
		}

		// Assuming a properly configured vxconsole, can form an absolute path that should be the
		// user's path to the gamedirs, i.e. xxx/xxx/platform, xxx/xxx/bin, etc
		char szPath[MAX_PATH];
		V_FileBase( pFileNode->filename, szPath, sizeof( szPath ) );
		if ( !V_stricmp( szPath, "dvddev" ) )
		{
			// ignore the reserved cache directory
			continue;
		}

		char szLocalPath[MAX_PATH];
		V_ComposeFileName( g_localPath, szPath, szLocalPath, sizeof( szLocalPath ) );
		g_GameDirTable.AddToTail( szLocalPath );
	}

	return true;
}

//-----------------------------------------------------------------------------
//	Acces the p4 helper system.
//-----------------------------------------------------------------------------
bool SetupP4()
{
	if ( g_p4 )
	{
		return true;
	}

	if ( ParseCommandLineArg( "-nop4" ) )
	{
		return false;
	}

	char szPerforcePath[MAX_PATH];
	V_ComposeFileName( g_localPath, "bin/p4lib.dll", szPerforcePath, sizeof( szPerforcePath ) );
	if ( !Sys_Exists( szPerforcePath ) )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "DVDDEV: Can't find expected %s.\n", szPerforcePath );
		return false;
	}

	// Initialize P4
	CSysModule *pModule = Sys_LoadModule( szPerforcePath );
	if ( !pModule )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "DVDDEV: Can't load %s.\n", szPerforcePath );
		return false;
	}

	CreateInterfaceFn fn = Sys_GetFactory( pModule );
	if ( !fn )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "DVDDEV: Can't get factory from %s.\n", szPerforcePath );
		Sys_UnloadModule( pModule );
		return false;
	}

	g_p4 = (IP4 *)fn( P4_INTERFACE_VERSION, NULL );
	if ( !g_p4 )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "DVDDEV: Can't get IP4 interface from %s.\n", szPerforcePath );
	}
	else
	{
// APSFIXME:
		// uh-oh, we don't have the filesystem, this is only used by p4 to get to the p4config
		// need to address this shortly
		// g_p4->Connect( FileSystem_GetFactory() );
		g_p4->Init();
		ConsoleWindowPrintf( XBX_CLR_DEFAULT, "DVDDEV: Using Client: %s\n", g_p4->String( g_p4->GetActiveClient().m_sName ) );
	}

	return true;
}

bool SyncDvdDevCache( bool bForce )
{
	if ( !SetupP4() )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "DVDDEV: Valid file serving not possible.\n" );
		return false;
	}

	if ( !GetTargetDetails() )
	{
		// very bad, no files at target, a nonsense image install or misconfigured vxconsole
		return false;
	}
	return BuildCandidateScripts( bForce );
}

bool SyncShaderCache( bool bForce )
{
	char szShaderCache[MAX_PATH];
	V_ComposeFileName( g_targetPath, "shadercache", szShaderCache, sizeof( szShaderCache ) );

	fileNode_t *pShaderFileDetails;
	GetTargetFileList_r( szShaderCache, true, FA_NORMAL|FA_DIRECTORY|FA_READONLY, 0, &pShaderFileDetails );

	// delete all files in shader cache that do not exist in the source tree
	fileNode_t*	pFileNode;
	for ( pFileNode = pShaderFileDetails; pFileNode; pFileNode = pFileNode->nextPtr )
	{
		const char *pShaderFile = StringAfterPrefix( pFileNode->filename, szShaderCache );
		if ( ( pFileNode->attributes & FA_DIRECTORY ) || !pShaderFile )
		{
			// only want files within the shader cache
			continue;
		}
		if ( pShaderFile[0] == '\\' )
		{
			pShaderFile++;
		}

		char szLocalFile[MAX_PATH];
		V_ComposeFileName( g_localPath, "..\\src\\materialsystem\\stdshaders", szLocalFile, sizeof( szLocalFile ) );
		V_ComposeFileName( szLocalFile, pShaderFile, szLocalFile, sizeof( szLocalFile ) );
		if ( !Sys_Exists( szLocalFile ) )
		{
			DmDeleteFile( pFileNode->filename, false );
		}
	}

	char szShaderPath[MAX_PATH];
	V_ComposeFileName( g_localPath, "..\\src\\materialsystem\\stdshaders\\", szShaderPath, sizeof( szShaderPath ) );
	
	char szPath[MAX_PATH];
	CUtlVector< fileList_t > shaderFiles;
	V_ComposeFileName( szShaderPath, "*.*", szPath, sizeof( szPath ) );
	FindFiles( szPath, true, shaderFiles );
	for ( int i = 0; i < shaderFiles.Count(); i++ )
	{
		const char *pFilename = StringAfterPrefix( shaderFiles[i].fileName, szShaderPath );
		if ( !pFilename )
		{
			continue;
		}

		if ( V_stristr( pFilename, ".fxc" ) || V_stristr( pFilename, ".h" ) )
		{
			char szTargetPath[MAX_PATH];
			V_ComposeFileName( g_targetPath, "shadercache", szTargetPath, sizeof( szTargetPath ) );
			V_ComposeFileName( szTargetPath, pFilename, szTargetPath, sizeof( szTargetPath ) );

			// shader source gets copied if the dates are different, as these modules are often rolled back
			int result = FileSyncEx( shaderFiles[i].fileName, szTargetPath, bForce ? FSYNC_ALWAYS : FSYNC_IFNEWEROROLDER, false, false );
			if ( result == -1 )
			{
				ConsoleWindowPrintf( XBX_CLR_RED, "Error: %s -> %s\n", shaderFiles[i].fileName.String(), szTargetPath );
			}
			else if ( result == 1 )
			{
				// minimal terse stats for most shader users
				ConsoleWindowPrintf( XBX_CLR_DEFAULT, "Copy %s -> %s\n", shaderFiles[i].fileName.String(), szTargetPath );
			}
		}
	}	

	return true;
}
