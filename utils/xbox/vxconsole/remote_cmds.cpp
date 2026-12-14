//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
//	REMOTE_CMDS.CPP
//
//	Remote commands received by an external application and dispatched.
//=====================================================================================//
#include "vxconsole.h"
#include "tier0/stacktools.h"

remoteCommand_t		*g_remoteCommands[MAX_RCMDS];
int					g_numRemoteCommands;

//-----------------------------------------------------------------------------
//	MatchRemoteCommands
//
//-----------------------------------------------------------------------------
int MatchRemoteCommands( char *pCmdStr, const char *cmdList[], int maxCmds )
{
	int numCommands = 0;

	// look in local
	int matchLen = strlen( pCmdStr );
	for ( int i=0; i<g_numRemoteCommands; i++ )
	{
		if ( !strnicmp( pCmdStr, g_remoteCommands[i]->strCommand, matchLen ) )
		{
			cmdList[numCommands++] = g_remoteCommands[i]->strCommand;
			if ( numCommands >= maxCmds )
				break;
		}
	}

	return ( numCommands );
}

//-----------------------------------------------------------------------------
// GetToken
//
//-----------------------------------------------------------------------------
char *GetToken( char **ppTokenStream )
{
	static char token[MAX_TOKENCHARS];
	int			len;
	char		c;
	char		*pData;

	len = 0;
	token[0] = 0;	

	if ( !ppTokenStream )
		return NULL;

	pData = *ppTokenStream;		

	// skip whitespace
skipwhite:
	while ( ( c = *pData ) <= ' ' )
	{
		if ( !c )
			goto cleanup;
		pData++;
	}
	
	// skip // comments
	if ( c=='/' && pData[1] == '/' )
	{
		while ( *pData && *pData != '\n' )
			pData++;
		goto skipwhite;
	}
	
	// handle quoted strings specially
	if ( c == '\"' )
	{
		pData++;
		while ( 1 )
		{
			c = *pData++;
			if ( c=='\"' || !c )
				goto cleanup;

			token[len] = c;
			len++;
			if ( len > MAX_TOKENCHARS-1 )
				goto cleanup;
		}
	}

	// parse a regular word
	do
	{
		token[len] = c;
		pData++;
		len++;
		if ( len > MAX_TOKENCHARS-1 )
			break;
		c = *pData;
	}
	while ( c > ' ' && c <= '~' );
	
cleanup:
	token[len] = 0;
	*ppTokenStream = pData;
	return ( token );
}

//-----------------------------------------------------------------------------
// SetXboxMemory() - Tries to set memory directly. If that fails (often) it uses a backup command handler system
//
//-----------------------------------------------------------------------------
static bool SetXboxMemory_UsingDmSendBinary( void *pWriteAddress, const void *pSource, uint32 iByteCount )
{
	uint32 iMessageSize = sizeof( uint8 ) + sizeof( void * ) + sizeof( uint32 );
	uint8 *pBinaryMessage = (uint8 *)stackalloc( iMessageSize );
	pBinaryMessage[0] = 1; //tells the receiving function that the data is sent using DmSendBinary()
	*(void **)(pBinaryMessage + 1) = (void *)BigDWord( (DWORD)pWriteAddress );
	*(uint32 *)(pBinaryMessage + 1 + sizeof( void * )) = (uint32)BigDWord( (DWORD)iByteCount );
	
	//get necessary buffer size (returned as negative bytes written)
	int iEncodingLength = EncodeBinaryToString( pBinaryMessage, iMessageSize, NULL, 0 );
	Assert( iEncodingLength < 0 );
	iEncodingLength = -iEncodingLength;

	const char cPrepend[] = VXCONSOLE_SETMEM_PREFIX "!";
	const int iPrependLength = sizeof( cPrepend ) - 1; //-1 for null term
	int iTotalLength = iPrependLength + iEncodingLength;

	char *pEncodedMessage = (char *)stackalloc( iTotalLength );
	memcpy( pEncodedMessage, cPrepend, iPrependLength );
	EncodeBinaryToString( pBinaryMessage, iMessageSize, pEncodedMessage + iPrependLength, iEncodingLength );

	if( DmSendCommand( g_pdmConnection, pEncodedMessage, NULL, NULL ) == XBDM_READYFORBIN )
	{
		HRESULT hr = DmSendBinary( g_pdmConnection, pSource, iByteCount );
		DmReceiveStatusResponse( g_pdmConnection, NULL, NULL );
		
		return (hr == XBDM_NOERR);
	}

	return false;
}

