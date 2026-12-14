//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $Workfile:     $
// $Date:         $
// $NoKeywords: $
//=============================================================================//
#include "server_pch.h"
#include "server.h"
#include "master.h"
#include "proto_oob.h"
#include "sv_main.h" // sv_getfakeclientcount()
#include "tier0/icommandline.h"
#include "findsteamservers.h"
#include "filesystem_engine.h"
#include "tier0/vcrmode.h"
#include "sv_steamauth.h"
#include "hltvserver.h"
#include "sv_master_legacy.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


bool g_bEnableMasterServerUpdater = true;


void SetMaster_f( const CCommand &args )
{
	if ( IsUsingMasterLegacyMode() )
	{
		g_pMaster->SetMaster_Legacy_f( args );
		return;
	}
	
	ISteamGameServer *s = Steam3Server().SteamGameServer();
	if ( !s )
		return;	
	
	const char *pszCmd = NULL;
	
	int count = args.ArgC();

	// Usage help
	if ( count < 2 )
	{
		ConMsg("Usage:\nsetmaster <enable | disable>\n");
		return;
	}

	pszCmd = args[1];
	if ( !pszCmd || !pszCmd[0] )
		return;

	// Check for disabling...
	if ( !Q_stricmp( pszCmd, "disable") )
	{
		g_bEnableMasterServerUpdater = false;
	}
	else if (!Q_stricmp( pszCmd, "enable") )
	{
		g_bEnableMasterServerUpdater = true;
	}
	else
	{
		ConMsg( "Invalid setmaster command\n" );
	}
	
	// Resend the rules just in case we added a new server.
	sv.SetMasterServerRulesDirty();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void Heartbeat_f()
{
	if ( g_nForkID != FORK_ID_PARENT_PROCESS )								// if we are the process parent, we won't advertise ourself to steam / xlsp
	{

		if ( IsUsingMasterLegacyMode() )
		{
			g_pMaster->Heartbeat_Legacy_f();
			return;
		}

		if( Steam3Server().SteamGameServer() )
		{
			Steam3Server().SteamGameServer()->ForceHeartbeat();
		}
	}
}


static ConCommand setmaster( "setmaster", SetMaster_f, "add/remove/enable/disable master servers", 0 );
static ConCommand heartbeat( "heartbeat", Heartbeat_f, "Force heartbeat of master servers", 0 );

