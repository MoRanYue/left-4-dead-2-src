//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: Xbox console link
//
//=====================================================================================//

#include "xbox/xbox_console.h"
#include "xbox/xbox_vxconsole.h"
#include "tier0/threadtools.h"
#include "tier0/tslist.h"
#include "tier0/ICommandLine.h"
#include "tier0/stacktools.h"
#include <xbdm.h>

#include "tier0/memdbgon.h"

// all redirecting funneled here, stop redirecting in this module only
#undef OutputDebugStringA

#pragma comment( lib, "xbdm.lib" )

struct DebugString_t
{
	unsigned int	color;
	char			*pString;
};

#define XBX_DBGCOMMANDPREFIX	"XCMD"
#define XBX_DBGRESPONSEPREFIX	"XACK"
#define XBX_DBGPRINTPREFIX		"XPRT"
#define XBX_DBGCOLORPREFIX		"XCLR"
#define XBX_DBGBINARYPREFIX		"XBIN"
#define XBX_DBGSETMEMPREFIX		"XSTM"

#define XBX_MAX_RCMDLENGTH		256
#define XBX_MAX_MESSAGE			2048

CThreadFastMutex				g_xbx_dbgChannelMutex;
CThreadFastMutex				g_xbx_dbgCommandHandlerMutex;
CThreadFastMutex				g_xbx_dbgSetMemoryHandlerMutex;
static char						g_xbx_dbgRemoteBuf[XBX_MAX_RCMDLENGTH];
static HANDLE					g_xbx_dbgValidEvent;
static HANDLE					g_xbx_dbgCmdCompleteEvent;
bool							g_xbx_bUseVXConsoleOutput = true;
bool							g_xbx_bDoSyncOutput;
static ThreadHandle_t			g_xbx_hDebugThread;
CTSQueue<DebugString_t>			g_xbx_DebugStringQueue;
extern CInterlockedInt			g_xbx_numProfileCounters;
extern unsigned int				g_xbx_profileCounters[];
extern char						g_xbx_profileName[];
int								g_xbx_freeMemory;

_inline bool XBX_NoXBDM()			{ return false; }

static CXboxConsole XboxConsole;

DLL_EXPORT IXboxConsole *GetConsoleInterface()
{
	return &XboxConsole;
}

// local version of this since we dont' have tier1 available.
static void local_strncpy( char *pDest, char const *pSrc, int maxLen )
{
	Assert( maxLen >= 0 );
	AssertValidWritePtr( pDest, maxLen );
	AssertValidStringPtr( pSrc );

	strncpy( pDest, pSrc, maxLen );
	if ( maxLen > 0 )
	{
		pDest[maxLen-1] = 0;
	}
}

#define COPY_ALL_CHARACTERS -1
//-----------------------------------------------------------------------------
// Purpose: If COPY_ALL_CHARACTERS == max_chars_to_copy then we try to add the whole pSrc to the end of pDest, otherwise
//  we copy only as many characters as are specified in max_chars_to_copy (or the # of characters in pSrc if thats's less).
// Input  : *pDest - destination buffer
//			*pSrc - string to append
//			destBufferSize - sizeof the buffer pointed to by pDest
//			max_chars_to_copy - COPY_ALL_CHARACTERS in pSrc or max # to copy
// Output : char * the copied buffer
//-----------------------------------------------------------------------------
// local version of this since we dont' have tier1 available.
static char *local_strncat(char *pDest, const char *pSrc, size_t destBufferSize, int max_chars_to_copy = COPY_ALL_CHARACTERS )
{
	size_t charstocopy = (size_t)0;

	Assert( destBufferSize >= 0 );
	AssertValidStringPtr( pDest);
	AssertValidStringPtr( pSrc );

	size_t len = strlen(pDest);
	size_t srclen = strlen( pSrc );
	if ( max_chars_to_copy <= COPY_ALL_CHARACTERS )
	{
		charstocopy = srclen;
	}
	else
	{
		charstocopy = (size_t)min( max_chars_to_copy, (int)srclen );
	}

	if ( len + charstocopy >= destBufferSize )
	{
		charstocopy = destBufferSize - len - 1;
	}

	if ( !charstocopy )
	{
		return pDest;
	}

	char *pOut = strncat( pDest, pSrc, charstocopy );
	pOut[destBufferSize-1] = 0;
	return pOut;
}

static unsigned int GetBestColor( unsigned int color )
{
	// non pure colors don't translate well - find closest pure hue
	unsigned int bestColor = color;
	int r = ( bestColor & 0xFF );
	int g = ( bestColor >> 8 ) & 0xFF;
	int b = ( bestColor >> 16 ) & 0xFF;
	if ( ( r && r != 255 ) || ( g && g != 255 ) || ( b && b != 255 ) )
	{
		int r0, g0, b0;
		unsigned int minDist = 0xFFFFFFFF;
		for ( int i=0; i<8; i++ )
		{
			r0 = g0 = b0 = 0;
			if ( i&4 )
				r0 = 255;
			if ( i&2 )
				g0 = 255;
			if ( i&1 )
				b0 = 255;
			unsigned int d = ( r-r0 )*( r-r0 ) + ( g-g0 )*( g-g0 ) + ( b-b0 )*( b-b0 );
			if ( minDist > d )
			{
				minDist = d;
				bestColor = XMAKECOLOR( r0, g0, b0 );
			}
		}
	}
	return bestColor;	
}

