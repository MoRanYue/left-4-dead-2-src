//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=====================================================================================//

#pragma once

#include <windows.h>
#include <mmreg.h>
#include <stdio.h>
#include <stdlib.h>
#include <direct.h>
#include <io.h>
#include <time.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utime.h>
#include "tier0/dbg.h"
#include "tier0/icommandline.h"
#include "appframework/appframework.h"
#include "characterset.h"
#include "tier1/strtools.h"
#include "tier1/UtlVector.h"
#include "tier1/UtlBuffer.h"
#include "tier1/UtlString.h"
#include "tier1/UtlRBTree.h"
#include "tier1/UtlDict.h"
#include "tier1/UtlSortVector.h"
#include "tier1/UtlStringMap.h"
#include "tier1/UtlSymbol.h"
#include "tier1/KeyValues.h"
#include "tier1/lzss.h"
#include "lzma/lzma.h"
#include "datamap.h"
#include "XZipTool.h"
#include "../../common/scriplib.h"
#include "../../common/cmdlib.h"
#include "tier2/tier2.h"
#include "dmserializers/idmserializers.h"
#include "datamodel/dmattribute.h"
#include "datamodel/dmelement.h"
#include "studiobyteswap.h"
#include "studio.h"
#include "vphysics_interface.h"
#include "materialsystem/IMaterial.h"
#include "materialsystem/hardwareverts.h"
#include "optimize.h"
#include "soundchars.h"
#include "mdllib/mdllib.h"
#include "vphysics2_interface.h"
#include "fmtstr.h"
#include "unicodefilehelpers.h"

enum fileType_e
{
	FILETYPE_UNKNOWN = 0,	// taken as-is, no conversion needed
	FILETYPE_IGNORE,		// forces a cull
	FILETYPE_WAV,
	FILETYPE_VTF,
	FILETYPE_MDL,
	FILETYPE_ANI,
	FILETYPE_VTX,
	FILETYPE_VVD,
	FILETYPE_PHY,
	FILETYPE_PHZ,
	FILETYPE_BSP,
	FILETYPE_AIN,
	FILETYPE_CCDAT,
	FILETYPE_MP3,
	FILETYPE_RESLST,
	FILETYPE_PCF,
	FILETYPE_SCENEIMAGE,
	FILETYPE_NAV,			// Left4Dead
	FILETYPE_RAW,
	FILETYPE_LMP,
	FILETYPE_LOCALIZED_TXT,
	FILETYPE_VMT,
	FILETYPE_KV_TXT,
};

// Keep this enum in sync with s_pErrorStrings[]
enum modelProcessResult_e
{
	MODELPROCESS_SUCCESS = 0,
	MODELPROCESS_UNDEFINED_ERROR,
	MODELPROCESS_LOD_CULL_ERROR,
	MODELPROCESS_VTXVVD_MISMATCH,
	MODELPROCESS_READFILE_ERROR,
	MODELPROCESS_ALIGNMENT_ERROR,
	MODELPROCESS_BYTESWAP_ERROR,
};

static const char *s_pErrorStrings[] = 
{
	"PROCESS SUCCESS",
	"UNDEFINED ERROR",
	"LOD CULL FAILED",
	"VTX/VVD MISSING",
	"READFILE FAILED",
	"MISALIGNED DATA",
	"BYTESWAP FAILED",
};

typedef struct
{
	modelProcessResult_e	result;
	CUtlString				fileName;
} errorList_t;

enum kvType_t
{
	KV_VMT = 0,
	KV_OTHER
};

//-----------------------------------------------------------------------------
// MakeGameData.cpp
//-----------------------------------------------------------------------------
char								*MakeTemporaryFilename( char *pPath, int pathSize );
void								DeleteTemporaryFiles( const char *pFileMask );
bool								ReadFileToBuffer( const char *pSourceName, CUtlBuffer &buffer, bool bText = false, bool bNoOpenFailureWarning = false );
bool								WriteBufferToFile( const char *pTargetName, CUtlBuffer &buffer, bool bWriteToZip, DiskWriteMode_t writeMode );
int									CompareFileTime( const char *pFilenameA, const char *pFilenameB );
fileType_e							ResolveFileType( const char *pSourceName, char *pTargetName, int targetNameSize );
bool								DoesFileExist( const char *pFilename );
int									FindFiles( const char* pFileMask, bool bRecurse, CUtlVector<fileList_t> &fileList );
bool								IsLocalizedFile( const char *pFileName );
bool								IsLocalizedPath( const char *pFileName );
bool								IsLocalizedFileEnabled( const char *pFileName, const char *pLanguageSuffix = NULL );
bool								IsLocalizationFile( const char *pFilename );
bool								CompressCallback( CUtlBuffer &inputBuffer, CUtlBuffer &outputBuffer );
extern DiskWriteMode_t				g_WriteModeForConversions;
extern CXZipTool					g_MasterXZip;
extern char							g_szGamePath[];
extern char							g_szModPath[];
extern bool							g_bModPathIsValid;
extern CUtlVector< CUtlString >		g_GameNames;
extern bool							g_bForce;
extern bool							g_bQuiet;
extern bool							g_bMakeZip;
extern bool							g_bIsPlatformZip;
extern IPhysicsCollision			*g_pPhysicsCollision;
extern char							g_szSourcePath[];
extern CUtlVector< errorList_t >	g_errorList;
extern bool							g_bCompatibleZipFormat;
extern bool							g_bIsUpdateZip;

