//===== Copyright © 1996-2009, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
//===========================================================================//

#include "mm_framework.h"
#include "mm_netmsgcontroller.h"

#include "matchsystem.h"

#include "mm_title_main.h"
#include "x360_lobbyapi.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


// Stress testing events listeners every frame
ConVar mm_events_listeners_validation( "mm_events_listeners_validation", "0", FCVAR_DEVELOPMENTONLY );


//
// Implementation of Steam invite listener
//
#if !defined( _X360 ) && !defined( NO_STEAM ) && !defined( SWDS )
class CMatchSteamInviteListener
{
public:
	void Register();
	STEAM_CALLBACK_MANUAL( CMatchSteamInviteListener, Steam_OnGameLobbyJoinRequested, GameLobbyJoinRequested_t, m_CallbackOnGameLobbyJoinRequested );
}
g_MatchSteamInviteListener;

void CMatchSteamInviteListener::Register()
{
	m_CallbackOnGameLobbyJoinRequested.Register( this, &CMatchSteamInviteListener::Steam_OnGameLobbyJoinRequested );
}

void CMatchSteamInviteListener::Steam_OnGameLobbyJoinRequested( GameLobbyJoinRequested_t *pJoinInvite )
{
	// Requesting to join this friend
	KeyValues *pSettings = KeyValues::FromString(
		"Settings",
		" System { "
			" network LIVE "
		" } "
		" Options { "
			" action joinsession "
		" } "
		);
	
	pSettings->SetUint64( "Options/sessionid", pJoinInvite->m_steamIDLobby.ConvertToUint64() );

	KeyValues::AutoDelete autodelete( pSettings );

	g_pMatchFramework->MatchSession( pSettings );
}
#else
class CMatchSteamInviteListener
{
public:
	void Register() {}
}
g_MatchSteamInviteListener;
#endif



//
// Implementation
//

CMatchFramework::CMatchFramework() :
	m_pMatchSession( NULL )
{
}

CMatchFramework::~CMatchFramework()
{
	;
}

InitReturnVal_t CMatchFramework::Init()
{
	InitReturnVal_t ret = INIT_OK;

	ret = MM_Title_Init();
	if ( ret != INIT_OK )
		return ret;

	g_MatchSteamInviteListener.Register();

	return INIT_OK;
}

void CMatchFramework::Shutdown()
{
	// Shutdown event system
	g_pMatchEventsSubscription->Shutdown();

	// Shutdown the title
	MM_Title_Shutdown();

	// Cancel any pending server updates before shutdown
	g_pServerManager->EnableServersUpdate( false );

	// Cancel any pending datacenter queries
	g_pDatacenter->EnableUpdate( false );
}

void CMatchFramework::RunFrame()
{
	// Run frame listeners validation if requested
	if ( mm_events_listeners_validation.GetBool() )
	{
		g_pMatchEventsSubscription->BroadcastEvent( new KeyValues( "mm_events_listeners_validation" ) );
	}

#ifdef _X360
	if ( IXOnline *pIXOnline = g_pMatchExtensions->GetIXOnline() )
		pIXOnline->RunFrame();

	MMX360_UpdateDormantOperations();

	SysSession360_UpdatePending();

	RunFrame_Invite();

	// Pump rate adjustments
	MatchSession_RateAdjustmentUpdate();
#endif

	// Let the network mgr run
	g_pConnectionlessLanMgr->Update();

	// Let the matchsystem run
	g_pMatchSystem->Update();

	// Let the match session run
	if ( m_pMatchSession )
		m_pMatchSession->Update();
}

IMatchExtensions * CMatchFramework::GetMatchExtensions()
{
	return g_pMatchExtensions;
}

IMatchEventsSubscription * CMatchFramework::GetEventsSubscription()
{
	return g_pMatchEventsSubscription;
}

IMatchTitle * CMatchFramework::GetMatchTitle()
{
	return g_pIMatchTitle;
}

IMatchTitleGameSettingsMgr * CMatchFramework::GetMatchTitleGameSettingsMgr()
{
	return g_pIMatchTitleGameSettingsMgr;
}

