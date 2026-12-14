//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
//	SYNC_FILES.CPP
//
//	Sync Files Routines.
//=====================================================================================//
#include "vxconsole.h"

// enable to always copy image files when version.txt changes
//#define FORCE_ON_VERSION_CHANGE

struct dvdimage_t
{
	char		szString[MAX_PATH];
	CUtlString	installPath;
	CUtlString	versionDetailString;
	CUtlString	notesString;
	CUtlString	buildLogPath;
	int			year;
	int			month;
	int			day;
	int			hour;
	int			minute;
	bool		bCurrent;
};

CUtlVector< dvdimage_t> g_install_dvdImages;
int			g_install_Selection;
bool		g_install_bForceSync;
bool		g_install_bCleanTarget;
BOOL		g_install_bShowCandidatesOnly;
UINT_PTR	g_install_ImagePollTimer;
char		g_install_LastKnownImageName[MAX_PATH];
bool		g_install_bEmulateDialog;
bool		g_install_bEmulateLVImage;
BOOL		g_install_bSyncLV;
BOOL		g_install_bSyncLanguages;
BOOL		g_install_bSyncMovies;
BOOL		g_install_bCacheLocally;
BOOL		g_install_bCacheExactImage;

DWORD g_emulatorProcessID;
BOOL CALLBACK EmulateDlg_EnumWindowsProc( HWND hWnd, LPARAM lParam ) 
{
	char titleBuffer[256];
	GetWindowText( hWnd, titleBuffer, sizeof( titleBuffer ) );

	if ( V_stristr( titleBuffer, "Game Disc Emulator" ) )
	{
		// found it, stop finding
		GetWindowThreadProcessId( hWnd, &g_emulatorProcessID );
		return FALSE;
	}

	return TRUE;
}
DWORD EmulateDlg_GetEmulatorProcessID()
{
	// Find any open instances of xbEmulate.exe
	g_emulatorProcessID = 0;
	EnumWindows( EmulateDlg_EnumWindowsProc, 0 );

	return g_emulatorProcessID;
}