//-----------------------------------------------------------------------------
// MakeTextures.cpp
//-----------------------------------------------------------------------------
bool CreateTargetFile_VTF( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool GetPreloadData_VTF( const char *pFilename, CUtlBuffer &fileBufferIn, CUtlBuffer &preloadBufferOut );
bool BuildPWLTextureList( void );
bool CreateTargetFile_VMT( const char *pSourceName, const char *pTargetName, bool bWriteToZip );

//-----------------------------------------------------------------------------
// MakeScenes.cpp
//-----------------------------------------------------------------------------
bool CreateSceneImageFile( char const *pchModPath, bool bWriteToZip, bool bLittleEndian, bool bQuiet, DiskWriteMode_t eWriteModeForConversions );

//-----------------------------------------------------------------------------
// MakeSounds.cpp
//-----------------------------------------------------------------------------
bool CreateTargetFile_WAV( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool CreateTargetFile_MP3( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool GetPreloadData_WAV( const char *pFilename, CUtlBuffer &fileBufferIn, CUtlBuffer &preloadBufferOut );
void BuildAudioConversionRules( void );

//-----------------------------------------------------------------------------
// MakeMaps.cpp
//-----------------------------------------------------------------------------
bool CreateTargetFile_BSP( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool CreateTargetFile_AIN( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool CreateTargetFile_LMP( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool GetDependants_BSP( const char *pBspName, CUtlVector< CUtlString > *pList );

//-----------------------------------------------------------------------------
// MakeResources.cpp
//-----------------------------------------------------------------------------
bool CreateTargetFile_CCDAT( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool CreateTargetFile_RESLST( const char *pSourceName, const char *pTargetName, bool bWriteToZip );

//-----------------------------------------------------------------------------
// MakeModels.cpp
//-----------------------------------------------------------------------------
bool InitStudioByteSwap( void );
void ShutdownStudioByteSwap( void );
bool CreateTargetFile_Model( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool GetDependants_MDL( const char *pModelName, CUtlVector< CUtlString > *pList );
bool GetPreloadData_VHV( const char *pFilename, CUtlBuffer &fileBufferIn, CUtlBuffer &preloadBufferOut );
bool GetPreloadData_VTX( const char *pFilename, CUtlBuffer &fileBufferIn, CUtlBuffer &preloadBufferOut );
bool GetPreloadData_VVD( const char *pFilename, CUtlBuffer &fileBufferIn, CUtlBuffer &preloadBufferOut );
bool PreprocessModelFiles( CUtlVector<fileList_t> &fileList );

//-----------------------------------------------------------------------------
// MakeShaders.cpp
//-----------------------------------------------------------------------------
bool GetPreloadData_VCS( const char *pFilename, CUtlBuffer &fileBufferIn, CUtlBuffer &preloadBufferOut );

//-----------------------------------------------------------------------------
// MakeMisc.cpp
//-----------------------------------------------------------------------------
bool ProcessDXSupportConfig( bool bWriteToZip );
bool CreateTargetFile_RAW( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool CreateTargetFile_LocalizedTXT( const char *pSourceName, const char *pTargetName, bool bWriteToZip );
bool FindScriptFile( const char *pFilename, char *pOutBuff, int nOutBuffSize, bool bCanFallback );
bool WriteCompiledKVPool( bool bWriteToZip );
bool CompileKVToBuffer( const char *pKVFilename, kvType_t kvType, CUtlBuffer &inBuffer, CUtlBuffer &outBuffer );
bool CreateTargetFile_CompiledKV_TXT( const char *pSourceName, const char *pTargetName, bool bWriteToZip );

//-----------------------------------------------------------------------------
// MakeResources.cpp
//-----------------------------------------------------------------------------
bool CreateTargetFile_PCF( const char *pSourceName, const char *pTargetName, bool bWriteToZip );

//-----------------------------------------------------------------------------
// MakeZip.cpp
//-----------------------------------------------------------------------------
void SetupCriticalPreloadScript();

//-----------------------------------------------------------------------------
// MakeNavs.cpp
//-----------------------------------------------------------------------------
bool CreateTargetFile_NAV( const char *pSourceName, const char *pTargetName, bool bWriteToZip );

//-----------------------------------------------------------------------------
// MakeSoundCache.cpp
//-----------------------------------------------------------------------------
bool CreateAudioCacheFile( char const *pchModPath, bool bQuiet );
bool UpdateAudioCacheFile( char const *pchModPath, bool bQuiet );
