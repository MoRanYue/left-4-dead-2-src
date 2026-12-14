//========= Copyright (c) 2026, Left 4 Dead 2 source restoration ============//
//
// Purpose: Minimal IAvi (VAvi001) implementation for the self-built valve_avi.
//
// The engine requires a non-NULL AVI interface on PC (sys_dll2.cpp), but the
// .avi recorder/material paths are legacy leftovers; L4D2 ships .bik videos
// only. Everything here is a safe no-op that keeps the interface valid.
//
//=============================================================================//

#include "tier0/platform.h"
#include "tier0/dbg.h"
#include "tier1/strtools.h"
#include "tier2/tier2.h"
#include "materialsystem/imaterial.h"
#include "filesystem.h"
#include "avi/iavi.h"

#include "tier0/memdbgon.h"

class CAvi : public IAvi
{
public:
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

	virtual void *QueryInterface( const char *pInterfaceName ) { return NULL; }
	virtual InitReturnVal_t Init() { return INIT_OK; }
	virtual void Shutdown() {}

	// IAvi
	virtual void SetMainWindow( void *hWnd ) {}

	virtual AVIHandle_t StartAVI( const AVIParams_t &params ) { return AVIHANDLE_INVALID; }
	virtual void FinishAVI( AVIHandle_t handle ) {}

	virtual void AppendMovieSound( AVIHandle_t h, short *buf, size_t bufsize ) {}
	virtual void AppendMovieFrame( AVIHandle_t h, const BGR888_t *pRGBData ) {}

	virtual AVIMaterial_t CreateAVIMaterial( const char *pMaterialName, const char *pFileName,
											 const char *pPathID )
	{
		return AVIMATERIAL_INVALID;
	}
	virtual void DestroyAVIMaterial( AVIMaterial_t hMaterial ) {}

	virtual void SetTime( AVIMaterial_t hMaterial, float flTime ) {}

	virtual IMaterial *GetMaterial( AVIMaterial_t hMaterial ) { return NULL; }

	virtual void GetTexCoordRange( AVIMaterial_t hMaterial, float *pMaxU, float *pMaxV )
	{
		*pMaxU = *pMaxV = 1.0f;
	}

	virtual void GetFrameSize( AVIMaterial_t hMaterial, int *pWidth, int *pHeight )
	{
		*pWidth = *pHeight = 0;
	}

	virtual int GetFrameRate( AVIMaterial_t hMaterial ) { return 0; }
	virtual int GetFrameCount( AVIMaterial_t hMaterial ) { return 0; }
	virtual void SetFrame( AVIMaterial_t hMaterial, float flFrame ) {}
};

static CAvi s_Avi;

IAvi *Avi_GetInterface()
{
	return static_cast< IAvi * >( &s_Avi );
}