static bool SetXboxMemory_UsingBinaryString( void *pWriteAddress, const void *pSource, uint32 iByteCount )
{
	uint32 iMessageSize = iByteCount + sizeof( void * ) + sizeof( uint8 );
	uint8 *pBinaryMessage = (uint8 *)stackalloc( iMessageSize );
	pBinaryMessage[0] = 0; //tells the receiving function that the data is in this message
	*(void **)(pBinaryMessage + 1) = (void *)BigDWord( (DWORD)pWriteAddress );
	memcpy( pBinaryMessage + 1 + sizeof( void * ), pSource, iByteCount );
	
	//get necessary buffer size (returned as negative bytes written)
	int iEncodingLength = EncodeBinaryToString( pBinaryMessage, iMessageSize, NULL, 0 );
	Assert( iEncodingLength < 0 );
	iEncodingLength = -iEncodingLength;

	const char cPrepend[] = VXCONSOLE_SETMEM_PREFIX "!";
	const int iPrependLength = sizeof( cPrepend ) - 1; //-1 for null term
	int iTotalLength = iPrependLength + iEncodingLength;

	char *pEncodedMessage = (char *)stackalloc( iTotalLength );
	memcpy( pEncodedMessage, cPrepend, iPrependLength );
	EncodeBinaryToString( pBinaryMessage, iMessageSize, pEncodedMessage + iPrependLength, iEncodingLength );

	if( DmSendCommand( g_pdmConnection, pEncodedMessage, NULL, NULL ) == XBDM_NOERR )
		return true;

	//Try again using DmSendBinary()
	return SetXboxMemory_UsingDmSendBinary( pWriteAddress, pSource, iByteCount );
}

bool SetXboxMemory( void *pWriteAddress, const void *pSource, uint32 iByteCount )
{
	if ( DmSetMemory( pWriteAddress, iByteCount, pSource, NULL ) == XBDM_NOERR )
		return true; //whew, that was easy

	if ( iByteCount < 256 ) //just encode it into the string and skip the DmSendBinary() overhead. Craps out somewhere between 384-450.
	{
		return SetXboxMemory_UsingBinaryString( pWriteAddress, pSource, iByteCount );
	}
	else
	{
		return SetXboxMemory_UsingDmSendBinary( pWriteAddress, pSource, iByteCount );
	}
}

//-----------------------------------------------------------------------------
// CommandCompleted
//
//-----------------------------------------------------------------------------
void CommandCompleted( int errCode )
{
	char	cmdString[MAX_PATH];

	// send command complete
	sprintf( cmdString, "%s!__complete__%d", VXCONSOLE_COMMAND_PREFIX, errCode );
	DmAPI_SendCommand( cmdString, true );
}

//-----------------------------------------------------------------------------
// DebugCommand
//-----------------------------------------------------------------------------
void DebugCommand( const char *pStrFormat, ... )
{
	char	buffer[MAX_QUEUEDSTRINGLEN];
	va_list arglist;

	if ( !g_debugCommands )
		return;

    va_start( arglist, pStrFormat );
    _vsnprintf( buffer, MAX_QUEUEDSTRINGLEN, pStrFormat, arglist );
    va_end( arglist );

	PrintToQueue( RGB( 0,128,0 ), "[CMD]: %s", buffer );
}