IMatchNetworkMsgController * CMatchFramework::GetMatchNetworkMsgController()
{
	return g_pMatchNetMsgControllerBase;
}

IMatchSystem * CMatchFramework::GetMatchSystem()
{
	return g_pMatchSystem;
}

#ifdef _X360

static XINVITE_INFO s_InviteInfo;
static bool s_bInviteSessionDelayedJoin;
static int s_nInviteConfirmed;

template < int datasize >
static bool IsZeroData( void const *pvData )
{
	static char s_zerodata[ datasize ];
	return !memcmp( s_zerodata, pvData, datasize );
}

static bool ValidateInviteController( int iController )
{
	XUSER_SIGNIN_STATE eSignInState = XUserGetSigninState( iController );
	XUSER_SIGNIN_INFO xsi = {0};
	if ( ( eSignInState != eXUserSigninState_SignedInToLive ) ||
		( ERROR_SUCCESS != XUserGetSigninInfo( iController, XUSER_GET_SIGNIN_INFO_ONLINE_XUID_ONLY, &xsi ) ) ||
		! ( xsi.dwInfoFlags & XUSER_INFO_FLAG_LIVE_ENABLED ) )
	{
		DevWarning( "ValidateInviteController: ctrl%d check1 failed (state=%d, flags=0x%X, xuid=%llx)!\n",
			eSignInState, xsi.dwInfoFlags, xsi.xuid );
		
		if ( KeyValues *notify = new KeyValues(
			"OnInvite", "action", "error", "error", "NotOnline" ) )
		{
			notify->SetInt( "user", iController );
			g_pMatchEventsSubscription->BroadcastEvent( notify );
		}
		
		return false;
	}

	BOOL bMultiplayer = FALSE;
	if ( ( ERROR_SUCCESS != XUserCheckPrivilege( iController, XPRIVILEGE_MULTIPLAYER_SESSIONS, &bMultiplayer ) ) ||
		( !bMultiplayer ) )
	{
		DevWarning( "ValidateInviteController: ctrl%d check2 failed (state=%d, flags=0x%X, xuid=%llx) - on multiplayer priv!\n",
			eSignInState, xsi.dwInfoFlags, xsi.xuid );

		if ( KeyValues *notify = new KeyValues(
			"OnInvite", "action", "error", "error", "NoMultiplayer" ) )
		{
			notify->SetInt( "user", iController );
			g_pMatchEventsSubscription->BroadcastEvent( notify );
		}

		return false;
	}

	return true;
}

static bool ValidateInviteControllers()
{
	for ( DWORD k = 0; k < XBX_GetNumGameUsers(); ++ k )
	{
		if ( !ValidateInviteController( XBX_GetUserId( k ) ) )
			return false;
	}
	return true;
}

static bool VerifyInviteEligibility()
{
	// Make sure that the inviter is not signed in
	for ( int k = 0; k < XUSER_MAX_COUNT; ++ k )
	{
		XUID xuid;
		if ( ERROR_SUCCESS == XUserGetXUID( k, &xuid ) &&
			xuid == s_InviteInfo.xuidInviter )
		{
			g_pMatchEventsSubscription->BroadcastEvent( new KeyValues(
				"OnInvite", "action", "error", "error", "SameConsole" ) );
			return false;
		}
	}

	// Check if the user is currently inactive
	bool bExistingUser = false;
	for ( DWORD k = 0; k < XBX_GetNumGameUsers(); ++ k )
	{
		if ( XBX_GetInvitedUserId() == (DWORD) XBX_GetUserId( k ) &&
			!XBX_GetUserIsGuest( k ) )
		{
			bExistingUser = true;
			break;
		}
	}

	// Check if this is the existing user that the invite is for a different session
	// than the session they are currently in (e.g. they are in a lobby and do
	// "Join Party and Game" with another user who is in the same lobby)
	char chInviteSessionInfo[ XSESSION_INFO_STRING_LENGTH ] = {0};
	MMX360_SessionInfoToString( s_InviteInfo.hostInfo, chInviteSessionInfo );
	if ( IMatchSession *pIMatchSession = g_pMatchFramework->GetMatchSession() )
	{
		bool bJoinable = ( ( IMatchSessionInternal * ) pIMatchSession )->IsAnotherSessionJoinable( chInviteSessionInfo );
		if ( !bJoinable && bExistingUser )
		{
			Warning( "VerifyInviteEligibility: declined invite due to local session!\n" );
			return false;
		}
	}

	// New user is eligible since otherwise he shouldn't be able to accept an invite
	if ( !bExistingUser || ( XBX_GetNumGameUsers() < 2 ) )
	{
		if ( !ValidateInviteController( XBX_GetInvitedUserId() ) )
			 return false;
		else
			return true;
	}

	// Check that every user is valid
	return ValidateInviteControllers();
}

