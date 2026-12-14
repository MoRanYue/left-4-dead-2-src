//========= Copyright (c) 2026, Left 4 Dead 2 source restoration ============//
//
// Purpose: Self-built implementation of Valve's Bink video module (valve_avi).
//
// The leaked tree contains public/avi/ibik.h but no implementation and Rad's
// Bink SDK headers. The retail game ships binkw32.dll (Bink 1.9) and a matching
// import library, so we drive that runtime directly:
//
//   * CreateMaterial() reads the .bik through IFileSystem (VPK aware), spills it
//     to a temp file because BinkOpen() wants a real path, and opens it.
//   * A procedural BGR888 texture (padded up to power-of-two) is created and
//     refreshed through an ITextureRegenerator on every decoded frame.
//   * Update() decodes, copies into the texture and advances, honouring the
//     loop flag; audio goes through Bink's DirectSound backend when the engine
//     hands us a device.
//
//=============================================================================//

#include "tier0/platform.h"
#include "tier0/dbg.h"
#include "tier1/keyvalues.h"
#include "tier1/strtools.h"
#include "tier1/generichash.h"
#include "tier2/tier2.h"
#include "filesystem.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/itexture.h"
#include "vtf/vtf.h"
#include "avi/ibik.h"
#include <windows.h>

#include "bink_api.h"

#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// Video description parsed from the Bink header (offsets are the Bink 1.x
// layout: an 'BIK'/'BIKi' signature followed by fixed 32-bit fields).
//-----------------------------------------------------------------------------
struct BikHeader_t
{
	unsigned int m_nWidth;
	unsigned int m_nHeight;
	unsigned int m_nFrameCount;
	unsigned int m_nFrameRate;
	unsigned int m_nFrameRateDiv;
};

static bool ParseBikHeader( const unsigned char *pData, int nSize, BikHeader_t *pOut )
{
	if ( nSize < 0x24 || pData[0] != 'B' || pData[1] != 'I' || pData[2] != 'K' )
		return false;

	// Bink 1 header layout (offsets from the 'BIKx' signature):
	//   0x04 file size, 0x08 frame count, 0x0C largest frame, 0x10 frame count,
	//   0x14 width, 0x18 height, 0x1C fps, 0x20 fps divisor, 0x24 flags.
	unsigned int nFrames, nFps, nFpsDiv, nWidth, nHeight;
	Q_memcpy( &nFrames,  pData + 0x08, 4 );
	Q_memcpy( &nWidth,   pData + 0x14, 4 );
	Q_memcpy( &nHeight,  pData + 0x18, 4 );
	Q_memcpy( &nFps,     pData + 0x1C, 4 );
	Q_memcpy( &nFpsDiv,  pData + 0x20, 4 );

	if ( nWidth == 0 || nHeight == 0 || nWidth > 4096 || nHeight > 4096 )
		return false;
	if ( nFrames == 0 || nFrames > 200000 )
		return false;
	if ( nFps == 0 || nFpsDiv == 0 )
		return false;

	pOut->m_nWidth        = nWidth;
	pOut->m_nHeight       = nHeight;
	pOut->m_nFrameCount   = nFrames;
	pOut->m_nFrameRate    = nFps;
	pOut->m_nFrameRateDiv = nFpsDiv;
	return true;
}

static int NextPow2( int nValue )
{
	int nResult = 1;
	while ( nResult < nValue )
		nResult <<= 1;
	return nResult;
}

//-----------------------------------------------------------------------------
// One playing video: Bink handle, texture + material, frame staging buffer.
//-----------------------------------------------------------------------------
class CBikMaterial
{
public:
	CBikMaterial() :
		m_pBink( NULL ), m_pTexture( NULL ), m_pMaterial( NULL ), m_pRegen( NULL ),
		m_pStaging( NULL ), m_nWidth( 0 ), m_nHeight( 0 ), m_nTexWidth( 0 ), m_nTexHeight( 0 ),
		m_nFrameCount( 0 ), m_nFrameRate( 0 ), m_nFrameRateDiv( 1 ), m_nCurrentFrame( 0 ),
		m_bLoop( false )
	{
		m_tempPath[ 0 ] = 0;
	}

	BINK				*m_pBink;
	ITexture			*m_pTexture;
	IMaterial			*m_pMaterial;
	class CBikTextureRegen *m_pRegen;

	unsigned char		*m_pStaging;		// m_nTexWidth x m_nTexHeight, BGR888