//-----------------------------------------------------------------------------
//	InstallDlg_InstallImage
// 
//-----------------------------------------------------------------------------
void InstallDlg_InstallImage( 
	const char *pInstallPath, 
	const char *pTargetPath, 
	bool bTargetIsXbox, 
	bool bForce, 
	bool bCleanTarget,
	bool bSyncLanguages,
	bool bSyncMovies,
	bool bSyncLV )
{
	int				errCode;
	char			*pToken;
	char			arg1[MAXTOKEN];
	char			arg2[MAXTOKEN];
	char			sourceFilename[MAX_PATH];
	char			sourcePath[MAX_PATH];
	char			targetFilename[MAX_PATH];
	char			filename[MAX_PATH];
	WIN32_FIND_DATA	findData;
	HANDLE			h;

	double startTime = Plat_FloatTime();

	if ( !pInstallPath[0] )
	{
		return;
	}

	ConsoleWindowPrintf( XBX_CLR_DEFAULT, "\nSyncing From Install Depot: %s\n", pInstallPath );

	// get the install script
	char szScriptPath[MAX_PATH];
	V_ComposeFileName( pInstallPath, "../dvd_install.txt", szScriptPath, sizeof( szScriptPath ) );
	if ( !Sys_Exists( szScriptPath ) )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Failed to open: %s\n", szScriptPath );
		return;
	}

	// sanity check
	// DVD image auto-build failure prevents the presence of the default.xex
	char szTempFilename[MAX_PATH];
	V_ComposeFileName( pInstallPath, "default.xex", szTempFilename, sizeof( szTempFilename ) );
	if ( !Sys_Exists( szTempFilename ) )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Cancelled Installation! DVD Image Auto-Build Process Failed - Missing default.xex!\n" );
		return;
	}

	// get the version detail
	char szVersionPath[MAX_PATH];
	char *pVersionDetailString = NULL;
	V_ComposeFileName( pInstallPath, "version.txt", szVersionPath, sizeof( szVersionPath ) );
	if ( Sys_LoadFile( szVersionPath, (void**)&pVersionDetailString ) <= 0 )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Cancelled Installation! DVD Image Auto-Build Process Failed! - Missing version.txt\n" );
		return;		
	}

	Sys_LoadScriptFile( szScriptPath );

	CProgress* pProgress = new CProgress;
	pProgress->Open( "Installing DVD Image...", true, false );

	int numFailed = 0;
	int numSkipped = 0;
	int numUpdated = 0;
	int version = 0;
	float numMBCopied = 0;

	bool bFailed = true;
	bool bSyntaxError = false;
	bool bCancelled = false;
	while ( 1 )
	{
		pToken = Sys_GetToken( true );
		if ( !pToken || !pToken[0] )
			break;

		if ( pProgress->IsCancel() )
		{
			bCancelled = true;
			break;
		}

		if ( !stricmp( pToken, "$version" ) )
		{
			// version <num> <targetroot>
			pToken = Sys_GetToken( false );
			if ( !pToken || !pToken[0] )
			{
				bSyntaxError = true;
				break;
			}
			version = atoi( pToken );
			if ( version < 0 )
			{
				version = 0;
			}

			pToken = Sys_GetToken( false );
			if ( !pToken || !pToken[0] )
			{
				bSyntaxError = true;
				break;
			}
			Sys_StripQuotesFromToken( pToken );
			V_FixSlashes( pToken );
			if ( pToken[0] == CORRECT_PATH_SEPARATOR )
			{
				// remove initial slash
				memcpy( pToken, pToken+1, strlen( pToken ) );
			}	

			char szRootPath[MAX_PATH];
			V_ComposeFileName( pTargetPath, pToken, szRootPath, sizeof( szRootPath ) );

			if ( bCleanTarget )
			{
				if ( bTargetIsXbox )
				{
					// delete any exisiting files at target
					DM_FILE_ATTRIBUTES	fileAttributes;
					HRESULT hr = DmGetFileAttributes( szRootPath, &fileAttributes );
					if ( hr == XBDM_NOERR )
					{
						// delete all files at valid target
						V_ComposeFileName( szRootPath, "*.*", szTempFilename, sizeof( szTempFilename ) );
						char *pArgs[3];
						pArgs[0] = "*del";
						pArgs[1] = szTempFilename;
						pArgs[2] = "/s";
						if ( !lc_del( 3, pArgs ) )
						{
							ConsoleWindowPrintf( XBX_CLR_RED, "Failed To Delete Files At '%s'.\n", szRootPath );
							break;
						}
					}
				}
				else
				{
					WIN32_FILE_ATTRIBUTE_DATA fileAttributes;
					if ( GetFileAttributesEx( szRootPath, GetFileExInfoStandard, &fileAttributes ) )
					{
						// delete all files at valid target
						V_ComposeFileName( szRootPath, "*.*", szTempFilename, sizeof( szTempFilename ) );
						if ( !DeleteFiles( szTempFilename, true, true ) )
						{
							ConsoleWindowPrintf( XBX_CLR_RED, "Failed To Delete Files At '%s'.\n", szRootPath );
							break;
						}
					}
				}
			}

			char szTargetVersionPath[MAX_PATH];
			V_ComposeFileName( szRootPath, "version.txt", szTargetVersionPath, sizeof( szTargetVersionPath ) );

			if ( !bForce )
			{
				char *pTargetVersionDetailString = NULL;
				bool bVersionValid;
				if ( bTargetIsXbox )
				{
					int fileSize;
					bVersionValid = LoadTargetFile( szTargetVersionPath, &fileSize, (void**)&pTargetVersionDetailString );
				}
				else
				{
					bVersionValid = ( Sys_LoadFile( szTargetVersionPath, (void**)&pTargetVersionDetailString, true ) > 0 );
				}
				if ( !bVersionValid )
				{
					// expected version does not exist
					// force full install
					bForce = true;
				}
#if defined( FORCE_ON_VERSION_CHANGE )
				else if ( strcmp( pVersionDetailString, pTargetVersionDetailString ) != 0 )
				{
					// different versions
					bForce = true;
				}
#endif
				Sys_Free( pTargetVersionDetailString );
			}

			if ( !FileSyncToAny( szVersionPath, szTargetVersionPath, bTargetIsXbox, FSYNC_ALWAYS, true, false ) )
			{
				numFailed++;
				break;
			}
		}
		else if ( !stricmp( pToken, "$print" ) )
		{
			// print <string>
			pToken = Sys_GetToken( false );
			if ( !pToken || !pToken[0] )
			{
				bSyntaxError = true;
				break;
			}
			Sys_StripQuotesFromToken( pToken );
			ConsoleWindowPrintf( XBX_CLR_DEFAULT, "%s\n", pToken );
		}
		else if ( !stricmp( pToken, "$copy" ) )
		{
			// copy <source> <target>
			pToken = Sys_GetToken( false );
			if ( !pToken || !pToken[0] )
			{
				bSyntaxError = true;
				break;
			}
			Sys_StripQuotesFromToken( pToken );
			V_FixSlashes( pToken );
			if ( !V_strnicmp( pToken, "DVD\\", 4 ) )
			{
				// skip past DVD, used as a placeholder
				pToken += 4;
			}
			V_ComposeFileName( pInstallPath, pToken, arg1, sizeof( arg1 ) );

			pToken = Sys_GetToken( false );
			if ( !pToken || !pToken[0] )
			{
				bSyntaxError = true;
				break;
			}
			Sys_StripQuotesFromToken( pToken );
			V_FixSlashes( pToken );
			if ( pToken[0] == CORRECT_PATH_SEPARATOR )
			{
				// remove initial slash
				memcpy( pToken, pToken+1, strlen( pToken ) );
			}	
			V_ComposeFileName( pTargetPath, pToken, arg2, sizeof( arg2 ) );

			Sys_StripFilename( arg1, sourcePath, sizeof( sourcePath ) );

			if ( !bSyncLV && V_stristr( arg1, "_lv" ) )
			{
				// sever the entire head
				continue;
			}

			if ( !bSyncLanguages && 
				( V_stristr( arg1, "_french" ) ||
				  V_stristr( arg1, "_german" ) ||
				  V_stristr( arg1, "_russian" ) ||
				  V_stristr( arg1, "_spanish" ) ) )
			{
				// sever the entire head
				continue;
			}

			h = FindFirstFile( arg1, &findData );
			if ( h != INVALID_HANDLE_VALUE )
			{
				do
				{
					if ( pProgress->IsCancel() )
					{
						bCancelled = true;
						break;
					}

					if ( !stricmp( findData.cFileName, "." ) || !stricmp( findData.cFileName, ".." ) )
					{
						continue;
					}
					if ( findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY )
					{
						continue;
					}

					strcpy( sourceFilename, sourcePath );
					Sys_AddFileSeperator( sourceFilename, sizeof( sourceFilename ) );
					strcat( sourceFilename, findData.cFileName );
					Sys_NormalizePath( sourceFilename, false );

					Sys_StripPath( arg2, filename, sizeof( filename ) );
					if ( filename[0] )
					{
						// target filename is specified
						strcpy( targetFilename, arg2 );
					}
					else
					{
						// target filename is path
						strcpy( targetFilename, arg2 );
						Sys_AddFileSeperator( targetFilename, sizeof( targetFilename ) );
						strcat( targetFilename, findData.cFileName );
						Sys_NormalizePath( targetFilename, false );
					}

					WIN32_FILE_ATTRIBUTE_DATA localAttributes;
					float sourceFileSize = 0;
					if ( GetFileAttributesEx( sourceFilename, GetFileExInfoStandard, &localAttributes ) )
					{
						sourceFileSize = (float)localAttributes.nFileSizeLow / (1024.0f * 1024.0f);
					}

					if ( !bSyncMovies && 
						( V_stristr( sourceFilename, ".bik" ) || V_stristr( sourceFilename, ".wmv" ) ) )
					{
						if ( sourceFileSize >= 20.0f )
						{
							// prevent large movie files
							continue;
						}
					}

					ConsoleWindowPrintf( XBX_CLR_DEFAULT, "\nCopying: %s -> %s\n", sourceFilename, targetFilename );

					char statusBuff1[MAX_PATH];
					V_snprintf( statusBuff1, sizeof( statusBuff1 ), "Copying (%.2f MB) ... Please Wait", sourceFileSize );
					pProgress->SetStatus( statusBuff1, sourceFilename, targetFilename );

					int fileSyncMode = bForce ? FSYNC_ALWAYS : FSYNC_IFNEWEROROLDER;
					errCode = FileSyncToAny( sourceFilename, targetFilename, bTargetIsXbox, fileSyncMode, true, false );
					if ( errCode < 0 )
					{
						ConsoleWindowPrintf( XBX_CLR_RED, "Sync Failure!\n" );
						numFailed++;
					}
					else if ( errCode == 0 )
					{
						ConsoleWindowPrintf( XBX_CLR_BLUE, "Sync Skipped!\n" );
						numSkipped++;
					}
					else if ( errCode == 1 )
					{
						ConsoleWindowPrintf( XBX_CLR_GREEN, "Sync Completed!\n" );
						numUpdated++;
						numMBCopied += sourceFileSize;
					}
				}
				while ( FindNextFile( h, &findData ) );

				FindClose( h );
			}
		}
		else if ( !stricmp( pToken, "$end" ) )
		{
			bFailed = false;
			break;
		}
		else
		{
			ConsoleWindowPrintf( XBX_CLR_RED, "Unknown token: '%s' in '%s'\n", pToken, szScriptPath );
			bSyntaxError = true;
			break;
		}
	}

	int iPDBCopyCount = 0;
	if ( g_bLocallySyncDVDPDBs && !( bSyntaxError || bCancelled || bFailed ) )
	{
		StackTranslation_CopyDVDPDBsToLocalFolder( pInstallPath, pProgress, &iPDBCopyCount );
	}

	double endTime = Plat_FloatTime();

	if ( bSyntaxError )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Syntax Error in '%s'.\n", szScriptPath );
	}

	if ( bCancelled )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Cancelled Installation!\n" );
	}
	else if ( bFailed )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Failed Installation!\n" );
	}
	else
	{
		char *pCRLF = V_stristr( pVersionDetailString, "\r\n" );
		if ( pCRLF )
		{
			*pCRLF = '\0';
		}

		// spew stats
		ConsoleWindowPrintf( XBX_CLR_BLACK, "\n" );
		ConsoleWindowPrintf( XBX_CLR_BLACK, "Installation Completed.\n" );
		ConsoleWindowPrintf( XBX_CLR_BLACK, "-----------------------\n" );
		ConsoleWindowPrintf( XBX_CLR_BLACK, "Version: %s\n", pVersionDetailString ? pVersionDetailString : "???" );

		if ( !bSyncLV  )
		{
			ConsoleWindowPrintf( XBX_CLR_BLACK, "Skipped: Low Violence.\n" );
		}
		if ( !bSyncLanguages )
		{
			ConsoleWindowPrintf( XBX_CLR_BLACK, "Skipped: Languages.\n" );
		}
		if ( !bSyncMovies )
		{
			ConsoleWindowPrintf( XBX_CLR_BLACK, "Skipped: Movies.\n" );
		}

		if ( numFailed )
		{
			ConsoleWindowPrintf( XBX_CLR_RED, "%d Failures.\n", numFailed );
		}		
		ConsoleWindowPrintf( XBX_CLR_BLACK, "%d Files In Sync.\n", numSkipped );
		ConsoleWindowPrintf( XBX_CLR_BLACK, "%d Files Updated.\n", numUpdated );
		if ( g_bLocallySyncDVDPDBs )
		{
			ConsoleWindowPrintf( XBX_CLR_BLACK, "%d PDBs Copied To Local Disk.\n", iPDBCopyCount );
		}
		if ( numUpdated )
		{
			ConsoleWindowPrintf( XBX_CLR_BLACK, "%.2f MB Copied, %.2f seconds, %.2f MB/s.\n", numMBCopied, endTime - startTime, numMBCopied / ( endTime - startTime ) );
		}

		StackTranslation_ResetSymbolSearchPath();
	}

	delete pProgress;
	Sys_Free( pVersionDetailString );
	Sys_FreeScriptFile();
}