static void JoinInviteSession()
{
	s_bInviteSessionDelayedJoin = false;

	if ( 0ull == ( uint64 const & ) s_InviteInfo.hostInfo.sessionID )
		return;
	
	if ( g_pMatchExtensions->GetIVEngineClient()->IsDrawingLoadingImage() )
	{
		s_bInviteSessionDelayedJoin = true;
		return;
	}

	DevMsg( "JoinInviteSession: sessionid = %llx, xuid = %llx\n", ( uint64 const & ) s_InviteInfo.hostInfo.sessionID, s_InviteInfo.xuidInvitee );

	//
	// Validate the user accepting the invite
	//
	if ( XBX_GetInvitedUserId() == INVALID_USER_ID )
	{
		DevWarning( "JoinInviteSession: no invited user!\n" );
		return;
	}
	XUSER_SIGNIN_STATE eSignInState = XUserGetSigninState( XBX_GetInvitedUserId() );
	XUSER_SIGNIN_INFO xsi = {0};
	if ( ( eSignInState != eXUserSigninState_SignedInToLive ) ||
		( ERROR_SUCCESS != XUserGetSigninInfo( XBX_GetInvitedUserId(), XUSER_GET_SIGNIN_INFO_ONLINE_XUID_ONLY, &xsi ) ) ||
		! ( xsi.dwInfoFlags & XUSER_INFO_FLAG_LIVE_ENABLED ) ||
		( xsi.dwInfoFlags & XUSER_INFO_FLAG_GUEST ) ||
		!IsEqualXUID( xsi.xuid, s_InviteInfo.xuidInvitee ) )
	{
		DevWarning( "JoinInviteSession: invited user signin information validation failed (state=%d, flags=0x%X, xuid=%llx)!\n",
			eSignInState, xsi.dwInfoFlags, xsi.xuid );
		return;
	}
	BOOL bMultiplayer = FALSE;
	if ( ( ERROR_SUCCESS != XUserCheckPrivilege( XBX_GetInvitedUserId(), XPRIVILEGE_MULTIPLAYER_SESSIONS, &bMultiplayer ) ) ||
		( !bMultiplayer ) )
	{
		DevWarning( "JoinInviteSession: no multiplayer priv!\n" );
		return;
	}

	//
	// Check if the currently-involved user is accepting the invite
	//
	bool bExistingUser = false;
	for ( DWORD k = 0; k < XBX_GetNumGameUsers(); ++ k )
	{
		if ( XBX_GetInvitedUserId() == (DWORD) XBX_GetUserId( k ) &&
			!XBX_GetUserIsGuest( k ) )
		{
			bExistingUser = true;
			break;
		}
	}
	if ( !bExistingUser )
	{
		// Another controller is accepting the invite or guest status
		// has changed.
		// then we need to reset all our XBX core state:

		DevMsg( "JoinInviteSession: activating inactive controller%d\n", XBX_GetInvitedUserId() );

		g_pMatchEventsSubscription->BroadcastEvent( new KeyValues( "OnProfilesWriteOpportunity", "reason", "deactivation" ) );

		XBX_ClearUserIdSlots();

		XBX_SetPrimaryUserId( XBX_GetInvitedUserId() );
		XBX_SetPrimaryUserIsGuest( 0 );

		XBX_SetUserId( 0, XBX_GetInvitedUserId() );
		XBX_SetUserIsGuest( 0, 0 );

		XBX_SetNumGameUsers( 1 );
		g_pMatchEventsSubscription->BroadcastEvent( new KeyValues( "OnProfilesChanged", "numProfiles", int(1) ) );
	}

	// Validate storage device
	s_nInviteConfirmed = -1;
	if ( KeyValues *notify = new KeyValues( "OnInvite" ) )
	{
		char chSessionInfo[ XSESSION_INFO_STRING_LENGTH ] = {0};
		MMX360_SessionInfoToString( s_InviteInfo.hostInfo, chSessionInfo );
		notify->SetInt( "user", XBX_GetInvitedUserId() );
		notify->SetString( "sessioninfo", chSessionInfo );
		notify->SetString( "action", "storage" );
		notify->SetPtr( "confirmed", &s_nInviteConfirmed );

		g_pMatchEventsSubscription->BroadcastEvent( notify );

		// If handlers decided they need to confirm storage devices, etc.
		if ( s_nInviteConfirmed != -1 )
		{
			DevMsg( "JoinInviteSession: waiting for storage device selection...\n" );
			return;
		}
	}

	// Verify eligibility
	DevMsg( "JoinInviteSession: verifying eligibility...\n" );
	if ( !VerifyInviteEligibility() )
		return;
	DevMsg( "JoinInviteSession: connecting...\n" );

	//
	// Argument validation
	//
	Assert( XBX_GetInvitedUserId() >= 0 );
	Assert( XBX_GetInvitedUserId() < XUSER_MAX_COUNT );
	Assert( XBX_GetSlotByUserId( XBX_GetInvitedUserId() ) < ( int ) XBX_GetNumGameUsers() );
	Assert( XBX_GetNumGameUsers() < MAX_SPLITSCREEN_CLIENTS );

	// Requesting to join the stored off session
	KeyValues *pSettings = KeyValues::FromString(
		"Settings",
		" System { "
			" network LIVE "
		" } "
		" Options { "
			" action joinsession "
		" } "
		);
	
	pSettings->SetUint64( "Options/sessionid", ( const uint64 & ) s_InviteInfo.hostInfo.sessionID );

	if ( !IsZeroData< sizeof( s_InviteInfo.hostInfo.keyExchangeKey ) >( &s_InviteInfo.hostInfo.keyExchangeKey ) )
	{
		// Missing sessioninfo will cause the session info to be discovered during session
		// creation time
		char chSessionInfoBuffer[ XSESSION_INFO_STRING_LENGTH ] = {0};
		MMX360_SessionInfoToString( s_InviteInfo.hostInfo, chSessionInfoBuffer );
		pSettings->SetString( "Options/sessioninfo", chSessionInfoBuffer );
	}
	
	KeyValues::AutoDelete autodelete( pSettings );
	ZeroMemory( &s_InviteInfo, sizeof( s_InviteInfo ) );

	g_pMatchFramework->MatchSession( pSettings );
}