	int					m_nWidth;
	int					m_nHeight;
	int					m_nTexWidth;
	int					m_nTexHeight;

	int					m_nFrameCount;
	int					m_nFrameRate;
	int					m_nFrameRateDiv;
	int					m_nCurrentFrame;
	bool				m_bLoop;
	bool				m_bFinished;		// non-loop clip reached its end

	char				m_tempPath[ MAX_PATH ];
};

//-----------------------------------------------------------------------------
// Copies the newest decoded frame into the procedural texture.
//-----------------------------------------------------------------------------
class CBikTextureRegen : public ITextureRegenerator
{
public:
	CBikTextureRegen( CBikMaterial *pMaterial ) : m_pMaterial( pMaterial ) {}

	virtual void RegenerateTextureBits( ITexture *pTexture, IVTFTexture *pVTFTexture, Rect_t *pRect )
	{
		if ( !m_pMaterial || !m_pMaterial->m_pStaging )
			return;

		const int nCopyWidth  = ( m_pMaterial->m_nWidth < pVTFTexture->Width() ) ? m_pMaterial->m_nWidth : pVTFTexture->Width();
		const int nCopyHeight = ( m_pMaterial->m_nHeight < pVTFTexture->Height() ) ? m_pMaterial->m_nHeight : pVTFTexture->Height();
		const int nSrcPitch   = m_pMaterial->m_nTexWidth * 3;
		const int nDstPitch   = pVTFTexture->RowSizeInBytes( 0 );
		unsigned char *pDst   = pVTFTexture->ImageData( 0, 0, 0 );

		if ( !pDst )
			return;

		// Fill the WHOLE texture, not just the video rectangle: the UI may draw
		// the material with 0..1 texcoords (GetTexCoordRange() is advisory), and
		// any texel we skip keeps whatever the allocator left there, which shows
		// up as magenta bands around the video.
		const int nDstTexHeight = pVTFTexture->Height();
		for ( int y = 0; y < nDstTexHeight; ++y )
		{
			unsigned char *pRowDst = pDst + y * nDstPitch;
			if ( y < nCopyHeight )
			{
				Q_memcpy( pRowDst, m_pMaterial->m_pStaging + y * nSrcPitch, nCopyWidth * 3 );
				if ( nDstPitch > nCopyWidth * 3 )
					Q_memset( pRowDst + nCopyWidth * 3, 0, nDstPitch - nCopyWidth * 3 );
			}
			else
			{
				Q_memset( pRowDst, 0, nDstPitch );
			}
		}
	}

	virtual void Release() { delete this; }

	CBikMaterial *m_pMaterial;
};

//-----------------------------------------------------------------------------
// The module
//-----------------------------------------------------------------------------
class CBik : public IBik
{
public:
	CBik() : m_pSoundDevice( NULL ), m_bSoundInstalled( false ) {}

	// IAppSystem
	virtual bool Connect( CreateInterfaceFn factory )
	{
		if ( !factory )
			return false;

		CreateInterfaceFn factoryList[ 1 ] = { factory };
		ConnectTier2Libraries( factoryList, 1 );

		return ( g_pMaterialSystem != NULL ) && ( g_pFullFileSystem != NULL );
	}

	virtual void Disconnect()
	{
		DisconnectTier2Libraries();
	}

	virtual void *QueryInterface( const char *pInterfaceName )
	{
		return NULL;
	}

	virtual InitReturnVal_t Init()
	{
		return INIT_OK;
	}

	virtual void Shutdown()
	{
		for ( int i = 0; i < ( int )m_Materials.Count(); ++i )
			DestroyMaterial( ( BIKMaterial_t )i );

		m_Materials.Purge();
	}

