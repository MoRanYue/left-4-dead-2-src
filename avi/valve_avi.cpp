//========= Copyright (c) 2026, Left 4 Dead 2 source restoration ============//
//
// Purpose: Exported CreateInterface() for the self-built valve_avi module.
//
//=============================================================================//

#include "tier0/platform.h"
#include "tier1/strtools.h"
#include "avi/ibik.h"
#include "avi/iavi.h"

IBik *Bik_GetInterface();
IAvi *Avi_GetInterface();

extern "C" __declspec( dllexport ) void *CreateInterface( const char *pName, int *pReturnCode )
{
	if ( pReturnCode )
		*pReturnCode = 0;

	if ( !pName )
		return NULL;

	if ( !Q_stricmp( pName, BIK_INTERFACE_VERSION ) )
		return static_cast< IBik * >( Bik_GetInterface() );

	if ( !Q_stricmp( pName, AVI_INTERFACE_VERSION ) )
		return static_cast< IAvi * >( Avi_GetInterface() );

	if ( pReturnCode )
		*pReturnCode = 1;
	return NULL;
}