//-----------------------------------------------------------------------------
//	InstallDlg_GetChanges
//
//-----------------------------------------------------------------------------
bool InstallDlg_GetChanges( HWND hWnd )
{
	g_install_Selection = -1;
	for ( int i = 0; i < g_install_dvdImages.Count(); i++ )
	{
		int state = ListView_GetItemState( GetDlgItem( hWnd, IDC_INSTALL_LIST ), i, LVIS_FOCUSED|LVIS_SELECTED );
		if ( state == ( LVIS_FOCUSED|LVIS_SELECTED ) )
		{
			g_install_Selection = i;
			break;
		}
	}

	if ( g_install_bEmulateDialog && g_install_Selection != -1)
	{
		char szXGDPath[MAX_PATH];
		V_ComposeFileName( 
			g_install_dvdImages[g_install_Selection].installPath, 
			g_install_bEmulateLVImage ? "dvd_layout_lv.xgd" : "dvd_layout.xgd", 
			szXGDPath, 
			sizeof( szXGDPath ) );
		if ( !Sys_Exists( szXGDPath ) )
		{
			Sys_MessageBox( "Emulate Failure", "Missing DVD Layout File.\nFailed to open: '%s'", szXGDPath );
			return false;
		}

		if ( !g_bPublicTest && EmulateDlg_GetEmulatorProcessID() )
		{
			// Attempted to find all instances and auto-shut them down, using command line support of PID.
			// Process timing issues made this unreliable, only worked with wacky sleep() pauses.
			// Instead, force user to do it. Guarantees active instance IS running this XGD.
			Sys_MessageBox( "Emulate Failure", "'Game Disc Emulator' already running.\nYou must close all prior instances of the 'Game Disc Emulator'." );
			return false;
		}
	}

	return true;
}