//-----------------------------------------------------------------------------
//	This level deals with buffering lines that don't have newlines.
//  FIXME: This could be simplified tremendously since we are gettting at most one line as input.  Would rather keep it stable at this point.
//-----------------------------------------------------------------------------
static void OutputSingleLineToDevice( unsigned int color, const char *pString, bool bHasNewlineAtEnd )
{
	const char cPrintPrefix[] = XBX_DBGPRINTPREFIX "!";
	const char cColorPrefix[] = XBX_DBGCOLORPREFIX;
	const char cColorEncoding[] = "[12345678]";
	const size_t cPrintPrefixLength = sizeof( cPrintPrefix ) - 1;
	const size_t cColorPrefixLength = sizeof( cColorPrefix ) - 1;
	const size_t cColorEncodingLength = sizeof( cColorEncoding ) - 1;
	const size_t cMaxPrintLength = XBX_MAX_RCMDLENGTH;

	// Data from last call that is waiting for a newline before printing.
	static char strAccumulate[cPrintPrefixLength + cColorPrefixLength + cColorEncodingLength + cMaxPrintLength] = XBX_DBGPRINTPREFIX "!" XBX_DBGCOLORPREFIX "[12345678]";
	static size_t iWriteIndex = 0;
	char *const pColorWrite = strAccumulate + cPrintPrefixLength + cColorPrefixLength;
	char *const pStringWrite = pColorWrite + cColorEncodingLength;
	
	// non pure colors don't translate well - find closest pure hue
	unsigned int bestColor = GetBestColor( color );
	static unsigned int colorLeftOver = 0x12345678; //color of leftover

	if( bestColor != colorLeftOver ) //change of color
	{
#if 0 //flushing on color change might not be the best idea
		if( iWriteIndex > 0 ) //flush what's already there
		{	
			DmSendNotificationString( strAccumulate ); //Send it

			// Clear out the accumulation buffer
			pStringWrite[0] = '\0';
			iWriteIndex = 0;
		}
#endif		
		
		// update encoded color
		char szNewColor[12];
		sprintf( szNewColor, "%8.8x", bestColor );
		memcpy( pColorWrite + 1, szNewColor, 8 ); //leave the rest of the string intact

		colorLeftOver = bestColor;
	}

	int iSize = strlen( pString );
	if( (iSize + iWriteIndex) >= cMaxPrintLength ) //overflow
	{
		if( iWriteIndex > 0 ) //flush what's already there
		{
			DmSendNotificationString( strAccumulate ); //Send it

			// Clear out the accumulation buffer
			pStringWrite[0] = '\0';
			iWriteIndex = 0;
		}

		iSize = MIN( iSize, cMaxPrintLength - 1 );
	}

	//append to the accumulation buffer
	memcpy( &pStringWrite[iWriteIndex], pString, iSize );
	iWriteIndex += iSize;
	pStringWrite[iWriteIndex] = '\0';

	if ( bHasNewlineAtEnd ) //good time to flush
	{
		DmSendNotificationString( strAccumulate ); //Send it

		// Clear out the accumulation buffer
		pStringWrite[0] = '\0';
		iWriteIndex = 0;
	}
}

//-----------------------------------------------------------------------------
//	Low level string output.
//	Input string should be stack based, can get clobbered.
//-----------------------------------------------------------------------------
static void OutputStringToDevice( unsigned int color, char *pString, bool bRemoteValid )
{
	if ( !bRemoteValid )
	{
		// local debug only
		OutputDebugStringA( pString );
		return;
	}

	// remote debug valid
	// chunk line out, for each cr
	char *pStart = pString;
	char *pEnd = pStart + strlen( pStart );
	char *pNext;
	while ( pStart < pEnd )
	{
		pNext = strchr( pStart, '\n' );
		bool bHasNewLine = ( pNext != NULL );
		if ( !pNext )
			pNext = pEnd;
		else
			*pNext = '\0';

		// Send the string
		OutputSingleLineToDevice( color, pStart, bHasNewLine );

		// advance past cr
		pStart = pNext + 1;
	}
}

//-----------------------------------------------------------------------------
//	XBX_IsConsoleConnected
//
//-----------------------------------------------------------------------------
bool CXboxConsole::IsConsoleConnected()
{
	bool bConnected;
 
	if ( g_xbx_dbgValidEvent == NULL )
	{
		// init was never called
		return false;
	}

	AUTO_LOCK_FM( g_xbx_dbgChannelMutex );

	bConnected = ( WaitForSingleObject( g_xbx_dbgValidEvent, 0 ) == WAIT_OBJECT_0 );

	return bConnected;
}