//-----------------------------------------------------------------------------
// Remote_NotifyPrintFunc
//
//-----------------------------------------------------------------------------
DWORD __stdcall Remote_NotifyPrintFunc( const CHAR *pStrNotification )
{
	int	color;

	if ( !strnicmp( pStrNotification, VXCONSOLE_PRINT_PREFIX, strlen( VXCONSOLE_PRINT_PREFIX ) ) )
	{
		// skip past prefix!
		pStrNotification += strlen( VXCONSOLE_PRINT_PREFIX )+1;
	}

	color = XBX_CLR_DEFAULT;

	if ( !strnicmp( pStrNotification, VXCONSOLE_COLOR_PREFIX, strlen( VXCONSOLE_COLOR_PREFIX ) ) )
	{
		// skip past prefix[12345678]
		char	buff[16];
		pStrNotification += strlen( VXCONSOLE_COLOR_PREFIX );
		memcpy( buff, pStrNotification, 10 );
		if ( buff[0] == '[' && buff[9] == ']' )
		{
			buff[0] = ' ';
			buff[9] = ' ';
			buff[10] = '\0';

			sscanf( buff, "%x", &color );
			pStrNotification += 10;
		}
	}

	const char cDecodePrefix[] = XBX_CALLSTACKDECODEPREFIX;
	NOTE_UNUSED( cDecodePrefix );
	const size_t cDecodePrefixLength = sizeof( cDecodePrefix ) - 1; //-1 for null term

	char *pCallStackDecode = (char *)strstr( pStrNotification, XBX_CALLSTACKDECODEPREFIX );
	if( pCallStackDecode ) //it's easier to hack up the string than create mini buffers all over the place. So replace pStrNotification with one it's safe to write to
	{
		int iStringLength = strlen( pStrNotification ) + 1;
		char *pWriteableStrNotification = (char *)stackalloc( iStringLength );
		memcpy( pWriteableStrNotification, pStrNotification, iStringLength );
		pCallStackDecode = pWriteableStrNotification + (pCallStackDecode - pStrNotification);
		pStrNotification = pWriteableStrNotification;
	}

	while ( pCallStackDecode != NULL ) //allow for multiple call stacks in a single message
	{
		char *pWriteableStrNotification = (char *)pStrNotification; //replacement with safe string made above
		Assert( pCallStackDecode >= pWriteableStrNotification );
		char *pParse = pCallStackDecode + cDecodePrefixLength; //V_strlen( ":CSDECODE[" )

		//decode in place
		uint8 *pDecodedData = (uint8 *)pParse;
		int iCount = DecodeBinaryFromString( pParse, pDecodedData, strlen( pParse ), &pParse );
		Assert( (iCount >= 0) && (*pParse == ']') );

		if( iCount > 0 )
		{
			COMPILE_TIME_ASSERT( TSISTYLEFLAG_LAST < (1<<8) ); //need to update the encoder/decoder to use more than a byte for style flags
			TranslateStackInfo_StyleFlags_t style = (TranslateStackInfo_StyleFlags_t)*pDecodedData;
			++pDecodedData;
			char *pSeparatorString = (char *)pDecodedData;
			int iSeparatorStringLength = V_strlen( pSeparatorString );
			pDecodedData += iSeparatorStringLength + 1;
			
			Assert( ((iCount - (iSeparatorStringLength + 2)) & (sizeof(void *) - 1)) == 0 );
			int iAddressCount = (iCount - (iSeparatorStringLength + 2)) /  sizeof( void * );
			void **pAddresses = (void **)pDecodedData;

			for( int i = 0; i != iAddressCount; ++i )
			{
				pAddresses[i] = (void *)BigDWord( (DWORD)pAddresses[i] ); //endian swap the data
			}

			char szSpewableCallStack[65536];

			int iSpewSizeRemaining = sizeof( szSpewableCallStack );
			char *pWrite = szSpewableCallStack;

			for( int i = 0; i != iAddressCount; ++i )
			{
				if( !StackTranslation_TranslatePointer( (ULONG_PTR)pAddresses[i], pWrite, iSpewSizeRemaining, style ) )
					break; //out of space

				int iLength = strlen( pWrite );
				pWrite += iLength;
				iSpewSizeRemaining -= iLength;

				if( iSpewSizeRemaining > iSeparatorStringLength )
				{
					memcpy( pWrite, pSeparatorString, iSeparatorStringLength );
					pWrite += iSeparatorStringLength;
					iSpewSizeRemaining -= iSeparatorStringLength;
				}
				*pWrite = '\0';
			}

			pWrite -= iSeparatorStringLength;
			iSpewSizeRemaining += iSeparatorStringLength;
			if( pWrite >= szSpewableCallStack )
				*pWrite = '\0';

			//remove the encoded call stack portion of the original string
			{
				int iOffset = pCallStackDecode - pStrNotification;
				pWriteableStrNotification[iOffset] = '\0';
			}

			PrintToQueue( color, "%s%s", pStrNotification, szSpewableCallStack );

			++pParse; //it was pointing at the ']'
			pStrNotification = pParse; //already printed the chunk of the message prior to pParse. Move along.
		}

		pCallStackDecode = strstr( pParse, XBX_CALLSTACKDECODEPREFIX ); //search for another
	}

	if( pStrNotification )
		PrintToQueue( color, "%s\n", pStrNotification );

    return S_OK;
}