	// IBik
	virtual BIKMaterial_t CreateMaterial( const char *pMaterialName, const char *pFileName,
										  const char *pPathID, int flags )
	{
		if ( !g_pMaterialSystem || !g_pFullFileSystem )
			return BIKMATERIAL_INVALID;

		// --- read the file (VPK or loose) -------------------------------
		int nFileSize = 0;
		unsigned char *pFileData = ReadWholeFile( pFileName, pPathID, &nFileSize );
		if ( !pFileData )
		{
			Warning( "valve_avi: unable to read '%s'\n", pFileName );
			return BIKMATERIAL_INVALID;
		}

		BikHeader_t header;
		if ( !ParseBikHeader( pFileData, nFileSize, &header ) )
		{
			Warning( "valve_avi: '%s' is not a Bink 1 video\n", pFileName );
			free( pFileData );
			return BIKMATERIAL_INVALID;
		}

		// BinkOpen() only accepts a path on disk, so spill it to %TEMP%.
		char szTempPath[ MAX_PATH ];
		GetTempPathA( sizeof( szTempPath ), szTempPath );
		Q_snprintf( szTempPath, sizeof( szTempPath ), "%sl4d2_bik_%08x_%d.bik",
					szTempPath, HashString( pFileName ), ( int )( m_Materials.Count() ) );

		FILE *fp = fopen( szTempPath, "wb" );
		if ( !fp )
		{
			Warning( "valve_avi: unable to create temp file '%s'\n", szTempPath );
			free( pFileData );
			return BIKMATERIAL_INVALID;
		}
		fwrite( pFileData, 1, nFileSize, fp );
		fclose( fp );
		free( pFileData );

		BINK *pBink = BinkOpen( szTempPath, 0 );
		if ( !pBink )
		{
			Warning( "valve_avi: BinkOpen failed for '%s' (%s)\n", pFileName,
					 BinkGetError() ? BinkGetError() : "unknown error" );
			DeleteFileA( szTempPath );
			return BIKMATERIAL_INVALID;
		}

		// --- texture + material ---------------------------------------
		CBikMaterial *pMat = new CBikMaterial();
		pMat->m_pBink        = pBink;
		pMat->m_nWidth       = ( int )header.m_nWidth;
		pMat->m_nHeight      = ( int )header.m_nHeight;
		pMat->m_nTexWidth    = NextPow2( pMat->m_nWidth );
		pMat->m_nTexHeight   = NextPow2( pMat->m_nHeight );
		pMat->m_nFrameCount  = ( int )header.m_nFrameCount;
		pMat->m_nFrameRate   = ( int )header.m_nFrameRate;
		pMat->m_nFrameRateDiv= ( int )header.m_nFrameRateDiv;
		pMat->m_nCurrentFrame= 0;
		pMat->m_bFinished    = false;
		pMat->m_bLoop        = ( flags & BIK_LOOP ) != 0;
		Q_strncpy( pMat->m_tempPath, szTempPath, sizeof( pMat->m_tempPath ) );

		pMat->m_pStaging = ( unsigned char * )malloc( pMat->m_nTexWidth * pMat->m_nTexHeight * 3 );
		if ( !pMat->m_pStaging )
		{
			BinkClose( pBink );
			DeleteFileA( szTempPath );
			delete pMat;
			return BIKMATERIAL_INVALID;
		}
		Q_memset( pMat->m_pStaging, 0, pMat->m_nTexWidth * pMat->m_nTexHeight * 3 );

		char szTextureName[ 64 ];
		Q_snprintf( szTextureName, sizeof( szTextureName ), "bik_%08x_%04x",
					HashString( pFileName ), ( unsigned short )m_Materials.Count() );

		const int nTextureFlags = TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD |
								  TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT;
		pMat->m_pTexture = g_pMaterialSystem->CreateProceduralTexture(
			szTextureName, TEXTURE_GROUP_OTHER, pMat->m_nTexWidth, pMat->m_nTexHeight,
			IMAGE_FORMAT_BGR888, nTextureFlags );

		if ( !pMat->m_pTexture || pMat->m_pTexture->IsError() )
		{
			Warning( "valve_avi: could not create video texture for '%s'\n", pFileName );
			if ( pMat->m_pTexture )
				pMat->m_pTexture->DecrementReferenceCount();
			free( pMat->m_pStaging );
			BinkClose( pBink );
			DeleteFileA( szTempPath );
			delete pMat;
			return BIKMATERIAL_INVALID;
		}

		pMat->m_pRegen = new CBikTextureRegen( pMat );
		pMat->m_pTexture->SetTextureRegenerator( pMat->m_pRegen );

		KeyValues *pVMTKeyValues = new KeyValues( "UnlitGeneric" );
		pVMTKeyValues->SetString( "$basetexture", szTextureName );
		pVMTKeyValues->SetInt( "$translucent", 1 );
		pVMTKeyValues->SetInt( "$ignorez", 1 );
		pVMTKeyValues->SetInt( "$nofog", 1 );
		pVMTKeyValues->SetInt( "$nocull", 1 );
		pMat->m_pMaterial = g_pMaterialSystem->CreateMaterial( pMaterialName, pVMTKeyValues );
		// CMaterial takes ownership of the procedural KeyValues (deleted in ~CMaterial); do not delete here.

		if ( !pMat->m_pMaterial )
		{
			Warning( "valve_avi: could not create material '%s'\n", pMaterialName );
			pMat->m_pTexture->SetTextureRegenerator( NULL );
			pMat->m_pTexture->DecrementReferenceCount();
			free( pMat->m_pStaging );
			BinkClose( pBink );
			DeleteFileA( szTempPath );
			delete pMat;
			return BIKMATERIAL_INVALID;
		}

		if ( pMat->m_bLoop )
			BinkSetWillLoop( pBink, 1 );

		if ( m_bSoundInstalled )
			BinkSetSoundOnOff( pBink, m_pSoundDevice ? 1 : 0 );

	// Deliberately do NOT decode here. The UI drives playback through
	// Update(); decoding eagerly and then calling BinkDoFrame() again on the
	// same frame makes Bink fail, which the UI treats as end-of-movie and
	// tears the material down every frame. The staging buffer starts black,
	// which is what a not-yet-updated video should look like anyway.

	m_Materials.AddToTail( pMat );
		return ( BIKMaterial_t )( m_Materials.Count() - 1 );
	}