//-----------------------------------------------------------------------------
//	Output string to listening console. Queues output for slave thread.
//	Needs to be lightweight.
//-----------------------------------------------------------------------------
void CXboxConsole::DebugString( unsigned int color, const char* pFormat, ... )
{
	if ( XBX_NoXBDM() )
		return;

	va_list	args;
	char	szStringBuffer[XBX_MAX_MESSAGE];
	int		length;

	// resolve string
	va_start( args, pFormat );
	length = _vsnprintf( szStringBuffer, sizeof( szStringBuffer ), pFormat, args );
	if ( length == -1 )
	{
		szStringBuffer[sizeof( szStringBuffer ) - 1] = '\0';
	}
	va_end( args );

	if ( !g_xbx_bDoSyncOutput )
	{
		// queue string for delayed output
		DebugString_t debugString;
		debugString.color = color;
		debugString.pString = strdup( szStringBuffer );
		g_xbx_DebugStringQueue.PushItem( debugString );
	}
	else
	{
		bool bRemoteValid = g_xbx_bUseVXConsoleOutput && XBX_IsConsoleConnected();
		OutputStringToDevice( color, szStringBuffer, bRemoteValid );
	}
}

//-----------------------------------------------------------------------------
//	Waits for debug queue to drain.
//-----------------------------------------------------------------------------
void CXboxConsole::FlushDebugOutput()
{
	while ( g_xbx_DebugStringQueue.Count() != 0 )
	{
		Sleep( 1 );
	}
}

//-----------------------------------------------------------------------------
//	_xdbg_strlen
//
//	Critical section safe.
//-----------------------------------------------------------------------------
int _xdbg_strlen( const CHAR* str )
{
    const CHAR* strEnd = str;

    while( *strEnd )
        strEnd++;

    return strEnd - str;
}

//-----------------------------------------------------------------------------
//	_xdbg_tolower
//
//	Critical section safe.
//-----------------------------------------------------------------------------
inline CHAR _xdbg_tolower( CHAR ch )
{
    if( ch >= 'A' && ch <= 'Z' )
        return ch - ( 'A' - 'a' );
    else
        return ch;
}

//-----------------------------------------------------------------------------
//	_xdbg_strnicmp
//
//	Critical section safe.
//-----------------------------------------------------------------------------
BOOL _xdbg_strnicmp( const CHAR* str1, const CHAR* str2, int n )
{
    while ( ( _xdbg_tolower( *str1 ) == _xdbg_tolower( *str2 ) ) && *str1 && n > 0 )
    {
        --n;
        ++str1;
        ++str2;
    }
    return ( !n || _xdbg_tolower( *str1 ) == _xdbg_tolower( *str2 ) );
}

//-----------------------------------------------------------------------------
//	_xdbg_strcpy
//
//	Critical section safe.
//-----------------------------------------------------------------------------
VOID _xdbg_strcpy( CHAR* strDest, const CHAR* strSrc )
{
    while ( ( *strDest++ = *strSrc++ ) != 0 );
}

//-----------------------------------------------------------------------------
//	_xdbg_strcpyn
//
//	Critical section safe.
//-----------------------------------------------------------------------------
VOID _xdbg_strcpyn( CHAR* strDest, const CHAR* strSrc, int numChars )
{
	while ( numChars>0 && ( *strDest++ = *strSrc++ ) != 0 )
		numChars--;
}

//-----------------------------------------------------------------------------
//	_xdbg_gettoken
//
//	Critical section safe.
//-----------------------------------------------------------------------------
void _xdbg_gettoken( CHAR** tokenStream, CHAR* token, int tokenSize )
{
	int		c;
	int		len;
	CHAR*	data;

	len = 0;

	// skip prefix whitespace
	data = *tokenStream;
	while ( ( c = *data ) <= ' ' ) 
	{
		if ( !c )
			goto cleanUp;
		data++;
	}

	// parse a token
	do
	{
		if ( len < tokenSize )
			token[len++] = c;

		data++;
		c = *data;
	} while ( c > ' ' );

	if ( len >= tokenSize ) 
		len = 0;

cleanUp:
	token[len]   = '\0';
	*tokenStream = data;
}

//-----------------------------------------------------------------------------
//	_xdbg_tokenize
//
//	Critical section safe.
//-----------------------------------------------------------------------------
int _xdbg_tokenize( CHAR* tokenStream, CHAR** tokens, int maxTokens )
{
	char	token[64];

	// tokenize stream into seperate tokens
	int	numTokens = 0;
	while ( 1 )
	{
		tokens[numTokens++] = tokenStream;
		if ( numTokens >= maxTokens )
			break;

		_xdbg_gettoken( &tokenStream, token, sizeof( token ) );
		if ( !tokenStream[0] || !token[0] )
			break;

		*tokenStream = '\0';
		tokenStream++;
	}
	return ( numTokens );
}