static void OnInviteAccepted()
{
	// Verify eligibility
	DevMsg( "OnInviteAccepted: verifying eligibility...\n" );
	if ( !VerifyInviteEligibility() )
		return;
	DevMsg( "OnInviteAccepted: confirming...\n" );

	// Make sure the user confirms the invite
	s_nInviteConfirmed = -1;
	if ( KeyValues *notify = new KeyValues( "OnInvite" ) )
	{
		char chSessionInfo[ XSESSION_INFO_STRING_LENGTH ] = {0};
		MMX360_SessionInfoToString( s_InviteInfo.hostInfo, chSessionInfo );
		notify->SetInt( "user", XBX_GetInvitedUserId() );
		notify->SetString( "sessioninfo", chSessionInfo );
		notify->SetString( "action", "accepted" );
		notify->SetPtr( "confirmed", &s_nInviteConfirmed );

		g_pMatchEventsSubscription->BroadcastEvent( notify );

		// If handlers decided they need to confirm destructive actions or
		// select storage devices, etc.
		if ( s_nInviteConfirmed != -1 )
		{
			DevMsg( "OnInviteAccepted: waiting for confirmation...\n" );
			return;
		}
	}
	DevMsg( "OnInviteAccepted: accepting...\n" );

	// Otherwise, launch depending on our current MOD
	// if ( !Q_stricmp( GetCurrentMod(), "left4dead2" ) ) <-- for multi-game package
	{
		// Kick off our join
		JoinInviteSession();
	}
	// 	else	<-- for multi-game package supporting cross-game invites
	// 	{
	// 		// Save off our session ID for later retrieval
	// 		// NOTE: We may need to actually save off the inviter's XID and search for them later on if we took too long or the
	// 		//		 session they were a part of went away
	// 
	// 		XBX_SetInviteSessionId( inviteInfo.hostInfo.sessionID );
	// 
	// 		// Quit via the menu path "QuitNoConfirm"
	// 		EngineVGui()->SystemNotification( SYSTEMNOTIFY_INVITE_SHUTDOWN, NULL );
	// 	}
}

