//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
//	STACK_TRANSLATION.CPP
//
//	Handle Stack/Symbol Translation for the XBox.
//=====================================================================================//

#include "vxconsole.h"
#include "tier0/stacktools.h"

static BOOL s_bReloadSymbols = true;

struct SymbolInfoStructs_t
{
	DMN_MODLOAD modLoad;
	DM_PDB_SIGNATURE pdbSignature;
	void *pEndAddress;
};

CUtlVector<SymbolInfoStructs_t> g_LoadedPDBs;

void StackTranslation_UnloadSymbols( void )
{
	for( int i = 0; i != g_LoadedPDBs.Count(); ++i )
	{
		DmUnloadSymbolsForModule( (ULONG_PTR)g_LoadedPDBs[i].modLoad.BaseAddress );
	}
	g_LoadedPDBs.RemoveAll();

	s_bReloadSymbols = true;
}


void LoadDebugInfoForModules( void )
{
	if( !g_connectedToApp )
	{
		StackTranslation_UnloadSymbols();
		return;
	}

	HRESULT error;
	PDM_WALK_MODULES pWalkMod = NULL;
	SymbolInfoStructs_t symbolInfoStruct;

	while( XBDM_NOERR == (error = DmWalkLoadedModules(&pWalkMod, &symbolInfoStruct.modLoad)) )
	{
		bool bAlreadyLoaded = false;
		for( int i = g_LoadedPDBs.Count(); --i >= 0; )
		{
			if( g_LoadedPDBs[i].modLoad.BaseAddress == symbolInfoStruct.modLoad.BaseAddress )
			{
				if( (g_LoadedPDBs[i].modLoad.CheckSum != symbolInfoStruct.modLoad.CheckSum) ||
					(g_LoadedPDBs[i].modLoad.TimeStamp != symbolInfoStruct.modLoad.TimeStamp) ||
					(g_LoadedPDBs[i].modLoad.Size != symbolInfoStruct.modLoad.Size) )
				{
					//not the right PDB. Reload
					DmUnloadSymbolsForModule( (ULONG_PTR)g_LoadedPDBs[i].modLoad.BaseAddress );
					g_LoadedPDBs.FastRemove( i );
				}
				else
				{
					bAlreadyLoaded = true;
				}
				break;
			}
		}

		if( bAlreadyLoaded )
			continue;

		if( DmFindPdbSignature( symbolInfoStruct.modLoad.BaseAddress, &symbolInfoStruct.pdbSignature ) == XBDM_NOERR )
		{
			if( DmLoadSymbolsForModuleEx( symbolInfoStruct.modLoad.Name, 
				symbolInfoStruct.modLoad.BaseAddress, 
				symbolInfoStruct.modLoad.Size, 
				symbolInfoStruct.modLoad.TimeStamp, 
				&symbolInfoStruct.pdbSignature ) == XBDM_NOERR )
			{
				//load it!
				symbolInfoStruct.pEndAddress = ((uint8 *)symbolInfoStruct.modLoad.BaseAddress) + symbolInfoStruct.modLoad.Size;
				bool bAppend = true;
				for( int i = 0; i != g_LoadedPDBs.Count(); ++i )
				{
					if( g_LoadedPDBs[i].modLoad.BaseAddress > symbolInfoStruct.modLoad.BaseAddress )
					{
						g_LoadedPDBs.InsertBefore( i, symbolInfoStruct );
						bAppend = false;
						break;
					}
				}

				if( bAppend )
				{
					g_LoadedPDBs.AddToTail( symbolInfoStruct );
				}
			}
		}
	}
	if (error != XBDM_ENDOFLIST)
	{
		// Handle error.
	}
	DmCloseLoadedModules(pWalkMod);

	s_bReloadSymbols = false;
}

