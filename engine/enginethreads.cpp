//========== Copyright © 2005, Valve Corporation, All rights reserved. ========
//
// Purpose:
//
//=============================================================================

#include "enginethreads.h"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"


bool g_bThreadedEngine = false;
int g_nMaterialSystemThread = 1;
int g_nServerThread = 0;
