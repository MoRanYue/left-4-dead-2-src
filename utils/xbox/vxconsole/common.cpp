//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
//	COMMON.CPP
//
//	Common/Misc specialized support routines not uniquely owned.
//=====================================================================================//
#include "vxconsole.h"

vprofState_e	g_vprof_state = VPROF_OFF;
char			g_szVersionString[MAX_PATH];

const char *GetCurrentImageVersionString( void )
{
	return g_szVersionString;
}

const char *UpdateCurrentImageVersionString( void )
{
	// determine current image
	// find expected version.txt at Xbox target
	g_szVersionString[0] = '\0';

	char szVersionPath[MAX_PATH];
	V_ComposeFileName( g_targetPath, "version.txt", szVersionPath, sizeof( szVersionPath ) );
	int fileSize;
	char *pVersionDetailString;
	if ( LoadTargetFile( szVersionPath, &fileSize, (void**)&pVersionDetailString ) )
	{
		if ( pVersionDetailString && pVersionDetailString[0] )
		{
			V_strncpy( g_szVersionString, pVersionDetailString, sizeof( g_szVersionString ) );
		}
		Sys_Free( pVersionDetailString );	
	}

	// set the image version
	unsigned int nVersion = 0;
	const char *pVersionNumber = StringAfterPrefix( g_szVersionString, "Change " );
	if ( pVersionNumber )
	{
		nVersion = atoi( pVersionNumber );
	}
	SetImageVersion( nVersion );

	return g_szVersionString;
}

const char *GetLocalImageVersionString( void )
{
	static char szLocalVersionString[MAX_PATH];

	// determine current image
	// find expected version.txt at cache target
	szLocalVersionString[0] = '\0';

	char szVersionPath[MAX_PATH];
	V_ComposeFileName( "c:\\dvd_l4d2", "version.txt", szVersionPath, sizeof( szVersionPath ) );
	char *pVersionDetailString;
	if ( Sys_LoadFile( szVersionPath, (void**)&pVersionDetailString, false ) > 0 )
	{
		if ( pVersionDetailString && pVersionDetailString[0] )
		{
			V_strncpy( szLocalVersionString, pVersionDetailString, sizeof( szLocalVersionString ) );
		}
		Sys_Free( pVersionDetailString );	
	}

	return szLocalVersionString;
}



void FormatImageVersionString( const char *pVersion, char *pOutString, int outSize ) 
{
	char szString[MAX_PATH];
	szString[0] = '\0';
	
	// first line is P4 info
	// second line is time/date (possibly not present)
	const char *pDVD = V_stristr( pVersion, "DVD_" );
	if ( pDVD )
	{		
		int year = 0;
		int month = 0;
		int day = 0;
		int hour12 = 0;
		int minute = 0;
		char timeOfDay[256];
		timeOfDay[0] = '\0';
		sscanf( pDVD, "DVD_%d_%d_%d_%d_%d_%s", &year, &month, &day, &hour12, &minute, timeOfDay );
		V_snprintf( szString, sizeof( szString ), "%2.2d/%2.2d/%4.4d %2.2d:%2.2d %s ", month, day, year, hour12, minute, timeOfDay );
	}
	
	// append the p4 info and remove CRLF
	V_strncat( szString, pVersion, sizeof( szString ) );
	char *pCRLF = V_stristr( szString, "\r\n" );
	if ( pCRLF )
	{
		*pCRLF = '\0';
	}

	V_strncpy( pOutString, szString, outSize );
}

//-----------------------------------------------------------------------------
//	NotImplementedYet
//
//-----------------------------------------------------------------------------
void NotImplementedYet()
{
	Sys_MessageBox( "Attention!", "Sorry, Not Implemented Yet." );
}

//-----------------------------------------------------------------------------
//	VProf_GetState
//
//-----------------------------------------------------------------------------
vprofState_e VProf_GetState()
{
	return g_vprof_state;
}

//-----------------------------------------------------------------------------
//	VProf_Enable
//
//	Coordinates multiple vprof commands for proper exclusion
//-----------------------------------------------------------------------------
void VProf_Enable( vprofState_e state )
{
	char	commandString[256];

	switch ( state )
	{
		case VPROF_CPU:
			strcpy( commandString, "vprof_off ; vprof_on ; vx_vprof_update cpu" );
			break;

		case VPROF_TEXTURE:
			strcpy( commandString, "vprof_off ; vprof_on ; vx_vprof_update texture" );
			break;

		case VPROF_TEXTUREFRAME:
			strcpy( commandString, "vprof_off ; vprof_on ; vx_vprof_update texture_frame" );
			break;

		default:
			state = VPROF_OFF;
			strcpy( commandString, "vprof_off" );
			break;

	}

	// track state
	if ( g_vprof_state != state )
	{
		g_vprof_state = state;

		// do command
		ProcessCommand( commandString );

		// update all the dependant titles
		CpuProfile_SetTitle();
		TexProfile_SetTitle();
	}
}