//-----------------------------------------------------------------------------
// Remote_NotifyDebugString
//
// Print as [DBG]:xxxx
//-----------------------------------------------------------------------------
DWORD __stdcall Remote_NotifyDebugString( ULONG dwNotification, DWORD dwParam )
{
    if ( g_captureDebugSpew )
    {
        PDMN_DEBUGSTR p = ( PDMN_DEBUGSTR )dwParam;
		int len;

		// strip all terminating cr
		len = p->Length-1;
		while ( len > 0 )
		{
			if ( p->String[len] != '\n' )
			{
				len++;
				break;
			}
			len--;
		}

		// for safety, terminate
		CHAR* strTemp = new CHAR[len+1];
		memcpy( strTemp, p->String, len*sizeof( CHAR ) );
		strTemp[len] = '\0';

		PrintToQueue( RGB( 0,0,255 ), "[DBG]: %s\n", strTemp );

		delete[] strTemp;
    }

    // Don't let the compiler complain about unused parameters
    ( VOID )dwNotification;

    return 0;
}

//-----------------------------------------------------------------------------
// Remote_NotifyBinaryFunc
//
//-----------------------------------------------------------------------------
DWORD __stdcall Remote_NotifyBinaryFunc( const CHAR *pStrNotification )
{
	const char szPrefix[] = VXCONSOLE_BINARY_PREFIX "!";
	NOTE_UNUSED( szPrefix );
	pStrNotification += sizeof( szPrefix ) - 1; //skip the prefix

	//first, get necessary buffer size
	int iMessageSize = DecodeBinaryFromString( pStrNotification, NULL, 0, NULL );
	if( iMessageSize == INT_MIN )
	{
		//Error with string
		return S_FALSE;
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
	DecodeBinaryFromString( pStrNotification, pDecodedData, iMessageSize );

	DWORD retval = S_OK;

	COMPILE_TIME_ASSERT( XBX_DBG_BNH_END < 256 ); //has to fit in a byte. Else revise protocol
	XBX_DBGBinaryNotification_HandlerID_t iHandler = (XBX_DBGBinaryNotification_HandlerID_t)*pDecodedData;
	++pDecodedData;
	--iMessageSize;

	if( iMessageSize <= 0 )
		pDecodedData = NULL;

	//use first byte as control dispatching
	switch( iHandler )
	{
	case XBX_DBG_BNH_STACKTRANSLATOR:
		retval = StackTranslation_BinaryHandler( pDecodedData, iMessageSize );
		break;


	default:
		retval = S_FALSE;
		break;
	};

	if( bDeleteMemory )
		delete []pDecodedData;

	return retval;
}

//-----------------------------------------------------------------------------
//	Remote_CompareCommands
//
//-----------------------------------------------------------------------------
int Remote_CompareCommands( const void *pElem1, const void *pElem2 )
{
	remoteCommand_t	*pCmd1;
	remoteCommand_t	*pCmd2;

	pCmd1 = *( remoteCommand_t** )( pElem1 );
	pCmd2 = *( remoteCommand_t** )( pElem2 );

	return ( strcmp( pCmd1->strCommand, pCmd2->strCommand ) );
}

//-----------------------------------------------------------------------------
//	Remote_DeleteCommands
//
//-----------------------------------------------------------------------------
void Remote_DeleteCommands()
{
	if ( !g_numRemoteCommands )
		return;

	for ( int i=0; i<g_numRemoteCommands; i++ )
	{
		delete [] g_remoteCommands[i]->strCommand;
		delete [] g_remoteCommands[i]->strHelp;
		delete g_remoteCommands[i];
	
		g_remoteCommands[i] = NULL;
	}
	
	g_numRemoteCommands = 0;
}

//-----------------------------------------------------------------------------
//	Remote_AddCommand
//
//-----------------------------------------------------------------------------
bool Remote_AddCommand( char *command, char *helptext )
{
	if ( g_numRemoteCommands == MAX_RCMDS )
	{
		// full
		return false;
	}

	// look for duplicate
	int i;
	for ( i = 0; i < g_numRemoteCommands; i++ )
	{
		if ( !stricmp( command, g_remoteCommands[i]->strCommand ) )
			break;
	}
	if ( i < g_numRemoteCommands )
	{
		// already in list, skip - not an error
		return true;
	}

	// add new command to list
	g_remoteCommands[g_numRemoteCommands] = new remoteCommand_t;
	g_remoteCommands[g_numRemoteCommands]->strCommand = new char[strlen( command )+1];
	strcpy( g_remoteCommands[g_numRemoteCommands]->strCommand, command );
		
	g_remoteCommands[g_numRemoteCommands]->strHelp = new char[strlen( helptext )+1];
	strcpy( g_remoteCommands[g_numRemoteCommands]->strHelp, helptext );

	g_numRemoteCommands++;

	// success
	return true;
}

//-----------------------------------------------------------------------------
//	rc_AddCommands
//
//	Exposes an app's list of remote commands
//-----------------------------------------------------------------------------
int rc_AddCommands( char *commandPtr )
{
	char*			cmdToken;
	int				numCommands;
	int				cmdList;
	int				retAddr;
	int				retVal;
	int				errCode;
	xrCommand_t*	locallist;

	errCode = -1;

	// pacifier for lengthy operation
	ConsoleWindowPrintf( RGB( 0, 0, 0 ), "Receiving Console Commands From Game..." );

	// get number of commands
	cmdToken = GetToken( &commandPtr );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &numCommands );

	// get command list
	cmdToken = GetToken( &commandPtr );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &cmdList );

	// get retAddr
	cmdToken = GetToken( &commandPtr );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &retAddr );

	locallist = new xrCommand_t[numCommands];
	memset( locallist, 0, numCommands*sizeof( xrCommand_t ) );

	// get the caller's command list 
	DmGetMemory( ( void* )cmdList, numCommands*sizeof( xrCommand_t ), locallist, NULL );

	ConsoleWindowPrintf( RGB( 0, 0, 0 ), "%d Commands...", numCommands );

	int numAdded = 0;
	for ( int i=0; i<numCommands; i++ )
	{
		if ( Remote_AddCommand( locallist[i].nameString, locallist[i].helpString ) )
		{
			numAdded++;
		}
		else
		{
			ConsoleWindowPrintf( XBX_CLR_RED, "Remote Commands Overflow!, ignoring %d commands.\n", numCommands - MAX_RCMDS );
			break;
		}
	}

	// sort the list
	qsort( g_remoteCommands, g_numRemoteCommands, sizeof( remoteCommand_t* ), Remote_CompareCommands );

	ConsoleWindowPrintf( RGB( 0, 0, 0 ), "Completed.\n" );

	// return the result
	retVal = numAdded;
	int xboxRetVal = BigDWord( retVal );
	DmSetMemory( ( void* )retAddr, sizeof( int ), &xboxRetVal, NULL );

	DebugCommand( "0x%8.8x = AddCommands( 0x%8.8x, 0x%8.8x )\n", retVal, numCommands, cmdList );

	delete [] locallist;

	// success
	errCode = 0;

	if ( g_playtestMode )
	{
		if ( g_connectedToApp )
		{
			// send the developer command
			ProcessCommand( "exec playtest.360.cfg" );
		}
	}