#endif

void CMatchFramework::RunFrame_Invite()
{
#ifdef _X360
	if ( s_bInviteSessionDelayedJoin )
		JoinInviteSession();
#endif
}

void CMatchFramework::AcceptInvite( int iController )
{
#ifdef _X360
	s_bInviteSessionDelayedJoin = false;

	// Grab our invite info
	DWORD dwError = g_pMatchExtensions->GetIXOnline()->XInviteGetAcceptedInfo( iController, &s_InviteInfo );
	if ( dwError != ERROR_SUCCESS )
	{
		ZeroMemory( &s_InviteInfo, sizeof( s_InviteInfo ) );
		return;
	}

	// We only care if we're asked to join this title's session
	if ( s_InviteInfo.dwTitleID != GetMatchTitle()->GetTitleID() )
	{
		ZeroMemory( &s_InviteInfo, sizeof( s_InviteInfo ) );
		return;
	}

	// We just mark the invited user and let the matchmaking handle profile changes
	XBX_SetInvitedUserId( iController );

	// Invite accepted logic after globals have been setup
	OnInviteAccepted();
#endif
}

IMatchSession *CMatchFramework::GetMatchSession()
{
	return m_pMatchSession;
}

static void SetNetUseSocketsForLoopback( bool bValue )
{
	static ConVarRef net_usesocketsforloopback( "net_usesocketsforloopback", true );
	if( net_usesocketsforloopback.IsValid() )
	{
		net_usesocketsforloopback.SetValue( bValue );
	}
}

void CMatchFramework::CreateSession( KeyValues *pSettings )
{
#ifndef SWDS
	if ( !pSettings )
		return;

	IMatchSessionInternal *pMatchSessionNew = NULL;

	//
	// Analyze the type of session requested to create
	//

	char const *szNetwork = pSettings->GetString( "System/network", "offline" );

#ifdef _X360
	if ( !Q_stricmp( "LIVE", szNetwork ) && !ValidateInviteControllers() )
		return;
#endif

	// Recompute XUIDs for the session type that we are creating
	g_pPlayerManager->RecomputePlayerXUIDs( szNetwork );

	//
	// Process create session request
	//
	if ( !Q_stricmp( "offline", szNetwork ) )
	{
		CMatchSessionOfflineCustom *pSession = new CMatchSessionOfflineCustom( pSettings );
		pMatchSessionNew = pSession;
	}
	else
	{
		CMatchSessionOnlineHost *pSession = new CMatchSessionOnlineHost( pSettings );
		pMatchSessionNew = pSession;
	}

	if ( pMatchSessionNew )
	{
		CloseSession();

		char const *szNetwork = pSettings->GetString( "System/network", "offline" );
		SetNetUseSocketsForLoopback( Q_stricmp( "offline", szNetwork ) ? true : false );
		m_pMatchSession = pMatchSessionNew;
	}
#endif
}