// the directory on the file server where log files are contained
static char g_FileserverPlaytestLogFileName[MAX_PATH];
static bool MakePlaytestLogFilePath( char * RESTRICT outPath, const int outLen )
{
	Assert( outLen > 0 );

	// get the time
	time_t ltime;
	time( &ltime );
	tm * RESTRICT pTime = localtime( &ltime );
	if ( g_xboxName[0] )
	{
		V_snprintf( outPath, outLen, 
			"%s\\logs\\%s\\%2.2d_%2.2d_%2.2d__%2.2d_%2.2d_%2.2d\\", 
			g_installPath, g_xboxName,
			pTime->tm_mon + 1, pTime->tm_mday, pTime->tm_year % 100, 
			pTime->tm_hour, pTime->tm_min, pTime->tm_sec ); 
		return true;
	}															

	if ( outLen > 0 )
	{
		outPath[0] = 0;
	}

	return false;
}

// Try to get a handle to the vxconsole log file,
// if in testing log mode. We will log both here
// and (elsewhere) to local disk.
FILE *GetPlaytestFileserverLogFile( void )
{
	char szLogPath[MAX_PATH];
	char szLogName[MAX_PATH];

	// if a log file has been opened on the file server already, return that.
	if ( g_FileserverPlaytestLogFileName[0] != 0 )
	{
		V_snprintf( szLogName, sizeof( szLogName ), "vxconsole_%s.log", g_xboxTargetName ); 
		V_ComposeFileName( g_FileserverPlaytestLogFileName, szLogName, szLogPath, sizeof( szLogPath ) );
		return fopen( szLogPath, "at+" );
	}

	return NULL;
}

FILE *GetPlaytestLocalLogFile( void )
{
	char szLogPath[MAX_PATH];
	char szLogName[MAX_PATH];

	V_snprintf( szLogName, sizeof( szLogName ), "vxconsole_%s.log", g_xboxTargetName ); 
	V_ComposeFileName( g_localPath, szLogName, szLogPath, sizeof( szLogPath ) );

	return fopen( szLogPath, "at+" );
}

// Call this function to cause the playtest log to start
// appearing on the fileserver rather than locally.
// If this fails, subsequent calls to HasFileserverLogDir() will return false.
void InitiateLoggingPlaytestToFileserver()
{
	if ( MakePlaytestLogFilePath( g_FileserverPlaytestLogFileName, sizeof( g_FileserverPlaytestLogFileName ) ) )
	{
		Sys_CreatePath( g_FileserverPlaytestLogFileName );
	}
}

void OnPlaytestModeChange( bool bTurnedOn )
{
	// if the button was just turned on, and we are already connected, turn on logging.
	if ( bTurnedOn && g_connectedToApp )
	{
		InitiateLoggingPlaytestToFileserver();
	}
}

void DrawHelper( HDC hdc, RECT *clientRect, pfnDraw drawFunc )
{
	HDC dcMemory = CreateCompatibleDC( hdc );
	HBITMAP bmMemory = CreateCompatibleBitmap( hdc, clientRect->right - clientRect->left, clientRect->bottom - clientRect->top );
	HBITMAP bmOld = (HBITMAP)SelectObject( dcMemory, bmMemory );

	HBRUSH br = CreateSolidBrush( g_backgroundColor );
	RECT fill;
	fill.left = fill.top = 0;
	fill.right = clientRect->right - clientRect->left;
	fill.bottom = clientRect->bottom - clientRect->top;
	FillRect( dcMemory, &fill, br );
	DeleteObject( br );

	(*drawFunc)( dcMemory, &fill );

	BitBlt( hdc, clientRect->left, clientRect->top, clientRect->right - clientRect->left, clientRect->bottom - clientRect->top, dcMemory, 0, 0, SRCCOPY );

	SelectObject( dcMemory, bmOld );
	DeleteObject( bmMemory );

	DeleteObject( dcMemory );
}