//-----------------------------------------------------------------------------
//	_xdbg_findtoken
//
//	Critical section safe. Returns -1 if not found
//-----------------------------------------------------------------------------
int _xdbg_findtoken( CHAR** tokens, int numTokens, CHAR* token )
{
	int	i;
	int	len;

	len = _xdbg_strlen( token );
	for ( i=0; i<numTokens; i++ )
	{
		if ( _xdbg_strnicmp( tokens[i], token, len ) )
			return i;
	}
	
	// not found
	return -1;
}

//-----------------------------------------------------------------------------
//	_DebugCommandHandler
//
//-----------------------------------------------------------------------------
HRESULT __stdcall _DebugCommandHandler( const CHAR* strCommand, CHAR* strResponse, DWORD dwResponseLen, PDM_CMDCONT pdmcc )
{
	CHAR			buff[256];
	CHAR*			args[8];
	int				numArgs;

	AUTO_LOCK_FM( g_xbx_dbgCommandHandlerMutex );

    // skip over the command prefix and the exclamation mark
    strCommand += _xdbg_strlen( XBX_DBGCOMMANDPREFIX ) + 1;

	if ( strCommand[0] == '\0' )
	{
		// just a ping
		goto cleanUp;
	}

	// get command and optional arguments
	_xdbg_strcpyn( buff, strCommand, sizeof( buff ) );
	numArgs = _xdbg_tokenize( buff, args, sizeof( args )/sizeof( CHAR* ) );

    if ( _xdbg_strnicmp( args[0], "__connect__", 11 ) )
    {
		if ( numArgs > 1 && atoi( args[1] ) == VXCONSOLE_PROTOCOL_VERSION )
		{
			// initial connect - respond that we're connected
			_xdbg_strcpyn( strResponse, XBX_DBGRESPONSEPREFIX "Connected To Application.", dwResponseLen );
			SetEvent( g_xbx_dbgValidEvent );

			// notify convar system to send its commands
			// allows vxconsole to re-connect during game
			_xdbg_strcpy( g_xbx_dbgRemoteBuf, "getcvars" );
			XBX_QueueEvent( XEV_REMOTECMD, ( int )g_xbx_dbgRemoteBuf, 0, 0 );
		}
		else
		{
			_snprintf( strResponse, dwResponseLen, XBX_DBGRESPONSEPREFIX "Rejecting Connection: Wrong protocol, expected %d, recieved %s.", VXCONSOLE_PROTOCOL_VERSION, args[1] );
		}
		goto cleanUp;
    }

	if ( _xdbg_strnicmp( args[0], "__disconnect__", 14 ) )
    {
		// respond that we're disconnected
        _xdbg_strcpyn( strResponse, XBX_DBGRESPONSEPREFIX "Disconnected.", dwResponseLen );
		ResetEvent( g_xbx_dbgValidEvent );
		goto cleanUp;
    }

    if ( _xdbg_strnicmp( args[0], "__complete__", 12 ) )
    {
		// remote server has finished command - respond to acknowledge
		_xdbg_strcpyn( strResponse, XBX_DBGRESPONSEPREFIX "OK", dwResponseLen );

		// set the complete event - allows expected synchronous calling mechanism
		SetEvent( g_xbx_dbgCmdCompleteEvent );
        goto cleanUp;
    }

    if ( _xdbg_strnicmp( args[0], "__memory__", 10 ) )
    {		
		// get memory usage stats from our allocator
		size_t usedMemory, freeMemory;
		g_pMemAlloc->GlobalMemoryStatus( &usedMemory, &freeMemory );

		g_xbx_freeMemory = freeMemory;

		if ( _xdbg_findtoken( args, numArgs, "quiet" ) > 0 )
		{
			_xdbg_strcpyn( strResponse, XBX_DBGRESPONSEPREFIX "OK", dwResponseLen );
		}
		else
		{
			const float MB = 1024*1024;
			_snprintf( strResponse, dwResponseLen, XBX_DBGRESPONSEPREFIX "Available: %.2f MB, Used: %.2f MB, Free: %.2f MB", 
				( usedMemory + freeMemory ) / MB, usedMemory / MB, freeMemory / MB );
		}
		goto cleanUp;
	}

	if ( g_xbx_dbgRemoteBuf[0] )
	{
		// previous command still pending
		_xdbg_strcpyn( strResponse, XBX_DBGRESPONSEPREFIX "Cannot Execute: Previous command still pending.", dwResponseLen );
	}
	else
	{
		// add the command to the event queue to be processed by main app
		_xdbg_strcpy( g_xbx_dbgRemoteBuf, strCommand );
		XBX_QueueEvent( XEV_REMOTECMD, ( int )g_xbx_dbgRemoteBuf, 0, 0 );
		_xdbg_strcpyn( strResponse, XBX_DBGRESPONSEPREFIX "OK", dwResponseLen );
	}

cleanUp:
    return XBDM_NOERR;
}

