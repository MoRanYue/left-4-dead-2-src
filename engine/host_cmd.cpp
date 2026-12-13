//========= Copyright � 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#undef fopen
// HACKHACK fix this include
#if defined( _WIN32 ) && !defined( _X360 )
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <stdio.h>
#include "tier0/vprof.h"
#include "server.h"
#include "host_cmd.h"
#include "keys.h"
#include "screen.h"
#include "vengineserver_impl.h"
#include "host_saverestore.h"
#include "sv_filter.h"
#include "gl_matsysiface.h"
#include "pr_edict.h"
#include "world.h"
#include "checksum_engine.h"
#include "const.h"
#include "sv_main.h"
#include "host.h"
#include "demo.h"
#include "cdll_int.h"
#include "networkstringtableserver.h"
#include "networkstringtableclient.h"
#include "host_state.h"
#include "host_jmp.h"
#include "string_t.h"
#include "tier0/dbg.h"
#include "testscriptmgr.h"
#include "r_local.h"
#include "playerstate.h"
#include "enginesingleuserfilter.h"
#include "profile.h"
#include "protocol.h"
#include "cl_main.h"
#include "sv_steamauth.h"
#include "zone.h"
#include "gameeventmanager.h"
#include "datacache/idatacache.h"
#include "sys_dll.h"
#include "cmd.h"
#include "tier0/icommandline.h"
#include "filesystem.h"
#include "filesystem_engine.h"
#include "icliententitylist.h"
#include "icliententity.h"
#include "hltvserver.h"
#include "cdll_engine_int.h"
#include "cl_steamauth.h"
#include "cl_splitscreen.h"
#include "downloadlistgenerator.h"
#ifndef DEDICATED
#include "vgui_baseui_interface.h"
#endif
#include "sound.h"
#include "voice.h"
#include "sv_rcon.h"
#if defined( _X360 )
#include "xbox/xbox_console.h"
#include "xbox/xbox_launch.h"
#endif
#include "filesystem/iqueuedloader.h"
#include "filesystem/ixboxinstaller.h"
#include "toolframework/itoolframework.h"
#include "fmtstr.h"
#include "tier3/tier3.h"
#include "matchmaking/imatchframework.h"
#include "tier2/tier2.h"
#include "igame.h"
#include "ixboxsystem.h"
extern IXboxSystem *g_pXboxSystem;

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define STEAM_PREFIX "STEAM_"

#ifndef DEDICATED
bool g_bInEditMode = false;
bool g_bInCommentaryMode = false;
#endif
KeyValues *g_pLaunchOptions = NULL;

static void HostnameChanged( IConVar *pConVar, const char *pOldValue, float flOldValue )
{
	Steam3Server().NotifyOfServerNameChange();

	if ( sv.IsActive() )
	{
		// look up the descriptor first to avoid a DevMsg for HL2 and mods that don't define a
		// hostname_change event
		CGameEventDescriptor *descriptor = g_GameEventManager.GetEventDescriptor( "hostname_changed" );
		if ( descriptor )
		{
			IGameEvent *event = g_GameEventManager.CreateEvent( "hostname_changed" );
			if ( event )
			{
				ConVarRef var( pConVar );
				event->SetString( "hostname", var.GetString() );
				g_GameEventManager.FireEvent( event );
			}
		}
	}
}
ConVar host_name( "hostname", "", FCVAR_RELEASE, "Hostname for server.", false, 0.0f, false, 0.0f, HostnameChanged );
ConVar host_map( "host_map", "", FCVAR_RELEASE, "Current map name." );

ConVar voice_recordtofile("voice_recordtofile", "0", FCVAR_RELEASE, "Record mic data and decompressed voice data into 'voice_micdata.wav' and 'voice_decompressed.wav'");
ConVar voice_inputfromfile("voice_inputfromfile", "0",FCVAR_RELEASE, "Get voice input from 'voice_input.wav' rather than from the microphone.");
static char spszVersionString[32];
static char spszNetworkVersionString[32];
static char spszProductString[32];

//
// For Xbox 360 every product has to default to a different
// network protocol version because there is no steam.inf to drive that
//
static int32 sHostVersion =
#if defined( LEFT4DEAD )
	#ifndef _DEMO
		0
	#else
		1
	#endif
#else
-1
#endif
;

// Note that we don't allow different HostVersions to network with each other
// but demo files are written with a specific version tag, bump this if you make
// a change that will break demos
static int32 sNetworkVersion = 2042;

// TRUE if correct magic number is found in Perforce.inf file which will not be included in Steam distro
bool g_bRunningFromPerforce = false;

//-----------------------------------------------------------------------------
const char *GetHostVersionString()
{
	return spszVersionString;
}

//-----------------------------------------------------------------------------
const char *GetNetworkVersionString()
{
	return spszNetworkVersionString;
}

//-----------------------------------------------------------------------------
const char *GetHostProductString()
{
	return spszProductString;
}

//-----------------------------------------------------------------------------
int32 GetHostVersion()
{
	return sHostVersion;
}

//-----------------------------------------------------------------------------
int32 GetNetworkVersion()
{
	return sNetworkVersion;
}

//-----------------------------------------------------------------------------
bool IsNetworkVersionCompatible( int version )
{
	if ( version >= 2040 && version <= 2042 && GetNetworkVersion() == 2042 )
	{
		return true;
	}

	return false;
}


//-----------------------------------------------------------------------------
uint GetSteamAppID()
{
#ifndef DEDICATED
	if ( Steam3Client().SteamUtils() )
		return Steam3Client().SteamUtils()->GetAppID();
#endif

	if ( Steam3Server().SteamGameServerUtils() )
		return Steam3Server().SteamGameServerUtils()->GetAppID();

	return 215;	// defaults to Source SDK Base (215) if no steam.inf can be found.
}

EUniverse GetSteamUniverse()
{
	static EUniverse s_universe =
#ifndef DEDICATED
		// Evil nesting of the ternary operator inside of an #ifdef -Zoid
		Steam3Client().SteamUtils() ? Steam3Client().SteamUtils()->GetConnectedUniverse() :
#endif
		Steam3Server().SteamGameServerUtils() ?	Steam3Server().SteamGameServerUtils()->GetConnectedUniverse() : k_EUniverseInvalid;

	return s_universe;
}

// Globals
int	gHostSpawnCount = 0;

// If any quit handlers balk, then aborts quit sequence
bool EngineTool_CheckQuitHandlers();

#if defined( _X360 )
void Quit_x360_f( bool bWarmRestart, bool bUnused )
{
#if defined( _DEMO )
	if ( Host_IsDemoExiting() )
	{
		// for safety, only want to play this under demo exit conditions
		// which guaranteed us a safe exiting context
		game->PlayVideoListAndWait( "media/DemoUpsellVids.txt" );
	}

	// demo version has to support variants of the launch structures
	// demo version must reply with exact demo launch structure if provided
	unsigned int launchID;
	int launchSize;
	void *pLaunchData;
	bool bValid = XboxLaunch()->GetLaunchData( &launchID, &pLaunchData, &launchSize );
	if ( bValid && Host_IsDemoHostedFromShell() )
	{
		XboxLaunch()->SetLaunchData( pLaunchData, launchSize, LF_UNKNOWNDATA );
		g_pMaterialSystem->PersistDisplay();
		XBX_DisconnectConsoleMonitor();

		const char *pImageName = XLAUNCH_KEYWORD_DEFAULT_APP;
		if ( launchID == LAUNCH_DATA_DEMO_ID )
		{
			pImageName = ((LD_DEMO*)pLaunchData)->szLauncherXEX;
		}
		XboxLaunch()->Launch( pImageName );
		return;
	}
#endif

	// must be first, will cause a reset of the launch if we have never been re-launched
	// all further XboxLaunch() operations MUST be writes, otherwise reset
	int nAttractID = XboxLaunch()->GetAttractID();
	if ( !nAttractID )
	{
		// not valid, cycle from the one we were on
		nAttractID = CL_GetCampaignStartupIndex();
	}

	ConVarRef x360_audio_english( "x360_audio_english" );
	XboxLaunch()->SetForceEnglish( x360_audio_english.GetBool() );

	int launchFlags = LF_EXITFROMGAME;

	// block until the installer stops
	g_pXboxInstaller->IsStopped( true );
	if ( g_pXboxInstaller->IsFullyInstalled() )
	{
		launchFlags |= LF_INSTALLEDTOCACHE;
	}

	// allocate the full payload
	int nPayloadSize = XboxLaunch()->MaxPayloadSize();
	byte *pPayload = (byte *)stackalloc( nPayloadSize );
	V_memset( pPayload, 0, sizeof( nPayloadSize ) );

	// payload is at least the command line
	// any user data needed must be placed AFTER the command line
	const char *pCmdLine = CommandLine()->GetCmdLine();
	int nCmdLineLength = (int)strlen( pCmdLine ) + 1;
	V_memcpy( pPayload, pCmdLine, min( nPayloadSize, nCmdLineLength ) );

	// add any other data here to payload, after the command line
	// ...

	// Collect settings to preserve across restarts
	int numGameUsers = XBX_GetNumGameUsers();
	char slot2ctrlr[4];
	char slot2guest[4];
	int ctrlr2storage[4];

	for ( int k = 0; k < 4; ++ k )
	{
		slot2ctrlr[k] = (char) XBX_GetUserId( k );
		slot2guest[k] = (char) XBX_GetUserIsGuest( k );
		ctrlr2storage[k] = XBX_GetStorageDeviceId( k );
	}

	// storage device may have changed since previous launch
	XboxLaunch()->SetStorageID( ctrlr2storage );

	// Close the storage devices
	g_pXboxSystem->CloseAllContainers();

	DWORD nUserID = XBX_GetPrimaryUserId();
	XboxLaunch()->SetUserID( nUserID );
	XboxLaunch()->SetSlotUsers( numGameUsers, slot2ctrlr, slot2guest );

	if ( bWarmRestart )
	{
		// a restart is an attempt at a hidden reboot-in-place
		launchFlags |= LF_WARMRESTART;
	}
	else
	{
		// a restart does not want these to change
		// the id needs to be the same across a reboot
		// a non-restart does want these to increase
		nAttractID++;
	}

	XboxLaunch()->SetAttractID( nAttractID );

	// set our own data and relaunch self
	bool bLaunch = XboxLaunch()->SetLaunchData( pPayload, nPayloadSize, launchFlags );
#if defined( _DEMO )
	bLaunch = true;
#endif
	if ( bLaunch )
	{
		// Can't send anything to VXConsole; about to abandon connection
		// VXConsole tries to respond but can't and throws the timeout crash
//		COM_TimestampedLog( "Launching: \"%s\" Flags: 0x%8.8x", pCmdLine, XboxLaunch()->GetLaunchFlags() );
		g_pMaterialSystem->PersistDisplay();
		XBX_DisconnectConsoleMonitor();
		XboxLaunch()->Launch( "default.xex" );
	}
}

