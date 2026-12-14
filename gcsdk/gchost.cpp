//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Holds a pointer to the GC's host's interface
//
//=============================================================================
#include "stdafx.h"


namespace GCSDK
{
IGameCoordinatorHost *g_pGCHost;

IGameCoordinatorHost *GGCHost()
{
	return g_pGCHost;
}


void SetGCHost( IGameCoordinatorHost *pHost )
{
	g_pGCHost = pHost;
}

} // namespace GCSDK
