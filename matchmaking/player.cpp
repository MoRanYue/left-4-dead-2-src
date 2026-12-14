//========= Copyright © 1996-2009, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=====================================================================================//

#include "mm_framework.h"

#ifndef _X360
#include "xbox/xboxstubs.h"
#endif

#include "smartptr.h"
#include "utlvector.h"

#include "x360_lobbyapi.h"
#include "leaderboards.h"

#include "gameui/igameui.h"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"


ConVar cl_names_debug( "cl_names_debug", "0", FCVAR_DEVELOPMENTONLY );
#define PLAYER_DEBUG_NAME "WWWWWWWWWWWWWWW"

static DWORD GetTitleSpecificDataId( int idx )
{
	static DWORD arrTSDI[3] = {
		XPROFILE_TITLE_SPECIFIC1,
		XPROFILE_TITLE_SPECIFIC2,
		XPROFILE_TITLE_SPECIFIC3
	};

	if ( idx >= 0 && idx < ARRAYSIZE( arrTSDI ) )
		return arrTSDI[idx];

	return DWORD(-1);
}

static int GetTitleSpecificDataIndex( DWORD TSDataId )
{
	switch( TSDataId )
	{
	case XPROFILE_TITLE_SPECIFIC1: return 0;
	case XPROFILE_TITLE_SPECIFIC2: return 1;
	case XPROFILE_TITLE_SPECIFIC3: return 2;
	default: return -1;
	}
}

static MM_XWriteOpportunity s_arrXWO[ XUSER_MAX_COUNT ]; // rely on static memory being zero'd

void SignalXWriteOpportunity( MM_XWriteOpportunity eXWO )
{
	if ( !eXWO )
	{
		Warning( "SignalXWriteOpportunity called with MMXWO_NONE!\n" );
		return;
	}
	else
	{
		Msg( "SignalXWriteOpportunity(%d)\n", eXWO );
	}

	// In case session has just started we bump every player's last write time
	// to the current time since player shouldn't write within the first 5 mins
	// from when the session started (TCR)
	if ( eXWO == MMXWO_SESSION_STARTED )
	{
		for ( int k = 0; k < XUSER_MAX_COUNT; ++ k )
		{
			IPlayerLocal *pLocalPlayer = g_pPlayerManager->GetLocalPlayer( k );
			if ( PlayerLocal *pPlayer = dynamic_cast< PlayerLocal * >( pLocalPlayer ) )
			{
				pPlayer->SetTitleDataWriteTime( Plat_FloatTime() );
			}
		}
		return;
	}

	for ( int k = 0; k < ARRAYSIZE( s_arrXWO ); ++ k )
	{
		// Only elevate write opportunity:
		// this way any other code can signal CHECKPOINT after SESSION_FINISHED
		// and the write will happen as SESSION_FINISHED
		if ( s_arrXWO[k] < eXWO )
			s_arrXWO[k] = eXWO;
	}
}

MM_XWriteOpportunity GetXWriteOpportunity( int iCtrlr )
{
	if ( iCtrlr >= 0 && iCtrlr < ARRAYSIZE( s_arrXWO ) )
	{
		MM_XWriteOpportunity result = s_arrXWO[ iCtrlr ];
		s_arrXWO[ iCtrlr ] = MMXWO_NONE; // reset
		return result;
	}
	else
		return MMXWO_NONE;
}

static CUtlVector< XUID > s_arrSessionSearchesQueue;
static int s_numSearchesOutstanding = 0;

ConVar mm_player_search_count( "mm_player_search_count", "5", FCVAR_DEVELOPMENTONLY );

void PumpSessionSearchQueue()
{
	while ( s_arrSessionSearchesQueue.Count() > 0 &&
		    s_numSearchesOutstanding < mm_player_search_count.GetInt() )
	{
		XUID xid = s_arrSessionSearchesQueue[0];
		s_arrSessionSearchesQueue.Remove( 0 );

		if ( PlayerFriend *player = g_pPlayerManager->FindPlayerFriend( xid ) )
		{
			player->StartSearchForSessionInfoImpl();
		}
	}
}


//
// PlayerFriend implementation
//

PlayerFriend::PlayerFriend( XUID xuid, FriendInfo_t const *pFriendInfo /* = NULL */ ) :
	m_uFriendMark( 0 ),
	m_bIsStale( false ),
	m_eSearchState( SEARCH_NONE ),
	m_pDetails( NULL )
{
	memset( m_wszRichPresence, 0, sizeof( m_wszRichPresence ) );
	memset( &m_xSessionID, 0, sizeof( m_xSessionID ) );
	memset( &m_GameSessionInfo, 0, sizeof( m_GameSessionInfo ) );

#ifdef _X360
	memset( &m_xsiSearchState, 0, sizeof( m_xsiSearchState ) );
	m_pQOS_xnaddr = NULL;
	m_pQOS_xnkid = NULL;
	m_pQOS_xnkey = NULL;
	m_XNQOS = NULL;
	memset( &m_SessionSearchOverlapped, 0, sizeof( m_SessionSearchOverlapped ) );
#endif

	m_xuid = xuid;
	m_eOnlineState = STATE_ONLINE;
	UpdateFriendInfo( pFriendInfo );
}

wchar_t const * PlayerFriend::GetRichPresence()
{
	return m_wszRichPresence;
}

KeyValues * PlayerFriend::GetGameDetails()
{
	return m_pDetails;
}

bool PlayerFriend::IsJoinable()
{
	return 0ull != ( const uint64 & ) m_xSessionID;
}

void PlayerFriend::Join()
{
	// Requesting to join this player
	KeyValues *pSettings = KeyValues::FromString(
		"Settings",
		" System { "
			" network LIVE "
		" } "
		" Options { "
			" action joinsession "
		" } "
		);
	
	if ( m_eSearchState == SEARCH_NONE )
	{
		pSettings->SetString( "System/network", m_pDetails->GetString( "System/network", "LIVE" ) );
	}

	pSettings->SetUint64( "Options/sessionid", ( const uint64 & ) m_xSessionID );

#ifdef _X360
	char chSessionInfoBuffer[ XSESSION_INFO_STRING_LENGTH ] = {0};
	MMX360_SessionInfoToString( m_GameSessionInfo, chSessionInfoBuffer );
	pSettings->SetString( "Options/sessioninfo", chSessionInfoBuffer );
#endif
	
	KeyValues::AutoDelete autodelete( pSettings );

	g_pMatchFramework->MatchSession( pSettings );
}

void PlayerFriend::Update()
{
	if ( !m_xuid )
		return;

#ifdef _X360
	if( m_eSearchState == SEARCH_XNKID )
	{
		Live_Update_SearchXNKID();
	}

	if ( m_eSearchState == SEARCH_QOS )
	{
		Live_Update_Search_QOS();
	}
#endif

	if ( m_eSearchState == SEARCH_COMPLETED )
	{
		m_eSearchState = SEARCH_NONE;

		-- s_numSearchesOutstanding;
		PumpSessionSearchQueue();

		if( V_memcmp( &( m_GameSessionInfo.sessionID ), &m_xSessionID, sizeof( m_xSessionID ) ) != 0)
		{
			// Re-discover everything again since session ID changed
			StartSearchForSessionInfo();
		}

		// Signal that we are finished with a search
		KeyValues *kvEvent = new KeyValues( "OnMatchPlayerMgrUpdate", "update", "friend" );
		kvEvent->SetUint64( "xuid", GetXUID() );
		g_pMatchFramework->GetEventsSubscription()->BroadcastEvent( kvEvent );
	}
}

#ifdef _X360

#ifdef _DEBUG
static ConVar mm_player_delay_xnkid( "mm_player_delay_xnkid", "0", FCVAR_DEVELOPMENTONLY );
static ConVar mm_player_delay_qos( "mm_player_delay_qos", "0", FCVAR_DEVELOPMENTONLY );