cleanUp:	
	return ( errCode );
}


//-----------------------------------------------------------------------------
//	The App is providing it's version
//-----------------------------------------------------------------------------
int rc_Version( char *pCommand )
{
	char*			cmdToken;
	unsigned int	nVersion;
	int				errCode;

	errCode = -1;
	nVersion = 0;

	// get version
	cmdToken = GetToken( &pCommand );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &nVersion );

	SetActiveVersion( nVersion );

	int retVal = 0;
	DebugCommand( "0x%8.8x = Version( 0x%8.8x )\n", retVal, nVersion );

	// success
	errCode = 0;

cleanUp:	
	return ( errCode );
}

//-----------------------------------------------------------------------------
// Remote_NotifyCommandFunc
//
//-----------------------------------------------------------------------------
DWORD __stdcall Remote_NotifyCommandFunc( const CHAR *strNotification )
{
	CHAR*	commandPtr;
	CHAR*	cmdToken;
	int		errCode;
	bool	async;

	// skip over the command prefix and the exclamation mark
    strNotification += strlen( VXCONSOLE_COMMAND_PREFIX ) + 1;
	commandPtr = ( CHAR* )strNotification;	

	// failure until otherwise
	errCode = -1;

	// default synchronous
	async = false;

	cmdToken = GetToken( &commandPtr );

	if ( cmdToken && !stricmp( cmdToken, "AddCommands()" ) )
	{
		errCode = rc_AddCommands( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "SetProfile()" ) )
	{
		// first arg dictates routing
		cmdToken = GetToken( &commandPtr );
		if ( cmdToken && !stricmp( cmdToken, "cpu" ) )
		{
			errCode = rc_SetCpuProfile( commandPtr );
		}
		else if ( cmdToken && !stricmp( cmdToken, "texture" ) )
		{
			errCode = rc_SetTexProfile( commandPtr );
		}

		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "SetProfileData()" ) )
	{
		// first arg dictates routing
		cmdToken = GetToken( &commandPtr );
		if ( cmdToken && !stricmp( cmdToken, "cpu" ) )
		{
			errCode = rc_SetCpuProfileData( commandPtr );
		}
		else if ( cmdToken && !stricmp( cmdToken, "texture" ) )
		{
			errCode = rc_SetTexProfileData( commandPtr );
		}

		async = true;
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "TextureList()" ) )
	{
		errCode = rc_TextureList( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "MaterialList()" ) )
	{
		errCode = rc_MaterialList( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "SoundList()" ) )
	{
		errCode = rc_SoundList( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "ModelList()" ) )
	{
		errCode = rc_ModelList( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "DataCacheList()" ) )
	{
		errCode = rc_DataCacheList( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "VProfNodeList()" ) )
	{
		errCode = rc_VProfNodeList( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "TimeStampLog()" ) )
	{
		errCode = rc_TimeStampLog( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "MemDump()" ) )
	{
		errCode = rc_MemDump( commandPtr );
		async = true;
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "MapInfo()" ) )
	{
		errCode = rc_MapInfo( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "Assert()" ) )
	{
		errCode = rc_Assert( commandPtr );
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "FreeMemory()" ) )
	{
		errCode = rc_FreeMemory( commandPtr );
		async = true;
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "Disconnect()" ) )
	{
		// disconnect requires specialized processing
		// send command status first while connection valid, then do actual disconnect
		// disconnect is always assumed to be valid, can't be denied
		CommandCompleted( 0 );
		DoDisconnect( TRUE );
		return S_OK;
	}
	else if ( cmdToken && !stricmp( cmdToken, "TraceComplete()" ) )
	{
		errCode = rc_TraceComplete( commandPtr );
		async = true;
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "BugReporter()" ) )
	{
		errCode = rc_BugReporter( commandPtr );
		async = true;
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "SyncShaderCache()" ) )
	{
		if ( SyncShaderCache( false ) )
		{
			errCode = 0;
		}
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "SyncDvdDevCache()" ) )
	{
		if ( SyncDvdDevCache( false ) )
		{
			errCode = 0;
		}
		goto cleanUp;
	}
	else if ( cmdToken && !stricmp( cmdToken, "Version()" ) )
	{
		errCode = rc_Version( commandPtr );
		async = true;
		goto cleanUp;
	}
	else
	{
		// unknown command
	    PrintToQueue( RGB( 255,0,0 ), "Unknown Command: %s\n", strNotification );
		goto cleanUp;
	}

cleanUp:
	if ( !async )
	{
		CommandCompleted( errCode );
	}

	return ( S_OK );
}
