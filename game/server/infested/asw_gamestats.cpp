//====== Copyright © 1996-2006, Valve Corporation, All rights reserved. =======//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"
#include "asw_gamerules.h"
#include "asw_gamestats.h"
#include "usermessages.h"
#include "player_resource.h"
#include "team.h"
#include "hl2orange.spa.h"
#include "asw_marine.h"
#include "asw_marine_profile.h"
#include "asw_game_resource.h"
#include "asw_marine_resource.h"
#include "asw_campaign_save.h"
#include "asw_debrief_stats.h"
#include "asw_player.h"
#include "asw_equipment_list.h"
#include "ivrenderview.h"

// Must run with -gamestats to be able to turn on/off stats with ConVar below.
static ConVar asw_stats_track( "asw_stats_track", "1", FCVAR_ARCHIVE, "Turn on//off Infested stats tracking." );
static ConVar asw_stats_verbose( "asw_stats_verbose", "0", FCVAR_NONE, "Turn on//off verbose logging of stats." );
static ConVar asw_stats_nogameplaycheck( "asw_stats_nogameplaycheck", "0", FCVAR_NONE , "Disable normal check for valid gameplay, send stats regardless." );

CASWGameStats CASW_GameStats;

// max stats recorded per list
#define MAX_STATS_REPORTED 8000


byte GetLight( CASW_Marine *pMarine )
{
	if ( !pMarine )
		return 255;

	return pMarine->m_iLightLevel;
}

//-----------------------------------------------------------------------------
// Purpose: Constructor
// Input  :  - 
//-----------------------------------------------------------------------------
CASWGameStats::CASWGameStats()
{
	gamestats = this;
	m_bAddedEndOfMissionStats = false;
	Clear();	
}

//-----------------------------------------------------------------------------
// Purpose: Destructor
// Input  :  - 
//-----------------------------------------------------------------------------
CASWGameStats::~CASWGameStats()
{
	Clear();
}

//-----------------------------------------------------------------------------
// Purpose: Clear out game stats
// Input  :  - 
//-----------------------------------------------------------------------------
void CASWGameStats::Clear( void )
{
	m_reportedStats.Clear();
}