static bool ShouldDelayBasedOnTimeThrottling( float &flStaticTimekeeper, float flDelay )
{
	if ( flDelay <= 0.0f )
	{
		flStaticTimekeeper = 0.0f;
		return false;
	}
	else if ( flStaticTimekeeper <= 0.0f )
	{
		flStaticTimekeeper = Plat_FloatTime();
		return true;
	}
	else if ( flStaticTimekeeper + flDelay < Plat_FloatTime() )
	{
		flStaticTimekeeper = 0.0f;
		return false;
	}
	else
	{
		return true;
	}
}

static bool ShouldDelayPlayerXnkid()
{
	static float s_flTime = 0.0f;
	return ShouldDelayBasedOnTimeThrottling( s_flTime, mm_player_delay_xnkid.GetFloat() );
}

static bool ShouldDelayPlayerQos()
{
	static float s_flTime = 0.0f;
	return ShouldDelayBasedOnTimeThrottling( s_flTime, mm_player_delay_qos.GetFloat() );
}
#else

inline static bool ShouldDelayPlayerXnkid() { return false; }
inline static bool ShouldDelayPlayerQos() { return false; }

#endif

void PlayerFriend::Live_Update_SearchXNKID()
{
	if( !XHasOverlappedIoCompleted( & m_SessionSearchOverlapped ) )
		return;

	if ( ShouldDelayPlayerXnkid() )
		return;

	DWORD result = 0;
	if( XGetOverlappedResult( &m_SessionSearchOverlapped, &result, false ) == ERROR_SUCCESS )
	{
		//result should be 1
		if( GetXSearchResults()->dwSearchResults >= 1)
		{
			V_memcpy( &m_GameSessionInfo, &( GetXSearchResults()->pResults[0].info ), sizeof( m_GameSessionInfo ) );
		}
		else
		{
			memset( &m_xSessionID, 0, sizeof( m_xSessionID ) );
			memset( &m_GameSessionInfo, 0, sizeof( m_GameSessionInfo ) );
			if ( m_pDetails )
				m_pDetails->deleteThis();
			m_pDetails = NULL;
		}
	}
	else
	{
		memset( &m_xSessionID, 0, sizeof( m_xSessionID ) );
		memset( &m_GameSessionInfo, 0, sizeof( m_GameSessionInfo ) );
		if ( m_pDetails )
			m_pDetails->deleteThis();
		m_pDetails = NULL;
	}

	m_eSearchState = SEARCH_COMPLETED;

	if ( ( const uint64 & ) m_GameSessionInfo.sessionID )
	{
		// Issue the QOS query
		m_xsiSearchState = m_GameSessionInfo;
		m_pQOS_xnaddr = &m_xsiSearchState.hostAddress;
		m_pQOS_xnkid = &m_xsiSearchState.sessionID;
		m_pQOS_xnkey = &m_xsiSearchState.keyExchangeKey;
		int err = g_pMatchExtensions->GetIXOnline()->XNetQosLookup( 1,
			&m_pQOS_xnaddr, &m_pQOS_xnkid, &m_pQOS_xnkey,
			0, NULL, NULL, 2, 0, 0, NULL, &m_XNQOS );

		if ( err == ERROR_SUCCESS )
			m_eSearchState = SEARCH_QOS;
	}
}

void PlayerFriend::Live_Update_Search_QOS()
{
	if( m_XNQOS->cxnqosPending != 0 )
		return;

	if ( ShouldDelayPlayerQos() )
		return;

	if ( m_pDetails )
		m_pDetails->deleteThis();
	m_pDetails = NULL;

	XNQOSINFO *pQOS = &m_XNQOS->axnqosinfo[0];
	if( pQOS->bFlags & XNET_XNQOSINFO_COMPLETE &&
		pQOS->bFlags & XNET_XNQOSINFO_DATA_RECEIVED &&
		pQOS->cbData && pQOS->pbData )
	{
		MM_GameDetails_QOS_t gd = { pQOS->pbData, pQOS->cbData, pQOS->wRttMedInMsecs };
		m_pDetails = g_pMatchFramework->GetMatchNetworkMsgController()->UnpackGameDetailsFromQOS( &gd );
	}

	g_pMatchExtensions->GetIXOnline()->XNetQosRelease( m_XNQOS );
	m_XNQOS = NULL;

	if ( m_pDetails )
	{
		// Set AUX fields like sessioninfo
		if ( KeyValues *kvOptions = m_pDetails->FindKey( "Options", true ) )
		{
			kvOptions->SetUint64( "sessionid", ( const uint64 & ) m_xSessionID );

			char chSessionInfoBuffer[ XSESSION_INFO_STRING_LENGTH ] = {0};
			MMX360_SessionInfoToString( m_GameSessionInfo, chSessionInfoBuffer );
			kvOptions->SetString( "sessioninfo", chSessionInfoBuffer );
		}

		// Set the "Player" key
		if ( KeyValues *kvPlayer = m_pDetails->FindKey( "Player", true ) )
		{
			kvPlayer->SetUint64( "xuid", GetXUID() );
			kvPlayer->SetUint64( "xuidOnline", GetXUID() );
			kvPlayer->SetString( "name", GetName() );
			kvPlayer->SetWString( "richpresence", GetRichPresence() );
		}
	}

	m_eSearchState = SEARCH_COMPLETED;
}

#elif !defined( NO_STEAM )

void PlayerFriend::Steam_OnLobbyDataUpdate( LobbyDataUpdate_t *pParam )
{
	// Only callbacks about lobby itself
	if ( pParam->m_ulSteamIDLobby != pParam->m_ulSteamIDMember )
		return;

	// Listening for only callbacks related to current player
	if ( pParam->m_ulSteamIDLobby != ( const uint64 & ) m_xSessionID )
		return;

	// Unregister the callback
	m_CallbackOnLobbyDataUpdate.Unregister();

	// Set session info
	memset( &m_GameSessionInfo, 0, sizeof( m_GameSessionInfo ) );
	m_GameSessionInfo.sessionID = m_xSessionID;

	// Describe the lobby
	if ( m_pDetails )
		m_pDetails->deleteThis();
	m_pDetails = NULL;

	m_pDetails = g_pMatchFramework->GetMatchNetworkMsgController()->UnpackGameDetailsFromSteamLobby( pParam->m_ulSteamIDLobby );

	if ( m_pDetails )
	{
		// Set AUX fields like session id
		if ( KeyValues *kvOptions = m_pDetails->FindKey( "Options", true ) )
		{
			kvOptions->SetUint64( "sessionid", pParam->m_ulSteamIDLobby );
		}

		// Set the "Player" key
		if ( KeyValues *kvPlayer = m_pDetails->FindKey( "Player", true ) )
		{
			kvPlayer->SetUint64( "xuid", GetXUID() );
			kvPlayer->SetUint64( "xuidOnline", GetXUID() );
			kvPlayer->SetString( "name", GetName() );
			kvPlayer->SetWString( "richpresence", GetRichPresence() );
		}
	}

	m_eSearchState = SEARCH_COMPLETED;
}

#endif

void PlayerFriend::Destroy()
{
	AbortSearch();

	delete this;
}