//-----------------------------------------------------------------------------
//	SortDVDImages
//
//-----------------------------------------------------------------------------
int SortDVDImages( const dvdimage_t *pA, const dvdimage_t *pB )
{
	int sort;
	sort = pB->year - pA->year;
	if ( sort )
	{
		return sort;
	}

	sort = pB->month - pA->month;
	if ( sort )
	{
		return sort;
	}

	sort = pB->day - pA->day;
	if ( sort )
	{
		return sort;
	}

	sort = pB->hour - pA->hour;
	if ( sort )
	{
		return sort;
	}

	sort = pB->minute - pA->minute;
	if ( sort )
	{
		return sort;
	}

	return sort;
}

//-----------------------------------------------------------------------------
//	InstallDlg_BuildImageList
//
//-----------------------------------------------------------------------------
void InstallDlg_BuildImageList( 
CUtlVector< dvdimage_t> &imageList, 
BOOL bCandidatesOnly, 
BOOL bLowViolenceOnly, 
bool bForEmulationOnly, 
const char *pCurrentVersionString )
{
	// get list of DVD images
	char szPath[MAX_PATH];
	V_ComposeFileName( g_installPath, "DVD_*", szPath, sizeof( szPath ) );

	WIN32_FIND_DATA	childData;	
	WIN32_FIND_DATA	imageData;	
	HANDLE h = FindFirstFile( szPath, &childData );
	if ( h != INVALID_HANDLE_VALUE )
	{
		do
		{
			if ( !stricmp( childData.cFileName, "." ) || !stricmp( childData.cFileName, ".." ) )
			{
				continue;
			}
			if ( !( childData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
			{
				// skip files
				continue;
			}

			char szInstallPath[MAX_PATH];
			V_strncpy( szInstallPath, g_installPath, sizeof( szInstallPath ) );

			imageData = childData;

			V_AppendSlash( szInstallPath, sizeof( szInstallPath ) );
			V_strncat( szInstallPath, imageData.cFileName, sizeof( szInstallPath ) );

			// qualify dvd dirs that are images
			char szBooterPath[MAX_PATH];
			V_ComposeFileName( szInstallPath, "default.xex", szBooterPath, sizeof( szBooterPath ) );
			if ( !Sys_Exists( szBooterPath ) )
			{
				continue;
			}
			char szVersionPath[MAX_PATH];
			V_ComposeFileName( szInstallPath, "version.txt", szVersionPath, sizeof( szVersionPath ) );
			char *pVersionDetailString = NULL;
			if ( Sys_LoadFile( szVersionPath, (void**)&pVersionDetailString ) == -1 )
			{
				continue;
			}
			if ( !pVersionDetailString || !pVersionDetailString[0] )
			{
				// not allowing empty version files
				continue;
			}

			char szNotesPath[MAX_PATH];
			V_ComposeFileName( szInstallPath, "notes.txt", szNotesPath, sizeof( szNotesPath ) );
			char *pNotesString = NULL;
			bool bNotesExist = ( Sys_LoadFile( szNotesPath, (void**)&pNotesString ) != -1 );
			if ( !bNotesExist && ( bCandidatesOnly || bLowViolenceOnly ) )
			{
				// candidate images have notes
				continue;
			}

			// optional notes
			char szNotes[256];
			szNotes[0] = '\0';

			if ( bNotesExist && pNotesString )
			{
				if ( bCandidatesOnly && 
					!V_stristr( pNotesString, "xlsp" ) && 
					!V_stristr( pNotesString, "cert" ) &&
					!V_stristr( pNotesString, "sync me" ) &&
					!V_stristr( pNotesString, "candidate" ) &&
					!V_stristr( pNotesString, "this one" ) &&
					!V_stristr( pNotesString, "final" ) &&
					!V_stristr( pNotesString, "test" ) )
				{
					Sys_Free( pNotesString );
					continue;					
				}

				if ( bLowViolenceOnly && 
					!V_stristr( pNotesString, "LV" ) && 
					!V_stristr( pNotesString, "LowViolenece" ) &&
					!V_stristr( pNotesString, "Low Violence" ) )
				{
					Sys_Free( pNotesString );
					continue;					
				}

				char szToken[256];
				char *pCurrentNote = pNotesString;
				while ( 1 )
				{
					while ( *pCurrentNote )
					{
						// skip leading non-whitespace
						if ( isprint( *pCurrentNote ) )
						{
							break;
						}
						pCurrentNote++;
					}
					if ( *pCurrentNote )
					{				
						int noteLen;
						char *pCRLF = V_stristr( pCurrentNote, "\r\n" );
						if ( pCRLF )
						{
							noteLen = pCRLF - pCurrentNote;
							noteLen = min( noteLen, sizeof( szToken )-1 );
							V_memcpy( szToken, pCurrentNote, noteLen );
							szToken[noteLen] = '\0';

							// comments are messy, remove trailing whitespace
							int currentLen = noteLen;
							while ( currentLen > 0 )
							{
								char ch = szToken[currentLen-1];
								if ( isprint( ch ) && !isspace( ch ) )
								{
									break;
								}
								else
								{
									szToken[currentLen-1] = '\0';
								}
								currentLen--;
							}
						}
						else
						{
							V_strncpy( szToken, pCurrentNote, sizeof( szToken ) );
							noteLen = strlen( pCurrentNote );
						}
						pCurrentNote += noteLen;

						// assemble each line
						Sys_StripQuotesFromToken( szToken );
						if ( szNotes[0] && szToken[0] )
						{
							// add seperator
							V_strncat( szNotes, ", ", sizeof( szNotes ) );
						}
						V_strncat( szNotes, szToken, sizeof( szNotes ) );
					}
					else
					{
						break;
					}
				}
				Sys_Free( pNotesString );
			}

			dvdimage_t image;
	
			if ( pCurrentVersionString && !V_strcmp( pVersionDetailString, pCurrentVersionString ) )
			{
				// alter the string to show this is the current version
				char *pNewString = (char *)Sys_Alloc( 4 + strlen( pVersionDetailString ) + 1 );
				sprintf( pNewString, "*** %s", pVersionDetailString );
				Sys_Free( pVersionDetailString );
				pVersionDetailString = pNewString;
				image.bCurrent = true;
			}
			else
			{
				image.bCurrent = false;
			}

			char *pCRLF = V_stristr( pVersionDetailString, "\r\n" );
			if ( pCRLF )
			{
				*pCRLF = '\0';
			}

			int year = 0;
			int month = 0;
			int day = 0;
			int hour12 = 0;
			int hour24 = 0;
			int minute = 0;
			char timeOfDay[256];
			timeOfDay[0] = '\0';

			sscanf( imageData.cFileName, "DVD_%d_%d_%d_%d_%d_%s", &year, &month, &day, &hour12, &minute, timeOfDay );

			hour24 = hour12;
			const char *pTimeOfDay = "";
			const char *pInfoString = timeOfDay;
			if ( !V_strnicmp( timeOfDay, "PM", 2 ) )
			{
				if ( hour12 != 12 )
				{
					// 24 hour time for correct sorting
					hour24 += 12;
				}
				pInfoString += 2;
				pTimeOfDay = " PM";
			}
			else if ( !V_strnicmp( timeOfDay, "AM", 2 ) )
			{
				if ( hour12 == 12 )
				{
					// 24 hour time for correct sorting
					hour24 = 0;
				}
				pInfoString += 2;
				pTimeOfDay = " AM";
			}

			char szCommentBuff[128];
			if ( pInfoString[0] == '_' )
			{
				// optional info after AM/PM
				pInfoString++;
				V_snprintf( szCommentBuff, sizeof( szCommentBuff ), " (%s)", pInfoString );
			}
			else
			{
				szCommentBuff[0] = '\0';
			}

			// store as 24 hour for easier sorting
			image.year = year;
			image.month = month;
			image.day = day;
			image.hour = hour24;
			image.minute = minute;

			V_snprintf( image.szString, sizeof( image.szString ), "%2.2d/%2.2d/%4.4d %2.2d:%2.2d%s%s", month, day, year, hour12, minute, pTimeOfDay, szCommentBuff );
			image.installPath = szInstallPath;
			image.versionDetailString = pVersionDetailString;
			image.notesString = szNotes;

			char szBuildLogPath[MAX_PATH];
			V_ComposeFileName( szInstallPath, "dvdlog.txt", szBuildLogPath, sizeof( szBuildLogPath ) );
			image.buildLogPath = szBuildLogPath;

			imageList.AddToTail( image );
			Sys_Free( pVersionDetailString );
		}
		while ( FindNextFile( h, &childData ) );
		FindClose( h );
	}

	// current image will be at head
	imageList.Sort( SortDVDImages );
}

//-----------------------------------------------------------------------------
//	InstallDlg_Populate
//
//-----------------------------------------------------------------------------
void InstallDlg_Populate( HWND hWnd )
{
	HWND hWndListView = GetDlgItem( hWnd, IDC_INSTALL_LIST );
	ListView_DeleteAllItems( hWndListView );

	const char *pCurrentVersionString;
	if ( !g_install_bEmulateDialog )
	{
		pCurrentVersionString = GetCurrentImageVersionString();
	}
	else
	{
		pCurrentVersionString = GetLocalImageVersionString();
	}

	g_install_dvdImages.Purge();
	InstallDlg_BuildImageList( 
		g_install_dvdImages, 
		g_install_bShowCandidatesOnly, 
		( g_install_bEmulateDialog ? g_install_bEmulateLVImage : false ),
		g_install_bEmulateDialog, 
		pCurrentVersionString );

	for ( int i = 0; i < g_install_dvdImages.Count(); i++ )
	{
		// setup and insert at end of list
		LVITEM	lvi;
		memset( &lvi, 0, sizeof( lvi ) );
		lvi.mask = LVIF_TEXT | LVIF_PARAM | LVIF_STATE; 
		lvi.iItem = i;
		lvi.iSubItem = 0;
		lvi.state = 0; 
		lvi.stateMask = 0;
		lvi.pszText = LPSTR_TEXTCALLBACK;  
		lvi.lParam = (LPARAM)i;

		ListView_InsertItem( hWndListView, &lvi );
	}

	if ( g_install_dvdImages.Count() )
	{
		ListView_SetItemState( hWndListView, 0, LVIS_SELECTED|LVIS_FOCUSED, LVIS_SELECTED|LVIS_FOCUSED );
	}
}


//-----------------------------------------------------------------------------
//	InstallDlg_ViewLog
//
//-----------------------------------------------------------------------------
void InstallDlg_ViewLog( HWND hWnd )
{
	// get current selection
	int selection = -1;
	for ( int i = 0; i < g_install_dvdImages.Count(); i++ )
	{
		int state = ListView_GetItemState( GetDlgItem( hWnd, IDC_INSTALL_LIST ), i, LVIS_FOCUSED|LVIS_SELECTED );
		if ( state == ( LVIS_FOCUSED|LVIS_SELECTED ) )
		{
			selection = i;
			break;
		}
	}

	if ( selection == -1 )
	{
		// no selection or empty
		return;
	}

	const char *pBuildLogPath = g_install_dvdImages[selection].buildLogPath.String();
	if ( !pBuildLogPath[0] )
	{
		Sys_MessageBox( CFmtStr( "Image: %s", g_install_dvdImages[selection].szString ), "No Build Log Found At:\n%s", g_install_dvdImages[selection].installPath.String() );
		return;
	}

	// form a proper command line for the new process
	char szCommandLine[MAX_PATH];
	V_snprintf( szCommandLine, sizeof( szCommandLine ), "\"%s\" \"%s\"", "notepad.exe", pBuildLogPath );

	STARTUPINFO si;
	memset( &si, 0, sizeof si );
	si.cb = sizeof( si );

	PROCESS_INFORMATION pi;
	if ( !CreateProcess( NULL, szCommandLine, NULL, NULL, FALSE, DETACHED_PROCESS, NULL, NULL, &si, &pi ) )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Failed to launch: %s\n", szCommandLine );
	}
}

//-----------------------------------------------------------------------------
//	InstallDlg_Setup
//
//-----------------------------------------------------------------------------
void InstallDlg_Setup( HWND hWnd )
{
	g_install_Selection = -1;
	g_install_bForceSync = false;
	g_install_bCleanTarget = false;

	CheckDlgButton( hWnd, IDC_INSTALL_CANDIDATES, g_install_bShowCandidatesOnly ? BST_CHECKED : BST_UNCHECKED );
	CheckDlgButton( hWnd, IDC_INSTALL_SYNCLV, g_install_bSyncLV ? BST_CHECKED : BST_UNCHECKED );
	CheckDlgButton( hWnd, IDC_INSTALL_SYNCLANGUAGES, g_install_bSyncLanguages ? BST_CHECKED : BST_UNCHECKED );
	CheckDlgButton( hWnd, IDC_INSTALL_SYNCMOVIES, g_install_bSyncMovies ? BST_CHECKED : BST_UNCHECKED );
	CheckDlgButton( hWnd, IDC_INSTALL_CACHELOCALLY, g_install_bCacheLocally ? BST_CHECKED : BST_UNCHECKED );
	CheckDlgButton( hWnd, IDC_INSTALL_CACHEEXACTIMAGE, g_install_bCacheExactImage ? BST_CHECKED : BST_UNCHECKED );

	HWND hWndListView = GetDlgItem( hWnd, IDC_INSTALL_LIST );

	// initialize columns
	LVCOLUMN lvc; 
	memset( &lvc, 0, sizeof( lvc ) );
	lvc.mask = LVCF_FMT|LVCF_WIDTH|LVCF_TEXT|LVCF_SUBITEM; 

	lvc.iSubItem = 0;
	lvc.fmt = LVCFMT_LEFT;
	lvc.cx = 150;
	lvc.pszText = ( LPSTR )"Date Built:";
	ListView_InsertColumn( hWndListView, 0, &lvc );

	lvc.iSubItem = 0;
	lvc.fmt = LVCFMT_LEFT;
	lvc.cx = 250;
	lvc.pszText = ( LPSTR )"Notes:";
	ListView_InsertColumn( hWndListView, 1, &lvc );

	lvc.iSubItem = 0;
	lvc.fmt = LVCFMT_LEFT;
	lvc.cx = 500;
	lvc.pszText = ( LPSTR )"Perforce Changelist:";
	ListView_InsertColumn( hWndListView, 2, &lvc );

	ListView_SetBkColor( hWndListView, g_backgroundColor );
	ListView_SetTextBkColor( hWndListView, g_backgroundColor );
	ListView_SetTextColor( hWndListView, g_textColor );

	DWORD style = LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES;
	ListView_SetExtendedListViewStyleEx( hWndListView, style, style );

	InstallDlg_Populate( hWnd );
}

//-----------------------------------------------------------------------------
//	InstallDlg_Proc
//
//-----------------------------------------------------------------------------
BOOL CALLBACK InstallDlg_Proc( HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam ) 
{ 
	switch ( message ) 
	{ 
	case WM_INITDIALOG:
		InstallDlg_Setup( hWnd );
		return ( TRUE );

	case WM_NOTIFY:
		switch ( ( ( LPNMHDR )lParam )->code )
		{
		case LVN_GETDISPINFO:
			NMLVDISPINFO* plvdi;
			plvdi = (NMLVDISPINFO*)lParam;
			int item = (int)plvdi->item.lParam;
			switch ( plvdi->item.iSubItem )
			{
			case 0:
				plvdi->item.pszText = g_install_dvdImages[item].szString;
				return TRUE;
			case 1:
				plvdi->item.pszText = (LPSTR)g_install_dvdImages[item].notesString.String();
				return TRUE;
			case 2:
				plvdi->item.pszText = (LPSTR)g_install_dvdImages[item].versionDetailString.String();
				return TRUE;
			}
		}
		break;

	case WM_COMMAND: 
		switch ( LOWORD( wParam ) ) 
		{
			case IDC_OK: 
				if ( InstallDlg_GetChanges( hWnd ) )
				{
					EndDialog( hWnd, wParam );
				}
				return ( TRUE ); 

			case IDC_INSTALL_VIEWLOG:
				InstallDlg_ViewLog( hWnd );
				return TRUE;

			case IDC_INSTALL_SYNCLANGUAGES:
				g_install_bSyncLanguages = IsDlgButtonChecked( hWnd, IDC_INSTALL_SYNCLANGUAGES ) != 0;
				break;

			case IDC_INSTALL_SYNCMOVIES:
				g_install_bSyncMovies = IsDlgButtonChecked( hWnd, IDC_INSTALL_SYNCMOVIES ) != 0;
				break;

			case IDC_INSTALL_SYNCLV:
				g_install_bSyncLV = IsDlgButtonChecked( hWnd, IDC_INSTALL_SYNCLV ) != 0;

			case IDC_INSTALL_CACHELOCALLY:
				g_install_bCacheLocally = IsDlgButtonChecked( hWnd, IDC_INSTALL_CACHELOCALLY ) != 0;
				break;

			case IDC_INSTALL_CACHEEXACTIMAGE:
				g_install_bCacheExactImage = IsDlgButtonChecked( hWnd, IDC_INSTALL_CACHEEXACTIMAGE ) != 0;
				break;

			case IDC_INSTALL_FORCESYNC:
				g_install_bForceSync = IsDlgButtonChecked( hWnd, IDC_INSTALL_FORCESYNC ) != 0;
				break;

			case IDC_INSTALL_CLEANTARGET:
				g_install_bCleanTarget = IsDlgButtonChecked( hWnd, IDC_INSTALL_CLEANTARGET ) != 0;
				break;

			case IDC_EMULATE_LOWVIOLENCE:
				g_install_bEmulateLVImage = IsDlgButtonChecked( hWnd, IDC_EMULATE_LOWVIOLENCE ) != 0;
			case IDC_INSTALL_CANDIDATES:
				g_install_bShowCandidatesOnly = IsDlgButtonChecked( hWnd, IDC_INSTALL_CANDIDATES ) != 0;
			case IDC_INSTALL_REFRESH:
				InstallDlg_Populate( hWnd );
				return TRUE;

			case IDCANCEL:
			case IDC_CANCEL: 
				EndDialog( hWnd, wParam );
				return ( TRUE ); 
		}
		break; 
	}
	return ( FALSE ); 
}

//-----------------------------------------------------------------------------
//	InstallDlg_Open
//
//-----------------------------------------------------------------------------
void InstallDlg_Open( void )
{
	g_install_bEmulateDialog = false;

	int result = DialogBox( g_hInstance, MAKEINTRESOURCE( IDD_INSTALL ), g_hDlgMain, ( DLGPROC )InstallDlg_Proc );
	if ( LOWORD( result ) == IDC_OK && g_install_Selection != -1 )
	{
		// iterate the sorted image list until current image found
		// newer images are at top, older images at bottom
		int iIndex;
		for ( iIndex = 0; iIndex < g_install_dvdImages.Count(); iIndex++ )
		{
			if ( g_install_dvdImages[iIndex].bCurrent )
			{
				break;
			}
		}
		if ( iIndex == g_install_dvdImages.Count() )
		{
			// no current image found
			// do the safest paranoid thing
			// DISABLED, this caused too much grief as daily images get purged
			// g_install_bForceSync = true;
		}
		else if ( g_install_Selection > iIndex )
		{
			// rolling back in time, user selected an older image
			// must force sync to ensure an older image is copied as-is
			g_install_bForceSync = true;
		}

		InstallDlg_InstallImage( 
			g_install_dvdImages[g_install_Selection].installPath.String(),
			g_targetPath,
			true,
			g_install_bForceSync,
			g_install_bCleanTarget,
			( g_install_bSyncLanguages != 0 ),
			( g_install_bSyncMovies != 0 ),
			( g_install_bSyncLV != 0 ) );

		UpdateCurrentImageVersionString();
	}

	// persist, regardless of ok/cancel
	Sys_SetRegistryInteger( "install_showcandidatesonly", g_install_bShowCandidatesOnly );
	Sys_SetRegistryInteger( "install_sync_lv", g_install_bSyncLV );
	Sys_SetRegistryInteger( "install_sync_languages", g_install_bSyncLanguages );
	Sys_SetRegistryInteger( "install_sync_movies", g_install_bSyncMovies );

	g_install_dvdImages.Purge();
}

//-----------------------------------------------------------------------------
// InstallDlg_ImagePollTimerProc
//
//-----------------------------------------------------------------------------
void InstallDlg_ImagePollTimerProc( HWND hwnd, UINT_PTR idEvent )
{
	static BOOL busy;

	if ( !g_bNotifyOnNewImage )
	{
		return;
	}

	if ( busy )
	{
		// not ready for new tick
		return;
	}

	// no more ticks until ready
	busy = TRUE;

	// get the quick image list, no detail
	CUtlVector< dvdimage_t> imageList;
	InstallDlg_BuildImageList( imageList, false, false, false, NULL );
	
	if ( imageList.Count() )
	{
		// first image is latest, check against last known image
		if ( V_stricmp( imageList[0].szString, g_install_LastKnownImageName ) )
		{
			V_strncpy( g_install_LastKnownImageName, imageList[0].szString, sizeof( g_install_LastKnownImageName ) );
			Sys_SetRegistryString( "install_LastKnownImageName", g_install_LastKnownImageName );

			ConsoleWindowPrintf( XBX_CLR_LTGREEN, "********************************************************\n" );
			ConsoleWindowPrintf( XBX_CLR_PURPLE, "A New DVD Image Has Been Detected: %s\n", imageList[0].szString );
			ConsoleWindowPrintf( XBX_CLR_PURPLE, "%s\n", imageList[0].versionDetailString.String() );
			ConsoleWindowPrintf( XBX_CLR_LTGREEN, "********************************************************\n" );

			FLASHWINFO flashWInfo = { sizeof( FLASHWINFO ), g_hDlgMain, FLASHW_ALL|FLASHW_TIMERNOFG, 5, 250 };
			FlashWindowEx( &flashWInfo );
		}
	}	

	busy = FALSE;
}

//-----------------------------------------------------------------------------
//	InstallDlg_Init
//
//-----------------------------------------------------------------------------
bool InstallDlg_Init( void )
{
	Sys_GetRegistryString( "install_LastKnownImageName", g_install_LastKnownImageName, "", sizeof( g_install_LastKnownImageName ) );

	// candidates to play test mode state, playtesters will see this on unless they explicitly disable it
	Sys_GetRegistryInteger( "install_showcandidatesonly", g_playtestMode, g_install_bShowCandidatesOnly );

	// sync options, can ignore large portions of install, as desired
	Sys_GetRegistryInteger( "install_sync_lv", true, g_install_bSyncLV );
	Sys_GetRegistryInteger( "install_sync_languages", true, g_install_bSyncLanguages );
	Sys_GetRegistryInteger( "install_sync_movies", true, g_install_bSyncMovies );
	Sys_GetRegistryInteger( "install_cache_locally", true, g_install_bCacheLocally );
	Sys_GetRegistryInteger( "install_cache_exact_image", true, g_install_bCacheExactImage );

	if ( !g_install_ImagePollTimer )
	{
		UINT_PTR timer = TIMERID_IMAGEPOLL;
		g_install_ImagePollTimer = SetTimer( g_hDlgMain, timer, 5*60*1000, NULL );
	}

	return true;
}

//-----------------------------------------------------------------------------
//	InstallDlg_Shutdown
//
//-----------------------------------------------------------------------------
void InstallDlg_Shutdown( void )
{
	if ( g_install_ImagePollTimer )
	{
		UINT_PTR timer = TIMERID_IMAGEPOLL;
		KillTimer( g_hDlgMain, timer );
		g_install_ImagePollTimer = NULL;
	}
}

//-----------------------------------------------------------------------------
//	EmulateDlg_EmulateImage
// 
//-----------------------------------------------------------------------------
bool EmulateDlg_EmulateImage( const char *pInstallPath, bool bInstallIsLocal, bool bLowViolence )
{
	char szXGDPath[MAX_PATH];

	if ( bInstallIsLocal )
	{
		V_ComposeFileName( 
			pInstallPath, 
			bLowViolence ? "dvd_local_layout_lv.xgd" : "dvd_local_layout.xgd", 
			szXGDPath, 
			sizeof( szXGDPath ) );
	}
	else
	{
		V_ComposeFileName( 
			pInstallPath, 
			bLowViolence ? "dvd_layout_lv.xgd" : "dvd_layout.xgd", 
			szXGDPath, 
			sizeof( szXGDPath ) );
	}

	if ( !Sys_Exists( szXGDPath ) )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Cannot find '%s'\n", szXGDPath );
		return false;
	}

	if ( !g_bPublicTest && EmulateDlg_GetEmulatorProcessID() )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "You must close all prior instances of the 'Game Disc Emulator'.\n" );
		return false;
	}

	STARTUPINFO si;
	si.cb = sizeof( si );
	memset( &si, 0, sizeof si );

	// form the absolute path to xbEmulate.exe, based on expected XEDK environment var
	char szXEDKPath[MAX_PATH];
	if ( !GetEnvironmentVariable( "XEDK", szXEDKPath, sizeof( szXEDKPath ) ) )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Missing XEDK Environment Variable. Xbox 360 XDK not installed properly!\n" );
		return false;
	}
	char szToolPath[MAX_PATH];
	V_ComposeFileName( szXEDKPath, "bin\\win32\\xbemulate.exe", szToolPath, sizeof( szToolPath ) );

	// form a proper command line for the new process
	char szCommandLine[MAX_PATH*4];

	PROCESS_INFORMATION pi;
	memset( &pi, 0, sizeof pi );

	V_snprintf( szCommandLine, sizeof( szCommandLine ), "\"%s\" /media \"%s\" /emulate start", szToolPath, szXGDPath );
	if ( !CreateProcess( NULL, szCommandLine, NULL, NULL, FALSE, DETACHED_PROCESS, NULL, NULL, &si, &pi ) )
	{
		ConsoleWindowPrintf( XBX_CLR_RED, "Failed to launch: %s\n", szCommandLine );
		return false;
	}

	return true;
}