//-----------------------------------------------------------------------------
//	XBX_SendRemoteCommand
//
//-----------------------------------------------------------------------------
void CXboxConsole::SendRemoteCommand( const char *pCommand, bool async )
{
	char cmdString[XBX_MAX_RCMDLENGTH];

	if ( XBX_NoXBDM() || !IsConsoleConnected() )
		return;

	AUTO_LOCK_FM( g_xbx_dbgChannelMutex );

	_snprintf( cmdString, sizeof( cmdString ), "%s!%s", XBX_DBGCOMMANDPREFIX, pCommand );
	HRESULT hr = DmSendNotificationString( cmdString );
	if ( FAILED( hr ) )
	{
		XBX_Error( "XBX_SendRemoteCommand: failed on %s", cmdString );
	}

	// wait for command completion
	if ( !async )
	{
		DWORD timeout;
		if ( !strnicmp( pCommand, "Assert()", 8 ) )
		{
			// the assert is waiting for user to make selection
			timeout = INFINITE;
		}
		else if ( !strnicmp( pCommand, "AddCommands()", 13 ) )
		{
			// AddCommands can take occasionally quite a while, so give it time.
			timeout = INFINITE;
		}
		else if ( !strnicmp( pCommand, "SyncDvdDevCache()", 17 ) )
		{
			// SyncDvdDevCache can take quite a while, so give it time.
			timeout = INFINITE;
		}
		else if ( !strnicmp( pCommand, "SyncShaderCache()", 17 ) )
		{
			// SyncShaderCache can take quite a while, so give it time.
			timeout = INFINITE;
		}
		else
		{
			// no vxconsole operation should take this long
			timeout = 15000;
		}

		if ( WaitForSingleObject( g_xbx_dbgCmdCompleteEvent, timeout ) == WAIT_TIMEOUT )
		{
			// we have no choice but to dump core
			DmCrashDump( false );
		}
	}
}

//-----------------------------------------------------------------------------
//	Handle delayed VXConsole transactions
//
//-----------------------------------------------------------------------------
static unsigned _DebugThreadFunc( void *pParam )
{
	while ( 1 )
	{
		Sleep( 10 );

		if ( !g_xbx_DebugStringQueue.Count() && !g_xbx_numProfileCounters && !g_xbx_freeMemory )
		{
			continue;
		}

		if ( g_xbx_numProfileCounters )
		{
			// build and send asynchronously
			char dbgCommand[XBX_MAX_RCMDLENGTH];
			_snprintf( dbgCommand, sizeof( dbgCommand ), "SetProfileData() %s 0x%8.8x", g_xbx_profileName, g_xbx_profileCounters );
			XBX_SendRemoteCommand( dbgCommand, true );

			// mark as sent
			g_xbx_numProfileCounters = 0;
		}

		if ( g_xbx_freeMemory )
		{
			// build and send asynchronously
			char dbgCommand[XBX_MAX_RCMDLENGTH];
			_snprintf( dbgCommand, sizeof( dbgCommand ), "FreeMemory() 0x%8.8x", g_xbx_freeMemory );
			XBX_SendRemoteCommand( dbgCommand, true );

			// mark as sent
			g_xbx_freeMemory = 0;
		}

		bool bRemoteValid = g_xbx_bUseVXConsoleOutput && XBX_IsConsoleConnected();
		while ( 1 )
		{
			DebugString_t debugString;
			if ( !g_xbx_DebugStringQueue.PopItem( &debugString ) )
			{
				break;
			}

			OutputStringToDevice( debugString.color, debugString.pString, bRemoteValid );
			free( debugString.pString );
		}
	}

	return 0;
}