CON_COMMAND( quit_x360, "" )
{
	Quit_x360_f( 
		args.FindArg( "restart" ) != NULL, 
		args.FindArg( "invite" ) != NULL );
}
#endif

// store arbitrary launch arguments in KeyValues to avoid having to add code for every new
//   launch parameter (like edit mode, commentary mode, background, etc. do)
void SetLaunchOptions( const CCommand &args )
{
	MEM_ALLOC_CREDIT();
	if ( g_pLaunchOptions )
	{
		g_pLaunchOptions->deleteThis();
	}
	g_pLaunchOptions = new KeyValues( "LaunchOptions" );
	for ( int i = 0 ; i < args.ArgC() ; i++ )
	{
		g_pLaunchOptions->SetString( va("Arg%d", i), args[i] );
	}
}

/*
==================
Host_Quit_f
==================
*/
void Host_Quit_f (void)
{
#ifndef _X360
#if !defined(DEDICATED)
	if ( !EngineTool_CheckQuitHandlers() )
	{
		return;
	}
#endif

	HostState_Shutdown();
#else
	Quit_x360_f( false, false );
#endif
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CON_COMMAND( _restart, "Shutdown and restart the engine." )
{
	/*
	// FIXME:  How to handle restarts?
#ifndef DEDICATED
	if ( !EngineTool_CheckQuitHandlers() )
	{
		return;
	}
#endif
	*/

	HostState_Restart();
}

#ifndef DEDICATED
//-----------------------------------------------------------------------------
// A console command to spew out driver information
//-----------------------------------------------------------------------------
void Host_LightCrosshair (void);

static ConCommand light_crosshair( "light_crosshair", Host_LightCrosshair, "Show texture color at crosshair", FCVAR_CHEAT );

void Host_LightCrosshair (void)
{
	Vector endPoint;
	Vector lightmapColor;

	// max_range * sqrt(3)
	VectorMA( MainViewOrigin(), COORD_EXTENT * 1.74f, MainViewForward(), endPoint );
	
	R_LightVec( MainViewOrigin(), endPoint, true, lightmapColor );
	int r = LinearToTexture( lightmapColor.x );
	int g = LinearToTexture( lightmapColor.y );
	int b = LinearToTexture( lightmapColor.z );

	ConMsg( "Luxel Value: %d %d %d\n", r, g, b );
}
#endif

/*
==================
Host_Status_PrintClient

Print client info to console 
==================
*/
void Host_Status_PrintClient( IClient *client, bool bShowAddress, void (*print) (const char *fmt, ...) )
{
	INetChannelInfo *nci = client->GetNetChannel();

	const char *state = "challenging";

	if ( client->IsActive() )
		state = "active";
	else if ( client->IsSpawned() )
		state = "spawning";
	else if ( client->IsConnected() )
		state = "connecting";
	
	if ( nci != NULL )
	{
		print( "# %2i %i \"%s\" %s %s %i %i %s %d", 
			client->GetUserID(), client->GetPlayerSlot() + 1, client->GetClientName(), client->GetNetworkIDString(), COM_FormatSeconds( nci->GetTimeConnected() ),
			(int)(1000.0f*nci->GetAvgLatency( FLOW_OUTGOING )), (int)(100.0f*nci->GetAvgLoss(FLOW_INCOMING)), state, (int)nci->GetDataRate() );

		if ( bShowAddress ) 
		{
			print( " %s", nci->GetAddress() );
		}
	}
	else
	{
		print( "#%2i \"%s\" %s %s", 
			client->GetUserID(), client->GetClientName(), client->GetNetworkIDString(), state );
	}
	
	print( "\n" );

}

void Host_Client_Printf(const char *fmt, ...)
{
	va_list		argptr;
	char		string[1024];

	va_start (argptr,fmt);
	Q_vsnprintf (string, sizeof( string ), fmt,argptr);
	va_end (argptr);

	host_client->ClientPrintf( "%s", string );
}

//-----------------------------------------------------------------------------
// Host_Status_f
//-----------------------------------------------------------------------------
CON_COMMAND( status, "Display map and connection status." )
{
	IClient	*client;
	int j;
	void (*print) (const char *fmt, ...);

	if ( cmd_source == src_command )
	{
		if ( !sv.IsActive() )
		{
			Cmd_ForwardToServer( args );
			return;
		}
		print = ConMsg;
	}
	else
	{
		print = Host_Client_Printf;
	}

	// ============================================================
	// Server status information.
	print( "hostname: %s\n", host_name.GetString() );

	const char *pchSecureReasonString = "";
	const char *pchUniverse = "";
	bool bGSSecure = Steam3Server().BSecure();
	if ( !bGSSecure && Steam3Server().BWantsSecure() )
	{
		if ( Steam3Server().BLoggedOn() )
		{
			pchSecureReasonString = "(secure mode enabled, connected to Steam3)";
		}
		else
		{
			pchSecureReasonString = "(secure mode enabled, disconnected from Steam3)";
		}
	}

	switch ( GetSteamUniverse() )
	{
		case k_EUniversePublic:
			pchUniverse = "";
			break;
		case k_EUniverseBeta:
			pchUniverse = "(beta)";
			break;
		case k_EUniverseInternal:
			pchUniverse = "(internal)";
			break;
		case k_EUniverseDev:
			pchUniverse = "(dev)";
			break;
		/* Deprecated by Steamworks v1.20 -- JDW
		case k_EUniverseRC:
			pchUniverse = "(rc)";
			break;
		*/
		default:
			pchUniverse = "(unknown)";
			break;
	}
	

	print( "version : %s %d %s %s %s\n", GetHostVersionString(), build_number(), bGSSecure ? "secure" : "insecure", pchSecureReasonString, pchUniverse );
	
	if ( NET_IsMultiplayer() )
	{
		const char *osType =
#if defined( WIN32 )
			"Windows";
#elif defined( _LINUX )
		"Linux";
#elif defined( OSX )
		"OSX";
#else
		"Unknown";
#endif

		char const *serverType = sv.IsHLTV() ? "HLTV" : ( sv.IsDedicated() ? "Dedicated" : "Listen" );

		netadr_t publicAdr;
		bool bPublicAvail = NET_GetPublicAdr( publicAdr );

		int port = sv.GetUDPPort();
		
		if ( bPublicAvail )
		{
			print( "udp/ip  : %s:%i [ public %s ]\n", net_local_adr.ToString(true), port, publicAdr.CompareAdr( net_local_adr, true ) ? "same" : publicAdr.ToString() );
		}
		else
		{
			print( "udp/ip  : %s:%i [ public n/a ]\n", net_local_adr.ToString(true), port );
		}

		print( "os      : %s %s\n", osType, serverType );
	}

#ifndef DEDICATED												// no client on dedicated server
	if ( !sv.IsDedicated() && GetBaseLocalClient().IsConnected() )
	{
		print( "map     : %s at ( %d, %d, %d )\n", sv.GetMapName(), (int)MainViewOrigin()[0], (int)MainViewOrigin()[1], (int)MainViewOrigin()[2]);
	}
	else
#endif
	{
		print( "map     : %s\n", sv.GetMapName() );
	}

	if ( hltv && hltv->IsActive() )
	{
		print( "sourcetv:  port %i, delay %.1fs\n", hltv->GetUDPPort(), hltv->GetDirector()->GetDelay() );
	}

	int nHumans;
	int nMaxHumans;
	int nBots;

	sv.GetMasterServerPlayerCounts( nHumans, nMaxHumans, nBots );

	print( "players : %i humans, %i bots (%i max) (%s) (%s)\n\n", nHumans, nBots, nMaxHumans, sv.IsHibernating() ? "hibernating" : "not hibernating", sv.IsReserved() ? va( "reserved %llx", sv.GetReservationCookie() ) : "unreserved" );
	// ============================================================
#if SUPPORT_NET_CONSOLE
	if ( g_pNetConsoleMgr && ( g_pNetConsoleMgr->m_bActive ) )
	{
		print( "netcon  :  %s:%i\n", net_local_adr.ToString( true), g_pNetConsoleMgr->m_Address.port );
	}
#endif

	// Early exit for this server.
	if ( args.ArgC() == 2 )
	{
		if ( !Q_stricmp( args[1], "short" ) )
		{
			for ( j=0 ; j < sv.GetClientCount() ; j++ )
			{
				client = sv.GetClient( j );

				if ( !client->IsActive() )
					continue;

				print( "#%i - %s\n" , j + 1, client->GetClientName() );
			}
			return;
		}
	}

	// the header for the status rows
	print( "# userid name uniqueid connected ping loss state rate" );
	if (cmd_source == src_command)
	{
		print( " adr" ); 
	}
	print( "\n" );

	for ( j=0 ; j < sv.GetClientCount() ; j++ )
	{
		client = sv.GetClient( j );

		if ( !client->IsConnected() )
			continue; // not connected yet, maybe challenging
		
		Host_Status_PrintClient( client, (cmd_source == src_command), print );
	}
	print( "#end\n" );

}

#if defined( _X360 )
CON_COMMAND( vx_mapinfo, "" )
{
	Vector org;
	QAngle ang;
	const char *pName;

	if ( GetBaseLocalClient().IsActive() )
	{
		pName = GetBaseLocalClient().m_szLevelNameShort;
		org = MainViewOrigin();
		VectorAngles( MainViewForward(), ang );
		IClientEntity *localPlayer = entitylist->GetClientEntity( GetBaseLocalClient().m_nPlayerSlot + 1 );
		if ( localPlayer )
		{
			org = localPlayer->GetAbsOrigin();
		}
	}
	else
	{
		pName = "";
		org.Init();
		ang.Init();
	}

	// send to vxconsole
	xMapInfo_t mapInfo;
	mapInfo.position[0] = org[0];
	mapInfo.position[1] = org[1];
	mapInfo.position[2] = org[2];
	mapInfo.angle[0]    = ang[0];
	mapInfo.angle[1]    = ang[1];
	mapInfo.angle[2]    = ang[2];
	mapInfo.build       = build_number();
	mapInfo.skill       = skill.GetInt();

	// generate the qualified path where .sav files are expected to be written
	char savePath[MAX_PATH];
	V_snprintf( savePath, sizeof( savePath ), "%s", saverestore->GetSaveDir() );
	V_StripTrailingSlash( savePath );
	g_pFileSystem->RelativePathToFullPath( savePath, "MOD", mapInfo.savePath, sizeof( mapInfo.savePath ) );
	V_FixSlashes( mapInfo.savePath );

	if ( pName[0] )
	{
		// generate the qualified path from where the map was loaded
		char mapPath[MAX_PATH];
		V_snprintf( mapPath, sizeof( mapPath ), "maps/%s.360.bsp", pName );
		g_pFileSystem->GetLocalPath( mapPath, mapInfo.mapPath, sizeof( mapInfo.mapPath ) );
		V_FixSlashes( mapInfo.mapPath );
	}
	else
	{
		mapInfo.mapPath[0] = '\0';
	}

	mapInfo.details[0] = '\0';

	ConVarRef host_thread_mode( "host_thread_mode" );
	ConVarRef mat_queue_mode( "mat_queue_mode" );
	ConVarRef snd_surround_speakers( "snd_surround_speakers" );
	ConVarRef net_fakelag( "net_fakelag" );
	ConVarRef net_fakeloss( "net_fakeloss" );

	// host name
	char hostName[64];
	DWORD length = sizeof( hostName );
#if !defined( _CERT )
	HRESULT hr = DmGetXboxName( hostName, &length );
	if ( hr != XBDM_NOERR )
	{
		V_strncpy( hostName, "???", sizeof( hostName ) );
	}
#else
	V_strncpy( hostName, "???", sizeof( hostName ) );
#endif
	V_strncat(
		mapInfo.details,
		CFmtStr( "Xbox: %s\n", hostName ),
		sizeof( mapInfo.details ) );

	V_strncat(
		mapInfo.details,
		CFmtStr( "Low Violence: %s\n", ( g_bLowViolence ? "On" : "Off" ) ),
		sizeof( mapInfo.details ) );

	V_strncat(
		mapInfo.details,
		CFmtStr( "Build: %d\n", build_number() ),
		sizeof( mapInfo.details ) );

	XVIDEO_MODE videoMode;
	XGetVideoMode( &videoMode );
	V_strncat(
		mapInfo.details,
		CFmtStr( "Display: %dx%d (%s)\n", videoMode.dwDisplayWidth, videoMode.dwDisplayHeight, videoMode.fIsWideScreen ? "widescreen" : "normal" ),
		sizeof( mapInfo.details ) );

	int backbufferWidth, backbufferHeight;
	materials->GetBackBufferDimensions( backbufferWidth, backbufferHeight );
	V_strncat(
		mapInfo.details,
		CFmtStr( "BackBuffer: %dx%d\n", backbufferWidth, backbufferHeight ),
		sizeof( mapInfo.details ) );

	// audio info
	const char *pAudioInfo = "Unknown";
	switch ( snd_surround_speakers.GetInt() )
	{
	case 2:
		pAudioInfo = "Stereo";
		break;
	case 5:
		pAudioInfo = "5.1 Digital Surround";
		break;
	}
	V_strncat(
		mapInfo.details,
		CFmtStr( "Audio: %s\n", pAudioInfo ),
		sizeof( mapInfo.details ) );

	// ui language
	V_strncat(
		mapInfo.details,
		CFmtStr( "UI: %s\n", cl_language.GetString() ),
		sizeof( mapInfo.details ) );

	// cvars
	V_strncat(
		mapInfo.details,
		CFmtStr( "host_thread_mode: %d\n", host_thread_mode.GetInt() ),
		sizeof( mapInfo.details ) );
	V_strncat(
		mapInfo.details,
		CFmtStr( "mat_queue_mode: %d\n", mat_queue_mode.GetInt() ),
		sizeof( mapInfo.details ) );

	V_strncat(
		mapInfo.details,
		CFmtStr( "net_fakelag: %.2f\n", net_fakelag.GetFloat() ),
		sizeof( mapInfo.details ) );
	V_strncat(
		mapInfo.details,
		CFmtStr( "net_fakeloss: %.2f\n", net_fakeloss.GetFloat() ),
		sizeof( mapInfo.details ) );

	// install status
	V_strncat(
		mapInfo.details,
		CFmtStr( "DVD Hosted: %s\n", g_pFullFileSystem->IsDVDHosted() ? "Enabled" : "Disabled" ),
		sizeof( mapInfo.details ) );
	
	if ( g_pFullFileSystem->IsInstalledToXboxHDDCache() )
	{
		V_strncat(
			mapInfo.details,
			"Existing Image Found.\n",
			sizeof( mapInfo.details ) );
	}
	if ( !g_pXboxInstaller->IsInstallEnabled() )
	{
		V_strncat(
			mapInfo.details,
			"Install Disabled.\n",
			sizeof( mapInfo.details ) );
	}
	if ( g_pXboxInstaller->IsFullyInstalled() )
	{
		V_strncat(
			mapInfo.details,
			"Fully Installed.\n",
			sizeof( mapInfo.details ) );
	}

	XBX_rMapInfo( &mapInfo );
}
#endif


//-----------------------------------------------------------------------------
// Host_Ping_f
//-----------------------------------------------------------------------------
CON_COMMAND( ping, "Display ping to server." )
{
	if ( cmd_source == src_command )
	{
		Cmd_ForwardToServer( args );
		return;
	}

	host_client->ClientPrintf( "Client ping times:\n" );

	for ( int i=0; i< sv.GetClientCount(); i++ )
	{
		IClient	*client = sv.GetClient(i);

		if ( !client->IsConnected() || client->IsFakeClient() )
			continue;

		host_client->ClientPrintf ("%4.0f ms : %s\n", 
			1000.0f * client->GetNetChannel()->GetAvgLatency( FLOW_OUTGOING ), client->GetClientName() );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : editmode - 
//-----------------------------------------------------------------------------
extern void GetPlatformMapPath( const char *pMapPath, char *pPlatformMapPath, int maxLength );

bool CL_HL2Demo_MapCheck( const char *name )
{
	if ( IsPC() && CL_IsHL2Demo() && !sv.IsDedicated() )
	{
		if (    !Q_stricmp( name, "d1_trainstation_01" ) || 
				!Q_stricmp( name, "d1_trainstation_02" ) || 
				!Q_stricmp( name, "d1_town_01" ) || 
				!Q_stricmp( name, "d1_town_01a" ) || 
				!Q_stricmp( name, "d1_town_02" ) || 
				!Q_stricmp( name, "d1_town_03" ) ||
				!Q_stricmp( name, "background01" ) ||
				!Q_stricmp( name, "background03" ) 
			)
		{
			return true;
		}
		return false;
	}

	return true;
}

bool CL_PortalDemo_MapCheck( const char *name )
{
	if ( IsPC() && CL_IsPortalDemo() && !sv.IsDedicated() )
	{
		if (    !Q_stricmp( name, "testchmb_a_00" ) || 
				!Q_stricmp( name, "testchmb_a_01" ) || 
				!Q_stricmp( name, "testchmb_a_02" ) || 
				!Q_stricmp( name, "testchmb_a_03" ) || 
				!Q_stricmp( name, "testchmb_a_04" ) || 
				!Q_stricmp( name, "testchmb_a_05" ) ||
				!Q_stricmp( name, "testchmb_a_06" ) ||
				!Q_stricmp( name, "background1" ) 
			)
		{
			return true;
		}
		return false;
	}

	return true;
}

enum EMapFlags
{
	EMAP_EDIT_MODE = (1<<0),
	EMAP_BACKGROUND = (1<<1),
	EMAP_COMMENTARY = (1<<2),
	EMAP_SPLITSCREEN = (1<<3)

};

int _Host_Map_f_CompletionFunc( char const *cmdname, char const *partial, char commands[ COMMAND_COMPLETION_MAXITEMS ][ COMMAND_COMPLETION_ITEM_LENGTH ] );

// Note, leaves name alone if no match possible
static bool Host_Map_Helper_FuzzyName( const CCommand &args, char *name, size_t bufsize )
{
	char commands[ COMMAND_COMPLETION_MAXITEMS ][ COMMAND_COMPLETION_ITEM_LENGTH ];
	CUtlString argv0;
	argv0 = args.Arg( 0 );
	argv0 += " ";

	if ( _Host_Map_f_CompletionFunc( argv0, args.ArgS(), commands ) > 0 )
	{
		Q_strncpy( name, &commands[ 0 ][ argv0.Length() ], bufsize );
		return true;
	}
	return false;
}

void Host_Map_Helper( const CCommand &args, EMapFlags flags )
{
#if defined( LEFT4DEAD )
	flags = (EMapFlags)( flags &~ EMAP_BACKGROUND );	// L4D has no bkgnd maps

	if ( IsPC() )
	{
		flags = (EMapFlags)( flags &~ EMAP_SPLITSCREEN );		// Disabling PC splitscreen
	}
#endif

#if defined( _DEMO ) && !defined( _X360 )
	flags = ( EMapFlags ) 0;
#endif

	char	name[MAX_QPATH];

	if ( cmd_source != src_command )
		return;
	
	if (args.ArgC() < 2)
	{
		Warning("No map specified\n");
		return;
	}

	bool bBackground = ( flags & EMAP_BACKGROUND ) != 0;
	bool bSplitScreenConnect = ( flags & EMAP_SPLITSCREEN ) != 0;

	char ppath[ MAX_QPATH ];

	// If there is a .bsp on the end, strip it off!
	Q_StripExtension( args[ 1 ], ppath, sizeof( ppath ) );

	// Call with quiet flag for initial search
	if ( !modelloader->Map_IsValid( ppath, true ) )
	{
		Host_Map_Helper_FuzzyName( args, ppath, sizeof( ppath ) );
		if ( !modelloader->Map_IsValid( ppath ) )
		{
			Warning( "map load failed: %s not found or invalid\n", ppath );
			return;
		}
	}

	GetPlatformMapPath( ppath, name, sizeof( name ) );

	COM_TimestampedLog( "*** Map Load: %s", name );
	
	// If I was in edit mode reload config file
	// to overwrite WC edit key bindings
#if !defined(DEDICATED)
	bool bEditmode = ( flags & EMAP_EDIT_MODE ) != 0;
	if ( !bEditmode )
	{
		if ( g_bInEditMode )
		{
			// Re-read config from disk
			Host_ReadConfiguration( -1, false );
			g_bInEditMode = false;
		}
	}
	else
	{
		g_bInEditMode = true;
	}
#endif

	SetLaunchOptions( args );
	if ( !CL_HL2Demo_MapCheck( name ) )
	{
		Warning( "map load failed: %s not found or invalid\n", name );
		return;	
	}

	if ( !CL_PortalDemo_MapCheck( name ) )
	{
		Warning( "map load failed: %s not found or invalid\n", name );
		return;	
	}

#ifndef DEDICATED
	// Stop demo loop
	GetBaseLocalClient().demonum = -1;
#endif

	Host_Disconnect( false );	// stop old game

#if !defined(DEDICATED)
	// Set after we leave the old map
	g_bInCommentaryMode = ( flags & EMAP_COMMENTARY ) != 0;
#endif 

	HostState_NewGame( name, false, bBackground, bSplitScreenConnect );

	if (args.ArgC() == 10)
	{
		if (Q_stricmp(args[2], "setpos") == 0
			&& Q_stricmp(args[6], "setang") == 0) 
		{
			Vector newpos;
			newpos.x = atof( args[3] );
			newpos.y = atof( args[4] );
			newpos.z = atof( args[5] );

			QAngle newangle;
			newangle.x = atof( args[7] );
			newangle.y = atof( args[8] );
			newangle.z = atof( args[9] );
			
			HostState_SetSpawnPoint(newpos, newangle);
		}
	}
}


// Handle a map command from the console.  Active clients are kicked off.
void Host_Map_f( const CCommand &args )
{
	Host_Map_Helper( args, (EMapFlags)0 );
}

// Handle smap command to connect multiple splitscreen users at once
void Host_SplitScreen_Map_f( const CCommand &args )
{
	Host_Map_Helper( args, EMAP_SPLITSCREEN );
}

//-----------------------------------------------------------------------------
// handle a map_edit <servername> command from the console. 
// Active clients are kicked off.
// UNDONE: protect this from use if not in dev. mode
//-----------------------------------------------------------------------------
#ifndef DEDICATED
CON_COMMAND( map_edit, "" )
{
	Host_Map_Helper( args, EMAP_EDIT_MODE );
}
#endif


//-----------------------------------------------------------------------------
// Purpose: Runs a map as the background
//-----------------------------------------------------------------------------
void Host_Map_Background_f( const CCommand &args )
{
	Host_Map_Helper( args, EMAP_BACKGROUND );
}


//-----------------------------------------------------------------------------
// Purpose: Runs a map in commentary mode
//-----------------------------------------------------------------------------
void Host_Map_Commentary_f( const CCommand &args )
{
	Host_Map_Helper( args, EMAP_COMMENTARY );
}


//-----------------------------------------------------------------------------
// Restarts the current server for a dead player
//-----------------------------------------------------------------------------
CON_COMMAND( restart, "Restart the game on the same level (add setpos to jump to current view position on restart)." )
{
	if ( 
#if !defined(DEDICATED)
		demoplayer->IsPlayingBack() || 
#endif
		!sv.IsActive() )
		return;

	if ( sv.IsMultiplayer() )
		return;

	if ( cmd_source != src_command )
		return;

	bool bRememberLocation = ( args.ArgC() == 2 && !Q_stricmp( args[1], "setpos" ) );

	bool bSplitScreenConnect = GET_NUM_SPLIT_SCREEN_PLAYERS() == 2 ;

	Host_Disconnect(false);	// stop old game

	if ( !CL_HL2Demo_MapCheck( sv.GetMapName() ) )
	{
		Warning( "map load failed: %s not found or invalid\n", sv.GetMapName() );
		return;	
	}

	if ( !CL_PortalDemo_MapCheck( sv.GetMapName() ) )
	{
		Warning( "map load failed: %s not found or invalid\n", sv.GetMapName() );
		return;	
	}

	HostState_NewGame( sv.GetMapName(), bRememberLocation, false, bSplitScreenConnect );
}


//-----------------------------------------------------------------------------
// Restarts the current server for a dead player
//-----------------------------------------------------------------------------
CON_COMMAND( reload, "Reload the most recent saved game (add setpos to jump to current view position on reload).")
{
#ifndef DEDICATED
	const char *pSaveName;
	char name[MAX_OSPATH];
#endif

	if ( 
#if !defined(DEDICATED)
		demoplayer->IsPlayingBack() || 
#endif
		!sv.IsActive() )
		return;

	if ( sv.IsMultiplayer() )
		return;

	if ( !serverGameDLL->SupportsSaveRestore() )
		return;

	if (cmd_source != src_command)
		return;

	bool remember_location = false;
	if ( args.ArgC() == 2 && 
		!Q_stricmp( args[1], "setpos" ) )
	{
		remember_location = true;
	}

	// See if there is a most recently saved game
	// Restart that game if there is
	// Otherwise, restart the starting game map
#ifndef DEDICATED
	pSaveName = saverestore->FindRecentSave( name, sizeof( name ) );

	// Put up loading plaque
  	SCR_BeginLoadingPlaque();

	Host_Disconnect( false );	// stop old game

	if ( pSaveName && saverestore->SaveFileExists( pSaveName ) )
	{
		HostState_LoadGame( pSaveName, remember_location, false );
	}
	else
#endif
	{
		if ( !CL_HL2Demo_MapCheck( host_map.GetString() ) )
		{
			Warning( "map load failed: %s not found or invalid\n", host_map.GetString() );
			return;	
		}

		if ( !CL_PortalDemo_MapCheck( host_map.GetString() ) )
		{
			Warning( "map load failed: %s not found or invalid\n", host_map.GetString() );
			return;	
		} 

		HostState_NewGame( host_map.GetString(), remember_location, false, false );
	}
}


//-----------------------------------------------------------------------------
// Purpose: Goes to a new map, taking all clients along
// Output : void Host_Changelevel_f
//-----------------------------------------------------------------------------
void Host_Changelevel_f( const CCommand &args )
{
	if ( args.ArgC() < 2 )
	{
		ConMsg( "changelevel <levelname> : continue game on a new level\n" );
		return;
	}

	if ( !sv.IsActive() )
	{
		ConMsg( "Can't changelevel, not running server\n" );
		return;
	}

	if ( !g_pVEngineServer->IsMapValid( args[1] ) )
	{
		Warning( "changelevel failed: %s not found\n", args[1] );
		return;
	}

	if ( !CL_HL2Demo_MapCheck(args[1]) )
	{
		Warning( "changelevel failed: %s not found\n", args[1] );
		return;	
	}

	if ( !CL_PortalDemo_MapCheck(args[1]) )
	{
		Warning( "changelevel failed: %s not found\n", args[1] );
		return;	
	}

	SetLaunchOptions( args );

	HostState_ChangeLevelMP( args[1], args[2] );
}

//-----------------------------------------------------------------------------
// Purpose: Changing levels within a unit, uses save/restore
//-----------------------------------------------------------------------------
void Host_Changelevel2_f( const CCommand &args )
{
	if ( args.ArgC() < 2 )
	{
		ConMsg ("changelevel2 <levelname> : continue game on a new level in the unit\n");
		return;
	}

	if ( !sv.IsActive() )
	{
		ConMsg( "Can't changelevel2, not in a map\n" );
		return;
	}

	if ( !g_pVEngineServer->IsMapValid( args[1] ) )
	{
		if ( !CL_IsHL2Demo() || (CL_IsHL2Demo() && !(!Q_stricmp( args[1], "d1_trainstation_03" ) || !Q_stricmp( args[1], "d1_town_02a" ))) )	
		{
			Warning( "changelevel2 failed: %s not found\n", args[1] );
			return;
		}
	}

#if !defined(DEDICATED)
	// needs to be before CL_HL2Demo_MapCheck() check as d1_trainstation_03 isn't a valid map
	if ( IsPC() && CL_IsHL2Demo() && !sv.IsDedicated() && !Q_stricmp( args[1], "d1_trainstation_03" ) ) 
	{
		void CL_DemoTransitionFromTrainstation();
		CL_DemoTransitionFromTrainstation();
		return; 
	}

	// needs to be before CL_HL2Demo_MapCheck() check as d1_trainstation_03 isn't a valid map
	if ( IsPC() && CL_IsHL2Demo() && !sv.IsDedicated() && !Q_stricmp( args[1], "d1_town_02a" ) && !Q_stricmp( args[2], "d1_town_02_02a" )) 
	{
		void CL_DemoTransitionFromRavenholm();
		CL_DemoTransitionFromRavenholm();
		return; 
	}

	if ( IsPC() && CL_IsPortalDemo() && !sv.IsDedicated() && !Q_stricmp( args[1], "testchmb_a_07" ) ) 
	{
		void CL_DemoTransitionFromTestChmb();
		CL_DemoTransitionFromTestChmb();
		return; 
	}

#endif

	// allow a level transition to d1_trainstation_03 so the Host_Changelevel() can act on it
	if ( !CL_HL2Demo_MapCheck( args[1] ) ) 
	{
		Warning( "changelevel failed: %s not found\n", args[1] );
		return;	
	}

	SetLaunchOptions( args );

	HostState_ChangeLevelSP( args[1], args[2] );
}

// PRESSDEMO, remove after E3
ConVar host_xbox_e3_restart( "host_xbox_e3_restart", "15", FCVAR_RELEASE, "E3 Demo Restart interval (in minutes)." );
//-----------------------------------------------------------------------------
// Purpose: Shut down client connection and any server
//-----------------------------------------------------------------------------
void Host_Disconnect( bool bShowMainMenu )
{
#ifdef _X360
	DevMsg( "======================= HOST_DISCONNECT =======================\n" );
#endif

	// shutdown the async server if this machine is running one
	if ( ThreadInMainThread() )
	{
		Host_FinishAsyncServer();
	}
	else
	{
		// this shouldn't be happening now
		DebuggerBreakIfDebugging();
		Host_AbortServer();
		return;
	}

#if defined( _X360 ) && !defined( _CERT )
	bool bPressDemo = ( CommandLine()->FindParm( "-pressdemo" ) != 0 );
	if ( bPressDemo && bShowMainMenu )
	{
		// Reset the user config
		FOR_EACH_VALID_SPLITSCREEN_PLAYER( hh )
		{
			Host_ResetConfiguration( hh );
		}
	}

	// force the press demo machine to do a veiled reboot
	if ( bShowMainMenu && 
		( Plat_FloatTime() > host_xbox_e3_restart.GetFloat() * 60 ) && 
		bPressDemo )
	{
		// if this succeeds, it won't return, the process ends here
		Quit_x360_f( true, false );
	}
#endif

	if ( IsX360() )
	{
		g_pQueuedLoader->EndMapLoading( false );
	}

	// We must return to a synchronous model before client disconnect().
	// Logic exists there that assumes D3D HW memory compaction/frees etc is viable
	// thus, no queued material operations can be pending
	Host_AllowQueuedMaterialSystem( false );

#ifndef DEDICATED
	g_bInCommentaryMode = false;

	if ( !sv.IsDedicated() )
	{
		FOR_EACH_VALID_SPLITSCREEN_PLAYER( hh )
		{
			ACTIVE_SPLITSCREEN_PLAYER_GUARD( hh );
			GetLocalClient().Disconnect( bShowMainMenu );
		}
	}
		
#endif

	DownloadListGenerator().Disconnect( bShowMainMenu );

	HostState_GameShutdown();
}
  
//-----------------------------------------------------------------------------
// Kill the client and any local server.
//-----------------------------------------------------------------------------
CON_COMMAND( disconnect, "Disconnect game from server." )
{
#ifndef DEDICATED
	GetBaseLocalClient().demonum = -1;
#endif

	Host_Disconnect(true);
}

static int VerToInt( const char *pszVersion )
{
	char szOut[ 32 ];
	const char *pIn = pszVersion;
	char *pOut = szOut;

	if ( !pszVersion || strlen( pszVersion ) > sizeof( szOut ) ) // double check we won't overflow the buffer
	{
		return 0;
	}

	while ( *pIn )
	{
		if ( *pIn != '.' )
		{
			*pOut++ = *pIn;
		}
		pIn++;
	}
	*pOut = '\0';

	return atoi( szOut );
}

//-----------------------------------------------------------------------------
#define VERSION_KEY "PatchVersion="
#define NETWORK_VERSION_KEY "NetworkVersion="
#define PRODUCT_KEY "ProductName="
#define APPID_KEY "AppID="
#define PRODUCT_STRING "valve"
#define VERSION_STRING "1.0.1.0"
#define FS_MAGIC_NUM_KEY "FSKey="

//-----------------------------------------------------------------------------
static bool ParseSteamInfFile( const char *szFileName, AppId_t &unSteamAppID )
{
	char *buffer;
	int bufsize = 0;
	FileHandle_t fp = NULL;

	int numKeys = 4;
	int gotKeys = 0;

	// Mod's steam.inf is first option, the the steam.inf in the game GCF. 
	fp = g_pFileSystem->Open( szFileName, "r" );
	if ( fp )
	{
		bufsize = g_pFileSystem->Size( fp );
		buffer = ( char * )stackalloc( bufsize + 1 );
		Assert( buffer );

		int iBytesRead = g_pFileSystem->Read( buffer, bufsize, fp );
		g_pFileSystem->Close( fp );

		buffer[iBytesRead] = '\0';

		// Read 
		const char *pbuf = buffer;

		while ( 1 )
		{
			pbuf = COM_Parse( pbuf );
			if ( !pbuf )
				break;

			if ( Q_strlen( com_token )  <= 0 )
				break;

			if ( gotKeys >= numKeys )
			{
				break;
			}

			if ( !Q_strnicmp( com_token, VERSION_KEY, Q_strlen( VERSION_KEY ) ) )
			{
				Q_strncpy( spszVersionString, com_token+Q_strlen( VERSION_KEY ), sizeof( spszVersionString ) - 1 );
				spszVersionString[ sizeof( spszVersionString ) - 1 ] = '\0';
				sHostVersion = VerToInt( spszVersionString );
				gotKeys++;
				continue;
			}

			if ( !Q_strnicmp( com_token, NETWORK_VERSION_KEY, Q_strlen( NETWORK_VERSION_KEY ) ) )
			{
				Q_strncpy( spszNetworkVersionString, com_token+Q_strlen( NETWORK_VERSION_KEY ), sizeof( spszNetworkVersionString ) - 1 );
				spszNetworkVersionString[ sizeof( spszNetworkVersionString ) - 1 ] = '\0';
				sNetworkVersion = VerToInt( spszNetworkVersionString );
				gotKeys++;
				continue;
			}

			if ( !Q_strnicmp( com_token, PRODUCT_KEY, Q_strlen( PRODUCT_KEY ) ) )
			{
				Q_strncpy( spszProductString, com_token+Q_strlen( PRODUCT_KEY ), sizeof( spszProductString ) - 1 );
				spszProductString[ sizeof( spszProductString ) - 1 ] = '\0';
				gotKeys++;
				continue;
			}

			// Steam reads the AppID out of steam_appid.txt
			if ( !Q_strnicmp( com_token, APPID_KEY, Q_strlen( APPID_KEY ) ) )
			{
				char szAppID[32];
				Q_strncpy( szAppID, com_token + Q_strlen( APPID_KEY ), sizeof( szAppID ) - 1 );
				unSteamAppID = atoi(szAppID);
				gotKeys++;
				continue;
			}
		}
	}

	return gotKeys == numKeys;
}

//-----------------------------------------------------------------------------
static bool ParsePerforceInfFile( const char *szFileName, uint64 &unFileSystemMagicNumber )
{
	char *buffer;
	int bufsize = 0;
	FileHandle_t fp = NULL;

	// Mod's steam.inf is first option, the the steam.inf in the game GCF. 
	fp = g_pFileSystem->Open( szFileName, "r" );
	if ( fp )
	{
		bufsize = g_pFileSystem->Size( fp );
		buffer = ( char * ) stackalloc( bufsize + 1 );
		Assert( buffer );

		int iBytesRead = g_pFileSystem->Read( buffer, bufsize, fp );
		g_pFileSystem->Close( fp );

		buffer[iBytesRead] = '\0';

		// Read 
		const char *pbuf = buffer;

		while ( 1 )
		{
			pbuf = COM_Parse( pbuf );
			if ( !pbuf )
				break;

			if ( Q_strlen( com_token )  <= 0 )
				break;

			// Get the magic number that allows us to run without Steam internally. This magic number should only live in the Perforce.inf
			// file which is never shipped. 
			if ( !Q_strnicmp( com_token, FS_MAGIC_NUM_KEY, Q_strlen( FS_MAGIC_NUM_KEY ) ) )
			{
				char szFSKey[64];
				Q_strncpy( szFSKey, com_token + Q_strlen( FS_MAGIC_NUM_KEY ), sizeof( szFSKey ) - 1 );
				unFileSystemMagicNumber = atoi(szFSKey);
				return true;
			}
		}
	}
	return false;
}


void Host_ParseConfiguration( bool bDedicated )
{
	if ( NET_IsDedicatedForXbox() )
	{
		uint64 unFSMagicNumber = 0;
		ParsePerforceInfFile( "perforce.inf", unFSMagicNumber );
		g_bRunningFromPerforce = ( unFSMagicNumber == 2190015756ull / 2 );

		return;
	}

#if !defined(_X360)
	Q_strcpy( spszVersionString, VERSION_STRING );
	sHostVersion = VerToInt( spszVersionString );
	Q_strcpy( spszProductString, PRODUCT_STRING );
	
	AppId_t unSteamAppID = k_uAppIdInvalid;
	uint64 unFSMagicNumber = 0;

	if ( !ParseSteamInfFile( "steam.inf", unSteamAppID ) )
	{
		Sys_Error( "Unable to load version from steam.inf" );
	}

	// if we aren't launched by Steam try reading a local perforce inf file
	// this lets us tell the internal staging/main builds to use the right app ids
	// if we arent launched by steam - we havent resolved our universe yet so we dont know
	// what it is - so check perforce.inf always for now
	ParsePerforceInfFile( "perforce.inf", unFSMagicNumber );

	// If the magic number is found in the perforce.inf then we are running from Perforce
	g_bRunningFromPerforce = ( unFSMagicNumber == 2190015756ull / 2 );

	if ( ( unSteamAppID != k_uAppIdInvalid ) && ( bDedicated || g_bRunningFromPerforce ) ) 
	{
		// steamclient.dll doesn't know about steam.inf files in mod folder,
		// it accepts a steam_appid.txt in the root directory if the game is
		// not started through Steam. So we create one there containing the
		// current AppID 
		FILE *f = fopen( "steam_appid.txt", "wb" );
		if ( f )
		{
			char rgchAppID[256];
			Q_snprintf( rgchAppID, sizeof(rgchAppID), "%u\n", unSteamAppID );
			fwrite( rgchAppID, Q_strlen(rgchAppID)+1, 1, f );
			fclose( f );
		}
	}

#ifdef _WIN32
	else
	{		
		AssertMsg( !g_pFileSystem->FileExists( "perforce.inf" ), "<mod dir>\\perforce.inf included in a steam cache, remove it!" );
	}
#endif // _WIN32
#endif 
}

CON_COMMAND( version, "Print version info string." )
{
	ConMsg( "Version %s (%s)\n", GetHostVersionString(), GetHostProductString() );
	ConMsg( "Network Version %s\n", GetNetworkVersionString() );
	ConMsg( "Exe build: %s %s (%i) (%i)\n", __TIME__, __DATE__, build_number(), GetSteamAppID() );
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CON_COMMAND( pause, "Toggle the server pause state." )
{
#ifndef DEDICATED
	if ( !sv.IsDedicated() )
	{
		if ( !GetBaseLocalClient().m_szLevelName[ 0 ] )
			return;
	}
#endif

	if ( cmd_source == src_command )
	{
		Cmd_ForwardToServer( args );
		return;
	}

	if ( !sv.IsPausable() )
		return;

	// toggle paused state
	sv.SetPaused( !sv.IsPaused() );
	
	// send text messaage who paused the game
	sv.BroadcastPrintf( "%s %s the game\n", host_client->GetClientName(), sv.IsPaused() ? "paused" : "unpaused" );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CON_COMMAND( setpause, "Set the pause state of the server." )
{
#ifndef DEDICATED
	if ( !sv.IsDedicated() )
	{
		if ( !GetBaseLocalClient().m_szLevelName[ 0 ] )
			return;
	}
#endif

	if ( cmd_source == src_command )
	{
		Cmd_ForwardToServer( args );
		return;
	}

	sv.SetPaused( true );

	// send text messaage who paused the game
	sv.BroadcastPrintf( "%s paused the game\n", host_client->GetClientName() );
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CON_COMMAND( unpause, "Unpause the game." )
{
#ifndef DEDICATED
	if ( !sv.IsDedicated() )
	{
		if ( !GetBaseLocalClient().m_szLevelName[ 0 ] )
			return;
	}
#endif

	if ( cmd_source == src_command )
	{
		Cmd_ForwardToServer( args );
		return;
	}
	
	sv.SetPaused( false );

	// send text messaage who unpaused the game
	sv.BroadcastPrintf( "%s unpaused the game\n", host_client->GetClientName() );
}

//-----------------------------------------------------------------------------
// Kicks a user off of the server using their userid or uniqueid
//-----------------------------------------------------------------------------
CON_COMMAND( kickid, "Kick a player by userid or uniqueid, with a message." )
{
	char		*who = "Console";
	const char	*pszArg1 = NULL, *pszMessage = NULL;
	IClient		*client = NULL;
	int			iSearchIndex = -1;
	char		szSearchString[128];
	int			argsStartNum = 1;
	bool		bSteamID = false;
	int			i = 0;

	if ( args.ArgC() <= 1 )
	{
		ConMsg( "Usage:  kickid < userid | uniqueid > { message }\n" );
		return;
	}

	// get the first argument
	pszArg1 = args[1];

	// if the first letter is a charcter then
	// we're searching for a uniqueid ( e.g. STEAM_ )
	if ( *pszArg1 < '0' || *pszArg1 > '9' )
	{
		// SteamID (need to reassemble it)
		if ( !Q_strnicmp( pszArg1, STEAM_PREFIX, strlen( STEAM_PREFIX ) ) && Q_strstr( args[2], ":" ) )
		{
			Q_snprintf( szSearchString, sizeof( szSearchString ), "%s:%s:%s", pszArg1, args[3], args[5] );
			argsStartNum = 5;
			bSteamID = true;
		}
		// some other ID (e.g. "UNKNOWN", "STEAM_ID_PENDING", "STEAM_ID_LAN")
		// NOTE: assumed to be one argument
		else
		{
			Q_snprintf( szSearchString, sizeof( szSearchString ), "%s", pszArg1 );
		}
	}
	// this is a userid
	else
	{
		iSearchIndex = Q_atoi( pszArg1 );
	}

	// check for a message
	if ( args.ArgC() > argsStartNum )
	{
		int j;
		int dataLen = 0;

		pszMessage = args.ArgS();
		for ( j = 1; j <= argsStartNum; j++ )
		{
			dataLen += Q_strlen( args[j] ) + 1; // +1 for the space between args
		}

		if ( bSteamID )
		{
			dataLen -= 5; // SteamIDs don't have spaces between the args[) values
		}

		if ( dataLen > Q_strlen( pszMessage ) ) // saftey check
		{
			pszMessage = NULL;
		}
		else
		{
			pszMessage += dataLen;
		}
	}

	// find this client
	for ( i = 0; i < sv.GetClientCount(); i++ )
	{
		client = sv.GetClient( i );

		if ( !client->IsConnected() )
		{
			continue;
		}

		// searching by UserID
		if ( iSearchIndex != -1 )
		{
			if ( client->GetUserID() == iSearchIndex )
			{
				// found!
				break;
			}
		}
		// searching by UniqueID
		else	
		{
			if ( Q_stricmp( client->GetNetworkIDString(), szSearchString ) == 0 ) 
			{
				// found!
				break;
			}
		}
	}

	// now kick them
	if ( i < sv.GetClientCount() )
	{
		if ( client->IsSplitScreenUser() && client->GetSplitScreenOwner() )
		{
			client = client->GetSplitScreenOwner();
		}

		if ( cmd_source != src_command )
		{
			who = host_client->m_Name;

			// can't kick yourself!
			if ( host_client == client && !sv.IsDedicated() )
			{
				return;
			}
		}

		if ( iSearchIndex != -1 || !client->IsFakeClient() )
		{
			if ( pszMessage )
			{
				client->Disconnect( "Kicked by %s : %s", who, pszMessage );
			}
			else
			{
				client->Disconnect( "Kicked by %s", who );
			}
		}
	}
	else
	{
		if ( iSearchIndex != -1 )
		{
			ConMsg( "userid \"%d\" not found\n", iSearchIndex );
		}
		else
		{
			ConMsg( "uniqueid \"%s\" not found\n", szSearchString );			
		}
	}
}

/*
==================
Host_Kick_f

Kicks a user off of the server using their name
==================
*/
CON_COMMAND( kick, "Kick a player by name." )
{
	char		*who = "Console";
	char		*pszName = NULL;
	IClient		*client = NULL;
	int			i = 0;
	char		name[64];

	if ( args.ArgC() <= 1 )
	{
		ConMsg( "Usage:  kick < name >\n" );
		return;
	}

	// copy the name to a local buffer
	memset( name, 0, sizeof(name) );
	Q_strncpy( name, args.ArgS(), sizeof(name) );
	pszName = name;

	// safety check
	if ( pszName && pszName[0] != 0 )
	{
		//HACK-HACK
		// check for the name surrounded by quotes (comes in this way from rcon)
		int len = Q_strlen( pszName ) - 1; // (minus one since we start at 0)
		if ( pszName[0] == '"' && pszName[len] == '"' )
		{
			// get rid of the quotes at the beginning and end
			pszName[len] = 0;
			pszName++;
		}

		for ( i = 0; i < sv.GetClientCount(); i++ )
		{
			client = sv.GetClient(i);

			if ( !client->IsConnected() )
				continue;

			// found!
			if ( Q_strcasecmp( client->GetClientName(), pszName ) == 0 ) 
				break;
		}

		// now kick them
		if ( i < sv.GetClientCount() )
		{
			if ( client->IsSplitScreenUser() && client->GetSplitScreenOwner() )
			{
				client = client->GetSplitScreenOwner();
			}

			if ( cmd_source != src_command )
			{
				who = host_client->m_Name;
			}

			// can't kick yourself!
			if ( host_client == client && !sv.IsDedicated() )
				return;

			client->Disconnect( "Kicked by %s", who );
		}
		else
		{
			ConMsg( "Can't kick \"%s\", name not found\n", pszName );
		}
	}
}

/*
===============================================================================

DEBUGGING TOOLS

===============================================================================
*/

void Host_PrintMemoryStatus()
{
#ifdef LINUX
	struct mallinfo memstats = mallinfo( );
	Msg( "Operating system reports sbrk size: %.2f MB, Used: %.2f MB, #mallocs = %d\n",
		memstats.arena / ( 1024.0 * 1024.0), memstats.uordblks / ( 1024.0 * 1024.0 ), memstats.hblks );
#elif defined(OSX)
	struct mstats stats = mstats();
	Msg( "Operating system reports  Used: %.2f MB, Free: %.2f Total: %.2f\n",
		stats.bytes_used / ( 1024.0 * 1024.0), stats.bytes_free / ( 1024.0 * 1024.0 ), stats.bytes_total / ( 1024 * 1024 ) );
#elif defined(WIN32)
	MEMORYSTATUS stat;
	GlobalMemoryStatus( &stat );
	Msg( "Operating system reports Available: %.2f MB, Used: %.2f MB, Free: %.2f MB\n", 
		stat.dwTotalPhys/( 1024.0f*1024.0f ) - 32.0f,
		( stat.dwTotalPhys - stat.dwAvailPhys )/( 1024.0f*1024.0f ) - 32.0f, 
		stat.dwAvailPhys/( 1024.0f*1024.0f ) );
#endif

#if !defined(NO_MALLOC_OVERRIDE)
	int nTotal = g_pMemAlloc->GetSize( 0 );
	if (nTotal == -1)
	{
		Msg( "Internal heap corrupted!\n" );
	}
	else
	{
		Msg( "Internal heap reports: %5.2f MB (%d bytes)\n", nTotal/(1024.0f*1024.0f), nTotal );
	}

	Msg( "\nHunk Memory Used %s:\n", sv.GetMapName() );
	Hunk_Print();

	Msg( "\nDatacache reports:\n" );
	g_pDataCache->OutputReport( DC_SUMMARY_REPORT, NULL );
#endif
}

//-----------------------------------------------------------------------------
// Dump memory stats
//-----------------------------------------------------------------------------
CON_COMMAND( memory, "Print memory stats." )
{
#if !defined(NO_MALLOC_OVERRIDE)
	ConMsg( "Heap Used:\n" );
	int nTotal = g_pMemAlloc->GetSize( 0 );
	if (nTotal == -1)
	{
		ConMsg( "Corrupted!\n" );
	}
	else
	{
		ConMsg( "%5.2f MB (%d bytes)\n", nTotal/(1024.0f*1024.0f), nTotal );
	}
#endif

#ifdef VPROF_ENABLED
	ConMsg("\nVideo Memory Used:\n");
	CVProfile *pProf = &g_VProfCurrentProfile;
	int prefixLen = strlen( "TexGroup_Global_" );
	float total = 0.0f;
	for ( int i=0; i < pProf->GetNumCounters(); i++ )
	{
		if ( pProf->GetCounterGroup( i ) == COUNTER_GROUP_TEXTURE_GLOBAL )
		{
			float value = pProf->GetCounterValue( i ) * (1.0f/(1024.0f*1024.0f) );
			total += value;
			const char *pName = pProf->GetCounterName( i );
			if ( !Q_strnicmp( pName, "TexGroup_Global_", prefixLen ) )
			{
				pName += prefixLen;
			}
			ConMsg( "%5.2f MB: %s\n", value, pName );
		}
	}
	ConMsg("------------------\n");
	ConMsg( "%5.2f MB: total\n", total );
#endif

	ConMsg( "\nHunk Memory Used %s:\n", sv.GetMapName() );
	Hunk_Print();
}

/*
===============================================================================

DEMO LOOP CONTROL

===============================================================================
*/


#ifndef DEDICATED

//MOTODO move all demo commands to demoplayer


//-----------------------------------------------------------------------------
// Purpose: Gets number of valid demo names
// Output : int
//-----------------------------------------------------------------------------
int Host_GetNumDemos()
{
	int c = 0;
#ifndef DEDICATED
	for ( int i = 0; i < MAX_DEMOS; ++i )
	{
		const char *demoname = GetBaseLocalClient().demos[ i ];
		if ( !demoname[ 0 ] )
			break;

		++c;
	}
#endif
	return c;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void Host_PrintDemoList()
{
	int count = Host_GetNumDemos();

#ifndef DEDICATED
	int next = GetBaseLocalClient().demonum;
	if ( next >= count || next < 0 )
	{
		next = 0;
	}

	for ( int i = 0; i < MAX_DEMOS; ++i )
	{
		const char *demoname = GetBaseLocalClient().demos[ i ];
		if ( !demoname[ 0 ] )
			break;

		bool isnextdemo = next == i ? true : false;

		DevMsg( "%3s % 2i : %20s\n", isnextdemo ? "-->" : "   ", i, GetBaseLocalClient().demos[ i ] );
	}
#endif

	if ( !count )
	{
		DevMsg( "No demos in list, use startdemos <demoname> <demoname2> to specify\n" );
	}
}


#ifndef DEDICATED
//-----------------------------------------------------------------------------
//
// Con commands related to demos, not available on dedicated servers
//
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// Purpose: Specify list of demos for the "demos" command
//-----------------------------------------------------------------------------
CON_COMMAND( startdemos, "Play demos in demo sequence." )
{
	int	c = args.ArgC() - 1;
	if (c > MAX_DEMOS)
	{
		Msg ("Max %i demos in demoloop\n", MAX_DEMOS);
		c = MAX_DEMOS;
	}
	Msg ("%i demo(s) in loop\n", c);

	for ( int i=1 ; i<c+1 ; i++ )
	{
		Q_strncpy( GetBaseLocalClient().demos[i-1], args[i], sizeof(GetBaseLocalClient().demos[0]) );
	}

	GetBaseLocalClient().demonum = 0;

	Host_PrintDemoList();

	if ( !sv.IsActive() && !demoplayer->IsPlayingBack() )
	{
		CL_NextDemo ();
	}
	else
	{
		GetBaseLocalClient().demonum = -1;
	}
}


//-----------------------------------------------------------------------------
// Purpose: Return to looping demos, optional resume demo index
//-----------------------------------------------------------------------------
CON_COMMAND( demos, "Demo demo file sequence." )
{
	CClientState &cl = GetBaseLocalClient();
	int oldn = cl.demonum;
	cl.demonum = -1;
	Host_Disconnect(false);
	cl.demonum = oldn;

	if (cl.demonum == -1)
		cl.demonum = 0;

	if ( args.ArgC() == 2 )
	{
		int numdemos = Host_GetNumDemos();
		if ( numdemos >= 1 )
		{
			cl.demonum = clamp( Q_atoi( args[1] ), 0, numdemos - 1 );
			DevMsg( "Jumping to %s\n", cl.demos[ cl.demonum ] );
		}
	}

	Host_PrintDemoList();

	CL_NextDemo ();
}

//-----------------------------------------------------------------------------
// Purpose: Stop current demo
//-----------------------------------------------------------------------------
CON_COMMAND_F( stopdemo, "Stop playing back a demo.", FCVAR_DONTRECORD )
{
	if ( !demoplayer->IsPlayingBack() )
		return;
	
	Host_Disconnect (true);
}

//-----------------------------------------------------------------------------
// Purpose: Skip to next demo
//-----------------------------------------------------------------------------
CON_COMMAND( nextdemo, "Play next demo in sequence." )
{
	if ( args.ArgC() == 2 )
	{
		int numdemos = Host_GetNumDemos();
		if ( numdemos >= 1 )
		{
			GetBaseLocalClient().demonum = clamp( Q_atoi( args[1] ), 0, numdemos - 1 );
			DevMsg( "Jumping to %s\n", GetBaseLocalClient().demos[ GetBaseLocalClient().demonum ] );
		}
	}
	Host_EndGame( false, "Moving to next demo..." );
}

//-----------------------------------------------------------------------------
// Purpose: Print out the current demo play order
//-----------------------------------------------------------------------------
CON_COMMAND( demolist, "Print demo sequence list." )
{
	Host_PrintDemoList();
}


//-----------------------------------------------------------------------------
// Purpose: Host_Soundfade_f
//-----------------------------------------------------------------------------
CON_COMMAND_F( soundfade, "Fade client volume.", FCVAR_SERVER_CAN_EXECUTE )
{
	float percent;
	float inTime, holdTime, outTime;

	if (args.ArgC() != 3 && args.ArgC() != 5)
	{
		Msg("soundfade <percent> <hold> [<out> <int>]\n");
		return;
	}

	percent = clamp( atof(args[1]), 0.0f, 100.0f );
	
	holdTime = MAX( 0.0f, atof(args[2]) );

	inTime = 0.0f;
	outTime = 0.0f;
	if (args.ArgC() == 5)
	{
		outTime = MAX( 0.0f, atof(args[3]) );
		inTime = MAX( 0.0f, atof( args[4]) );
	}

	S_SoundFade( percent, holdTime, outTime, inTime );
}

#endif // !DEDICATED

#endif


//-----------------------------------------------------------------------------
// Shutdown the server
//-----------------------------------------------------------------------------
CON_COMMAND( killserver, "Shutdown the server." )
{
	Host_Disconnect(true);
	
	if ( !sv.IsDedicated() )
	{
		// close network sockets and reopen if multiplayer game
		NET_SetMutiplayer( false );
		NET_SetMutiplayer( g_pMatchFramework->GetMatchTitle()->IsMultiplayer() );
	}
}

#if !defined(DEDICATED)
void Host_VoiceRecordStart_f(void)
{
	ConVarRef voice_vox( "voice_vox" );

	if ( voice_vox.GetBool() == true )
		return;

	int iSsSlot = GET_ACTIVE_SPLITCREEN_SLOT();
	if ( GetLocalClient( iSsSlot ).IsActive() )
	{
		const char *pUncompressedFile = NULL;
		const char *pDecompressedFile = NULL;
		const char *pInputFile = NULL;

		if (voice_recordtofile.GetInt())
		{
			pUncompressedFile = "voice_micdata.wav";
			pDecompressedFile = "voice_decompressed.wav";
		}

		if (voice_inputfromfile.GetInt())
		{
			pInputFile = "voice_input.wav";
		}
#if !defined( NO_VOICE )
		if (Voice_RecordStart(pUncompressedFile, pDecompressedFile, pInputFile))
		{
		}
#endif
	}
}

void Host_VoiceRecordStop_f( const CCommand &args )
{
	ConVarRef voice_vox( "voice_vox" );

	if ( voice_vox.GetBool() == true )
		return;

	int iSsSlot = GET_ACTIVE_SPLITCREEN_SLOT();
	if ( GetLocalClient( iSsSlot ).IsActive() )
	{
#if !defined( NO_VOICE )
		if (Voice_IsRecording())
		{
			CL_SendVoicePacket(true);
			Voice_RecordStop();
		}

		if ( args.ArgC() == 2 && V_strcasecmp( args[1], "force" ) == 0 )
		{
			// do nothing
		}
		else
		{

			voice_vox.SetValue( 0 );
		}
#endif
	}
}
#endif

// TERROR: adding a toggle for voice
void Host_VoiceToggle_f( const CCommand &args )
{
#ifndef DEDICATED
#if !defined( NO_VOICE )
	if ( GetBaseLocalClient().IsActive() )
	{
		bool bToggle = false;

		if ( args.ArgC() == 2 && V_strcasecmp( args[1], "on" ) == 0 )
		{
			bToggle = true;
		}

		if ( Voice_IsRecording() && bToggle == false )
		{
			CL_SendVoicePacket(true);
			Voice_RecordStop();
		}
		else if ( bToggle == true && Voice_IsRecording() == false )
		{
			const char *pUncompressedFile = NULL;
			const char *pDecompressedFile = NULL;
			const char *pInputFile = NULL;

			if (voice_recordtofile.GetInt())
			{
				pUncompressedFile = "voice_micdata.wav";
				pDecompressedFile = "voice_decompressed.wav";
			}

			if (voice_inputfromfile.GetInt())
			{
				pInputFile = "voice_input.wav";
			}

			Voice_RecordStart( pUncompressedFile, pDecompressedFile, pInputFile );
		}
	}
#endif
#endif
}

//-----------------------------------------------------------------------------
// Purpose: Wrapper for modelloader->Print() function call
//-----------------------------------------------------------------------------
CON_COMMAND( listmodels, "List loaded models." )
{
	modelloader->Print();
}

/*
==================
Host_IncrementCVar
==================
*/
CON_COMMAND_F( incrementvar, "Increment specified convar value.", FCVAR_DONTRECORD )
{
	if( args.ArgC() != 5 )
	{
		Warning( "Usage: incrementvar varName minValue maxValue delta\n" );
		return;
	}

	const char *varName = args[ 1 ];
	if( !varName )
	{
		ConDMsg( "Host_IncrementCVar_f without a varname\n" );
		return;
	}

	ConVar *var = ( ConVar * )g_pCVar->FindVar( varName );
	if( !var )
	{
		ConDMsg( "cvar \"%s\" not found\n", varName );
		return;
	}

	float currentValue = var->GetFloat();
	float startValue = atof( args[ 2 ] );
	float endValue = atof( args[ 3 ] );
	float delta = atof( args[ 4 ] );
	float newValue = currentValue + delta;
	if( newValue > endValue )
	{
		newValue = startValue;
	}
	else if ( newValue < startValue )
	{
		newValue = endValue;
	}

	// Conver incrementvar command to direct sets to avoid any problems with state in a demo loop.
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), va("%s %f", varName, newValue) );

	ConDMsg( "%s = %f\n", var->GetName(), newValue );
}


//-----------------------------------------------------------------------------
// Host_MultiplyCVar_f
//-----------------------------------------------------------------------------
CON_COMMAND_F( multvar, "Multiply specified convar value.", FCVAR_DONTRECORD )
{
	if (( args.ArgC() != 5 ))
	{
		Warning( "Usage: multvar varName minValue maxValue factor\n" );
		return;
	}

	const char *varName = args[ 1 ];
	if( !varName )
	{
		ConDMsg( "multvar without a varname\n" );
		return;
	}

	ConVar *var = ( ConVar * )g_pCVar->FindVar( varName );
	if( !var )
	{
		ConDMsg( "cvar \"%s\" not found\n", varName );
		return;
	}

	float currentValue = var->GetFloat();
	float startValue = atof( args[ 2 ] );
	float endValue = atof( args[ 3 ] );
	float factor = atof( args[ 4 ] );
	float newValue = currentValue * factor;
	if( newValue > endValue )
	{
		newValue = endValue;
	}
	else if ( newValue < startValue )
	{
		newValue = startValue;
	}

	// Conver incrementvar command to direct sets to avoid any problems with state in a demo loop.
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), va("%s %f", varName, newValue) );

	ConDMsg( "%s = %f\n", var->GetName(), newValue );
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CON_COMMAND( dumpstringtables, "Print string tables to console." )
{
	SV_PrintStringTables();
#ifndef DEDICATED
	CL_PrintStringTables();
#endif
}

CON_COMMAND( stringtabledictionary, "Create dictionary for current strings." )
{
	if ( !sv.IsActive() )
	{
		Warning( "stringtabledictionary: only valid when running a map\n" );
		return;
	}

	SV_CreateDictionary( sv.GetMapName() );
}

// Register shared commands
ConCommand quit("quit", Host_Quit_f, "Exit the engine.");
static ConCommand cmd_exit("exit", Host_Quit_f, "Exit the engine.");

#ifndef DEDICATED
#ifdef VOICE_OVER_IP
static ConCommand startvoicerecord("+voicerecord", Host_VoiceRecordStart_f);
static ConCommand endvoicerecord("-voicerecord", Host_VoiceRecordStop_f);
static ConCommand togglevoicerecord("voicerecord_toggle", Host_VoiceToggle_f);
#endif // VOICE_OVER_IP

#endif

//-----------------------------------------------------------------------------
// Purpose: Force a null pointer crash. useful for testing minidumps
//-----------------------------------------------------------------------------
CON_COMMAND_F( crash, "Cause the engine to crash (Debug!!)", FCVAR_CHEAT )
{ 
	Msg( "forcing crash\n" );
	char *p = 0;
	*p = 0;
}

CON_COMMAND_F( flush, "Flush unlocked cache memory.", FCVAR_CHEAT )
{
#if !defined( DEDICATED )
	g_ClientDLL->InvalidateMdlCache();
#endif // DEDICATED
	serverGameDLL->InvalidateMdlCache();
	g_pDataCache->Flush( true );
}

CON_COMMAND_F( flush_locked, "Flush unlocked and locked cache memory.", FCVAR_CHEAT )
{
#if !defined( DEDICATED )
	g_ClientDLL->InvalidateMdlCache();
#endif // DEDICATED
	serverGameDLL->InvalidateMdlCache();
	g_pDataCache->Flush( false );
}

CON_COMMAND( cache_print, "cache_print [section]\nPrint out contents of cache memory." )
{
	const char *pszSection = NULL;
	if ( args.ArgC() == 2 )
	{
		pszSection = args[ 1 ];
	}
	g_pDataCache->OutputReport( DC_DETAIL_REPORT, pszSection );
}

CON_COMMAND( cache_print_lru, "cache_print_lru [section]\nPrint out contents of cache memory." )
{
	const char *pszSection = NULL;
	if ( args.ArgC() == 2 )
	{
		pszSection = args[ 1 ];
	}
	g_pDataCache->OutputReport( DC_DETAIL_REPORT_LRU, pszSection );
}

CON_COMMAND( cache_print_summary, "cache_print_summary [section]\nPrint out a summary contents of cache memory." )
{
	const char *pszSection = NULL;
	if ( args.ArgC() == 2 )
	{
		pszSection = args[ 1 ];
	}
	g_pDataCache->OutputReport( DC_SUMMARY_REPORT, pszSection );
}

#if defined( _X360 )
CON_COMMAND( vx_datacache_list, "vx_datacache_list" )
{
	g_pDataCache->OutputReport( DC_DETAIL_REPORT_VXCONSOLE, NULL );
}
#endif

#ifndef _DEMO
#ifndef DEDICATED
// NOTE: As of shipping the 360 version of L4D, this command will not work correctly. See changelist 612757 (terror src) for why.
CON_COMMAND_F( ss_connect, "If connected with available split screen slots, connects a split screen player to this machine.", FCVAR_DEVELOPMENTONLY )
{
	if ( cmd_source != src_command )
	{
		return;
	}

	if ( host_state.max_splitscreen_players == 1 )
	{
		if ( toolframework->InToolMode() )
		{
			Msg( "Can't ss_connect, split screen not supported when running -tools mode.\n" );
		}
		else
		{
			Msg( "Can't ss_connect, game does not support split screen.\n" );
		}
		return;
	}

	if ( !GetBaseLocalClient().IsConnected() )
	{
		Msg( "Can't ss_connect, not connected to game.\n" );
		return;
	}
	

	int nSlot = 1;
#ifndef DEDICATED
	while ( splitscreen->IsValidSplitScreenSlot( nSlot ) )
	{
		++nSlot;
	}
#endif

	if ( nSlot >= host_state.max_splitscreen_players )
	{
		Msg( "Can't ss_connect, no more split screen player slots!\n" );
		return;
	}

	CLC_SplitPlayerConnect msg;

	// Grab convars for next available slot
	{
		Host_BuildUserInfoUpdateMessage( nSlot, msg.m_UserInfo, false );
	}

	GetBaseLocalClient().m_NetChannel->SendNetMsg( msg );
}


CON_COMMAND_F( ss_disconnect, "If connected with available split screen slots, connects a split screen player to this machine.", FCVAR_DEVELOPMENTONLY )
{
	if ( cmd_source == src_command )
	{
		// Get the first valid slot
		int nSlot = -1;
		for ( int i = 1; i < host_state.max_splitscreen_players; ++i )
		{
			if ( IS_VALID_SPLIT_SCREEN_SLOT( i ) )
			{
				nSlot = i;
				break;

			}
		}

		if ( args.ArgC() > 1 )
		{
			int cmdslot = Q_atoi( args.Arg( 1 ) );
			if ( IS_VALID_SPLIT_SCREEN_SLOT( cmdslot ) )
			{
				nSlot = cmdslot;
			}
			else
			{
				Msg( "Can't ss_disconnect, slot %d not active\n", cmdslot );
				return;
			}
		}

		if ( ! IS_VALID_SPLIT_SCREEN_SLOT( nSlot ) )
		{
			Msg( "Can't ss_disconnect, no split screen users active\n" );
			return;
		}

		char buf[ 256 ];
		Q_snprintf( buf, sizeof( buf ), "ss_disconnect %d\n", nSlot );

		CCommand argsClient;
		argsClient.Tokenize( buf );
		Cmd_ForwardToServer( argsClient );
#ifndef DEDICATED
		splitscreen->SetDisconnecting( nSlot, true );
#endif
		return;
	}

#ifndef DEDICATED
	host_client->SplitScreenDisconnect( args );
#endif
}

#endif
#endif

#if 0
CON_COMMAND_F( infinite_loop, "Hang server with an infinite loop to test crash recovery.", FCVAR_CHEAT )
{
	for(;;)
	{
		ThreadSleep( 500 );
	}
}

CON_COMMAND_F( null_ptr_references, "Produce a null ptr reference.", FCVAR_CHEAT )
{
	*((int *) 0 ) = 77;
}
#endif


// make valve_ds only?
CON_COMMAND_F( memory_list, "dump memory list (linux only)", FCVAR_CHEAT )
{
	DumpMemoryLog( 128 * 1024 );
}

// make valve_ds only?
CON_COMMAND_F( memory_status, "show memory stats (linux only)", FCVAR_CHEAT )
{
	DumpMemorySummary();
}

// make valve_ds only?
CON_COMMAND_F( memory_mark, "snapshot current allocation status", FCVAR_CHEAT )
{
	SetMemoryMark();
}
// make valve_ds only?
CON_COMMAND_F( memory_diff, "show memory stats relative to snapshot", FCVAR_CHEAT )
{
	DumpChangedMemory( 64 * 1024 );
}
