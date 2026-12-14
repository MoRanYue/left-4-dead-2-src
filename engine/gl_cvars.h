//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
// $NoKeywords: $
//
//===========================================================================//

#ifndef GL_CVARS_H
#define GL_CVARS_H

#ifdef _WIN32
#pragma once
#endif

#include "convar.h"
#include "cmd.h"

#include "tier2/tier2.h"
#include "matchmaking/imatchframework.h"
#include "server.h"

// Stuff that's dealt with by the material system
extern	ConVar	mat_wireframe;		// Draw the world in wireframe mode
extern	ConVar	mat_normals;		// Draw the world with vertex normals
extern	ConVar	mat_luxels;			// Draw lightmaps as checkerboards
extern  ConVar	mat_loadtextures;	// Can help load levels quickly for debugging.
extern	ConVar	mat_bumpbasis;		// Draw the world with the bump basis vectors drawn
extern	ConVar	mat_envmapsize;		// Dimensions of square skybox bitmap (in 3D screen shots, not game textures)
extern  ConVar  mat_envmaptgasize;
extern  ConVar  mat_levelflush;
extern	ConVar	mat_hdr_level;

static inline bool CanCheat()
{
	extern	ConVar	sv_cheats;
	extern	ConVar	cl_debug_respect_cheat_vars;

#ifdef _DEBUG
	bool bRespectCheatVars = cl_debug_respect_cheat_vars.GetBool() && !Cmd_IsRptActive();
	if ( bRespectCheatVars )
		return sv_cheats.GetBool();
	return true;
#else
	ConVar *pCvCheats = &sv_cheats;
	extern ConVar sv_hosting_lobby;
	if ( sv_hosting_lobby.IsFlagSet( FCVAR_DEVELOPMENTONLY ) )
		// Vitaliy: very strict checking to restrict cheating to non matchmaking listen-servers only!
		// When running from Perforce or SteamBeta all convars FCVAR_DEVELOPMENTONLY
		// flags are cleared, so we will not be checking any matchmaking settings.
		// When running from Steam Public the FCVAR_DEVELOPMENTONLY flag will stay intact
		// and we proceed with more checks.
	{
		if ( g_pMatchFramework && g_pMatchFramework->GetMatchSession() )
			pCvCheats = NULL;
		if ( sv.IsReserved() )
			pCvCheats = NULL;
		if ( sv_hosting_lobby.GetBool() )
			pCvCheats = NULL;
	}
	return ( ( pCvCheats && pCvCheats->GetBool() ) || Cmd_IsRptActive() );
#endif
}

static inline int WireFrameMode( void )
{
	if ( CanCheat() )
		return mat_wireframe.GetInt();
	return 0;
}

static inline bool ShouldDrawInWireFrameMode( void )
{
	if ( CanCheat() )
		return ( mat_wireframe.GetInt() != 0 );
	return false;
}

extern	ConVar	r_drawbrushmodels;

#endif	//GL_CVARS_H