HRESULT __stdcall _DebugSetMemoryHandlerContProc( PDM_CMDCONT pdmcc, LPSTR szResponse, DWORD cchResponse )
{
	/*
	XBDM_READYFORBIN
	On entry to the continuation function, the members of DM_CMDCONT contain the following:

		HandlingFunction — the continuation function that has been called. 
		DataSize — the number of bytes received. If this number is zero, then either the connection has been unexpectedly closed, or the initial value of BytesRemaining was zero, indicating that no data was expected. In either case that this number is zero, the continuation function should not expect to be called again. 
		Buffer — a pointer to the received data; unchanged unless it was previously NULL. 
		BufferSize — the size of the buffer, unchanged unless Buffer was previously NULL. 
		CustomData — unchanged. 
		BytesRemaining — the number of bytes of incoming data, including the bytes indicated by DataSize. 


	On exit from the continuation function, the members of DM_CMDCONT should be set as follows:

		HandlingFunction —the continuation function that is to be called when binary data is received. 
		DataSize — undefined. 
		Buffer — a buffer to hold incoming binary data. If this is NULL, the command dispatcher provides a small (256-byte) buffer. 
		BufferSize — the size of the buffer indicated by Buffer. 
		CustomData — as desired. 
		BytesRemaining — the number of remaining bytes of incoming data. If this number is zero, the command dispatcher acts on the assumption there is no more data to receive, and the continuation function is not called again. If this number is zero, the return value of the function is sent over the connection as the result of the transaction; if this number is nonzero, the return value of the function is ignored. 
	
	Note    If DataSize is zero on entry, BytesRemaining must be zero on exit to indicate that the binary transaction is complete. Failure to set BytesRemaining to zero in this case may result in loss of synchronization between the host console and the client.
	Note    There is no provision in the protocol for early termination of the binary transfer due to errors, other than for loss of the connection. If an error is detected during receipt of the data, the handling function must continue to accept data. Failure to do so may result in loss of synchronization between the host console and the client.
	*/
	if( pdmcc->DataSize != 0 )
	{
		//the buffer we're passing around is the final destination of the data. Just keep updating positions and counts to write all the data
		pdmcc->Buffer = ((uint8 *)pdmcc->Buffer) + pdmcc->DataSize;
		pdmcc->BufferSize -= pdmcc->DataSize;
		pdmcc->BytesRemaining = pdmcc->BufferSize;

		if( pdmcc->BytesRemaining == 0 ) //all done
			g_xbx_dbgSetMemoryHandlerMutex.Unlock();

		return XBDM_NOERR;
	}	

	//error of some kind
	pdmcc->BytesRemaining = 0;
	g_xbx_dbgSetMemoryHandlerMutex.Unlock();
	return XBDM_NOERR;	
}


HRESULT __stdcall _DebugSetMemoryHandler( const CHAR* strCommand, CHAR* strResponse, DWORD dwResponseLen, PDM_CMDCONT pdmcc )
{
	g_xbx_dbgSetMemoryHandlerMutex.Lock(); //only unlock if we're not using the continuation function, or if continuation has finished

	const char cSetMemPrefix[] = XBX_DBGSETMEMPREFIX "!";

	// skip over the command prefix and the exclamation mark
	strCommand += sizeof( cSetMemPrefix ) - 1; //-1 for null terminator

	//the rest of the message is binary encoded as a string

	//first, get necessary buffer size
	int iMessageSize = DecodeBinaryFromString( strCommand, NULL, 0, NULL );
	if( iMessageSize == INT_MIN )
	{
		//Error with string
		return XBDM_NOERR;
	}

	//necessary size is returned from DecodeBinaryFromString() as a negative number of bytes processed
	Assert( iMessageSize < 0 );
	iMessageSize = -iMessageSize;

	bool bDeleteMemory;
	uint8 *pDecodedData;
	if( iMessageSize < (128 * 1024) ) //blob smaller than 128k?
	{
		//use stack memory
		pDecodedData = (uint8 *)stackalloc( iMessageSize );
		bDeleteMemory = false;
	}
	else
	{
		//use new/delete
		pDecodedData = new uint8 [iMessageSize];
		bDeleteMemory = true;
	}
	DecodeBinaryFromString( strCommand, pDecodedData, iMessageSize );

	DWORD retval = XBDM_NOERR;

	uint8 iHandler = *pDecodedData;
	++pDecodedData;
	--iMessageSize;

	if( iMessageSize <= 0 )
		pDecodedData = NULL;

	//use first byte as control dispatching
	switch( iHandler )
	{
	case 0: //set memory directly from this message
		{
			void *pWrite = *(void **)pDecodedData;
			pDecodedData += sizeof( void * );
			iMessageSize -= sizeof( void * );
			pWrite = (void *)BigDWord( (DWORD)pWrite );
			memcpy( pWrite, pDecodedData, iMessageSize );
			break;
		}

	case 1: //set memory using xbox defined binary transaction protocols
		{
			void *pWrite = *(void **)pDecodedData;
			pDecodedData += sizeof( void * );
			pWrite = (void *)BigDWord( (DWORD)pWrite );

			uint32 iDataSize = *(uint32 *)pDecodedData;
			iDataSize = (uint32)BigDWord( (DWORD)iDataSize );

			/*
			XBDM_READYFORBIN
			On exit from the command handler, the members of DM_CMDCONT should be set as follows:

				HandlingFunction—the continuation function that is to be called when binary data is received. 
				DataSize — undefined. 
				Buffer — a buffer to hold incoming binary data. If this is NULL, the command dispatcher provides a small (256-byte) buffer. 
				BufferSize — the size of the buffer indicated by Buffer. 
				CustomData — any value; this value remains constant throughout the conversation unless changed by the continuation function. 
				BytesRemaining — the number of bytes of incoming data. This number may be zero.	
			*/

			//we'll be having the xbox use the memory we want to set as it's temp buffer. Writing directly to where the data needs to be.
			pdmcc->HandlingFunction = _DebugSetMemoryHandlerContProc;
			pdmcc->Buffer = pWrite;
			pdmcc->BufferSize = iDataSize;
			pdmcc->BytesRemaining = iDataSize;
			retval = XBDM_READYFORBIN;
			break;
		}
		NO_DEFAULT;
	};

	if( bDeleteMemory )
		delete []pDecodedData;

	if( retval != XBDM_READYFORBIN )
		g_xbx_dbgSetMemoryHandlerMutex.Unlock();

	return retval;
}