//-----------------------------------------------------------------------------
// Purpose: Adds our data to the gamestats data that gets uploaded.
//			Returns true if we added data, false if we didn't
//-----------------------------------------------------------------------------
bool CASWGameStats::AddDataForSend( KeyValues *pKV, StatSendType_t sendType )
{
	// we only have data to send at level shutdown
	if ( sendType != STATSEND_LEVELSHUTDOWN )
		return false;

	// do we have anything to report?
	if ( !m_reportedStats.m_bValidData )
		return false;

	// Save data per map.

	CUtlDict<ASW_Gamestats_LevelStats_t, unsigned short> &dictMapStats = m_reportedStats.m_dictMapStats;
	Assert( dictMapStats.Count() <= 1 );

	for ( int iMap = dictMapStats.First(); iMap != dictMapStats.InvalidIndex(); iMap = dictMapStats.Next( iMap ) )
	{
		// Get the current map.
		ASW_Gamestats_LevelStats_t *pCurrentMap = &dictMapStats[iMap];
		Assert( pCurrentMap );

		KeyValues *pKVData = new KeyValues( "asw_mapdata" );
		pKVData->SetInt( "TotalTime", pCurrentMap->m_Header.m_iTotalTime );

		pKV->AddSubKey( pKVData );

		// save deaths
		for ( int i = 0; i < pCurrentMap->m_aMarineDeaths.Count(); i++ )
		{
			ASW_Gamestats_LevelStats_t::MarineDeathsLump_t &lump = pCurrentMap->m_aMarineDeaths[i];

			pKVData = new KeyValues( "asw_deaths" );

			pKVData->SetInt( "Time", (int) lump.fTime );
			pKVData->SetInt( "X", lump.nPosition[0] );
			pKVData->SetInt( "Y", lump.nPosition[1] );
			pKVData->SetInt( "Z", lump.nPosition[2] );
			pKVData->SetInt( "AttackerClass", lump.iAttackerClass );
			pKVData->SetInt( "MarineProfile", lump.iMarineProfile );
			pKVData->SetInt( "Light", lump.iLightLevel );
			
			pKV->AddSubKey( pKVData );
		}

		for ( int i = 0; i < pCurrentMap->m_aMarineTookDamage.Count(); i++ )
		{
			ASW_Gamestats_LevelStats_t::MarineTookDamageLump_t &lump = pCurrentMap->m_aMarineTookDamage[i];

			pKVData = new KeyValues( "asw_damage" );

			pKVData->SetInt( "Time", (int) lump.fTime );
			pKVData->SetInt( "X", lump.nMarinePosition[0] );
			pKVData->SetInt( "Y", lump.nMarinePosition[1] );
			pKVData->SetInt( "Z", lump.nMarinePosition[2] );
			pKVData->SetInt( "AttackerX", lump.nAttackerPosition[0] );
			pKVData->SetInt( "AttackerY", lump.nAttackerPosition[1] );
			pKVData->SetInt( "AttackerZ", lump.nAttackerPosition[2] );
			pKVData->SetInt( "AttackerClass", lump.iAttackerClass );
			pKVData->SetInt( "Damage", lump.iDamage );
			pKVData->SetInt( "MarineProfile", lump.iMarineProfile );
			pKVData->SetInt( "Light", lump.iLightLevel );

			pKV->AddSubKey( pKVData );
		}


		for ( int i = 0; i < pCurrentMap->m_aBreadcrumbs.Count(); i++ )
		{
			ASW_Gamestats_LevelStats_t::BreadcrumbLump_t &lump = pCurrentMap->m_aBreadcrumbs[i];

			pKVData = new KeyValues( "asw_breadcrumb" );

			pKVData->SetInt( "Time", (int) lump.fTime );
			pKVData->SetInt( "X", lump.nMarinePosition[0] );
			pKVData->SetInt( "Y", lump.nMarinePosition[1] );
			pKVData->SetInt( "Z", lump.nMarinePosition[2] );
			pKVData->SetInt( "MarineProfile", lump.iMarineProfile );

			pKV->AddSubKey( pKVData );
		}

		for ( int i = 0; i < pCurrentMap->m_aReloads.Count(); i++ )
		{
			ASW_Gamestats_LevelStats_t::ReloadLump_t &lump = pCurrentMap->m_aReloads[i];

			pKVData = new KeyValues( "asw_reloads" );

			pKVData->SetInt( "Time", (int) lump.fTime );
			pKVData->SetInt( "X", lump.nMarinePosition[0] );
			pKVData->SetInt( "Y", lump.nMarinePosition[1] );
			pKVData->SetInt( "Z", lump.nMarinePosition[2] );
			pKVData->SetInt( "MarineProfile", lump.iMarineProfile );
			pKVData->SetInt( "Weapon", lump.iWeaponClass );
			

			pKV->AddSubKey( pKVData );
		}

		for ( int i = 0; i < pCurrentMap->m_aPickups.Count(); i++ )
		{
			ASW_Gamestats_LevelStats_t::PickupLump_t &lump = pCurrentMap->m_aPickups[i];

			pKVData = new KeyValues( "asw_pickups" );

			pKVData->SetInt( "Time", (int) lump.fTime );
			pKVData->SetInt( "X", lump.nMarinePosition[0] );
			pKVData->SetInt( "Y", lump.nMarinePosition[1] );
			pKVData->SetInt( "Z", lump.nMarinePosition[2] );
			pKVData->SetInt( "MarineProfile", lump.iMarineProfile );
			pKVData->SetInt( "Pickup", lump.iPickupClass );
			pKVData->SetInt( "Dropped", lump.iDroppedClass );

			pKV->AddSubKey( pKVData );
		}

		for ( int i = 0; i < pCurrentMap->m_aAlienSpawns.Count(); i++ )
		{
			ASW_Gamestats_LevelStats_t::AlienSpawnsLump_t &lump = pCurrentMap->m_aAlienSpawns[i];

			pKVData = new KeyValues( "asw_alienspawns" );

			pKVData->SetInt( "Time", (int) lump.fTime );
			pKVData->SetInt( "X", lump.nPosition[0] );
			pKVData->SetInt( "Y", lump.nPosition[1] );
			pKVData->SetInt( "Z", lump.nPosition[2] );
			pKVData->SetInt( "AlienClass", lump.iAlienClass );

			pKV->AddSubKey( pKVData );
		}

		for ( int i = 0; i < pCurrentMap->m_aAlienDeaths.Count(); i++ )
		{
			ASW_Gamestats_LevelStats_t::AlienDeathsLump_t &lump = pCurrentMap->m_aAlienDeaths[i];

			pKVData = new KeyValues( "asw_aliendeaths" );

			pKVData->SetInt( "Time", (int) lump.fTime );
			pKVData->SetInt( "X", lump.nPosition[0] );
			pKVData->SetInt( "Y", lump.nPosition[1] );
			pKVData->SetInt( "Z", lump.nPosition[2] );
			pKVData->SetInt( "AlienClass", lump.iAlienClass );

			pKV->AddSubKey( pKVData );
		}

		for ( int i = 0; i < pCurrentMap->m_aMarines.Count(); i++ )
		{
			ASW_Gamestats_LevelStats_t::MarinesLump_t &lump = pCurrentMap->m_aMarines[i];

			pKVData = new KeyValues( "asw_marines" );

			pKVData->SetInt( "MarineProfile", lump.iMarineProfile );
			pKVData->SetInt( "EquipPrimary", lump.iPrimaryEquip );
			pKVData->SetInt( "EquipSecondary", lump.iSecondaryEquip );
			pKVData->SetInt( "EquipExtra", lump.iExtraEquip );

			for ( int k=0;k<ASW_NUM_MARINE_SKILLS;k++ )
			{
				pKVData->SetInt( UTIL_VarArgs("MarineSkill%d", k) , lump.iMarineSkill[k] );
			}

			pKVData->SetInt( "TakenWound", lump.bTakenWoundDamage ? 1 : 0 );
			pKVData->SetInt( "HealthHalved", lump.bHealthHalved ? 1 : 0 );
			pKVData->SetInt( "Kills", lump.nKills );
			pKVData->SetInt( "Accuracy", lump.iAccuracy );
			pKVData->SetInt( "FriendlyFire", lump.nFriendlyFireDamage );
			pKVData->SetInt( "Damage", lump.nDamageTaken );
			pKVData->SetInt( "Shots", lump.nShotsFired );
			pKVData->SetInt( "ClassSpecific", lump.nClassSpecific );
			pKVData->SetInt( "SkillPointsAwarded", lump.iSkillPointsAwarded );

			pKV->AddSubKey( pKVData );
		}

		for ( int i = 0; i < pCurrentMap->m_aTeam.Count(); i++ )
		{
			ASW_Gamestats_LevelStats_t::TeamLump_t &lump = pCurrentMap->m_aTeam[i];

			pKVData = new KeyValues( "asw_team" );

			pKVData->SetInt( "TimeTaken", (int) lump.fTimeTaken );
			pKVData->SetInt( "Kills", lump.nKills );
			pKVData->SetInt( "RetryNum", lump.nRetryNum );
			pKVData->SetInt( "NumPlayers", lump.iNumPlayers );
			pKVData->SetInt( "Campaign", lump.bCampaign ? 1 : 0 );
			pKVData->SetInt( "Difficulty", lump.iDifficulty );
			pKVData->SetInt( "Skill", lump.iSkill );
			pKVData->SetInt( "MaxPlayers", lump.iMaxPlayers );

			pKV->AddSubKey( pKVData );
		}
	}

	// clear stats since we've now reported these
	m_reportedStats.Clear();

	return true;

}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CASWGameStats::Init( void )
{
	//ListenForGameEvent( "teamplay_game_over" );	
	m_bAddedEndOfMissionStats = false;

	return true;
}