void AddNetworkModPDBImageToSearchPath( char *&pWrite, int &iRemainingLength, const char *szInstallPath )
{
	int iLength;
	char szTemp[MAX_PATH];
	V_snprintf( szTemp, MAX_PATH, "%s\\*", szInstallPath );
	WIN32_FIND_DATA	searchForMods;
	HANDLE hSearch = FindFirstFile( szTemp, &searchForMods );
	szTemp[V_strlen(szTemp) - 2] = '\0'; //kill the "\*"
	if( hSearch != INVALID_HANDLE_VALUE )
	{
		do
		{
			if ( !( searchForMods.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
			{
				// skip files
				continue;
			}
			if( searchForMods.cFileName[0] == '.' )
			{
				if( (searchForMods.cFileName[1] == '\0') || ((searchForMods.cFileName[1] == '.') && (searchForMods.cFileName[2] == '\0')) )
					continue;
			}

			if( stricmp( searchForMods.cFileName, "bin" ) == 0 ) //skip bin directory
				continue;

#if 1
			//due to performance issues with crawling the network. Assume any directory is a mod directory with a bin subdir
			iLength = V_snprintf( pWrite, iRemainingLength, ";%s\\%s\\bin", szTemp, searchForMods.cFileName );
			pWrite += iLength;
			iRemainingLength -= iLength;
#else
			//check for bin directory
			WIN32_FIND_DATA	dummyData;
			V_snprintf( dummyData.cFileName, MAX_PATH, "%s\\%s\\bin\\*", szTemp, searchForMods.cFileName );

			int iDirLen = V_strlen( searchForMods.cFileName );
			char *pDirWrite = searchForMods.cFileName + iDirLen;
			//V_strncpy( pDirWrite, "\\bin\\*.dll", MAX_PATH - iDirLen );


			HANDLE hTest = FindFirstFile( dummyData.cFileName, &dummyData );
			if( hTest != INVALID_HANDLE_VALUE ) // directory\bin\* exists. Assume it's a mod and add the path
			{
				FindClose( hTest );
				V_strncpy( pDirWrite, "\\bin", MAX_PATH - iDirLen );

				//directory has a bin directory. Assume it's a mod directory and add it to the path.
				iLength = V_snprintf( pWrite, iRemainingLength, ";%s\\%s\\bin", szTemp, searchForMods.cFileName );
				pWrite += iLength;
				iRemainingLength -= iLength;
			}
#endif
		} while ( FindNextFile( hSearch, &searchForMods ) && (iRemainingLength > 1) );
		FindClose( hSearch );
	}
}

//-----------------------------------------------------------------------------
//	FindFirstImage
//
//-----------------------------------------------------------------------------
bool FindFirstImage( const char *pszRoot, WIN32_FIND_DATA *pFindData )
{
	bool bFound = false;
	if ( pszRoot )
	{
		WIN32_FIND_DATA local;
		WIN32_FIND_DATA *pSafe = &local;

		if ( pFindData )
		{
			pSafe = pFindData;
		}

		char szPath[MAX_PATH];
		V_ComposeFileName( pszRoot, "DVD_*", szPath, sizeof( szPath ) );
		HANDLE h = FindFirstFile( szPath, pSafe );
		if ( h != INVALID_HANDLE_VALUE )
		{
			do
			{
				if ( !stricmp( pSafe->cFileName, "." ) || !stricmp( pSafe->cFileName, ".." ) )
				{
					continue;
				}
				if ( !( pSafe->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
				{
					// skip files
					continue;
				}
				bFound = true;
			}
			while ( !bFound && FindNextFile( h, pSafe ) );
			FindClose( h );
		}
	}
	return bFound;

}

void AddEntirePDBImageListToSearchPath( char *&pWrite, int &iRemainingLength )
{
	//add all the dvd image pdb's from fileserver. Hopefully starting with the currently synced image
	//adapted from InstallDlg_BuildImageList()
	//TODO: load from newest to oldest
	
	//Flat     :  expect immediate children of g_installPath to be named with the DVD_%d_%d_... convention.
	//Otherwise:  expect grandchildren (one level deeper) to be named with the DVD_%d_%d... convention.
	bool bFlat = FindFirstImage( g_installPath, NULL );

	// get list of DVD images
	char szPath[MAX_PATH];
	V_ComposeFileName( g_installPath, bFlat ? "PDBs\\DVD_*" : "*", szPath, sizeof( szPath ) );

	WIN32_FIND_DATA	childData;	
	WIN32_FIND_DATA	imageData;	
	HANDLE h = FindFirstFile( szPath, &childData );
	if ( h != INVALID_HANDLE_VALUE )
	{
		do
		{
			if ( !( childData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
			{
				// skip files
				continue;
			}
			if( childData.cFileName[0] == '.' )
			{
				if( (childData.cFileName[1] == '\0') || ((childData.cFileName[1] == '.') && (childData.cFileName[2] == '\0')) )
					continue;
			}


			char szInstallPath[MAX_PATH];
			V_strncpy( szInstallPath, g_installPath, sizeof( szInstallPath ) );

			if ( bFlat )
			{
				imageData = childData;

				V_AppendSlash( szInstallPath, sizeof( szInstallPath ) );
				V_strncat( szInstallPath, "\\PDBs", sizeof( szInstallPath ) );
			}
			else
			{
				V_AppendSlash( szInstallPath, sizeof( szInstallPath ) );
				V_strncat( szInstallPath, childData.cFileName, sizeof( szInstallPath ) );

				V_AppendSlash( szInstallPath, sizeof( szInstallPath ) );
				V_strncat( szInstallPath, "\\PDBs", sizeof( szInstallPath ) );

				if ( !FindFirstImage( szInstallPath, &imageData ) )
				{
					continue;
				}
			}

			V_AppendSlash( szInstallPath, sizeof( szInstallPath ) );
			V_strncat( szInstallPath, imageData.cFileName, sizeof( szInstallPath ) );

			//add this image and it's bin directory to the search path
			int iLength = V_snprintf( pWrite, iRemainingLength, ";%s\\bin;%s", szInstallPath, szInstallPath );
			//int iLength = V_snprintf( pWrite, iRemainingLength, ";%s\\bin", szInstallPath ); //only load image/bin since default.xex's pdb is usually uninteresting
			pWrite += iLength;
			iRemainingLength -= iLength;


			//add mod subdirectories
			AddNetworkModPDBImageToSearchPath( pWrite, iRemainingLength, szInstallPath );
		}
		while ( FindNextFile( h, &childData ) && (iRemainingLength > 1) );
		FindClose( h );
	}
}

void AddSyncedPDBImageToSearchPath( char *&pWrite, int &iRemainingLength )
{
	//  get current version
	const char *pLoadedVersionString = UpdateCurrentImageVersionString();

	//Another adaptation of InstallDlg_BuildImageList()
	//Flat     :  expect immediate children of g_installPath to be named with the DVD_%d_%d_... convention.
	//Otherwise:  expect grandchildren (one level deeper) to be named with the DVD_%d_%d... convention.
	bool bFlat = FindFirstImage( g_installPath, NULL );

	// get list of DVD images
	char szPath[MAX_PATH];
	V_ComposeFileName( g_installPath, bFlat ? "DVD_*" : "*", szPath, sizeof( szPath ) );

	WIN32_FIND_DATA	childData;	
	WIN32_FIND_DATA	imageData;	
	HANDLE h = FindFirstFile( szPath, &childData );
	if ( h != INVALID_HANDLE_VALUE )
	{
		do
		{
			if ( !( childData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
			{
				// skip files
				continue;
			}
			if( childData.cFileName[0] == '.' )
			{
				if( (childData.cFileName[1] == '\0') || ((childData.cFileName[1] == '.') && (childData.cFileName[2] == '\0')) )
					continue;
			}


			char szInstallPath[MAX_PATH];
			V_strncpy( szInstallPath, g_installPath, sizeof( szInstallPath ) );

			if ( bFlat )
			{
				imageData = childData;
			}
			else
			{
				V_AppendSlash( szInstallPath, sizeof( szInstallPath ) );
				V_strncat( szInstallPath, childData.cFileName, sizeof( szInstallPath ) );

				if ( !FindFirstImage( szInstallPath, &imageData ) )
				{
					continue;
				}
			}

			V_AppendSlash( szInstallPath, sizeof( szInstallPath ) );
			V_strncat( szInstallPath, imageData.cFileName, sizeof( szInstallPath ) );

			char szVersionPath[MAX_PATH];
			V_ComposeFileName( szInstallPath, "version.txt", szVersionPath, sizeof( szVersionPath ) );
			char *pVersionDetailString = NULL;
			if ( !Sys_Exists( szVersionPath ) )
			{
				continue;
			}
			if ( Sys_LoadFile( szVersionPath, (void**)&pVersionDetailString ) == -1 )
			{
				continue;
			}

			if ( (pVersionDetailString != NULL) && !V_strcmp( pVersionDetailString, pLoadedVersionString ) )
			{
				//this is the current image
				int iOffset = V_strlen( szInstallPath ) - V_strlen( imageData.cFileName );
				char *pWritePDBDir = szInstallPath + iOffset; //should be just after the last slash

				V_snprintf( pWritePDBDir, sizeof( szInstallPath ) - iOffset, "PDBs\\%s", imageData.cFileName );				

				//add this image and it's bin directory to the search path
				int iLength = V_snprintf( pWrite, iRemainingLength, ";%s\\bin;%s", szInstallPath, szInstallPath );
				pWrite += iLength;
				iRemainingLength -= iLength;

				//add mod subdirectories
				AddNetworkModPDBImageToSearchPath( pWrite, iRemainingLength, szInstallPath );

				break;
			}
		}
		while ( FindNextFile( h, &childData ) && (iRemainingLength > 1) );
		FindClose( h );
	}
}


void StackTranslation_ResetSymbolSearchPath( void )
{
	// DISABLED - needs a rewrite, not compliant, confusing, and not error tolerant.
	return;

	char szTemp[MAX_PATH];
	char szSearchPath[131072]; //Path approached 55k during initial testing when adding every available network path
	char *pWrite = szSearchPath;
	*pWrite = '\0';
	int iRemainingLength = 131072;

	for( int i = 0; i != g_LoadedPDBs.Count(); ++i )
	{
		DmUnloadSymbolsForModule( (ULONG_PTR)g_LoadedPDBs[i].modLoad.BaseAddress );
	}
	g_LoadedPDBs.RemoveAll();
	
	//first up, local paths. game, game/bin, game/*for each mod*/bin
	{
		bool bIsCurrentDirectory = false;
		int iLength;
		if( g_localPath[0] != '\0' )
		{
			iLength = V_strlen( g_localPath );
			memcpy( pWrite, g_localPath, iLength + 1 );
		}
		else
		{
			iLength = GetCurrentDirectory( MAX_PATH, pWrite );
			bIsCurrentDirectory = true;
		}
		
		if( iLength != 0 )
		{
			V_FixupPathName( szTemp, MAX_PATH, pWrite );
			*pWrite = '\0';
			iLength = V_strlen( szTemp );
			bool bValidPath = true;
			
			char *pRead = szTemp + iLength;
			if( bIsCurrentDirectory )
			{
				//opted not to check for game\bin because that's not guaranteed to be the p4 sync pattern even though it's the standard
				while( (pRead > szTemp) && (*pRead != '\\') )
				{
					--pRead;
				}

				if( (pRead == szTemp) || (V_stricmp( pRead, "\\bin" ) != 0) )
				{
					bValidPath = false;
				}
				else
				{
					*pRead = '\0'; //strip \bin from the path to get the the game directory
				}
			}

			if( bValidPath )
			{
				//working directory is not completely fubar. Add it

				iLength = V_snprintf( pWrite, iRemainingLength, "%s\\bin;%s", szTemp, szTemp );
				pWrite += iLength;
				iRemainingLength -= iLength;

				//Have game/ and game/bin/
				//now add all mod bin directories
				{
					pRead[0] = '\\';
					pRead[1] = '*';
					pRead[2] = '\0';

					WIN32_FIND_DATA	childData;
					HANDLE h = FindFirstFile( szTemp, &childData );
					pRead[0] = '\0';
					if ( h != INVALID_HANDLE_VALUE )
					{
						do
						{
							if ( !( childData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
							{
								// skip files
								continue;
							}
							if( childData.cFileName[0] == '.' )
							{
								if( (childData.cFileName[1] == '\0') || ((childData.cFileName[1] == '.') && (childData.cFileName[2] == '\0')) )
									continue;
							}

							if( stricmp( childData.cFileName, "X360_DVD_PDBs" ) == 0 )
								continue; //handled more specifically below

							WIN32_FIND_DATA	dummyData;
							V_snprintf( dummyData.cFileName, MAX_PATH, "%s\\%s\\bin\\*.pdb", szTemp, childData.cFileName );

							int iDirLen = V_strlen( childData.cFileName );
							char *pDirWrite = childData.cFileName + iDirLen;
							
							HANDLE hTest = FindFirstFile( dummyData.cFileName, &dummyData );
							if( hTest != INVALID_HANDLE_VALUE ) // directory\bin\*.pdb exists. Assume it's a mod and add the path
							{
								FindClose( hTest );
								V_strncpy( pDirWrite, "\\bin", MAX_PATH - iDirLen );

								//directory has a bin directory. Assume it's a mod directory and add it to the path.
								iLength = V_snprintf( pWrite, iRemainingLength, ";%s\\%s", szTemp, childData.cFileName );
								pWrite += iLength;
								iRemainingLength -= iLength;
							}
						}
						while ( FindNextFile( h, &childData ) );
						FindClose( h );
					}
				}

				//Add X360_DVD_PDBs and subdirectories containing pdb's
				if( g_bLocallySyncDVDPDBs )
				{
					char *pDVDSubStr = pRead + V_snprintf( pRead, MAX_PATH + pRead - szTemp, "\\X360_DVD_PDBs\\*" ) - 2;

					WIN32_FIND_DATA	childData;
					HANDLE h = FindFirstFile( szTemp, &childData );
					pDVDSubStr[0] = '\0'; //strip the "\*"

					if ( h != INVALID_HANDLE_VALUE )
					{
						//dvd image pdb directory exists, add it
						iLength = V_snprintf( pWrite, iRemainingLength, ";%s\\bin;%s", szTemp, szTemp );
						pWrite += iLength;
						iRemainingLength -= iLength;

						//add mod bin subdirectories
						do
						{
							if ( !( childData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
							{
								// skip files
								continue;
							}
							if( childData.cFileName[0] == '.' )
							{
								if( (childData.cFileName[1] == '\0') || ((childData.cFileName[1] == '.') && (childData.cFileName[2] == '\0')) )
									continue;
							}

							WIN32_FIND_DATA	dummyData;
							V_snprintf( dummyData.cFileName, MAX_PATH, "%s\\%s\\bin\\*.pdb", szTemp, childData.cFileName );

							int iDirLen = V_strlen( childData.cFileName );
							char *pDirWrite = childData.cFileName + iDirLen;
							//V_strncpy( pDirWrite, "\\bin\\*.dll", MAX_PATH - iDirLen );


							HANDLE hTest = FindFirstFile( dummyData.cFileName, &dummyData );
							if( hTest != INVALID_HANDLE_VALUE ) // directory\bin\*.pdb exists. Assume it's a mod and add the path
							{
								FindClose( hTest );
								V_strncpy( pDirWrite, "\\bin", MAX_PATH - iDirLen );

								//directory has a bin directory. Assume it's a mod directory and add it to the path.
								iLength = V_snprintf( pWrite, iRemainingLength, ";%s\\%s", szTemp, childData.cFileName );
								pWrite += iLength;
								iRemainingLength -= iLength;
							}
						}
						while ( FindNextFile( h, &childData ) );
						FindClose( h );
					}
				}
			}
		}
	}

	//also add the network path for the pdb's of the synced image, just in case
	AddSyncedPDBImageToSearchPath( pWrite, iRemainingLength ); //try to use the pdb's from the synced image first

	//	AddEntirePDBImageListToSearchPath( pWrite, iRemainingLength ); //this can get really long
	

	char *pSearchPath = szSearchPath;
	if( *pSearchPath == ';' ) //possible to have this be the first character in some failure cases
		++pSearchPath;

	DmSetSymbolSearchPath( pSearchPath );
	//MessageBox( NULL, pSearchPath, "PDB search path", 0 );
}


void StackTranslation_Startup( void )
{
	StackTranslation_ResetSymbolSearchPath();
}

//360 debug libraries don't include a way to look up module name from an address
bool X360GetModuleNameFromAddress( void *pAddress, CHAR *ModuleName, SIZE_T BufferSize )
{
	int iHigh = g_LoadedPDBs.Count();

	if( iHigh == 0 )
		return false;

	int iLow = 0;
	SymbolInfoStructs_t *pStructs = g_LoadedPDBs.Base();

	//binary search
	while( iLow < iHigh )
	{
		int iCurrent = (iLow + iHigh) >> 1;
		if( pAddress < pStructs[iCurrent].modLoad.BaseAddress )
		{
			iHigh = iCurrent;
		}
		else
		{
			if( pAddress < pStructs[iCurrent].pEndAddress )
			{
				//this is the one
				V_strncpy( ModuleName, pStructs[iCurrent].modLoad.Name, BufferSize );
				return true;
			}

			iLow = iCurrent + 1;
		}
	}

	if( iHigh < g_LoadedPDBs.Count() )
	{
		if( pAddress > pStructs[iHigh].modLoad.BaseAddress )
		{
			if( pAddress < pStructs[iHigh].pEndAddress )
			{
				//this is the one
				V_strncpy( ModuleName, pStructs[iHigh].modLoad.Name, BufferSize );
				return true;
			}
		}
	}

	return false;
}

//only returns false if we ran out of buffer space.
bool StackTranslation_TranslatePointer( ULONG_PTR pAddress, char *pTranslationOut, int iTranslationBufferLength, TranslateStackInfo_StyleFlags_t style )
{
	if( pTranslationOut == NULL )
		return false;

	if( iTranslationBufferLength <= 0 )
		return false;

	if( s_bReloadSymbols )
		LoadDebugInfoForModules();

	//sample desired output
	// valid translation -		"tier0.dll!CHelperFunctionsLoader::TranslatePointer - u:\Dev\L4D\src\tier0\stacktools.cpp(162) + 4 bytes"
	// fallback translation -	"tier0.dll!0x01234567"

	tchar *pWrite = pTranslationOut;
	*pWrite = '\0';
	int iLength;

	if( style & TSISTYLEFLAG_MODULENAME )
	{
		if( !X360GetModuleNameFromAddress( (void *)pAddress, pWrite, iTranslationBufferLength ) )
			V_strncpy( pWrite, "unknown_module", iTranslationBufferLength );

		iLength = strlen( pWrite );
		pWrite += iLength;
		iTranslationBufferLength -= iLength;

		if( iTranslationBufferLength < 2 )
			return false; //need more buffer

		if( style & TSISTYLEFLAG_SYMBOLNAME )
		{
			*pWrite = '!';
			++pWrite;
			--iTranslationBufferLength;
			*pWrite = '\0';
		}			
	}

	ULONG dwDisplacement;

	//use symbol name to test if the rest is going to work. So grab it whether they want it or not
	if( DmGetSymbolFromAddress( pAddress, pWrite, min( iTranslationBufferLength, MAX_PATH ), &dwDisplacement ) != XBDM_NOERR )
	{
		_snprintf( pWrite, iTranslationBufferLength, "0x%p", pAddress );
		return (int)strlen( pWrite ) < iTranslationBufferLength;
	}
	else if( style & TSISTYLEFLAG_SYMBOLNAME )
	{
		iLength = strlen( pWrite );
		pWrite += iLength;
		iTranslationBufferLength -= iLength;
	}
	else
	{
		*pWrite = '\0'; //symbol name lookup worked, but unwanted, discard
	}

	if( style & (TSISTYLEFLAG_FULLPATH | TSISTYLEFLAG_SHORTPATH | TSISTYLEFLAG_LINE | TSISTYLEFLAG_LINEANDOFFSET) )
	{
		if( pWrite != pTranslationOut ) //if we've written anything yet, separate the printed data from the file name and line
		{
			if( iTranslationBufferLength < 6 )
				return false; //need more buffer

			pWrite[0] = ' '; //append " - "
			pWrite[1] = '-';
			pWrite[2] = ' ';
			pWrite[3] = '\0';
			pWrite += 3;
			iTranslationBufferLength -= 3;
		}

		ULONG iLine;
		char szFileName[MAX_PATH];
		if( DmGetSourceLineFromAddress( pAddress, szFileName, MAX_PATH, &iLine ) == XBDM_NOERR )
		{
			if( style & TSISTYLEFLAG_FULLPATH )
			{
				iLength = strlen( szFileName );
				memcpy( pWrite, szFileName, iLength + 1 );
				pWrite += iLength;
				iTranslationBufferLength -= iLength;
			}
			else if( style & TSISTYLEFLAG_SHORTPATH )
			{
				//shorten the path and copy
				iLength = strlen( szFileName );
				char *pShortened = szFileName + iLength;
				int iSlashesAllowed = 3;
				while( pShortened > szFileName )
				{
					if( (*pShortened == '\\') || (*pShortened == '/') )
					{
						--iSlashesAllowed;
						if( iSlashesAllowed == 0 )
							break;
					}

					--pShortened;
				}

				iLength = strlen( pShortened );
				if( iTranslationBufferLength <= iLength )
				{
					//Remove the " - " that we can't append to
					pWrite -= 3;
					iTranslationBufferLength += 3;
					*pWrite = '\0';
					return false;
				}

				memcpy( pWrite, szFileName, iLength + 1 );
				pWrite += iLength;
				iTranslationBufferLength -= iLength;
			}

			if( style & (TSISTYLEFLAG_LINE | TSISTYLEFLAG_LINEANDOFFSET) )
			{
				_snprintf( pWrite, iTranslationBufferLength, "(%d)", iLine ); //no line offset available with these functions
			}
		}
		else
		{
			//Remove the " - " that we didn't append to
			pWrite -= 3;
			iTranslationBufferLength += 3;
			*pWrite = '\0';
		}
	}

	return (int)strlen( pWrite ) < iTranslationBufferLength; //we have a mostly valid output, but didn't quite make it
}

extern void CommandCompleted( int errCode );
DWORD StackTranslation_GetTranslationInfoHandler( uint8 *pData, int iDataSize )
{
	if( s_bReloadSymbols )
		LoadDebugInfoForModules();

	if( iDataSize < (sizeof( int * ) + sizeof( uint32)) )
	{
		CommandCompleted( S_FALSE );
		return S_FALSE; //corrupt message
	}
	int iTranslated = 0;

	int *pRetValWrite = *(int **)pData; //where we return the number of translated entries
	pData += sizeof( int * );
	pRetValWrite = BigDWord( pRetValWrite ); //endian swap

	uint32 iRequestCount = *(uint32 *)pData;
	pData += sizeof( uint32 );
	iRequestCount = (uint32)BigDWord( (DWORD)iRequestCount );

	if( iDataSize < (int)(sizeof( int * ) + sizeof( uint32) + (sizeof( void * ) * iRequestCount) + sizeof( FullStackInfo_t * )) )
	{
		CommandCompleted( S_FALSE );
		return S_FALSE; //corrupt message
	}

	void **pAddresses = (void **)pData;
	pData += iRequestCount * sizeof( void * );
	FullStackInfo_t *pTranslateWrite = *(FullStackInfo_t **)pData;
	pTranslateWrite = BigDWord( pTranslateWrite ); //endian swap

	FullStackInfo_t *pStackInfoTemp = (FullStackInfo_t *)stackalloc( iRequestCount * sizeof( FullStackInfo_t ) );
	for( uint32 i = 0; i != iRequestCount; ++i )
	{
		pStackInfoTemp[i].pAddress = pAddresses[i]; //Don't bother byteswapping twice

		ULONG_PTR pAddress = (ULONG_PTR)BigDWord( (DWORD)pAddresses[i] );

		if( !X360GetModuleNameFromAddress( (void *)pAddress, pStackInfoTemp[i].szModuleName, sizeof( pStackInfoTemp[i].szModuleName ) ) )
		{
			pStackInfoTemp[i].szModuleName[0] = '\0';
		}

		ULONG offset;
		if( DmGetSymbolFromAddress( pAddress, pStackInfoTemp[i].szSymbol, sizeof( pStackInfoTemp[i].szSymbol ), &offset ) == XBDM_NOERR )
		{
			pStackInfoTemp[i].iSymbolOffset = (uint32)BigDWord( (DWORD)offset );
		}
		else
		{
			pStackInfoTemp[i].szSymbol[0] = '\0';
			pStackInfoTemp[i].iSymbolOffset = 0;
		}

		ULONG line;
		if( DmGetSourceLineFromAddress( pAddress, pStackInfoTemp[i].szFileName, sizeof(pStackInfoTemp[i].szFileName), &line ) == XBDM_NOERR )
		{
			pStackInfoTemp[i].iLine = (uint32)BigDWord( (DWORD)line );
		}
		else
		{
			pStackInfoTemp[i].szFileName[0] = '\0';
			pStackInfoTemp[i].iLine = 0;
		}
	}

	iTranslated = BigDWord( iRequestCount );
	
	if( SetXboxMemory( (void *)pTranslateWrite, pStackInfoTemp, sizeof( FullStackInfo_t ) * iRequestCount ) )
	{
		if( SetXboxMemory( (void *)pRetValWrite, &iTranslated, sizeof( int ) ) )
		{
			CommandCompleted( S_OK );
			return S_OK;
		}
	}

	CommandCompleted( S_FALSE );
	return S_FALSE;
}

bool RecursivePDBCopy( CProgress *pProgress, const char *szDestPath, char *pDestWritePosition, int iDestLengthRemaining, const char *szSourcePath, char *pSourceWritePosition, int iSourceLengthRemaining, int &iCopyCount )
{
	//Paths should end in \, Write positions just past that final slash

	V_strncpy( pSourceWritePosition, "*.*", iSourceLengthRemaining );
	
	WIN32_FIND_DATA searchResults;
	HANDLE hSearch = FindFirstFile( szSourcePath, &searchResults );
	*pSourceWritePosition = '\0'; //strip the *.* back off
	
	if( hSearch != INVALID_HANDLE_VALUE )
	{
		bool bFirstCopy = true;
		do
		{
			if( searchResults.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY )
			{
				//directory
				if( searchResults.cFileName[0] == '.' )
				{
					if( (searchResults.cFileName[1] == '\0') || ((searchResults.cFileName[1] == '.') && (searchResults.cFileName[2] == '\0')) )
						continue; //stupid "." or ".." directories
				}

				int iEntryNameLength = V_strlen( searchResults.cFileName );

				if( (iEntryNameLength >= iDestLengthRemaining) || (iEntryNameLength >= iSourceLengthRemaining) )
				{
					FindClose( hSearch );
					return false; //don't have room in path names to traverse
				}

				memcpy( pDestWritePosition, searchResults.cFileName, iEntryNameLength );
				memcpy( pSourceWritePosition, searchResults.cFileName, iEntryNameLength );
				pDestWritePosition[iEntryNameLength] = '\\';
				pSourceWritePosition[iEntryNameLength] = '\\';
				++iEntryNameLength;
				pDestWritePosition[iEntryNameLength] = '\0';
				pSourceWritePosition[iEntryNameLength] = '\0';

				if( !RecursivePDBCopy( pProgress, szDestPath, &pDestWritePosition[iEntryNameLength], iDestLengthRemaining - iEntryNameLength, 
										szSourcePath, &pSourceWritePosition[iEntryNameLength], iSourceLengthRemaining - iEntryNameLength, iCopyCount ) )
				{
					FindClose( hSearch );
					return false; //don't have room in path names to traverse
				}

				//strip directory back off
				*pDestWritePosition = '\0';
				*pSourceWritePosition = '\0';
			}
			else
			{
				//file
				int iEntryNameLength = V_strlen( searchResults.cFileName );

				if( (iEntryNameLength > 4) && (V_stricmp( &searchResults.cFileName[iEntryNameLength - 4], ".pdb" ) == 0) )
				{
					//a pdb, copy it
					if( bFirstCopy )
					{
						Sys_CreatePath( szDestPath );
						bFirstCopy = false;
					}

					memcpy( pDestWritePosition, searchResults.cFileName, iEntryNameLength + 1 );
					memcpy( pSourceWritePosition, searchResults.cFileName, iEntryNameLength + 1 );

					
					float sourceFileSize = 0.0f;
					WIN32_FILE_ATTRIBUTE_DATA fileAttributes;
					if ( GetFileAttributesEx( szSourcePath, GetFileExInfoStandard, &fileAttributes ) )
					{
						sourceFileSize = (float)fileAttributes.nFileSizeLow / (1024.0f * 1024.0f);
					}

					char statusBuff1[128];
					V_snprintf( statusBuff1, sizeof( statusBuff1 ), "Copying PDB to local disk (%.2f MB) ... Please Wait", sourceFileSize );

					pProgress->SetStatus( statusBuff1, szSourcePath, szDestPath );

					if( !CopyFile( szSourcePath, szDestPath, FALSE ) )
					{
						FindClose( hSearch );
						return false; //one failure to copy is warning enough that we should probably stop trying
					}
					++iCopyCount;

					//strip filename back off
					*pDestWritePosition = '\0';
					*pSourceWritePosition = '\0';
				}
			}
		} while ( FindNextFile( hSearch, &searchResults ) );
		FindClose( hSearch );
	}

	return true;
}

bool StackTranslation_CopyDVDPDBsToLocalFolder( const char *pDVDImagePath, CProgress *pProgress, int *pNumPDBsCopied )
{
	if( g_localPath[0] == '\0' )
		return false;

	char szDestinationPath[MAX_PATH];
	int iDestLength = V_strlen( g_localPath );
	memcpy( szDestinationPath, g_localPath, iDestLength + 1 );
	
	//trim trailing slashes
	while( (iDestLength > 0) && ((szDestinationPath[iDestLength - 1] == '\\') || (szDestinationPath[iDestLength - 1] == '/')) )
	{
		--iDestLength;
		szDestinationPath[iDestLength] = '\0';
	}	
		
	iDestLength += V_snprintf( &szDestinationPath[iDestLength], MAX_PATH - iDestLength, "\\X360_DVD_PDBs\\" );

	char szSourcePath[MAX_PATH];
	V_strncpy( szSourcePath, pDVDImagePath, MAX_PATH );
	int iSourceLength = V_strlen( szSourcePath );

	char szImageName[MAX_PATH];
	//pDVDImagePath path should be roughly "\\fileserver\user\XBox\Xbox_PROJECTNAME\DVD_YYYY_MM_DD_HH_MM_AM", we need that last bit saved and stripped off
	for( char *pParse = &szSourcePath[iSourceLength]; pParse >= szSourcePath; --pParse )
	{
		if( (*pParse == '\\') || (*pParse == '/') )
		{
			++pParse;
			if( V_strnicmp( pParse, "DVD_", 4 ) == 0 )
			{
				//sweet, found the image name
				V_strncpy( szImageName, pParse, MAX_PATH );
				iSourceLength = pParse - szSourcePath;
				*pParse = '\0';
				break;
			}
			else
			{
				return false;
			}
		}
	}

	//szSourcePath should now be "\\fileserver\user\XBox\Xbox_PROJECTNAME\" and szImageName should be "DVD_YYYY_MM_DD_HH_MM_AM"
	iSourceLength += V_snprintf( &szSourcePath[iSourceLength], MAX_PATH - iSourceLength, "PDBs\\%s\\", szImageName );
	
	//szSourcePath should now be "\\fileserver\user\XBox\Xbox_PROJECTNAME\PDBs\DVD_YYYY_MM_DD_HH_MM_AM\", pSourcePathDynamicPart should be pointing at the null terminator
	
	//check to make sure our path is correct by checking for existance of default.pdb
	V_strncpy( &szSourcePath[iSourceLength], "default.pdb", MAX_PATH - iSourceLength );
	if( !Sys_Exists( szSourcePath ) )
		return false;

	szSourcePath[iSourceLength] = '\0'; //strip the final "default.pdb" back off

	int iDummyCount = 0;
	if( pNumPDBsCopied == NULL )
		pNumPDBsCopied = &iDummyCount;

	return RecursivePDBCopy( pProgress, szDestinationPath, &szDestinationPath[iDestLength], MAX_PATH - iDestLength, szSourcePath, &szSourcePath[iSourceLength], MAX_PATH - iSourceLength, *pNumPDBsCopied );
}


//-----------------------------------------------------------------------------
// rc_StackTranslate
//
// Sent from application when addresses need to be translated
//-----------------------------------------------------------------------------
DWORD StackTranslation_BinaryHandler( uint8 *pData, int iDataSize )
{
	StackTranslation_BinaryHandler_Command_t command = (StackTranslation_BinaryHandler_Command_t)*pData;
	++pData;
	--iDataSize;
	switch( command )
	{
	case ST_BHC_LOADEDLIBARY:
		s_bReloadSymbols = true;
		//PrintToQueue( RGB( 0,255,0 ), "StackTranslation_BinaryHandler: Reloading module debug info\n" );
		break;

	case ST_BHC_GETTRANSLATIONINFO:
		return StackTranslation_GetTranslationInfoHandler( pData, iDataSize );
		break;

	NO_DEFAULT;
	}
	
	return S_OK;
}