void PlayerFriend::AbortSearch()
{
#ifdef _X360
#elif !defined( NO_STEAM )
	m_CallbackOnLobbyDataUpdate.Unregister();
#endif

	// Clean up the queue
	while ( s_arrSessionSearchesQueue.FindAndRemove( m_xuid ) )
		continue;

	bool bAbortedSearch = false;

	switch ( m_eSearchState )
	{
#ifdef _X360
	case SEARCH_XNKID:
		MMX360_CancelOverlapped( &m_SessionSearchOverlapped );
		bAbortedSearch = true;
		break;

	case SEARCH_QOS:
		// We should gracefully abort the QOS operation outstanding
		g_pMatchExtensions->GetIXOnline()->XNetQosRelease( m_XNQOS );
		m_XNQOS = NULL;
		bAbortedSearch = true;
		break;
#else
	case SEARCH_WAIT_LOBBY_DATA:
		bAbortedSearch = true;
		break;
#endif

	case SEARCH_COMPLETED:
		bAbortedSearch = true;
		break;
	}

	if ( bAbortedSearch )
	{
		-- s_numSearchesOutstanding;
		PumpSessionSearchQueue();
	}

	m_eSearchState = SEARCH_NONE;

	if ( m_pDetails )
		m_pDetails->deleteThis();
	m_pDetails = NULL;
}

void PlayerFriend::SetFriendMark( unsigned maskSetting )
{
	m_uFriendMark = maskSetting;
}

unsigned PlayerFriend::GetFriendMark()
{
	return m_uFriendMark;
}

void PlayerFriend::SetIsStale( bool bStale )
{
	m_bIsStale = bStale;
}

bool PlayerFriend::GetIsStale()
{
	return m_bIsStale;
}

void PlayerFriend::UpdateFriendInfo( FriendInfo_t const *pFriendInfo )
{
	if ( !pFriendInfo )
		return;

	if ( pFriendInfo->m_szName )
		Q_strncpy( m_szName, pFriendInfo->m_szName, ARRAYSIZE( m_szName ) );

	if ( pFriendInfo->m_wszRichPresence )
		Q_wcsncpy( m_wszRichPresence, pFriendInfo->m_wszRichPresence, ARRAYSIZE( m_wszRichPresence ) );
	
	if ( cl_names_debug.GetBool() )
	{
		Q_strncpy( m_szName, PLAYER_DEBUG_NAME, ARRAYSIZE( m_szName ) );
	}

	if ( pFriendInfo->m_pGameDetails )
	{
		AbortSearch();
		
		if ( m_pDetails )
			m_pDetails->deleteThis();
		m_pDetails = pFriendInfo->m_pGameDetails->MakeCopy();
		
#ifdef _X360
		char const *szSessionInfo = m_pDetails->GetString( "Options/sessioninfo" );
		MMX360_SessionInfoFromString( m_GameSessionInfo, szSessionInfo );
		m_xSessionID = m_GameSessionInfo.sessionID;
#else
		uint64 uiSessionId = m_pDetails->GetUint64( "Options/sessionid" );
		m_xSessionID = ( XNKID & ) uiSessionId;
#endif

		// Signal that we are finished with a search
		KeyValues *kvEvent = new KeyValues( "OnMatchPlayerMgrUpdate", "update", "friend" );
		kvEvent->SetUint64( "xuid", GetXUID() );
		g_pMatchFramework->GetEventsSubscription()->BroadcastEvent( kvEvent );
	}
	else if ( pFriendInfo->m_uiTitleID &&
		pFriendInfo->m_uiTitleID != g_pMatchFramework->GetMatchTitle()->GetTitleID() )
	{
		if ( m_pDetails )
			m_pDetails->deleteThis();

		m_pDetails = new KeyValues( "TitleSettings" );
		m_pDetails->SetUint64( "titleid", pFriendInfo->m_uiTitleID );
	}
	else
	{
		m_xSessionID = pFriendInfo->m_xSessionID;

		if( m_eSearchState == SEARCH_NONE )
		{
			StartSearchForSessionInfo();
		}
	}
}

bool PlayerFriend::IsUpdatingInfo()
{
	return m_eSearchState != SEARCH_NONE;
}


void PlayerFriend::StartSearchForSessionInfo()
{
	if ( !m_xuid )
		return;

	if ( m_eSearchState != SEARCH_NONE )
		return;

	m_eSearchState = SEARCH_QUEUED;

	// Check if we are not already in the queue
	if ( s_arrSessionSearchesQueue.Find( m_xuid ) == s_arrSessionSearchesQueue.InvalidIndex() )
	{
		s_arrSessionSearchesQueue.AddToTail( m_xuid );
	}

	PumpSessionSearchQueue();
}

