//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: Conversion for general wierd files.
//
//=====================================================================================//

#include "MakeGameData.h"

//-----------------------------------------------------------------------------
// The DX Support file is a very fat expensive KV file, causes a run-time startup slowdown.
// Becauase it normally lives in the game\bin directory, it can't be in the zip or preloaded.
// Thus, it gets reprocessed into just the trivial 360 portion and placed into the platform.zip
// Yes, it's evil.
//-----------------------------------------------------------------------------
bool ProcessDXSupportConfig( bool bWriteToZip )
{
	if ( !g_bIsPlatformZip )
	{
		// only relevant when building platform zip, otherwise no-op
		return false;
	}

	const char *pConfigName = "dxsupport.cfg";
	char szTempPath[MAX_PATH];
	char szSourcePath[MAX_PATH];
	V_ComposeFileName( g_szModPath, "../bin", szTempPath, sizeof( szTempPath ) );
	V_ComposeFileName( szTempPath, pConfigName, szSourcePath, sizeof( szSourcePath ) );

	CUtlBuffer sourceBuf( 0, 0, CUtlBuffer::TEXT_BUFFER );
	if ( !g_pFullFileSystem->ReadFile( szSourcePath, NULL, sourceBuf ) )
	{
		Warning( "Error! Couldn't open file '%s'!\n", pConfigName ); 
		return false;
	}

	KeyValues *pKV = new KeyValues( "" );
	if ( !pKV->LoadFromBuffer( "dxsupport.cfg", sourceBuf ) )
	{
		Warning( "Error! Couldn't parse config file '%s'!\n", pConfigName ); 
		pKV->deleteThis();
		return false;
	}

	// only care about the xbox specific dxlevel 98 block
	KeyValues *pXboxSubKey = NULL;
	for ( KeyValues *pSubKey = pKV->GetFirstSubKey(); pSubKey != NULL && pXboxSubKey == NULL; pSubKey = pSubKey->GetNextKey() )
	{
		// descend each sub block
		for ( KeyValues *pKey = pSubKey->GetFirstSubKey(); pKey != NULL && pXboxSubKey == NULL; pKey = pKey->GetNextKey() )
		{
			if ( !V_stricmp( pKey->GetName(), "name" ) && pKey->GetInt( (const char *)NULL ) == 98 )
			{
				pXboxSubKey = pSubKey;
			}
		}
	}
	
	if ( !pXboxSubKey )
	{
		Warning( "Error! Couldn't find expected dxlevel 98 in config file '%s'!\n", pConfigName ); 
		pKV->deleteThis();
		return false;
	}

	CUtlBuffer kvBuffer( 0, 0, CUtlBuffer::TEXT_BUFFER );
	kvBuffer.Printf( "\"dxsupport\"\n" );
	kvBuffer.Printf( "{\n" );
	kvBuffer.Printf( "\t\"0\"\n" );
	kvBuffer.Printf( "\t{\n" );
	for ( KeyValues *pKey = pXboxSubKey->GetFirstSubKey(); pKey != NULL; pKey = pKey->GetNextKey() )
	{
		kvBuffer.Printf( "\t\t\"%s\" \"%s\"\n", pKey->GetName(), pKey->GetString( (const char *)NULL ) );
	}
	kvBuffer.Printf( "\t}\n" );
	kvBuffer.Printf( "}\n" );

	CUtlBuffer targetBuf( 0, 0, CUtlBuffer::TEXT_BUFFER | CUtlBuffer::CONTAINS_CRLF );
	kvBuffer.ConvertCRLF( targetBuf );

	// only appears in zip file
	bool bSuccess = WriteBufferToFile( pConfigName, targetBuf, bWriteToZip, WRITE_TO_DISK_NEVER );

	pKV->deleteThis();

	return bSuccess;
}

//-----------------------------------------------------------------------------
// Purpose: read source, do work, and write to target
//-----------------------------------------------------------------------------
bool CreateTargetFile_RAW( const char *pSourceName, const char *pTargetName, bool bWriteToZip )
{
	CUtlBuffer	sourceBuffer;
	CUtlBuffer	targetBuffer;

	char szPWLName[MAX_PATH];
	char *pInputName = (char *)pSourceName;

	// the xbox only wants the .pwl.raw version
	V_StripExtension( pSourceName, szPWLName, sizeof( szPWLName ) );
	V_DefaultExtension( szPWLName, ".pwl.raw", sizeof( szPWLName ) );
	if ( DoesFileExist( szPWLName ) )
	{
		pInputName = szPWLName;
	}
	else
	{
		// missing the xbox version, use nothing
		// cannot simply fallback to the pc version due to horrid artifacts
		Warning( "Error: Missing PWL: '%s'\n", szPWLName );
		return false;
	}
	
	if ( !ReadFileToBuffer( pInputName, sourceBuffer ) )
	{
		return false;
	}

	bool bSuccess = WriteBufferToFile( pTargetName, sourceBuffer, bWriteToZip, g_WriteModeForConversions );

	return bSuccess;
}