//-----------------------------------------------------------------------------
//	XBX_InitConsoleMonitor
//
//-----------------------------------------------------------------------------
void CXboxConsole::InitConsoleMonitor( bool bWaitForConnect )
{
	if ( XBX_NoXBDM() )
		return;

	// create our events
	g_xbx_dbgValidEvent = CreateEvent( XBOX_DONTCARE, TRUE, FALSE, NULL );
	g_xbx_dbgCmdCompleteEvent = CreateEvent( XBOX_DONTCARE, FALSE, FALSE, NULL );

	// register our command handler with the debug monitor
	HRESULT hr = DmRegisterCommandProcessor( XBX_DBGCOMMANDPREFIX, _DebugCommandHandler );
	if ( FAILED( hr ) )
	{
		XBX_Error( "XBX_InitConsoleMonitor: failed to register command processor" );
	}

	// register a binary retrieval handler as a backup to failed DmSetMemory() calls on the PC
	hr = DmRegisterCommandProcessor( XBX_DBGSETMEMPREFIX, _DebugSetMemoryHandler );
	if ( FAILED( hr ) )
	{
		XBX_Error( "XBX_InitConsoleMonitor: failed to register set memory handler" );
	}

	// user can have output bypass slave thread
	g_xbx_bDoSyncOutput = CommandLine()->FindParm( "-syncoutput" ) != 0;

	// create a slave thread to do delayed VXConsole transactions
	ThreadId_t threadID;
	g_xbx_hDebugThread = CreateSimpleThread( _DebugThreadFunc, NULL, &threadID, 16*1024 ); 
	ThreadSetDebugName( threadID, "DebugThread" );
	ThreadSetAffinity( g_xbx_hDebugThread, XBOX_PROCESSOR_5 );

	if ( bWaitForConnect )
	{
		XBX_DebugString( XBX_CLR_DEFAULT, "Waiting For VXConsole Connection...\n" );
		WaitForSingleObject( g_xbx_dbgValidEvent, INFINITE );
	}
}

//-----------------------------------------------------------------------------
//	Sends a disconnect signal to possibly attached VXConsole.
//-----------------------------------------------------------------------------
void CXboxConsole::DisconnectConsoleMonitor()
{
	if ( XBX_NoXBDM() )
		return;

	// caller is trying to safely stop vxconsole traffic, disconnect must be synchronous
	XBX_SendRemoteCommand( "Disconnect()", false );
}

bool CXboxConsole::GetXboxName( char *pName, unsigned *pLength )
{
	return ( DmGetXboxName( pName, (DWORD *)pLength ) == XBDM_NOERR );
}

void CXboxConsole::CrashDump( bool b )
{
	DmCrashDump(b);
}

void CXboxConsole::CrashDumpFullHeap( bool b )
{
	DM_DUMP_SETTINGS dumpSettings;
	if ( DmGetDumpSettings( &dumpSettings ) != XBDM_NOERR ) 
	{
		DmCrashDump( b );
	}
	else
	{
		// set us to full dump mode, then set us back to whatever we were.
		const DWORD oldReportingFlags = dumpSettings.ReportingFlags;
		const DWORD allHeapTypeFlags = DUMP_RF_FORMAT_FULL | DUMP_RF_FORMAT_PARTIAL | DUMP_RF_FORMAT_NOHEAP | DUMP_RF_FORMAT_RETAIL;
		dumpSettings.ReportingFlags = ( dumpSettings.ReportingFlags & ~allHeapTypeFlags ) | DUMP_RF_FORMAT_FULL;
		DmSetDumpSettings( &dumpSettings );
		DmCrashDump( b );
		dumpSettings.ReportingFlags = oldReportingFlags;
		DmSetDumpSettings( &dumpSettings );
	}
}

//-----------------------------------------------------------------------------
// Walk to a specific module and dump size info
//-----------------------------------------------------------------------------
int CXboxConsole::DumpModuleSize( const char *pName )
{
	HRESULT error;
	PDM_WALK_MODULES pWalkMod = NULL;
	DMN_MODLOAD modLoad;
	int size = 0;

	// iterate and find match
	do 
	{
		error = DmWalkLoadedModules( &pWalkMod, &modLoad );
		if ( XBDM_NOERR == error && !stricmp( modLoad.Name, pName ) )
		{
			Msg( "0x%8.8x, %5.2f MB, %s\n", modLoad.BaseAddress, modLoad.Size/( 1024.0f*1024.0f ), modLoad.Name );
			size = modLoad.Size;
			error = XBDM_ENDOFLIST;
		}
	} 
	while ( XBDM_NOERR == error );
	DmCloseLoadedModules( pWalkMod );

	if ( error != XBDM_ENDOFLIST )
	{
		Warning( "DmWalkLoadedModules() failed.\n" );
	}

	return size;
}

