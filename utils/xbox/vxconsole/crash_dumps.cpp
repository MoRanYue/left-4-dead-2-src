//========= Copyright © 1996-2008, Valve Corporation, All rights reserved. ============//
//
//	CRASH_DUMPS.CPP
//
//=====================================================================================//
#include "vxconsole.h"

void CrashDumps_Publish( void )
{
	// get list of dumps
	char *pDumpPath = "e:\\dumps";
	fileNode_t *pFileList = NULL;
	if ( !GetTargetFileList_r( pDumpPath, true, FA_NORMAL|FA_READONLY, 0, &pFileList ) )
	{
		ConsoleWindowPrintf( RGB( 255,0,0 ), "Cannot access '%s'.\n", pDumpPath );
		return;
	}

	fileNode_t*	pFileNode;
	int numDumps = 0;
	for ( pFileNode = pFileList; pFileNode; pFileNode = pFileNode->nextPtr )
	{
		numDumps++;
	}

	ConsoleWindowPrintf( XBX_CLR_DEFAULT, "\n" );
	if ( !numDumps )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "No Crash Dumps Found in '%s'.\n", pDumpPath );
		return;
	}

	CProgress* pProgress = NULL;
	if ( numDumps >= 2 )
	{
		pProgress = new CProgress;
	}
	if ( pProgress )
	{
		pProgress->Open( "Publishing Crash Dumps...", false, true );
		pProgress->SetMeter( 0, numDumps );
	}

	if ( !g_installPath[0] )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Installation depot not set in Configuration!\n" );
	}

	TIME_ZONE_INFORMATION tzInfo;
	GetTimeZoneInformation( &tzInfo );

	numDumps = 1;
	for ( pFileNode = pFileList; pFileNode; pFileNode = pFileNode->nextPtr )
	{
		SYSTEMTIME	fatxSystemTime;
		FileTimeToSystemTime( &pFileNode->changeTime, &fatxSystemTime );
		SYSTEMTIME	fatxLocalTime;
		SystemTimeToTzSpecificLocalTime( &tzInfo, &fatxSystemTime, &fatxLocalTime );

		// xbox name and time provide uniqueness
		char szDumpPath[MAX_PATH];
		V_snprintf( szDumpPath, 
			sizeof( szDumpPath ), 
			"dumps/%s/%2.2d_%2.2d_%4.4d__%2.2d_%2.2d_%2.2d",
			g_xboxName,
			fatxLocalTime.wMonth,
			fatxLocalTime.wDay,
			fatxLocalTime.wYear,
			fatxLocalTime.wHour,
			fatxLocalTime.wMinute,
			fatxLocalTime.wSecond );
		char szTargetPath[MAX_PATH];
		V_ComposeFileName( g_installPath, szDumpPath, szTargetPath, sizeof( szTargetPath ) );

		const char *pDumpName = pFileNode->filename + strlen( pDumpPath ) + 1;
		char szFinalTargetPath[MAX_PATH];
		V_ComposeFileName( szTargetPath, pDumpName, szFinalTargetPath, sizeof( szFinalTargetPath ) );
		Sys_CreatePath( szFinalTargetPath );

		ConsoleWindowPrintf( XBX_CLR_DEFAULT, "Publishing: '%s'\n", szFinalTargetPath );

		char statusBuff1[MAX_PATH];
		V_snprintf( statusBuff1, sizeof( statusBuff1 ), "From: %s (%.2f MB)", pFileNode->filename, (float)pFileNode->sizeLow / (1024.0f * 1024.0f) );
		char statusBuff2[MAX_PATH];
		V_snprintf( statusBuff2, sizeof( statusBuff2 ), "To: %s", szFinalTargetPath );

		if ( pProgress )
		{
			pProgress->SetStatus( "Copying...", statusBuff1, statusBuff2 );
		}

		HRESULT hr = DmReceiveFile( szFinalTargetPath, pFileNode->filename );
		if ( hr != XBDM_NOERR )
		{
			// failed
			ConsoleWindowPrintf( XBX_CLR_RED, "Copy Failed: '%s'\n", szFinalTargetPath );
		}
		else
		{
			DmDeleteFile( pFileNode->filename, false );

			HANDLE hFile; 
			hFile = CreateFile( 
				szFinalTargetPath,
				GENERIC_READ|GENERIC_WRITE,
				FILE_SHARE_READ,
				NULL,
				OPEN_EXISTING,
				FILE_ATTRIBUTE_NORMAL, 
				NULL ); 
			if ( hFile != INVALID_HANDLE_VALUE ) 
			{
				if ( !SetFileTime( hFile, &pFileNode->creationTime, NULL, &pFileNode->changeTime ) )
				{
					DWORD dwError = GetLastError();
					NOTE_UNUSED( dwError );
				}
				CloseHandle( hFile );
			}
		}

		numDumps++;
		if ( pProgress )
		{
			pProgress->SetMeter( numDumps, -1 );
		}
	}

	if ( pFileList )
	{
		FreeTargetFileList( pFileList );
	}

	delete pProgress;

	ConsoleWindowPrintf( XBX_CLR_DEFAULT, "Done.\n" );
}