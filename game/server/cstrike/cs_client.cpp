//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//
//=============================================================================//
/*

===== tf_client.cpp ========================================================

  HL2 client/server game specific stuff

*/

#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "entitylist.h"
#include "physics.h"
#include "game.h"
#include "ai_network.h"
#include "ai_node.h"
#include "ai_hull.h"
#include "shake.h"
#include "player_resource.h"
#include "engine/ienginesound.h"
#include "cs_player.h"
#include "cs_gamerules.h"
#ifndef TERROR
#include "cs_bot.h"
#endif
#include "tier0/vprof.h"

// TERROR
#include "director.h"
#include "terrorplayer.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


extern CBaseEntity *FindPickerEntity( CBasePlayer *pPlayer );

extern bool			g_fGameOver;


void FinishClientPutInServer( CCSPlayer *pPlayer )
{
	// See if this player came across a transition
	bool continuingPlayer = false;
#ifdef TERROR
	if ( TheDirector->IsTransitioned() )
	{
		continuingPlayer = ToTerrorPlayer( pPlayer )->OnEndChangeLevel();
	}

	// Clear out our view entity in case we were looking through a camera on the previous level.
	// The engine holds on to this data via edicts, so looking through another ent's eyes will
	// end up looking through a completely different ent after the changelevel.
	pPlayer->SetViewEntity( NULL );
#endif

	if ( !continuingPlayer )
	{
		pPlayer->InitialSpawn();
#ifndef TERROR
		CCSBot *bot = dynamic_cast< CCSBot * >( pPlayer );
		if ( bot )
		{
			// Calls Spawn - lets not get recursive
			bot->Initialize( g_botInitProfile, g_botInitTeam );
		}
		else
		{
			//pPlayer->Spawn();	// TERROR: the director will spawn us in anyway...
		}
#endif

		if (!pPlayer->IsBot())
		{
			// When the player first joins the server, they
			pPlayer->m_iNumSpawns = 0;
			pPlayer->m_takedamage = DAMAGE_NO;
			pPlayer->pl.deadflag = true;
			pPlayer->m_lifeState = LIFE_DEAD;
			pPlayer->AddEffects( EF_NODRAW );
			pPlayer->ChangeTeam( TEAM_UNASSIGNED );
			pPlayer->SetThink( NULL );
			pPlayer->AddAccount( mp_startmoney.GetInt() );

			// Move them to the first intro camera.
			pPlayer->MoveToNextIntroCamera();
			pPlayer->SetMoveType( MOVETYPE_NONE );
		}
	}
	else if ( !pPlayer->IsBot() )
	{
		pPlayer->m_iNumSpawns = 0;
	}


	char sName[128];
	V_strncpy( sName, pPlayer->GetPlayerName(), sizeof( sName ) );

	// Bots don't have GetPlayerName set up yet, so just key off their name convar.
	if ( sName[0] == 0 )
	{
		const char *name = engine->GetClientConVarValue( pPlayer->entindex(), "name" );
		V_strncpy( sName, name, sizeof( sName ) );
	}

	// First parse the name and remove any %'s
	for ( char *pApersand = sName; pApersand != NULL && *pApersand != 0; pApersand++ )
	{
		// Replace it with a space
		if ( *pApersand == '%' )
				*pApersand = ' ';
	}

	// TERROR: don't notify of ZombiePlayerBots joining the server
	if ( !pPlayer->IsNetClient() && V_stristr( sName, "Zombie" ) )
	{
		return;
	}

	// notify other clients of player joining the game
	UTIL_ClientPrintAll( HUD_PRINTNOTIFY, "#Game_connected", sName[0] != 0 ? sName : "<unconnected>" );
}

/*
===========
ClientPutInServer

called each time a player is spawned into the game
============
*/
void ClientPutInServer( edict_t *pEdict, const char *playername )
{
	// Allocate a CBaseTFPlayer for pev, and call spawn
#ifdef TERROR
	CTerrorPlayer *pPlayer = CTerrorPlayer::CreatePlayer( "player", pEdict );
#else
	CCSPlayer *pPlayer = CCSPlayer::CreatePlayer( "player", pEdict );
#endif

	pPlayer->SetPlayerName( playername );
}