void CXboxConsole::DumpDllInfo( const char *pBasePath )
{
	// Directories containing dlls
	static char *dllDirs[] = 
	{
		"bin",
		"hl2\\bin",
		"tf\\bin",
		"portal\\bin",
		"episodic\\bin",
		"left4dead2\\bin",
	};

	char binPath[MAX_PATH];
	char dllPath[MAX_PATH];
	char searchPath[MAX_PATH];

	HMODULE hModule;
	WIN32_FIND_DATA wfd;
	HANDLE hFind;

	Msg( "Dumping Module Sizes...\n" );

	for ( int i = 0; i < ARRAYSIZE( dllDirs ); ++i )
	{
		int totalSize = 0;

		_snprintf( binPath, sizeof( binPath ), "%s\\%s", pBasePath, dllDirs[i] );
		_snprintf( searchPath, sizeof( binPath ), "%s\\*.dll", binPath );

		// show the directory we're searching
		Msg( "\nDirectory: %s\n\n", binPath );

		// Start the find and check for failure.
		hFind = FindFirstFile( searchPath, &wfd );
		if ( INVALID_HANDLE_VALUE == hFind )
		{
			Warning( "No Files Found.\n" );
		}
		else
		{
			// Load and unload each dll individually.
			do
			{
				if ( !strstr( wfd.cFileName, "_360." ) )
				{
					// exclude explicit pc dlls
					// FindFirstFile does not support a spec mask of *_360.dll on the Xbox HDD
					continue;
				}

				_snprintf( dllPath, sizeof( dllPath ), "%s\\%s", binPath, wfd.cFileName );
				hModule = LoadLibrary( dllPath );
				if ( hModule )
				{
					totalSize += DumpModuleSize( wfd.cFileName );
					FreeLibrary( hModule );
				}
				else
				{
					Warning( "Failed to load: %s\n", dllPath );
				}
			} 
			while( FindNextFile( hFind, &wfd ) );

			FindClose( hFind );

			Msg( "Total Size: %.2f MB\n", totalSize/( 1024.0f*1024.0f ) ); 
		}
	}
}

void CXboxConsole::OutputDebugString( const char *p )
{
	::OutputDebugStringA( p );
}

bool CXboxConsole::IsDebuggerPresent()
{
	return ( DmIsDebuggerPresent() != 0 );
}

//For sending off short chunks of data in a fire and forget mechanism
bool CXboxConsole::SendBinaryData( const void *pData, int iDataSize, bool bAsync, DWORD dwSyncTimout )
{
	if ( XBX_NoXBDM() || !IsConsoleConnected() )
		return false;

	AUTO_LOCK_FM( g_xbx_dbgChannelMutex ); //borrowing sync functionality from CXboxConsole::SendRemoteCommand() instead of copy/pasting a duplicate

	const char cPrepend[] = XBX_DBGBINARYPREFIX "!";
	int iPrependLength = sizeof( cPrepend ) - 1;
	int iEncodingLength = -EncodeBinaryToString( pData, iDataSize, NULL, 0 ); //get necessary size, returned as negative byte count
	int iTotalLength = iEncodingLength + iPrependLength;

	char *notificationString;
	bool bDeleteMemory;
	if( iTotalLength < (128 * 1024) ) //less than 128k?
	{
		//use stack
		notificationString = (char *)stackalloc( iTotalLength );
		bDeleteMemory = false;
	}
	else
	{
		//use new/delete
		Warning( "Large packet sent with XBX_SendBinaryData(). Consider better transfer methods\n" );
		notificationString = new char [iTotalLength];
		bDeleteMemory = true;
	}

	memcpy( notificationString, cPrepend, iPrependLength );
	EncodeBinaryToString( pData, iDataSize, notificationString + iPrependLength, iEncodingLength );

	if ( FAILED( DmSendNotificationString( notificationString ) ) )
	{
		XBX_Error( "XBX_SendBinaryData: failed on %s", notificationString );
		
		if( bDeleteMemory )
			delete []notificationString;

		return false;
	}
	
	// Wait for command completion. Borrowing sync functionality from CXboxConsole::SendRemoteCommand() instead of copy/pasting a duplicate
	if ( !bAsync )
	{
		if ( WaitForSingleObject( g_xbx_dbgCmdCompleteEvent, dwSyncTimout ) == WAIT_TIMEOUT )
		{
			DmCrashDump( false ); // we have no choice but to dump core according to CXboxConsole::SendRemoteCommand(). I wish we could passively fail

			if( bDeleteMemory )
				delete []notificationString;

			return false; //shouldn't get here.
		}
	}

	if( bDeleteMemory )
		delete []notificationString;

	return true;
}