void PlayerFriend::StartSearchForSessionInfoImpl()
{
#ifdef _X360
	if ( !XBX_GetNumGameUsers() || XBX_GetPrimaryUserIsGuest() )
	{
		memset( &m_xSessionID, 0, sizeof( m_xSessionID ) );
		memset( &m_GameSessionInfo, 0, sizeof( m_GameSessionInfo ) );
		if ( m_pDetails )
			m_pDetails->deleteThis();
		m_pDetails = NULL;

		m_eSearchState = SEARCH_NONE;

		return;
	}
#endif

	if( m_eSearchState == SEARCH_NONE ||
		m_eSearchState == SEARCH_QUEUED )
	{
#ifdef _X360

		if( ( const uint64 & ) m_xSessionID )
		{
			int iCtrlr = XBX_GetPrimaryUserId();

			DWORD numBytesResult = 0;
			DWORD dwError = g_pMatchExtensions->GetIXOnline()->XSessionSearchByID( m_xSessionID, iCtrlr, &numBytesResult, NULL, NULL );
			if( dwError != ERROR_INSUFFICIENT_BUFFER )
			{
				memset( &m_xSessionID, 0, sizeof( m_xSessionID ) );
				memset( &m_GameSessionInfo, 0, sizeof( m_GameSessionInfo ) );
				if ( m_pDetails )
					m_pDetails->deleteThis();
				m_pDetails = NULL;

				m_eSearchState = SEARCH_NONE;
				return;
			}

			m_bufSessionSearchResults.EnsureCapacity( numBytesResult );
			ZeroMemory( GetXSearchResults(), numBytesResult );

			dwError = g_pMatchExtensions->GetIXOnline()->XSessionSearchByID( m_xSessionID, iCtrlr, &numBytesResult, GetXSearchResults(), &m_SessionSearchOverlapped );
			if( dwError != ERROR_IO_PENDING )
			{
				memset( &m_xSessionID, 0, sizeof( m_xSessionID ) );
				memset( &m_GameSessionInfo, 0, sizeof( m_GameSessionInfo ) );
				if ( m_pDetails )
					m_pDetails->deleteThis();
				m_pDetails = NULL;

				m_eSearchState = SEARCH_NONE;
				return;
			}

			m_eSearchState = SEARCH_XNKID;

#elif !defined( NO_STEAM )

		if ( steamapicontext->SteamMatchmaking() &&
			( const uint64 & ) m_xSessionID &&
			steamapicontext->SteamMatchmaking()->RequestLobbyData( ( const uint64 & ) m_xSessionID ) )
		{
			// Enable the callback
			m_CallbackOnLobbyDataUpdate.Register( this, &PlayerFriend::Steam_OnLobbyDataUpdate );

			m_eSearchState = SEARCH_WAIT_LOBBY_DATA;

#else

		if ( 0 )
		{

#endif
			
			++ s_numSearchesOutstanding;
		}
		else
		{
			memset( &m_xSessionID, 0, sizeof( m_xSessionID ) );
			memset( &m_GameSessionInfo, 0, sizeof( m_GameSessionInfo ) );
			if ( m_pDetails )
				m_pDetails->deleteThis();
			m_pDetails = NULL;

			m_eSearchState = SEARCH_NONE;
		}
	}
}






//
// PlayerLocal implementation
//

PlayerLocal::PlayerLocal( int iController ) :
	m_eLoadedTitleData( eXUserSigninState_NotSignedIn ),
	m_flLastSave( 0.0f ),
	m_pLeaderboardData( new KeyValues( "Leaderboard" ) ),
	m_autodelete_pLeaderboardData( m_pLeaderboardData )
{
	Assert( iController >= 0 && iController < XUSER_MAX_COUNT );

	memset( &m_ProfileData, 0, sizeof( m_ProfileData ) );
	memset( m_bufTitleData, 0, sizeof( m_bufTitleData ) );
	memset( m_bSaveTitleData, 0, sizeof( m_bSaveTitleData ) );

	m_iController = iController;
	GetXWriteOpportunity( iController ); // reset

#ifdef _X360

	if ( !XBX_GetPrimaryUserIsGuest() )
	{
		XUserGetXUID( iController, &m_xuid );
	}

	DetectOnlineState();
#elif !defined( NO_STEAM )
	m_xuid = (XUID) steamapicontext->SteamUser()->GetSteamID().ConvertToUint64();
	m_eOnlineState = steamapicontext->SteamUser()->BLoggedOn() ? IPlayer::STATE_ONLINE : IPlayer::STATE_OFFLINE;
#endif

#ifdef _X360
	if( m_xuid )
	{
		XUserGetName( m_iController, m_szName, ARRAYSIZE( m_szName ) );
		LoadPlayerProfileData();
	}
	else if ( char const *szGuestName = g_pMatchFramework->GetMatchTitle()->GetGuestPlayerName( m_iController ) )
	{
		Q_strncpy( m_szName, szGuestName, ARRAYSIZE( m_szName ) );
	}
	else
	{
		m_szName[0] = 0;
	}
#elif !defined( NO_STEAM )
	// Get user name from Steam
	if ( steamapicontext->SteamUser() && steamapicontext->SteamFriends() )
	{
		CSteamID steamID;
		steamID.SetFromUint64( m_xuid );

		const char *pszName = steamapicontext->SteamFriends()->GetFriendPersonaName( steamID );
		if ( pszName )
		{
			Q_strncpy( m_szName, pszName, ARRAYSIZE( m_szName ) );
		}			
	}
	m_CallbackOnPersonaStateChange.Register( this, &PlayerLocal::Steam_OnPersonaStateChange );
	m_CallbackOnServersConnected.Register( this, &PlayerLocal::Steam_OnServersConnected );
	m_CallbackOnServersDisconnected.Register( this, &PlayerLocal::Steam_OnServersDisconnected );
#endif

	if ( cl_names_debug.GetBool() )
	{
		Q_strncpy( m_szName, PLAYER_DEBUG_NAME, ARRAYSIZE( m_szName ) );
	}
}

void PlayerLocal::LoadTitleData()
{
	if ( m_eLoadedTitleData == eXUserSigninState_SignedInToLive )
		// already processed
		return;

	if ( m_eLoadedTitleData >= GetAssumedSigninState() )
		// already processed
		return;

#ifdef _X360
	float flTimeStart = Plat_FloatTime();
	Msg( "Player %d : LoadTitleData...\n", m_iController );

	DWORD dwNumDataIds = TITLE_DATA_COUNT;
	CArrayAutoPtr< DWORD > pdwTitleDataIds( new DWORD[ dwNumDataIds ] );
	for ( DWORD k = 0; k < dwNumDataIds; ++ k )
		pdwTitleDataIds[k] = GetTitleSpecificDataId( k );

	m_eLoadedTitleData = GetAssumedSigninState();

	DWORD resultsSize = 0;
	DWORD ret = ERROR_FILE_NOT_FOUND;

	if ( m_eLoadedTitleData == eXUserSigninState_SignedInLocally )
	{
		ret = g_pMatchExtensions->GetIXOnline()->XUserReadProfileSettings(
			g_pMatchFramework->GetMatchTitle()->GetTitleID(), m_iController,
			dwNumDataIds, pdwTitleDataIds.Get(),
			&resultsSize, NULL,
			NULL );
	}
	else if ( m_eLoadedTitleData == eXUserSigninState_SignedInToLive )
	{
		ret = g_pMatchExtensions->GetIXOnline()->XUserReadProfileSettingsByXuid(
			g_pMatchFramework->GetMatchTitle()->GetTitleID(), m_iController,
			1, &m_xuid,
			dwNumDataIds, pdwTitleDataIds.Get(),
			&resultsSize, NULL,
			NULL );
	}

	if ( ret != ERROR_INSUFFICIENT_BUFFER )
	{
		Warning( "Player %d : LoadTitleData failed to get size (err=0x%08X)!\n", m_iController, ret );
		// Failed
		return;
	}

	CArrayAutoPtr< char > spResultBuffer( new char[ resultsSize ] );
	XUSER_READ_PROFILE_SETTING_RESULT *pResult = (XUSER_READ_PROFILE_SETTING_RESULT *) spResultBuffer.Get();

	if ( m_eLoadedTitleData == eXUserSigninState_SignedInLocally )
	{
		ret = g_pMatchExtensions->GetIXOnline()->XUserReadProfileSettings(
			g_pMatchFramework->GetMatchTitle()->GetTitleID(), m_iController,
			dwNumDataIds, pdwTitleDataIds.Get(),
			&resultsSize, pResult,
			NULL );
	}
	else if ( m_eLoadedTitleData == eXUserSigninState_SignedInToLive )
	{
		ret = g_pMatchExtensions->GetIXOnline()->XUserReadProfileSettingsByXuid(
			g_pMatchFramework->GetMatchTitle()->GetTitleID(), m_iController,
			1, &m_xuid,
			dwNumDataIds, pdwTitleDataIds.Get(),
			&resultsSize, pResult,
			NULL );
	}

	if ( ret != ERROR_SUCCESS )
	{
		Warning( "Player %d : LoadTitleData failed to read data (err=0x%08X)!\n", m_iController, ret );
		// Failed
		return;
	}

	for ( DWORD iSetting = 0; iSetting < pResult->dwSettingsLen; ++ iSetting )
	{
		XUSER_PROFILE_SETTING const &xps = pResult->pSettings[ iSetting ];

		if ( xps.data.type != XUSER_DATA_TYPE_BINARY )
			continue;
		if ( xps.data.binary.cbData != XPROFILE_SETTING_MAX_SIZE )
			continue;

		int iDataIndex = GetTitleSpecificDataIndex( xps.dwSettingId );
		if ( iDataIndex >= 0 )
		{
			Msg( "Player %d : LoadTitleData succeeded with Data%d\n",
				m_iController, iDataIndex );
			V_memcpy( m_bufTitleData[ iDataIndex ], xps.data.binary.pbData, XPROFILE_SETTING_MAX_SIZE );
		}
	}

	// Clear the dirty flag after dirty
	V_memset( m_bSaveTitleData, 0, sizeof( m_bSaveTitleData ) );

	Msg( "Player %d : LoadTitleData finished (%.3f sec).\n",
		m_iController, Plat_FloatTime() - flTimeStart );

	g_pMatchEventsSubscription->BroadcastEvent( new KeyValues( "OnProfileDataLoaded", "iController", m_iController ) );

#elif !defined ( NO_STEAM )

	// Must be signed on
	if ( eXUserSigninState_SignedInToLive != GetAssumedSigninState() )
		return;

	// Request user stats
	m_eLoadedTitleData = eXUserSigninState_SignedInToLive;
	m_CallbackOnUserStatsReceived.Register( this, &PlayerLocal::Steam_OnUserStatsReceived );
	steamapicontext->SteamUserStats()->RequestCurrentStats();

#endif
}

#if !defined( _X360 ) && !defined ( NO_STEAM )

void PlayerLocal::Steam_OnUserStatsReceived( UserStatsReceived_t *pParam )
{
	// Unregister our callback
	m_CallbackOnUserStatsReceived.Unregister();

	// If failed, we'll request one more time
	if ( pParam->m_eResult != k_EResultOK )
	{
		m_eLoadedTitleData = eXUserSigninState_NotSignedIn;
		return;
	}

	//
	// Load all our stats data
	//
	TitleDataFieldsDescription_t const *pTitleDataTable = g_pMatchFramework->GetMatchTitle()->DescribeTitleDataStorage();
	for ( ; pTitleDataTable && pTitleDataTable->m_szFieldName; ++ pTitleDataTable )
	{
		switch( pTitleDataTable->m_eDataType )
		{
		case TitleDataFieldsDescription_t::DT_U8:
		case TitleDataFieldsDescription_t::DT_U16:
		case TitleDataFieldsDescription_t::DT_U32:
			{
				uint32 i32field[3] = {0};

				if ( steamapicontext->SteamUserStats()->GetStat( pTitleDataTable->m_szFieldName, ( int32 * ) &i32field[0] ) )
				{
					*( uint16 * )( &i32field[1] ) = uint16( i32field[0] );
					*( uint8  * )( &i32field[2] ) = uint8 ( i32field[0] );
					
					memcpy( &m_bufTitleData[ pTitleDataTable->m_iTitleDataBlock ][ pTitleDataTable->m_numBytesOffset ],
						&i32field[ 2 - ( pTitleDataTable->m_eDataType / 16 ) ], pTitleDataTable->m_eDataType / 8 );
				}
			}
			break;
		
		case TitleDataFieldsDescription_t::DT_FLOAT:
			{
				float flField = 0.0f;
				if ( steamapicontext->SteamUserStats()->GetStat( pTitleDataTable->m_szFieldName, &flField ) )
				{
					memcpy( &m_bufTitleData[ pTitleDataTable->m_iTitleDataBlock ][ pTitleDataTable->m_numBytesOffset ],
						&flField, pTitleDataTable->m_eDataType / 8 );
				}
			}
			break;

		case TitleDataFieldsDescription_t::DT_U64:
			{
				uint32 i32field[2] = { 0 };

				char chBuffer[ 256 ] = {0};

				for ( int k = 0; k < ARRAYSIZE( i32field ); ++ k )
				{
					Q_snprintf( chBuffer, ARRAYSIZE( chBuffer ), "%s.%d", pTitleDataTable->m_szFieldName, k );
					if ( !steamapicontext->SteamUserStats()->GetStat( chBuffer, ( int32 * ) &i32field[k] ) )
						i32field[k] = 0;
				}
				
				memcpy( &m_bufTitleData[ pTitleDataTable->m_iTitleDataBlock ][ pTitleDataTable->m_numBytesOffset ],
					&i32field[0], pTitleDataTable->m_eDataType / 8 );
			}
			break;
		}
	}

	//
	// Finished reading stats
	//
	DevMsg( "User%d stats retrieved.\n", m_iController );

	g_pMatchEventsSubscription->BroadcastEvent( new KeyValues( "OnProfileDataLoaded", "iController", m_iController ) );
}

void PlayerLocal::Steam_OnPersonaStateChange( PersonaStateChange_t *pParam )
{
	if ( !steamapicontext ||
		!steamapicontext->SteamUtils() ||
		!steamapicontext->SteamFriends() ||
		!steamapicontext->SteamUser() ||
		!pParam ||
		!m_xuid )
		return;

	// Check that something changed about local user
	if ( m_xuid == pParam->m_ulSteamID )
	{
		if ( pParam->m_nChangeFlags & k_EPersonaChangeName )
		{
			CSteamID steamID;
			steamID.SetFromUint64( m_xuid );

			if ( char const *szName = steamapicontext->SteamFriends()->GetFriendPersonaName( steamID ) )
			{
				Q_strncpy( m_szName, szName, ARRAYSIZE( m_szName ) );
			}
			
			if ( cl_names_debug.GetBool() )
			{
				Q_strncpy( m_szName, PLAYER_DEBUG_NAME, ARRAYSIZE( m_szName ) );
			}
		}
	}
}

void PlayerLocal::UpdatePlayersSteamLogon()
{
	if ( !steamapicontext->SteamUser() )
		return;

	IPlayer::OnlineState_t eState = steamapicontext->SteamUser()->BLoggedOn() ? IPlayer::STATE_ONLINE : IPlayer::STATE_OFFLINE;

	m_eOnlineState = eState;

	// TODO: Add trigger when disconnection from Steam occurs
}

void PlayerLocal::Steam_OnServersConnected( SteamServersConnected_t *pParam )
{
	DevMsg( "Steam_OnServersConnected\n" );
	
	UpdatePlayersSteamLogon();
}

void PlayerLocal::Steam_OnServersDisconnected( SteamServersDisconnected_t *pParam )
{
	DevWarning( "Steam_OnServersDisconnected\n" );

	UpdatePlayersSteamLogon();
}

#endif

void PlayerLocal::SetTitleDataWriteTime( float flTime )
{
	m_flLastSave = flTime;
}

void PlayerLocal::WriteTitleData()
{
#if defined( _DEMO ) && defined( _X360 )
	// Demo versions are not allowed to write profile data
	return;
#endif

	if ( !m_xuid )
		return;

#ifdef _X360
	// NOTE: Need to call this here, because this has side effects.
	// Getting the opportunity will clear the opportunity. This is used
	// to only allow writes to happen at times out of game where we
	// can be sure we don't hitch. If we don't do it here, then we can get into
	// a state where some previous opportunity to write was set (say,
	// leaving a cooperative game) with no stats to be saved. If that happens
	// and we don't reset the state, then the next time we enter a new level
	// it'll save at a bad time.
	MM_XWriteOpportunity eXWO = GetXWriteOpportunity( m_iController );
#endif

	//
	// Determine if XWrite is required first
	//

	DWORD numXWritesRequired = 0;

	for ( int iData = 0; iData < ARRAYSIZE( m_bSaveTitleData ); ++ iData )
	{
		if ( !m_bSaveTitleData[iData] )
			continue;

		++ numXWritesRequired;
	}

	if ( !numXWritesRequired )
		// early out if nothing to do here
		return;

	if ( m_eLoadedTitleData < GetAssumedSigninState() )
	{
		// haven't loaded data for the state
		return;
	}

#ifdef _X360
	//
	// Check if we can actually XWrite (TCR 136)
	//
	static const float s_flXWritesFreq = 5 * 60 + 1; // 5 minutes
	bool bCanXWrite = true;
	if ( Plat_FloatTime() - m_flLastSave < s_flXWritesFreq )
		 bCanXWrite = false;

	switch ( eXWO )
	{
	default:
	case MMXWO_NONE:
		bCanXWrite = false;
		break;
	case MMXWO_CHECKPOINT:
		break;
	case MMXWO_SESSION_FINISHED:
		bCanXWrite = true;
		break;
	}

	if ( !bCanXWrite )
	{
		// have to wait longer
		return;
	}

	//
	// Prepare the XWrite batch
	//

	float flTimeStart = Plat_FloatTime();
	Msg( "Player %d : WriteTitleData initiated...\n", m_iController );

	CUtlVector< XUSER_PROFILE_SETTING > pXPS;

	DWORD dwNumDataBufferBytes = ARRAYSIZE( m_bSaveTitleData ) * XPROFILE_SETTING_MAX_SIZE;
	CArrayAutoPtr< char > spDataBuffer( new char[ dwNumDataBufferBytes ] );
	V_memset( spDataBuffer.Get(), 0, dwNumDataBufferBytes );

	for ( int iData = 0; iData < ARRAYSIZE( m_bSaveTitleData ); ++ iData )
	{
		if ( !m_bSaveTitleData[iData] )
			continue;

		Msg( "Player %d : WriteTitleData preparing TitleData%d...\n", m_iController, iData + 1 );

		XUSER_PROFILE_SETTING xps;
		V_memset( &xps, 0, sizeof( xps ) );
		xps.dwSettingId = GetTitleSpecificDataId( iData );
		xps.data.type = XUSER_DATA_TYPE_BINARY;
		xps.data.binary.cbData = XPROFILE_SETTING_MAX_SIZE;
		xps.data.binary.pbData = (PBYTE) spDataBuffer.Get() + iData * XPROFILE_SETTING_MAX_SIZE;

		V_memcpy( xps.data.binary.pbData, m_bufTitleData[ iData ], XPROFILE_SETTING_MAX_SIZE );

		pXPS.AddToTail( xps );
	}

	// Clear dirty state
	V_memset( m_bSaveTitleData, 0, sizeof( m_bSaveTitleData ) );

	//
	// Issue the XWrite operation
	//
	DWORD ret;
	m_flLastSave = Plat_FloatTime();
	ret = g_pMatchExtensions->GetIXOnline()->XUserWriteProfileSettings( m_iController, pXPS.Count(), pXPS.Base(), NULL );

	if ( ret != ERROR_SUCCESS )
	{
		Warning( "Player %d : WriteTitleData failed (%.3f sec), err=0x%08X\n",
			m_iController, Plat_FloatTime() - flTimeStart, ret );

		g_pMatchEventsSubscription->BroadcastEvent( new KeyValues( "OnProfileUnavailable", "iController", m_iController ) );
	}
	else
	{
		Msg( "Player %d : WriteTitleData finished (%.3f sec).\n",
			m_iController, Plat_FloatTime() - flTimeStart );
	}

#elif !defined( NO_STEAM )

	// On PC we can freely upload stats
	//
	// Prepare the data
	//
	TitleDataFieldsDescription_t const *pTitleDataTable = g_pMatchFramework->GetMatchTitle()->DescribeTitleDataStorage();
	for ( ; pTitleDataTable && pTitleDataTable->m_szFieldName; ++ pTitleDataTable )
	{
		if ( !m_bSaveTitleData[ pTitleDataTable->m_iTitleDataBlock ] )
			continue;

		switch( pTitleDataTable->m_eDataType )
		{
		case TitleDataFieldsDescription_t::DT_U8:
		case TitleDataFieldsDescription_t::DT_U16:
		case TitleDataFieldsDescription_t::DT_U32:
			{
				uint32 i32field[4] = {0};
				
				memcpy( &i32field[3],
					&m_bufTitleData[ pTitleDataTable->m_iTitleDataBlock ][ pTitleDataTable->m_numBytesOffset ],
					pTitleDataTable->m_eDataType / 8 );

				i32field[0] = *( uint32 * )( &i32field[3] );
				i32field[1] = *( uint16 * )( &i32field[3] );
				i32field[2] = *( uint8  * )( &i32field[3] );

				steamapicontext->SteamUserStats()->SetStat( pTitleDataTable->m_szFieldName, ( int32 ) i32field[ 2 - ( pTitleDataTable->m_eDataType / 16 ) ] );
			}
			break;

		case TitleDataFieldsDescription_t::DT_FLOAT:
			{
				float flField = 0.0f;
				
				memcpy( &flField,
					&m_bufTitleData[ pTitleDataTable->m_iTitleDataBlock ][ pTitleDataTable->m_numBytesOffset ],
					pTitleDataTable->m_eDataType / 8 );

				steamapicontext->SteamUserStats()->SetStat( pTitleDataTable->m_szFieldName, flField );
			}
			break;

		case TitleDataFieldsDescription_t::DT_U64:
			{
				uint32 i32field[2] = { 0 };

				memcpy( &i32field[0],
					&m_bufTitleData[ pTitleDataTable->m_iTitleDataBlock ][ pTitleDataTable->m_numBytesOffset ],
					pTitleDataTable->m_eDataType / 8 );

				char chBuffer[ 256 ] = {0};

				for ( int k = 0; k < ARRAYSIZE( i32field ); ++ k )
				{
					Q_snprintf( chBuffer, ARRAYSIZE( chBuffer ), "%s.%d", pTitleDataTable->m_szFieldName, k );
					steamapicontext->SteamUserStats()->SetStat( chBuffer, ( int32 ) i32field[k] );
				}
			}
			break;
		}
	}

	//
	//	Done
	//	Clear dirty state
	//
	V_memset( m_bSaveTitleData, 0, sizeof( m_bSaveTitleData ) );

	steamapicontext->SteamUserStats()->StoreStats();
	GetXWriteOpportunity( m_iController ); // clear XWrite opportunity

	DevMsg( "User stats written.\n" );
#endif

	g_pMatchEventsSubscription->BroadcastEvent( new KeyValues( "OnProfileDataSaved", "iController", m_iController ) );
}

void PlayerLocal::Update()
{
	// When we are playing as guest, no updates
	if ( !m_xuid )
		return;

	// Load title data if not loaded yet
	LoadTitleData();

	// Save title data if time has come to do so
	WriteTitleData();
}

void PlayerLocal::Destroy()
{
	m_iController = XUSER_INDEX_NONE;
	m_xuid = 0;
	m_eOnlineState = STATE_OFFLINE;

#ifdef _X360
#elif !defined( NO_STEAM )
	m_CallbackOnUserStatsReceived.Unregister();
	m_CallbackOnPersonaStateChange.Unregister();
#endif

	delete this;
}

void PlayerLocal::RecomputeXUID( char const *szNetwork )
{
	if ( !m_xuid )
		return;

#ifdef _X360
	DWORD dwFlagSignin = XUSER_GET_SIGNIN_INFO_OFFLINE_XUID_ONLY;
	if ( !Q_stricmp( "LIVE", szNetwork ) )
		dwFlagSignin = XUSER_GET_SIGNIN_INFO_ONLINE_XUID_ONLY;

	XUSER_SIGNIN_INFO xsi;
	if ( ERROR_SUCCESS != XUserGetSigninInfo( m_iController, dwFlagSignin, &xsi ) ||
		!xsi.xuid )
	{
		if ( ERROR_SUCCESS != XUserGetXUID( m_iController, &xsi.xuid ) )
		{
			DevWarning( "Player::RecomputeXUID failed! Leaving ctrlr%d as %llx.\n", m_iController, m_xuid );
		}
		else
		{
			m_xuid = xsi.xuid;
		}
	}
	else
	{
		m_xuid = xsi.xuid;
	}
#endif
}

void PlayerLocal::DetectOnlineState()
{
#ifdef _X360
	OnlineState_t eOnlineState = IPlayer::STATE_OFFLINE;
	if ( !XBX_GetPrimaryUserIsGuest() )
	{
		if ( XUserGetSigninState( m_iController ) == eXUserSigninState_SignedInToLive )
		{
			eOnlineState = IPlayer::STATE_NO_MULTIPLAYER;
			BOOL bValue = false;
			if ( ERROR_SUCCESS == XUserCheckPrivilege( m_iController, XPRIVILEGE_MULTIPLAYER_SESSIONS, &bValue ) && bValue )
				eOnlineState = IPlayer::STATE_ONLINE;
		}
	}
	m_eOnlineState = eOnlineState;
#endif
}

const UserProfileData & PlayerLocal::GetPlayerProfileData()
{
	return m_ProfileData;
}

void PlayerLocal::LoadPlayerProfileData()
{
#ifdef _X360

	// These are the values we're interested in having returned (must match the indices above)
	const DWORD dwSettingIds[] =
	{
		XPROFILE_GAMERCARD_REP,
		XPROFILE_GAMER_DIFFICULTY,
		XPROFILE_GAMER_CONTROL_SENSITIVITY,
		XPROFILE_GAMER_YAXIS_INVERSION,
		XPROFILE_OPTION_CONTROLLER_VIBRATION,
		XPROFILE_GAMER_PREFERRED_COLOR_FIRST,
		XPROFILE_GAMER_PREFERRED_COLOR_SECOND,
		XPROFILE_GAMER_ACTION_AUTO_AIM,
		XPROFILE_GAMER_ACTION_AUTO_CENTER,
		XPROFILE_GAMER_ACTION_MOVEMENT_CONTROL,
		XPROFILE_GAMERCARD_REGION,
		XPROFILE_GAMERCARD_ACHIEVEMENTS_EARNED ,
		XPROFILE_GAMERCARD_CRED,
		XPROFILE_GAMERCARD_ZONE,
		XPROFILE_GAMERCARD_TITLES_PLAYED,
		XPROFILE_GAMERCARD_TITLE_ACHIEVEMENTS_EARNED,
		XPROFILE_GAMERCARD_TITLE_CRED_EARNED
	};

	enum { NUM_PROFILE_SETTINGS = ARRAYSIZE( dwSettingIds ) };

	// First, we call with a NULL pointer and zero size to retrieve the buffer size we'll get back
	DWORD dwResultSize = 0;	// Must be zero to get the correct size back
	XUSER_READ_PROFILE_SETTING_RESULT *pResults = NULL;
	DWORD dwError = g_pMatchExtensions->GetIXOnline()->XUserReadProfileSettings(	0,			// Family ID (current title)
		m_iController,
		NUM_PROFILE_SETTINGS,
		dwSettingIds,
		&dwResultSize,
		pResults,
		NULL );

	// We need this to inform us that it's given us a size back for the buffer
	if ( dwError != ERROR_INSUFFICIENT_BUFFER )
	{
		Warning( "Player %d : LoadPlayerProfileData failed to get size (err=0x%08X)!\n", m_iController, dwError );
		return;
	}

	// Now we allocate that buffer and supply it to the call
	BYTE *pData = (BYTE *) stackalloc( dwResultSize );
	ZeroMemory( pData, dwResultSize );

	pResults = (XUSER_READ_PROFILE_SETTING_RESULT *) pData;

	dwError = g_pMatchExtensions->GetIXOnline()->XUserReadProfileSettings(	0,			// Family ID (current title)
		m_iController,
		NUM_PROFILE_SETTINGS,
		dwSettingIds,
		&dwResultSize,
		pResults,
		NULL );	// Not overlapped, must be synchronous

	// We now have a raw buffer of results
	if ( dwError != ERROR_SUCCESS )
	{
		Warning( "Player %d : LoadTitleData failed to get data (err=0x%08X)!\n", m_iController, dwError );
		return;
	}

	for ( DWORD k = 0; k < pResults->dwSettingsLen; ++ k )
	{
		XUSER_PROFILE_SETTING const &xps = pResults->pSettings[k];
		switch ( xps.dwSettingId )
		{
		case XPROFILE_GAMERCARD_REP:
			m_ProfileData.reputation = xps.data.fData;
			break;
		case XPROFILE_GAMER_DIFFICULTY:
			m_ProfileData.difficulty = xps.data.nData;
			break;
		case XPROFILE_GAMER_CONTROL_SENSITIVITY:
			m_ProfileData.sensitivity = xps.data.nData;
			break;
		case XPROFILE_GAMER_YAXIS_INVERSION:
			m_ProfileData.yaxis = xps.data.nData;
			break;
		case XPROFILE_OPTION_CONTROLLER_VIBRATION:
			m_ProfileData.vibration = xps.data.nData;
			break;
		case XPROFILE_GAMER_PREFERRED_COLOR_FIRST:
			m_ProfileData.color1 = xps.data.nData;
			break;
		case XPROFILE_GAMER_PREFERRED_COLOR_SECOND:
			m_ProfileData.color2 = xps.data.nData;
			break;
		case XPROFILE_GAMER_ACTION_AUTO_AIM:
			m_ProfileData.action_autoaim = xps.data.nData;
			break;
		case XPROFILE_GAMER_ACTION_AUTO_CENTER:
			m_ProfileData.action_autocenter = xps.data.nData;
			break;
		case XPROFILE_GAMER_ACTION_MOVEMENT_CONTROL:
			m_ProfileData.action_movementcontrol = xps.data.nData;
			break;
		case XPROFILE_GAMERCARD_REGION:
			m_ProfileData.region = xps.data.nData;
			break;
		case XPROFILE_GAMERCARD_ACHIEVEMENTS_EARNED:
			m_ProfileData.achearned = xps.data.nData;
			break;
		case XPROFILE_GAMERCARD_CRED:
			m_ProfileData.cred = xps.data.nData;
			break;
		case XPROFILE_GAMERCARD_ZONE:
			m_ProfileData.zone = xps.data.nData;
			break;
		case XPROFILE_GAMERCARD_TITLES_PLAYED:
			m_ProfileData.titlesplayed = xps.data.nData;
			break;
		case XPROFILE_GAMERCARD_TITLE_ACHIEVEMENTS_EARNED:
			m_ProfileData.titleachearned = xps.data.nData;
			break;
		case XPROFILE_GAMERCARD_TITLE_CRED_EARNED:
			m_ProfileData.titlecred = xps.data.nData;
			break;
		}
	}

	Msg( "Player %d : LoadPlayerProfileData finished\n", m_iController );
#endif
}

const void * PlayerLocal::GetPlayerTitleData( int iTitleDataIndex )
{
	if ( iTitleDataIndex >= 0 && iTitleDataIndex < TITLE_DATA_COUNT )
	{
		return m_bufTitleData[ iTitleDataIndex ];
	}
	else
	{
		return NULL;
	}
}

void PlayerLocal::UpdatePlayerTitleData( int iTitleDataIndex, const void *pvNewTitleData, int numBytesOffset, int numNewBytes )
{
	if ( iTitleDataIndex < 0 || iTitleDataIndex >= TITLE_DATA_COUNT )
		return;

	if ( !pvNewTitleData )
		return;

	if ( numBytesOffset < 0 || numNewBytes <= 0 || numBytesOffset + numNewBytes > XPROFILE_SETTING_MAX_SIZE )
		return;

	char *pvData = m_bufTitleData[ iTitleDataIndex ];
	if ( memcmp( pvData + numBytesOffset, pvNewTitleData, numNewBytes ) )
	{
		memcpy( pvData + numBytesOffset, pvNewTitleData, numNewBytes );
		m_bSaveTitleData[iTitleDataIndex] = true;
	}
}

void PlayerLocal::GetLeaderboardData( KeyValues *pLeaderboardInfo )
{
	// Iterate over all views specified
	for ( KeyValues *pView = pLeaderboardInfo->GetFirstTrueSubKey(); pView; pView = pView->GetNextTrueSubKey() )
	{
		char const *szViewName = pView->GetName();

		KeyValues *pCurrentData = m_pLeaderboardData->FindKey( szViewName );

		// If no such data yet or refresh was requested, then queue this request
		if ( pView->GetInt( ":refresh" ) || !pCurrentData )
		{
			if ( g_pLeaderboardRequestQueue )
				g_pLeaderboardRequestQueue->Request( pView );
		}

		// If we have data, then fill in the values
		pView->MergeFrom( pCurrentData, KeyValues::MERGE_KV_BORROW );
	}
}

void PlayerLocal::UpdateLeaderboardData( KeyValues *pLeaderboardInfo )
{
	DevMsg( "PlayerLocal::UpdateLeaderboardData for %s ...\n", GetName() );

#ifdef _X360
	IX360LeaderboardBatchWriter *pLbWriter = MMX360_CreateLeaderboardBatchWriter( m_xuid );
#endif

	// Iterate over all views specified
	for ( KeyValues *pView = pLeaderboardInfo->GetFirstTrueSubKey(); pView; pView = pView->GetNextTrueSubKey() )
	{
		char const *szViewName = pView->GetName();

		// Find leaderboard description
		KeyValues *pDescription = g_pMMF->GetMatchTitle()->DescribeTitleLeaderboard( szViewName );
		if ( !pDescription )
		{
			DevWarning( "   View %s failed to allocate description!\n", szViewName );
		}
		KeyValues::AutoDelete autodelete_pDescription( pDescription );

		KeyValues *pCurrentData = m_pLeaderboardData->FindKey( szViewName );
		if ( !pDescription->GetBool( ":nocache" ) && !pCurrentData )
		{
			pCurrentData = new KeyValues( szViewName );
			m_pLeaderboardData->AddSubKey( pCurrentData );
		}

		// On PC we just issue a write per each request, no batching
		if ( IsPC() )
		{
			if ( pDescription )
			{
#if !defined( _X360 ) && !defined( NO_STEAM )
				Steam_WriteLeaderboardData( pDescription, pView );
#endif
			}
			continue;
		}

		// Check if the rating field passes rule requirement
		if ( KeyValues *pValDesc = pDescription->FindKey( ":rating" ) )
		{
			char const *szValue = pDescription->GetString( ":rating/name" );
			KeyValues *val = pView->FindKey( szValue );
			if ( !val || !*szValue )
			{
				DevWarning( "   View %s is rated, but no :rating field '%s' in update!\n", szViewName, szValue );
				continue;
			}

			char const *szRule = pValDesc->GetString( "rule" );
			IPropertyRule *pRuleObj = GetRuleByName( szRule );
			if ( !pRuleObj )
			{
				DevWarning( "   View %s is rated, but invalid rule '%s' specified!\n", szViewName, szRule );
				continue;
			}

			uint64 uiValue = val->GetUint64();
			uint64 uiCurrent = pCurrentData->GetUint64( szValue );
			if ( !pRuleObj->ApplyRuleUint64( uiCurrent, uiValue ) )
			{
				DevMsg( "   View %s is rated, rejected by rule '%s' ( old %lld, new %lld )!\n", szViewName, szRule, uiCurrent, val->GetUint64() );
				continue;
			}

			DevMsg( "   View %s is rated, rule '%s' passed ( old %lld, new %lld )!\n", szViewName, szRule, uiCurrent, uiValue );
			pCurrentData->SetUint64( ":rating", uiValue );
			// ... and proceed setting other contexts and properties
		}

		// Iterate over all values
		for ( KeyValues *val = pView->GetFirstValue(); val; val = val->GetNextValue() )
		{
			char const *szValue = val->GetName();

			if ( szValue[0] == ':' )
				continue;	// no update for system fields

			if ( KeyValues *pValDesc = pDescription->FindKey( szValue ) )
			{
				char const *szRule = pValDesc->GetString( "rule" );
				IPropertyRule *pRuleObj = GetRuleByName( szRule );
				if ( !pRuleObj )
				{
					DevWarning( "   View %s/%s has invalid rule '%s' specified!\n", szViewName, szValue, szRule );
					continue;
				}

				char const *szType = pValDesc->GetString( "type" );

				if ( !Q_stricmp( "uint64", szType ) )
				{
					uint64 uiValue = val->GetUint64();
					uint64 uiCurrent = pCurrentData->GetUint64( szValue );

					// Check if new value passes the rule
					if ( !pRuleObj->ApplyRuleUint64( uiCurrent, uiValue ) )
					{
						DevMsg( "   View %s/%s rejected by rule '%s' ( old %lld, new %lld )!\n",
							szViewName, szValue, szRule, uiCurrent, val->GetUint64() );
						continue;
					}

					DevMsg( "   View %s/%s updated by rule '%s' ( old %lld, new %lld )!\n",
						szViewName, szValue, szRule, uiCurrent, uiValue );
					pCurrentData->SetUint64( szValue, uiValue );
					
#ifdef _X360
					if ( pLbWriter )
					{
						XUSER_PROPERTY xProp = {0};
						xProp.dwPropertyId = pValDesc->GetInt( "prop" );
						xProp.value.type = XUSER_DATA_TYPE_INT64;
						xProp.value.i64Data = uiValue;

						pLbWriter->AddProperty( pDescription->GetInt( ":id" ), xProp );
					}
#endif
				}
				else if ( !Q_stricmp( "float", szType ) )
				{
					float flValue = val->GetFloat();
					float flCurrent = pCurrentData->GetFloat( szValue );

					// Check if new value passes the rule
					if ( !pRuleObj->ApplyRuleFloat( flCurrent, flValue ) )
					{
						DevMsg( "   View %s/%s rejected by rule '%s' ( old %.4f, new %.4f )!\n",
							szViewName, szValue, szRule, flCurrent, val->GetFloat() );
						continue;
					}

					DevMsg( "   View %s/%s updated by rule '%s' ( old %.4f, new %.4f )!\n",
						szViewName, szValue, szRule, flCurrent, flValue );
					pCurrentData->SetFloat( szValue, flValue );
					
#ifdef _X360
					if ( pLbWriter )
					{
						XUSER_PROPERTY xProp = {0};
						xProp.dwPropertyId = pValDesc->GetInt( "prop" );
						xProp.value.type = XUSER_DATA_TYPE_FLOAT;
						xProp.value.i64Data = flValue;

						pLbWriter->AddProperty( pDescription->GetInt( ":id" ), xProp );
					}
#endif
				}
				else
				{
					DevWarning( "   View %s/%s has invalid type '%s' specified!\n", szViewName, szValue, szType );
				}
			}
			else
			{
				DevWarning( "   View %s/%s is missing description!\n", szViewName, szValue );
			}
		}
	}

	//
	// Now submit all accumulated leaderboard writes
	//
#ifdef _X360
	if ( pLbWriter )
	{
		pLbWriter->WriteBatchAndDestroy();
		pLbWriter = NULL;
	}
	else
	{
		Warning( "PlayerLocal::UpdateLeaderboardData failed to save leaderboard data to writer!\n" );
		Assert( 0 );
	}
#endif

	DevMsg( "PlayerLocal::UpdateLeaderboardData for %s finished.\n", GetName() );
}

void PlayerLocal::OnLeaderboardRequestFinished( KeyValues *pLeaderboardData )
{
	m_pLeaderboardData->MergeFrom( pLeaderboardData, KeyValues::MERGE_KV_UPDATE );

	KeyValues *kvEvent = new KeyValues( "OnProfileLeaderboardData" );
	kvEvent->SetInt( "iController", m_iController );
	kvEvent->MergeFrom( pLeaderboardData, KeyValues::MERGE_KV_UPDATE );
	g_pMatchEventsSubscription->BroadcastEvent( kvEvent );
}

XUSER_SIGNIN_STATE PlayerLocal::GetAssumedSigninState()
{
#ifdef _X360
	return ( GetOnlineState() != STATE_OFFLINE ) ? ( eXUserSigninState_SignedInToLive ) : ( eXUserSigninState_SignedInLocally );
#elif !defined( NO_STEAM )
	if ( !steamapicontext->SteamUser() || !steamapicontext->SteamUserStats() )
		return eXUserSigninState_NotSignedIn;
	if ( !steamapicontext->SteamUser()->BLoggedOn() )
		return eXUserSigninState_SignedInLocally;
	return eXUserSigninState_SignedInToLive;
#else
	return eXUserSigninState_NotSignedIn;
#endif
}

#ifdef _X360
CON_COMMAND_F( ms_player_dump_properties, "Prints a dump the current players property data", FCVAR_CHEAT )
{
	Msg( "[L4DMM] ms_player_dump_properties...\n" );
	Msg( "        Num game users: %d\n", XBX_GetNumGameUsers() );
	for ( unsigned int iUserSlot = 0; iUserSlot < XBX_GetNumGameUsers(); ++ iUserSlot )
	{
		int iCtrlr = XBX_GetUserId( iUserSlot );
		Msg( "        Slot%d ctrlr%d: %s\n", iUserSlot, iCtrlr, XBX_GetUserIsGuest( iUserSlot ) ? "guest" : "profile" );
	}
	Msg( "        ms_player_dump_properties finished.\n" );
}
#endif