#define MAX_LOCALIZED_CHARS 4096

//-----------------------------------------------------------------------------
// A localized text file is converted in place. These conversions are NEVER written
// to disk. Only the converted buffer is serialized to the zip. Localized files
// can be more than halved by removing the useless [English] hints.
//-----------------------------------------------------------------------------
bool CreateTargetFile_LocalizedTXT( const char *pSourceName, const char *pTargetName, bool bWriteToZip )
{
	CUtlBuffer	sourceBuffer;
	CUtlBuffer	targetBuffer;

	if ( !ReadFileToBuffer( pSourceName, sourceBuffer, false, false ) )
	{
		return false;
	}

	bool bEnglishFile = V_stristr( pSourceName, "_english" ) != NULL;
	if ( bEnglishFile )
	{
		// english files have no tokens to strip
		// emit as-is to the zip only, no processing
		return WriteBufferToFile( pTargetName, sourceBuffer, bWriteToZip, WRITE_TO_DISK_NEVER );
	}

	// null terminate
	sourceBuffer.PutShort( 0x0000 );

	// target will be at least same size, ideally smaller
	targetBuffer.EnsureCapacity( sourceBuffer.TellPut() );

	wchar_t *pData = (wchar_t *)sourceBuffer.Base();
	if ( pData[0] != 0xFEFF )
	{
		// bad signature, file has been badly classified as a localized txt file
		return false;
	}

	// skip past signature
	pData++;

	targetBuffer.PutShort( (unsigned short)0xFEFF );

	bool bFoundTokens = false;
	while ( 1 )
	{
		bool bKeyQuoted;
		wchar_t unicodeKeyToken[128];
		pData = ReadUnicodeToken( pData, unicodeKeyToken, ARRAYSIZE( unicodeKeyToken ), bKeyQuoted );
		if ( !unicodeKeyToken[0] )
			break;

		// convert the key to ansi
		char ansiKeyToken[128];
		V_UnicodeToUTF8( unicodeKeyToken, ansiKeyToken, sizeof( ansiKeyToken ) );

		// if we have a C++ style comment, read to end of line and continue
		if ( !V_strnicmp( ansiKeyToken, "//", 2 ) )
		{
			pData = ReadToEndOfLine( pData );
			continue;
		}

		if ( !V_stricmp( ansiKeyToken, "}" ) ) 
		{
			WriteAsciiStringAsUnicode( targetBuffer, "}\n", false );
			continue;
		}

		// read the value, but do not translate
		bool bValueQuoted;
		wchar_t unicodeValueToken[MAX_LOCALIZED_CHARS];
		pData = ReadUnicodeTokenNoSpecial( pData, unicodeValueToken, 4096, bValueQuoted );
		if ( !unicodeValueToken[0] && !bValueQuoted )
			break;

		if ( !bFoundTokens )
		{
			if ( !V_stricmp( ansiKeyToken, "language" ) )
			{
				WriteUnicodeString( targetBuffer, unicodeKeyToken, bKeyQuoted );
				WriteAsciiStringAsUnicode( targetBuffer, "\t", false );
				WriteUnicodeString( targetBuffer, unicodeValueToken, bValueQuoted );
				WriteAsciiStringAsUnicode( targetBuffer, "\n", false );
			}
			else if ( !V_stricmp( ansiKeyToken, "lang" ) || !V_stricmp( ansiKeyToken, "tokens" ) )
			{
				WriteUnicodeString( targetBuffer, unicodeKeyToken, bKeyQuoted );
				WriteAsciiStringAsUnicode( targetBuffer, "\n", false );
				WriteAsciiStringAsUnicode( targetBuffer, "{\n", false );
				bFoundTokens = ( V_stricmp( ansiKeyToken, "tokens" ) == 0 );
			}
		}
		else
		{
			if ( !V_strnicmp( ansiKeyToken, "[english]", 9 ) )
			{
				// cull the english key and value
			}
			else
			{
				// check for optional end-of-line conditional
				bool bConditionQuoted;
				wchar_t conditional[MAX_LOCALIZED_CHARS];
				wchar_t *pTempData = ReadUnicodeToken( pData, conditional, MAX_LOCALIZED_CHARS, bConditionQuoted );

				// emit key value
				WriteUnicodeString( targetBuffer, unicodeKeyToken, bKeyQuoted );
				WriteAsciiStringAsUnicode( targetBuffer, "\t", false );
				WriteUnicodeString( targetBuffer, unicodeValueToken, bValueQuoted );

				if ( !bConditionQuoted && wcsstr( conditional, L"[$" ) )
				{
					// emit end-of-line conditional
					WriteAsciiStringAsUnicode( targetBuffer, "\t", false );
					WriteUnicodeString( targetBuffer, conditional, false );
					// accept the parsed token
					pData = pTempData;
				}

				WriteAsciiStringAsUnicode( targetBuffer, "\n", false );
			}
		}
	}

	// emit to the zip only, never write the converted data
	return WriteBufferToFile( pTargetName, targetBuffer, bWriteToZip, WRITE_TO_DISK_NEVER );
}

