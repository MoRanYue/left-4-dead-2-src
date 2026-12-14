//========= Copyright © 1996-2009, Valve Corporation, All rights reserved. ============//
//
// Purpose: Steam API context hooks
//

#include "mm_framework.h"

#include "memdbgon.h"

#if !defined( _X360 ) && !defined( NO_STEAM ) && !defined( SWDS )

// Context for the Game Coordinator
static GCSDK::CGCClient g_GCClient;
GCSDK::CGCClient *GGCClient()
{
	return &g_GCClient;
}

static CSteamAPIContext g_SteamAPIContext;
CSteamAPIContext *steamapicontext = &g_SteamAPIContext;

// Init the steam APIs
void SteamApiContext_Init()
{
	if ( !SteamAPI_InitSafe() )
		return;

	if ( !steamapicontext->Init() )
		return;

#ifndef _DEMO
	if ( SteamClient() )
	{
		ISteamGameCoordinator *pGCInterface = 
			(ISteamGameCoordinator*)SteamClient()->GetISteamGenericInterface( SteamAPI_GetHSteamUser(), SteamAPI_GetHSteamPipe(), STEAMGAMECOORDINATOR_INTERFACE_VERSION );
		GGCClient()->BInit( pGCInterface );
	}
#endif
}

// Shut down the steam APIs
void SteamApiContext_Shutdown()
{
	steamapicontext->Clear();
	// SteamAPI_Shutdown(); << Steam shutdown is controlled by engine
	GGCClient()->Uninit();
	GCSDK::UninitTempTextBuffers();
}

#else

class CSteamAPIContext *steamapicontext = NULL;
void SteamApiContext_Init()
{
}

void SteamApiContext_Shutdown()
{
}

GCSDK::CGCClient *GGCClient()
{
	return NULL;
}

#endif