void CMatchFramework::MatchSession( KeyValues *pSettings )
{
#ifndef SWDS
	if ( !pSettings )
		return;

	IMatchSessionInternal *pMatchSessionNew = NULL;

	//
	// Analyze what kind of client-side matchmaking
	// needs to happen.
	//

	char const *szNetwork = pSettings->GetString( "System/network", "LIVE" );
	char const *szAction = pSettings->GetString( "Options/action", "" );

	// Recompute XUIDs for the session type that we are creating
	g_pPlayerManager->RecomputePlayerXUIDs( szNetwork );

	//
	// Process match session request
	//
	if ( !Q_stricmp( "joinsession", szAction ) )
	{
#ifdef _X360
		// For LIVE sessions we need to be eligible
		if ( !Q_stricmp( "LIVE", szNetwork ) && !ValidateInviteControllers() )
			return;
#endif

		// We have an explicit session to join
		CMatchSessionOnlineClient *pSession = new CMatchSessionOnlineClient( pSettings );
		pMatchSessionNew = pSession;
	}
	else if ( !Q_stricmp( "joininvitesession", szAction ) )
	{
#ifdef _X360
		ZeroMemory( &s_InviteInfo, sizeof( s_InviteInfo ) );
		XUSER_SIGNIN_INFO xsi;
		if ( ERROR_SUCCESS == XUserGetSigninInfo( XBX_GetInvitedUserId(), XUSER_GET_SIGNIN_INFO_ONLINE_XUID_ONLY, &xsi ) )
			s_InviteInfo.xuidInvitee = xsi.xuid;

		uint64 uiSessionID = pSettings->GetUint64( "Options/sessionid", 0ull );
		s_InviteInfo.hostInfo.sessionID = ( XNKID & ) uiSessionID;

		OnInviteAccepted();
#endif
	}
	else // "quickmatch" or "custommatch"
	{
#ifdef _X360
		// For LIVE sessions we need to be eligible
		if ( !Q_stricmp( "LIVE", szNetwork ) && !ValidateInviteControllers() )
			return;
#endif

		CMatchSessionOnlineSearch *pSession = new CMatchSessionOnlineSearch( pSettings );
		pMatchSessionNew = pSession;
	}

	if ( pMatchSessionNew )
	{
		CloseSession();

		SetNetUseSocketsForLoopback( Q_stricmp( "offline", szNetwork ) ? true : false );
		m_pMatchSession = pMatchSessionNew;
	}
#endif
}

void CMatchFramework::CloseSession()
{
	// Destroy the session
	if ( m_pMatchSession )
	{
		IMatchSessionInternal *pMatchSession = m_pMatchSession;
		m_pMatchSession = NULL;
		pMatchSession->Destroy();

		g_pMatchEventsSubscription->BroadcastEvent( new KeyValues( "OnMatchSessionUpdate", "state", "closed" ) );
	}

	SetNetUseSocketsForLoopback( false );
}

void CMatchFramework::OnEvent( KeyValues *pEvent )
{
	char const *szEvent = pEvent->GetName();

	if ( !Q_stricmp( "mmF->CloseSession", szEvent ) )
	{
		CloseSession();
		return;
	}
	else if ( !Q_stricmp( "OnInvite", szEvent ) )
	{
#ifdef _X360
		if ( !Q_stricmp( "join", pEvent->GetString( "action" ) ) )
		{
			s_bInviteSessionDelayedJoin = true;
		}
		else if ( !Q_stricmp( "deny", pEvent->GetString( "action" ) ) )
		{
			ZeroMemory( &s_InviteInfo, sizeof( s_InviteInfo ) );
			s_bInviteSessionDelayedJoin = false;
		}
#endif
		return;
	}

	//
	// Delegate to the managers
	//
	if ( g_pPlayerManager )
		g_pPlayerManager->OnEvent( pEvent );
	if ( g_pServerManager )
		g_pServerManager->OnEvent( pEvent );
	if ( g_pDatacenter )
		g_pDatacenter->OnEvent( pEvent );

	//
	// Delegate to the title
	//
	if ( g_pIMatchTitleEventsSink )
		g_pIMatchTitleEventsSink->OnEvent( pEvent );

	//
	// Delegate to the session
	//
	if ( m_pMatchSession )
		m_pMatchSession->OnEvent( pEvent );
}

void CMatchFramework::SetCurrentMatchSession( IMatchSessionInternal *pNewMatchSession )
{
	m_pMatchSession = pNewMatchSession;
}