//-----------------------------------------------------------------------------
// Find the script file in mod dir first, then base mod dir. This is used to
// for dirs that don't have gameinfo's, i.e. _lv, _dlc, _tempcontent. The base
// mod dir usually anchors the processing script.
//-----------------------------------------------------------------------------
bool FindScriptFile( const char *pFilename, char *pOutBuff, int nOutBuffSize, bool bCanFallback )
{
	// try mod path first
	char scriptPath[MAX_PATH];
	V_ComposeFileName( g_szModPath, pFilename, scriptPath, sizeof( scriptPath ) );

	// caller gets path filled out regardless of presence
	V_strncpy( pOutBuff, scriptPath, nOutBuffSize );

	// the spec'd mod path trumps any fallback
	if ( g_pFullFileSystem->FileExists( scriptPath ) )
	{
		return true;
	}

	if ( !bCanFallback )
	{
		// not present, caller only wants the local mod path searched
		return false;
	}

	// strip suffix, try base mod path
	const char *pUnderscore = V_strrchr( g_szModPath, '_' );
	if ( !pUnderscore )
	{
		return false;
	}

	// needs to be a valid mod path suffix, strip the underscore
	// could be a _dlc, _lv, _tempcontent, _localization etc
	char baseModPath[MAX_PATH];
	V_strncpy( baseModPath, g_szModPath, pUnderscore - g_szModPath + 1 );

	// a valid base mod path will have a gameinfo.txt present
	char baseScriptPath[MAX_PATH];
	V_ComposeFileName( baseModPath, "gameinfo.txt", baseScriptPath, sizeof( baseScriptPath ) );
	if ( !g_pFullFileSystem->FileExists( baseScriptPath ) )
	{
		return false;
	}

	V_ComposeFileName( baseModPath, pFilename, baseScriptPath, sizeof( baseScriptPath ) );
	if ( !g_pFullFileSystem->FileExists( baseScriptPath ) )
	{
		return false;
	}

	// found
	V_strncpy( pOutBuff, baseScriptPath, nOutBuffSize );
	return true;
}

CUtlFilenameSymbolTable g_KVStringPool;

bool WriteCompiledKVPool( bool bWriteToZip )
{
	CUtlBuffer kvPoolBuffer;

	// save for xbox
	kvPoolBuffer.ActivateByteSwapping( true );

	char modName[MAX_PATH];
	V_FileBase( g_szModPath, modName, sizeof( modName ) );
	CRC32_t poolKey = CRC32_ProcessSingleBuffer( modName, V_strlen( modName ) );
	kvPoolBuffer.PutUnsignedInt( poolKey );

	if ( !g_KVStringPool.SaveToBuffer( kvPoolBuffer ) )
	{
		// should havce been able to save
		Error( "WriteCompiledKVPool() failed.\n" );
		return false;
	}

	if ( kvPoolBuffer.TellMaxPut() <= 4 )
	{
		// pool is empty, nothing to write
		return true;
	}

	if ( CommandLine()->FindParm( "-kvinfo" ) )
	{
		g_KVStringPool.SpewStrings();
	}

	// the kvpool only gets written when making a zip, its not a loose file concept
	return WriteBufferToFile( "kvpool.360.image", kvPoolBuffer, bWriteToZip, WRITE_TO_DISK_NEVER );
}

