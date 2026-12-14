//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: .360.VTF Creation
//
//=====================================================================================//

#include "MakeGameData.h"
#include "vtf/vtf.h"

static CUtlSymbolTable g_PWLTextureTable( 0, 32, true );

//-----------------------------------------------------------------------------
// Purpose: Returns true if specified texture name is marked for PWL.
//-----------------------------------------------------------------------------
bool IsTextureMarkedPWL( const char *pSourcePath )
{
	char szLookup[MAX_PATH];

	V_StripExtension( pSourcePath, szLookup, sizeof( szLookup ) );
	V_strlower( szLookup );
	V_RemoveDotSlashes( szLookup );

	if ( UTL_INVAL_SYMBOL != g_PWLTextureTable.Find( szLookup ) )
	{
		// texture is a PWL candidate
		return true;
	}

	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Builds the dictionary of PWL acceptable files.
//-----------------------------------------------------------------------------
bool BuildPWLTextureList( void )
{
	CUtlBuffer buffer;
	char szFilename[MAX_PATH];
	
	FindScriptFile( "materials/srgbvtfs.txt", szFilename, sizeof ( szFilename ), true );

	if ( !ReadFileToBuffer( szFilename, buffer, true, true ) )
	{
		Warning( "Missing expected SRGB dictionary '%s'.\nTexture Conversions will be wrong!\n", szFilename );
		return false;
	}

	// parse PWL texture list
	char szToken[MAX_PATH];
	while( buffer.IsValid() )
	{
		// get entire line due to possible spaces in filename
		buffer.GetLine( szToken, sizeof( szToken ) );

		// texture list may have empty lines and mangled CR-LF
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

		// normalize and add as full path
		char szFilename[MAX_PATH];
		char szFullPath[MAX_PATH];
		V_ComposeFileName( "materials", szToken, szFilename, sizeof( szFilename ) );
		V_ComposeFileName( g_szModPath, szFilename, szFullPath, sizeof( szFullPath ) );
		V_strlower( szFullPath );
		V_RemoveDotSlashes( szFullPath );

		// add unqiue names only
		if ( UTL_INVAL_SYMBOL == g_PWLTextureTable.Find( szFullPath ) )
		{
			g_PWLTextureTable.AddString( szFullPath );
		}
	}

	return true;	
}

//-----------------------------------------------------------------------------
// Purpose: Create the 360 VTF, use the library!
//-----------------------------------------------------------------------------
bool CreateTargetFile_VTF( const char *pSourceName, const char *pTargetName, bool bWriteToZip )
{
	CUtlBuffer	sourceBuffer;
	CUtlBuffer	targetBuffer;

	char szPWLName[MAX_PATH];
	char *pInputName = (char *)pSourceName;
	if ( IsTextureMarkedPWL( pSourceName ) )
	{
		V_StripExtension( pSourceName, szPWLName, sizeof( szPWLName ) );
		V_DefaultExtension( szPWLName, ".pwl.vtf", sizeof( szPWLName ) );
		if ( DoesFileExist( szPWLName ) )
		{
			pInputName = szPWLName;
			Msg( "PWL: '%s' -> '%s'\n", pSourceName, pInputName );
		}
		else
		{
			Warning( "Error: Missing PWL: '%s', failing to '%s'\n", szPWLName, pSourceName );
		}
	}

	if ( !ReadFileToBuffer( pInputName, sourceBuffer ) )
	{
		return false;
	}

	// using library conversion routine
	bool bSuccess = ConvertVTFTo360Format( pInputName, sourceBuffer, targetBuffer, NULL );
	if ( bSuccess )
	{
		bSuccess = WriteBufferToFile( pTargetName, targetBuffer, bWriteToZip, g_WriteModeForConversions );
	}

	return bSuccess;
}

//-----------------------------------------------------------------------------
// Get the preload data for a vtf file
//-----------------------------------------------------------------------------
bool GetPreloadData_VTF( const char *pFilename, CUtlBuffer &fileBufferIn, CUtlBuffer &preloadBufferOut )
{
	char szPWLName[MAX_PATH];
	char *pInputName = (char *)pFilename;
	if ( IsTextureMarkedPWL( pFilename ) )
	{
		V_StripExtension( pFilename, szPWLName, sizeof( szPWLName ) );
		V_DefaultExtension( szPWLName, ".pwl.vtf", sizeof( szPWLName ) );
		if ( DoesFileExist( szPWLName ) )
		{
			pInputName = szPWLName;
		}
		else
		{
			Warning( "Error: Missing PWL: '%s', failing to '%s'\n", szPWLName, pFilename );
		}
	}

	if ( !GetVTFPreload360Data( pInputName, fileBufferIn, preloadBufferOut ) )
	{
		Warning( "Can't preload: '%s', has bad version\n", pInputName );
		return false;
	}

	return true;
}

bool CreateTargetFile_VMT( const char *pSourceName, const char *pTargetName, bool bWriteToZip )
{
	CUtlBuffer	sourceBuffer;
	CUtlBuffer	targetBuffer;

	if ( !ReadFileToBuffer( pSourceName, sourceBuffer, true, false ) )
	{
		return false;
	}

	if ( !CompileKVToBuffer( pSourceName, KV_VMT, sourceBuffer, targetBuffer ) )
	{
		// write source as is
		// vmt is unchanged, so no loose conversion gets written (only to zip)
		Warning( "Not Compiling: %s\n", pSourceName );
		return WriteBufferToFile( pTargetName, sourceBuffer, bWriteToZip, WRITE_TO_DISK_NEVER );
	}

	// write compiled VMT to zip
	return WriteBufferToFile( pTargetName, targetBuffer, bWriteToZip, WRITE_TO_DISK_NEVER );
}