	virtual void DestroyMaterial( BIKMaterial_t hMaterial )
	{
		CBikMaterial *pMat = GetMaterialInternal( hMaterial );
		if ( !pMat )
			return;

		if ( pMat->m_pBink )
			BinkClose( pMat->m_pBink );

		if ( pMat->m_pTexture )
		{
			pMat->m_pTexture->SetTextureRegenerator( NULL );
			pMat->m_pTexture->DecrementReferenceCount();
		}
		if ( pMat->m_pMaterial )
			pMat->m_pMaterial->DecrementReferenceCount();

		if ( pMat->m_tempPath[ 0 ] )
			DeleteFileA( pMat->m_tempPath );

		free( pMat->m_pStaging );
		delete pMat;
		m_Materials[ hMaterial ] = NULL;
	}

	virtual bool Update( BIKMaterial_t hMaterial )
	{
		CBikMaterial *pMat = GetMaterialInternal( hMaterial );
		if ( !pMat || !pMat->m_pBink || pMat->m_bFinished )
			return false;

		// Bink 1's BinkWait() returns non-zero while the next frame is still
		// being decoded; BinkDoFrame() returns zero even on success (verified
		// with a standalone probe against the retail binkw32.dll), so the
		// return value must not be treated as a failure flag.
		if ( BinkWait( pMat->m_pBink ) )
			return true;

		BinkDoFrame( pMat->m_pBink );

		CopyToTexture( pMat );

		BinkNextFrame( pMat->m_pBink );
		pMat->m_nCurrentFrame++;

		if ( pMat->m_nCurrentFrame >= pMat->m_nFrameCount )
		{
			if ( pMat->m_bLoop )
			{
				BinkGoto( pMat->m_pBink, 0, 1 );
				pMat->m_nCurrentFrame = 0;
			}
			else
			{
				pMat->m_bFinished = true;
			}
		}

		return true;
	}

	virtual bool ReadyForSwap( BIKMaterial_t hMaterial )
	{
		CBikMaterial *pMat = GetMaterialInternal( hMaterial );
		if ( !pMat || !pMat->m_pBink || pMat->m_bFinished )
			return false;
		return !BinkWait( pMat->m_pBink );
	}

	virtual IMaterial *GetMaterial( BIKMaterial_t hMaterial )
	{
		CBikMaterial *pMat = GetMaterialInternal( hMaterial );
		return pMat ? pMat->m_pMaterial : NULL;
	}

	virtual void GetTexCoordRange( BIKMaterial_t hMaterial, float *pMaxU, float *pMaxV )
	{
		CBikMaterial *pMat = GetMaterialInternal( hMaterial );
		if ( !pMat )
		{
			*pMaxU = *pMaxV = 1.0f;
			return;
		}
		*pMaxU = ( float )pMat->m_nWidth / ( float )pMat->m_nTexWidth;
		*pMaxV = ( float )pMat->m_nHeight / ( float )pMat->m_nTexHeight;
	}

	virtual void GetFrameSize( BIKMaterial_t hMaterial, int *pWidth, int *pHeight )
	{
		CBikMaterial *pMat = GetMaterialInternal( hMaterial );
		*pWidth  = pMat ? pMat->m_nWidth : 0;
		*pHeight = pMat ? pMat->m_nHeight : 0;
	}