void ClientActive( edict_t *pEdict, bool bLoadGame )
{
	// Can't load games in CS!
	// But we can in Terror?
	//Assert( !bLoadGame );

	CCSPlayer *pPlayer = ToCSPlayer( CBaseEntity::Instance( pEdict ) );

#ifdef TERROR
	if ( TheDirector->IsTransitioned() )
	{
		const char *playername = engine->GetClientConVarValue( ENTINDEX( pEdict ), "name" );

		char trimmedName[MAX_PLAYER_NAME_LENGTH];
		Q_strncpy( trimmedName, playername, sizeof( trimmedName ) );
		pPlayer->PlayerData()->netname = AllocPooledString( trimmedName );
	}
#endif

	FinishClientPutInServer( pPlayer );
}


/*
===============
const char *GetGameDescription()

Returns the descriptive name of this .dll.  E.g., Half-Life, or Team Fortress 2
===============
*/
const char *GetGameDescription()
{
	if ( g_pGameRules ) // this function may be called before the world has spawned, and the game rules initialized
		return g_pGameRules->GetGameDescription();
	else
#ifdef TERROR
		return "Left 4 Dead 2";
#else
		return "Counter-Strike: Source";
#endif
}


//-----------------------------------------------------------------------------
// Purpose: Precache game-specific models & sounds
//-----------------------------------------------------------------------------
PRECACHE_REGISTER_BEGIN( GLOBAL, ClientGamePrecache )
	// Materials used by the client effects
	PRECACHE( MODEL, "sprites/white.vmt" );
#ifndef TERROR
	PRECACHE( MODEL, "sprites/physbeam.vmt" );
#endif

	// Legacy temp ents sounds
	PRECACHE( GAMESOUND, "Bounce.PistolShell" );
	PRECACHE( GAMESOUND, "Bounce.RifleShell" );
	PRECACHE( GAMESOUND, "Bounce.ShotgunShell" );
PRECACHE_REGISTER_END()

void ClientGamePrecache( void )
{
	// Flashbang-related files
	/*
	engine->ForceExactFile( "sprites/white.vmt" );
	engine->ForceExactFile( "sprites/white.vtf" );
	engine->ForceExactFile( "vgui/white.vmt" );
	engine->ForceExactFile( "vgui/white.vtf" );
	engine->ForceExactFile( "effects/flashbang.vmt" );
	engine->ForceExactFile( "effects/flashbang_white.vmt" );
	*/

	// Smoke grenade-related files
	engine->ForceExactFile( "particle/particle_smokegrenade1.vmt" );
	engine->ForceExactFile( "particle/particle_smokegrenade.vtf" );

	// Sniper scope
	engine->ForceExactFile( "sprites/scope_arc.vmt" );
	engine->ForceExactFile( "sprites/scope_arc.vtf" );

	// DSP presets - don't want people avoiding the deafening + ear ring
	engine->ForceExactFile( "scripts/dsp_presets.txt" );
}


// called by ClientKill and DeadThink
void respawn( CBaseEntity *pEdict, bool fCopyCorpse )
{
	if (gpGlobals->coop || gpGlobals->deathmatch)
	{
		if ( fCopyCorpse )
		{
			// make a copy of the dead body for appearances sake
			dynamic_cast< CBasePlayer* >( pEdict )->CreateCorpse();
		}

		// respawn player
#ifdef TERROR
		if ( TheDirector->IsTransitioned() )
		{
			ToTerrorPlayer(pEdict)->RestoreSpawn();
		}
		else
		{
			pEdict->Spawn();
		}
#else
		pEdict->Spawn();
#endif
	}
	else
	{       // restart the entire server
		engine->ServerCommand("reload\n");
	}
}

void GameStartFrame( void )
{
	VPROF( "GameStartFrame" );

	if ( g_fGameOver )
		return;

	gpGlobals->teamplay = teamplay.GetInt() ? true : false;
}

//=========================================================
// instantiate the proper game rules object
//=========================================================
void InstallGameRules()
{
#ifdef TERROR
	CreateGameRulesObject( "CTerrorGameRules" );
#else
	CreateGameRulesObject( "CCSGameRules" );
#endif
}