void EmulateDlg_Open( void )
{
	g_install_bEmulateDialog = true;

	int result = DialogBox( g_hInstance, MAKEINTRESOURCE( IDD_EMULATE ), g_hDlgMain, ( DLGPROC )InstallDlg_Proc );
	if ( LOWORD( result ) == IDC_OK && g_install_Selection != -1 )
	{
		const char *pInstallTargetPath;
		if ( g_install_bCacheLocally )
		{
			pInstallTargetPath = "c:\\dvd_l4d2";

			if ( g_install_bCacheExactImage && EmulateDlg_GetEmulatorProcessID() )
			{
				ConsoleWindowPrintf( XBX_CLR_RED, "Cannot clear out emulator image cache due to open file references.\n" );
				ConsoleWindowPrintf( XBX_CLR_RED, "You must close all prior instances of the 'Game Disc Emulator'.\n" );
				return;
			}

			InstallDlg_InstallImage( 
				g_install_dvdImages[g_install_Selection].installPath.String(),
				pInstallTargetPath,
				false,
				false,
				( g_install_bCacheExactImage != 0 ),
				true,
				true,
				true );

			// the layouts won't copy, do it manually
			char szSourceXGDPath[MAX_PATH];
			char szTargetXGDPath[MAX_PATH];

			// place the XGDs in the image
			V_ComposeFileName( g_install_dvdImages[g_install_Selection].installPath.String(), "dvd_local_layout.xgd", szSourceXGDPath, sizeof( szSourceXGDPath ) );
			V_ComposeFileName( pInstallTargetPath, "dvd_local_layout.xgd", szTargetXGDPath, sizeof( szTargetXGDPath ) );
			FileSyncToAny( szSourceXGDPath, szTargetXGDPath, false, FSYNC_IFNEWEROROLDER, true, false );

			V_ComposeFileName( g_install_dvdImages[g_install_Selection].installPath.String(), "dvd_local_layout_lv.xgd", szSourceXGDPath, sizeof( szSourceXGDPath ) );
			V_ComposeFileName( pInstallTargetPath, "dvd_local_layout_lv.xgd", szTargetXGDPath, sizeof( szTargetXGDPath ) );
			FileSyncToAny( szSourceXGDPath, szTargetXGDPath, false, FSYNC_IFNEWEROROLDER, true, false );
		}
		else
		{
			pInstallTargetPath = g_install_dvdImages[g_install_Selection].installPath.String();
		}

		EmulateDlg_EmulateImage( 
			pInstallTargetPath,
			( g_install_bCacheLocally != 0 ),
			( g_install_bEmulateLVImage != 0 ) );
	}

	Sys_SetRegistryInteger( "install_showcandidatesonly", g_install_bShowCandidatesOnly );
	Sys_SetRegistryInteger( "install_cache_locally", g_install_bCacheLocally );
	Sys_SetRegistryInteger( "install_cache_exact_image", g_install_bCacheExactImage );

	g_install_dvdImages.Purge();
}