	virtual int GetFrameRate( BIKMaterial_t hMaterial )
	{
		CBikMaterial *pMat = GetMaterialInternal( hMaterial );
		if ( !pMat || pMat->m_nFrameRateDiv <= 0 )
			return 30;
		return ( pMat->m_nFrameRate + pMat->m_nFrameRateDiv / 2 ) / pMat->m_nFrameRateDiv;
	}

	virtual int GetFrameCount( BIKMaterial_t hMaterial )
	{
		CBikMaterial *pMat = GetMaterialInternal( hMaterial );
		return pMat ? pMat->m_nFrameCount : 0;
	}

	virtual void SetFrame( BIKMaterial_t hMaterial, float flFrame )
	{
		CBikMaterial *pMat = GetMaterialInternal( hMaterial );
		if ( !pMat )
			return;

		int nFrame = ( int )flFrame;
		if ( nFrame < 0 )
			nFrame = 0;
		if ( nFrame >= pMat->m_nFrameCount )
			nFrame = pMat->m_nFrameCount - 1;

		BinkGoto( pMat->m_pBink, ( unsigned int )nFrame, 1 );
		pMat->m_nCurrentFrame = nFrame;
	}

	virtual bool SetDirectSoundDevice( void *pDevice )
	{
		m_pSoundDevice = pDevice;
		BinkSetSoundSystem( BinkOpenDirectSound, ( unsigned int )pDevice );
		m_bSoundInstalled = true;

		for ( int i = 0; i < ( int )m_Materials.Count(); ++i )
		{
			if ( m_Materials[ i ] && m_Materials[ i ]->m_pBink )
				BinkSetSoundOnOff( m_Materials[ i ]->m_pBink, pDevice ? 1 : 0 );
		}
		return pDevice != NULL;
	}

	virtual bool SetMilesSoundDevice( void *pDevice )
	{
		m_pSoundDevice = pDevice;
		BinkSetSoundSystem( BinkOpenMiles, ( unsigned int )pDevice );
		m_bSoundInstalled = true;
		return pDevice != NULL;
	}

private:
	CBikMaterial *GetMaterialInternal( BIKMaterial_t hMaterial )
	{
		if ( hMaterial == BIKMATERIAL_INVALID || hMaterial >= m_Materials.Count() )
			return NULL;
		return m_Materials[ hMaterial ];
	}

	void CopyToTexture( CBikMaterial *pMat )
	{
		BinkCopyToBuffer( pMat->m_pBink, pMat->m_pStaging, pMat->m_nTexWidth * 3,
						  pMat->m_nTexHeight, 0, 0, BINKSURFACE24 );
		pMat->m_pTexture->Download();
	}

	//-----------------------------------------------------------------------------
	// Reads a VPK or loose file into memory.
	//-----------------------------------------------------------------------------
	unsigned char *ReadWholeFile( const char *pFileName, const char *pPathID, int *pOutSize )
	{
		*pOutSize = 0;

		// Loose file on disk (startup movies go through GetLocalPath).
		FILE *fp = fopen( pFileName, "rb" );
		if ( fp )
		{
			fseek( fp, 0, SEEK_END );
			int nSize = ( int )ftell( fp );
			fseek( fp, 0, SEEK_SET );
			unsigned char *pData = ( unsigned char * )malloc( nSize + 1 );
			if ( pData && fread( pData, 1, nSize, fp ) == ( size_t )nSize )
			{
				fclose( fp );
				*pOutSize = nSize;
				return pData;
			}
			free( pData );
			fclose( fp );
			return NULL;
		}

		// VPK path.
		FileHandle_t hFile = g_pFullFileSystem->Open( pFileName, "rb", pPathID ? pPathID : "GAME" );
		if ( !hFile )
			return NULL;

		int nSize = g_pFullFileSystem->Size( hFile );
		unsigned char *pData = ( unsigned char * )malloc( nSize + 1 );
		if ( !pData )
		{
			g_pFullFileSystem->Close( hFile );
			return NULL;
		}

		int nRead = g_pFullFileSystem->Read( pData, nSize, hFile );
		g_pFullFileSystem->Close( hFile );

		if ( nRead != nSize )
		{
			free( pData );
			return NULL;
		}

		*pOutSize = nSize;
		return pData;
	}

	CUtlVector< CBikMaterial * >	m_Materials;
	void							*m_pSoundDevice;
	bool							m_bSoundInstalled;
};

//-----------------------------------------------------------------------------
// Exposed interface
//-----------------------------------------------------------------------------
static CBik s_Bik;

IBik *Bik_GetInterface()
{
	return static_cast< IBik * >( &s_Bik );
}