static unsigned int FindOrAddKVString( kvType_t kvType, const char *pKeyName, const char *pString )
{
	char cleanString[MAX_PATH];

	// normalize the string to be pooled
	V_strncpy( cleanString, pString, sizeof( cleanString ) );
	V_strlower( cleanString );
	V_FixSlashes( cleanString, '\\' );

	if ( kvType == KV_VMT )
	{
		// vmt should not have extensions in its path names (except include)
		// insted of spewing, we just quietly strip them, as the runtime does normally
		// this prevents duplicate pointless pool entries
		if ( pKeyName && !V_stristr( pKeyName, "include" ) )
		{
			if ( strchr( cleanString, '\\' ) && strchr( cleanString, '.' ) )
			{
				// strip extension
				V_StripExtension( cleanString, cleanString, sizeof( cleanString ) );
			}
		}
	}

	unsigned int keySymbol = (unsigned int)g_KVStringPool.FindOrAddFileName( cleanString );

	// evil, since this is going to be consumed on the xbox we have to use internal knowledge
	// of the string pool and do an inter-swap so the embedded shorts are in the expected
	// final read order.
	// swap the order to fix, as the write only sees this as an anonymous int (which is the incorrect thing to do)
	unsigned short file = ( keySymbol >> 16 ) & 0xFFFF;
	unsigned short path = keySymbol & 0xFFFF;
	keySymbol = ( path << 16 ) | file;

	return (unsigned int)keySymbol;
}

//-----------------------------------------------------------------------------
// Recursive compile KV to buffer
//-----------------------------------------------------------------------------
static bool CompileKVToBuffer_r( kvType_t kvType, KeyValues *pKV, CUtlBuffer &buffer )
{
	if ( buffer.IsText() ) // must be a binary buffer
		return false;

	if ( !buffer.IsValid() ) // must be valid, no overflows etc
		return false;

	for ( KeyValues *pSubKey = pKV->GetFirstSubKey(); pSubKey != NULL; pSubKey = pSubKey->GetNextKey() )
	{
		int dataType = pSubKey->GetDataType();
		const char *pKeyName = pSubKey->GetName();

		if ( kvType == KV_VMT )
		{
			if ( dataType != KeyValues::TYPE_NONE && pKeyName[0] == '%' )
			{
				// strip vmt tool keys, not used by runtime game
				continue;
			}
		}

		if ( dataType == KeyValues::TYPE_INT )
		{
			int value = pSubKey->GetInt();
			if ( value == 0 )
			{
				dataType = KeyValues::TYPE_COMPILED_INT_0;
			}
			else if ( value == 1 )
			{
				dataType = KeyValues::TYPE_COMPILED_INT_1;
			}
			else if ( value >= -128 && value <= 127 )
			{
				dataType = KeyValues::TYPE_COMPILED_INT_BYTE;
			}
		}

		// write type
		buffer.PutUnsignedChar( dataType );

		// write name
		unsigned int keySymbol = FindOrAddKVString( kvType, NULL, pKeyName );
		buffer.PutUnsignedInt( keySymbol );

		// write type
		switch ( dataType )
		{
		case KeyValues::TYPE_NONE:
			{
				CompileKVToBuffer_r( kvType, pSubKey, buffer );
				break;
			}

		case KeyValues::TYPE_STRING:
			{
				const char* pValueString = pSubKey->GetString();
				unsigned int valueSymbol = FindOrAddKVString( kvType, pKeyName, pValueString );
				buffer.PutUnsignedInt( valueSymbol );
				break;
			}

		case KeyValues::TYPE_WSTRING:
			{
				const wchar_t* pValueString = pSubKey->GetWString();
				int nLength = Q_wcslen( pValueString );
				buffer.PutUnsignedShort( nLength );
				for( int k = 0; k < nLength; ++k )
				{
					buffer.PutUnsignedShort( ( unsigned short ) pValueString[k] );
				}
				break;
			}

		case KeyValues::TYPE_INT:
			{
				int value = pSubKey->GetInt();
				buffer.PutInt( value );				
				break;
			}

		case KeyValues::TYPE_UINT64:
			{
				uint64 value = pSubKey->GetUint64();
				buffer.PutInt64( value );
				break;
			}

		case KeyValues::TYPE_FLOAT:
			{
				float value = pSubKey->GetFloat();
				buffer.PutFloat( value );
				break;
			}

		case KeyValues::TYPE_COLOR:
			{
				Color value = pSubKey->GetColor();
				buffer.PutUnsignedChar( value[0] );
				buffer.PutUnsignedChar( value[1] );
				buffer.PutUnsignedChar( value[2] );
				buffer.PutUnsignedChar( value[3] );
				break;
			}

		case KeyValues::TYPE_PTR:
			{
				void *pValue = pSubKey->GetPtr();
				buffer.PutUnsignedInt( (unsigned int)pValue );
				break;
			}

		case KeyValues::TYPE_COMPILED_INT_0:
			{
				// the type encodes the value
				break;
			}

		case KeyValues::TYPE_COMPILED_INT_1:
			{
				// the type encodes the value
				break;
			}

		case KeyValues::TYPE_COMPILED_INT_BYTE:
			{
				int value = pSubKey->GetInt();
				buffer.PutChar( value );				
				break;
			}

		default:
			// unknown key, needs support
			return false;
		}
	}

	// write tail, marks end of peers
	buffer.PutUnsignedChar( KeyValues::TYPE_NUMTYPES );

	return buffer.IsValid();
}