//-----------------------------------------------------------------------------
// Purpose: Event handler
//-----------------------------------------------------------------------------
void CASWGameStats::FireGameEvent( IGameEvent *event )
{
	//const char *pEventName = event->GetName();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CASWGameStats::Event_LevelInit( void )
{
	ClearCurrentGameData();

	// Get the host ip and port.
	int nIPAddr = 0;
	short nPort = 0;
	ConVar *hostip = cvar->FindVar( "hostip" );
	if ( hostip )
	{
		nIPAddr = hostip->GetInt();
	}			

	ConVar *hostport = cvar->FindVar( "hostip" );
	if ( hostport )
	{
		nPort = hostport->GetInt();
	}			

	m_reportedStats.m_pCurrentGame->Init( STRING( gpGlobals->mapname ), nIPAddr, nPort, gpGlobals->curtime );
	m_reportedStats.m_bValidData = false;

	ASW_Gamestats_LevelStats_t *map = m_reportedStats.FindOrAddMapStats( STRING( gpGlobals->mapname ) );
	map->Init( STRING( gpGlobals->mapname ), nIPAddr, nPort, gpGlobals->curtime );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CASWGameStats::Event_LevelShutdown( float flElapsed )
{
	if ( m_reportedStats.m_pCurrentGame )
	{
		flElapsed = gpGlobals->curtime - m_reportedStats.m_pCurrentGame->m_flRoundStartTime;
		m_reportedStats.m_pCurrentGame->m_Header.m_iTotalTime += (int) flElapsed;
	}
	
	// add current game data in to data for this level
	AccumulateGameData();
}

//LevelShutdownPreEntity

//-----------------------------------------------------------------------------
// Purpose: Adds data from current game into accumulated data for this level.
//-----------------------------------------------------------------------------
void CASWGameStats::AccumulateGameData()
{
	// find or add a bucket for this level
	ASW_Gamestats_LevelStats_t *map = m_reportedStats.FindOrAddMapStats( STRING( gpGlobals->mapname ) );
	// get current game data
	ASW_Gamestats_LevelStats_t *game = m_reportedStats.m_pCurrentGame;
	if ( !map || !game || !asw_stats_track.GetBool() || !ASWGameRules() )
		return;
		
	CASW_Game_Resource *pGameResource = ASWGameResource();
	if ( !pGameResource )
		return;

	int iNumMarines = pGameResource->GetMaxMarineResources();
	int iTotalKills = 0;
	for (int i=0;i<iNumMarines;i++)
	{
		CASW_Marine_Resource *pMR = pGameResource->GetMarineResource( i );
		if ( !pMR )
			continue;

		iTotalKills += pMR->m_iAliensKilled.Get();		
	}
	float fTimeTaken = gpGlobals->curtime - ASWGameRules()->m_fMissionStartedTime;

	// check they actually started the mission and aren't on the campaign map/outro
	bool bIsRealGameplay = ( ASWGameRules()->GetGameState() >= ASW_GS_INGAME && ASWGameRules()->GetGameState() <= ASW_GS_DEBRIEF && iTotalKills > 0 && fTimeTaken > 60.0f ); 

	if ( bIsRealGameplay || asw_stats_nogameplaycheck.GetInt() )
	{
		AddEndOfMissionStats();

		// if this looks like real game play, add it to stats
		map->Accumulate( game );
		m_reportedStats.m_bValidData = true;
	}

	ClearCurrentGameData();
}

//-----------------------------------------------------------------------------
// Purpose: Clears data for current game
//-----------------------------------------------------------------------------
void CASWGameStats::ClearCurrentGameData()
{
	if ( m_reportedStats.m_pCurrentGame )
	{
		delete m_reportedStats.m_pCurrentGame;
	}
	m_reportedStats.m_pCurrentGame = new ASW_Gamestats_LevelStats_t;
}

void CASWGameStats::Event_MarineKilled( CASW_Marine *pMarine, const CTakeDamageInfo &info )
{
	if ( !pMarine )
		return;

	ASW_Gamestats_LevelStats_t::MarineDeathsLump_t lump;
	lump.fTime = gpGlobals->curtime;
	
	// set the location of the event
	const Vector &Position = pMarine->GetAbsOrigin();
	lump.nPosition[ 0 ] = static_cast<int>( Position.x );
	lump.nPosition[ 1 ] = static_cast<int>( Position.y );
	lump.nPosition[ 2 ] = static_cast<int>( Position.z );


	CBaseEntity *pKiller = info.GetAttacker();
	lump.iAttackerClass = ASW_Gamestats_LevelStats_t::GetStatsClass( pKiller ? pKiller->GetClassname() : NULL, pKiller ? STRING(pKiller->GetEntityName()) : NULL );

	lump.iMarineProfile = pMarine->GetMarineProfile()->m_ProfileIndex;
	lump.iLightLevel = GetLight( pMarine );

	// add it to the list
	ASW_Gamestats_LevelStats_t *map = m_reportedStats.m_pCurrentGame;
	if ( map && map->m_aMarineDeaths.Count() < MAX_STATS_REPORTED )
	{
		map->m_aMarineDeaths.AddToTail( lump );
	}
}

void CASWGameStats::Event_MarineTookDamage( CASW_Marine *pMarine, const CTakeDamageInfo &info )
{
	if ( !pMarine )
		return;

	ASW_Gamestats_LevelStats_t::MarineTookDamageLump_t lump;
	lump.fTime = gpGlobals->curtime;

	// set the location of the event
	const Vector &Position = pMarine->GetAbsOrigin();
	lump.nMarinePosition[ 0 ] = static_cast<int>( Position.x );
	lump.nMarinePosition[ 1 ] = static_cast<int>( Position.y );
	lump.nMarinePosition[ 2 ] = static_cast<int>( Position.z );


	CBaseEntity *pAttacker = info.GetAttacker();
	if ( pAttacker )
	{
		lump.iAttackerClass = ASW_Gamestats_LevelStats_t::GetStatsClass( pAttacker->GetClassname(), STRING(pAttacker->GetEntityName()) );

		const Vector &APosition = pAttacker->GetAbsOrigin();
		lump.nAttackerPosition[ 0 ] = static_cast<int>( APosition.x );
		lump.nAttackerPosition[ 1 ] = static_cast<int>( APosition.y );
		lump.nAttackerPosition[ 2 ] = static_cast<int>( APosition.z );
	}
	else
	{

		lump.nAttackerPosition[ 0 ] = lump.nAttackerPosition[ 1 ] = lump.nAttackerPosition[ 2 ] = 0;
		lump.iAttackerClass = 0;
	}

	lump.iDamage = static_cast<int>( info.GetDamage() );
	lump.iMarineProfile = pMarine->GetMarineProfile()->m_ProfileIndex;
	lump.iLightLevel = GetLight( pMarine );

	// add it to the list
	ASW_Gamestats_LevelStats_t *map = m_reportedStats.m_pCurrentGame;
	if ( map && map->m_aMarineTookDamage.Count() < MAX_STATS_REPORTED )
	{
		map->m_aMarineTookDamage.AddToTail( lump );
	}
}

void CASWGameStats::Event_MarineBreadcrumb( CASW_Marine *pMarine )
{
	if ( !pMarine )
		return;

	ASW_Gamestats_LevelStats_t::BreadcrumbLump_t lump;
	lump.fTime = gpGlobals->curtime;

	// set the location of the event
	const Vector &Position = pMarine->GetAbsOrigin();
	lump.nMarinePosition[ 0 ] = static_cast<int>( Position.x );
	lump.nMarinePosition[ 1 ] = static_cast<int>( Position.y );
	lump.nMarinePosition[ 2 ] = static_cast<int>( Position.z );

	lump.iMarineProfile = pMarine->GetMarineProfile()->m_ProfileIndex;

	// add it to the list
	ASW_Gamestats_LevelStats_t *map = m_reportedStats.m_pCurrentGame;
	if ( map && map->m_aBreadcrumbs.Count() < MAX_STATS_REPORTED )
	{
		map->m_aBreadcrumbs.AddToTail( lump );
	}
}

void CASWGameStats::Event_MarineReloading( CASW_Marine *pMarine, const char *szWeaponClass )
{
	if ( !pMarine )
		return;

	ASW_Gamestats_LevelStats_t::ReloadLump_t lump;
	lump.fTime = gpGlobals->curtime;

	// set the location of the event
	const Vector &Position = pMarine->GetAbsOrigin();
	lump.nMarinePosition[ 0 ] = static_cast<int>( Position.x );
	lump.nMarinePosition[ 1 ] = static_cast<int>( Position.y );
	lump.nMarinePosition[ 2 ] = static_cast<int>( Position.z );

	lump.iMarineProfile = pMarine->GetMarineProfile()->m_ProfileIndex;
	lump.iWeaponClass = ASW_Gamestats_LevelStats_t::GetStatsClass( szWeaponClass );

	// add it to the list
	ASW_Gamestats_LevelStats_t *map = m_reportedStats.m_pCurrentGame;
	if ( map && map->m_aReloads.Count() < MAX_STATS_REPORTED )
	{
		map->m_aReloads.AddToTail( lump );
	}
}

void CASWGameStats::Event_MarineTookPickup( CASW_Marine *pMarine, const char *szPickupClass, const char *szDroppedClass )
{
	if ( !pMarine )
		return;

	ASW_Gamestats_LevelStats_t::PickupLump_t lump;
	lump.fTime = gpGlobals->curtime;

	// set the location of the event
	const Vector &Position = pMarine->GetAbsOrigin();
	lump.nMarinePosition[ 0 ] = static_cast<int>( Position.x );
	lump.nMarinePosition[ 1 ] = static_cast<int>( Position.y );
	lump.nMarinePosition[ 2 ] = static_cast<int>( Position.z );

	lump.iMarineProfile = pMarine->GetMarineProfile()->m_ProfileIndex;
	lump.iPickupClass = ASW_Gamestats_LevelStats_t::GetStatsClass( szPickupClass );
	lump.iDroppedClass = ASW_Gamestats_LevelStats_t::GetStatsClass( szDroppedClass );

	// add it to the list
	ASW_Gamestats_LevelStats_t *map = m_reportedStats.m_pCurrentGame;
	if ( map && map->m_aPickups.Count() < MAX_STATS_REPORTED )
	{
		map->m_aPickups.AddToTail( lump );
	}
}

void CASWGameStats::Event_AlienSpawned( CBaseEntity *pAlien )
{
	if ( !pAlien )
		return;

	ASW_Gamestats_LevelStats_t::AlienSpawnsLump_t lump;
	lump.fTime = gpGlobals->curtime;

	// set the location of the event
	const Vector &Position = pAlien->GetAbsOrigin();
	lump.nPosition[ 0 ] = static_cast<int>( Position.x );
	lump.nPosition[ 1 ] = static_cast<int>( Position.y );
	lump.nPosition[ 2 ] = static_cast<int>( Position.z );

	lump.iAlienClass = ASW_Gamestats_LevelStats_t::GetStatsClass( pAlien->GetClassname() );

	// add it to the list
	ASW_Gamestats_LevelStats_t *map = m_reportedStats.m_pCurrentGame;
	if ( map && map->m_aAlienSpawns.Count() < MAX_STATS_REPORTED )
	{
		map->m_aAlienSpawns.AddToTail( lump );
	}
}

void CASWGameStats::Event_AlienKilled( CBaseEntity *pAlien, const CTakeDamageInfo &info )
{
	if ( !pAlien )
		return;

	ASW_Gamestats_LevelStats_t::AlienDeathsLump_t lump;
	lump.fTime = gpGlobals->curtime;

	// set the location of the event
	const Vector &Position = pAlien->GetAbsOrigin();
	lump.nPosition[ 0 ] = static_cast<int>( Position.x );
	lump.nPosition[ 1 ] = static_cast<int>( Position.y );
	lump.nPosition[ 2 ] = static_cast<int>( Position.z );

	lump.iAlienClass = ASW_Gamestats_LevelStats_t::GetStatsClass( pAlien->GetClassname() );
	lump.iAttackerClass = ASW_Gamestats_LevelStats_t::GetStatsClass( info.GetAttacker() ? info.GetAttacker()->GetClassname() : NULL );

	// add it to the list
	ASW_Gamestats_LevelStats_t *map = m_reportedStats.m_pCurrentGame;
	if ( map && map->m_aAlienDeaths.Count() < MAX_STATS_REPORTED )
	{
		map->m_aAlienDeaths.AddToTail( lump );
	}
}

void CASWGameStats::Event_MissionStarted()
{

}

void CASWGameStats::Event_MissionComplete( bool bSuccess )
{

}

int CASWGameStats::GetStatsClassForMarine( int iMarineProfileIndex )
{
	if ( !MarineProfileList() )
		return 0;

	CASW_Marine_Profile *pProfile = MarineProfileList()->GetProfile( iMarineProfileIndex );
	if ( !pProfile )
		return 0;

	return ASW_Gamestats_LevelStats_t::GetStatsClass( "asw_marine", pProfile->m_ShortName );
}

int CASWGameStats::GetStatsClassForEquip( int iEquipIndex, bool bExtra )
{
	if ( !ASWEquipmentList() )
		return 0;

	CASW_EquipItem *pItem = NULL;
	if ( bExtra )
	{
		pItem = ASWEquipmentList()->GetExtra( iEquipIndex );
	}
	else
	{
		pItem = ASWEquipmentList()->GetRegular( iEquipIndex );
	}
	
	if ( !pItem )
	{
		Msg(" Failed to get EquipItem for weapon %d extra %d\n", iEquipIndex, bExtra );
		return 0;
	}

	return ASW_Gamestats_LevelStats_t::GetStatsClass( STRING( pItem->m_EquipClass ) );
}

void CASWGameStats::AddEndOfMissionStats()
{
	// don't add stats twice for one mission
	if ( m_bAddedEndOfMissionStats )
		return;

	CASW_Game_Resource *pGameResource = ASWGameResource();
	if ( !pGameResource )
		return;

	CASW_Campaign_Save *pCampaign = ASWGameRules()->IsCampaignGame() ? ASWGameRules()->GetCampaignSave() : NULL;

	CASW_Debrief_Stats *pDebriefStats = ASWGameRules()->m_hDebriefStats.Get();

	int iNumMarines = pGameResource->GetMaxMarineResources();
	int iTotalKills = 0;

	for (int i=0;i<iNumMarines;i++)
	{
		CASW_Marine_Resource *pMR = pGameResource->GetMarineResource( i );
		if ( !pMR )
			continue;

		CASW_Marine_Profile *pProfile = pMR->GetProfile();
		if ( !pProfile )
			continue;

		ASW_Gamestats_LevelStats_t::MarinesLump_t lump;
		lump.iMarineProfile = pMR->m_MarineProfileIndex.Get();
		lump.iPrimaryEquip = GetStatsClassForEquip( pMR->m_iInitialPrimary, false );
		lump.iSecondaryEquip = GetStatsClassForEquip( pMR->m_iInitialSecondary, false );
		lump.iExtraEquip = GetStatsClassForEquip( pMR->m_iInitialExtra, true );
		lump.nKills = pMR->m_iAliensKilled.Get();
		iTotalKills += lump.nKills;

		float acc = 0;
		if (pMR->m_iPlayerShotsFired > 0)
		{				
			acc = float(pMR->m_iPlayerShotsFired - pMR->m_iPlayerShotsMissed) / float(pMR->m_iPlayerShotsFired);
			acc *= 100.0f;
		}
		lump.iAccuracy = (int) acc;
		lump.bTakenWoundDamage = pMR->m_bTakenWoundDamage.Get();
		lump.bHealthHalved = pMR->m_bHealthHalved.Get();
		lump.nShotsFired = pMR->m_iShotsFired.Get();

		if ( pProfile->m_bTech )
		{
			lump.nClassSpecific = pMR->m_iFastDoorHacks + pMR->m_iFastComputerHacks;
		}
		else if ( pProfile->m_bFirstAid )
		{
			lump.nClassSpecific = pMR->m_iMedicHealing;
		}
		else if ( pProfile->m_bSapper )
		{
			lump.nClassSpecific = pMR->m_iMineKills;
		}
		else
		{
			lump.nClassSpecific = 0;
		}

		if ( pCampaign )
		{
			for (int k=0;k<ASW_NUM_MARINE_SKILLS;k++)
			{
				lump.iMarineSkill[k] = pCampaign->m_iMarineSkill[pMR->m_MarineProfileIndex.Get()][k];
			}
			lump.iSkillPointsAwarded = pDebriefStats ? pDebriefStats->m_iSkillPointsAwarded[i] : 0;
		}
		else
		{
			for (int k=0;k<ASW_NUM_MARINE_SKILLS;k++)
			{
				lump.iMarineSkill[k] = 0;
			}
			lump.iSkillPointsAwarded = 0;
		}

		// add it to the list
		ASW_Gamestats_LevelStats_t *map = m_reportedStats.m_pCurrentGame;
		if ( map && map->m_aMarines.Count() < MAX_STATS_REPORTED )
		{
			map->m_aMarines.AddToTail( lump );
		}
	}

	ASW_Gamestats_LevelStats_t::TeamLump_t lump;
	lump.fTimeTaken = gpGlobals->curtime - ASWGameRules()->m_fMissionStartedTime;
	lump.nKills = iTotalKills;
	lump.nRetryNum = pCampaign ? pCampaign->GetRetries() : 0;

	// count players
	lump.iNumPlayers = 0;
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )	
	{
		CASW_Player* pOtherPlayer = dynamic_cast<CASW_Player*>(UTIL_PlayerByIndex(i));

		if ( pOtherPlayer && pOtherPlayer->IsConnected())
			lump.iNumPlayers++;
	}
	lump.bCampaign = (pCampaign != NULL);
	lump.iSkill = ASWGameRules()->GetSkillLevel();
	lump.iDifficulty = ASWGameRules()->GetMissionDifficulty();
	lump.iMaxPlayers = gpGlobals->maxClients;

	// add it to the list
	ASW_Gamestats_LevelStats_t *map = m_reportedStats.m_pCurrentGame;
	if ( map && map->m_aTeam.Count() < MAX_STATS_REPORTED )
	{
		map->m_aTeam.AddToTail( lump );
	}
}