bool CompileKVToBuffer( const char *pKVFilename, kvType_t kvType, CUtlBuffer &inBuffer, CUtlBuffer &outBuffer )
{
	const char *pBuffer = (const char *)inBuffer.Base();

	// cannot compile exotic KVs with runtime dependent parsing
	// includes must be resolved at runtime due to variant search paths
	// conditionals are also dependent on runtime state
	if ( V_stristr( pBuffer, "#include" ) ||
		V_stristr( pBuffer, "#base" ) ||
		V_stristr( pBuffer, "[$" ) )
	{
		// cannot compile it
		return false;
	}

	KeyValues *pKV = new KeyValues( "kv" );
	if ( !pKV->LoadFromBuffer( pKVFilename, inBuffer ) )
	{
		// cannot compile it
		pKV->deleteThis();
		return false;
	}

	// mark as binary format for xbox
	outBuffer.Purge();
	outBuffer.ActivateByteSwapping( true );
	outBuffer.PutUnsignedChar( KV_BINARY_POOLED_FORMAT );

	// construct unique key based on moddir name
	// this is used to bind the string pool which is unique to each moddir
	char modName[MAX_PATH];
	V_FileBase( g_szModPath, modName, sizeof( modName ) );
	CRC32_t poolKey = CRC32_ProcessSingleBuffer( modName, V_strlen( modName ) );
	outBuffer.PutUnsignedInt( poolKey );

	int dataType = pKV->GetDataType();
	if ( dataType != KeyValues::TYPE_NONE )
	{
		// cannot compile it
		// this violates my understanding of a KV tree layout
		Assert( 0 );
		pKV->deleteThis();
		return false;
	}
	outBuffer.PutUnsignedChar( dataType );

	const char *pKVName = pKV->GetName();
	unsigned int keySymbol = FindOrAddKVString( kvType, NULL, pKVName );
	outBuffer.PutUnsignedInt( keySymbol );

	// iterate kv, compiling to binary, building pool
	if ( !CompileKVToBuffer_r( kvType, pKV, outBuffer ) )
	{
		// should have been able to compile it, logic error, fix it now
		Warning( "CompileKVToBuffer() failed on %s\n", pKVFilename );
		pKV->deleteThis();
		return false;
	}

	// succes
	pKV->deleteThis();
	return true;
}

bool CreateTargetFile_CompiledKV_TXT( const char *pSourceName, const char *pTargetName, bool bWriteToZip )
{
	CUtlBuffer	sourceBuffer;
	CUtlBuffer	targetBuffer;

	if ( !ReadFileToBuffer( pSourceName, sourceBuffer, true, false ) )
	{
		return false;
	}

	if ( !CompileKVToBuffer( pSourceName, KV_OTHER, sourceBuffer, targetBuffer ) )
	{
		// write source as is
		// source is unchanged, so no loose conversion gets written (only to zip)
		Warning( "Not Compiling: %s\n", pSourceName );
		return WriteBufferToFile( pTargetName, sourceBuffer, bWriteToZip, WRITE_TO_DISK_NEVER );
	}

	// write compiled KV to zip
	return WriteBufferToFile( pTargetName, targetBuffer, bWriteToZip, WRITE_TO_DISK_NEVER );
}

