//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: Client DLL VGUI2 Viewport
//
// $Workfile:     $
// $Date:         $
//
//-----------------------------------------------------------------------------
// $Log: $
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"

#pragma warning( disable : 4800  )  // disable forcing int to bool performance warning

// VGUI panel includes
#include <vgui_controls/panel.h>
#include <vgui/isurface.h>
#include <keyvalues.h>
#include <vgui/cursor.h>
#include <vgui/ischeme.h>
#include <vgui/ivgui.h>
#include <vgui/ilocalize.h>
#include <vgui/vgui.h>

// client dll/engine defines
#include "hud.h"
#include <voice_status.h>

// cstrike specific dialogs
#include "cstriketextwindow.h"
#include "cstriketeammenu.h"
#include "cstrikeclassmenu.h"
#ifndef TERROR
#include "cstrikebuymenu.h"
#include "cstrikebuyequipmenu.h"
#include "cstrikespectatorgui.h"
#endif
#ifdef TERROR
#include "hud\terrorspectatorgui.h"
#include "clientscoreboardterror.h"
#else
#include "cstrikeclientscoreboard.h"
#endif
#include "clientmode_csnormal.h"
#include "igameuifuncs.h"
#include "terror/terrorclassmenu.h"
#include "terrorteammenu.h"
#include "terror/hud/terrorspectatorgui.h"
#include "terror/hud/radialmenu.h"
#include "terror/hud/reportscreen/reportscreen.h"
#include "terrorshared.h"
#include "spawnmodemenus.h"

// viewport definitions
#include <baseviewport.h>
#include "counterstrikeviewport.h"
#include "cs_gamerules.h"
// #include "c_user_message_register.h"
#include "vguicenterprint.h"
#include "text_message.h"

#ifdef TERROR
#include "vgui/terrortextwindow.h"
#endif


static void OpenPanelWithCheck( const char *panelToOpen, const char *panelToCheck )
{
	IViewPortPanel *checkPanel = GetViewPortInterface()->FindPanelByName( panelToCheck );
	if ( !checkPanel || !checkPanel->IsVisible() )
	{
		GetViewPortInterface()->ShowPanel( panelToOpen, true );
	}
}


#ifndef TERROR
CON_COMMAND( buyequip, "Show equipment buy menu" )
{
	C_CSPlayer *pPlayer = C_CSPlayer::GetLocalCSPlayer();

	if( pPlayer && pPlayer->m_lifeState == LIFE_ALIVE && pPlayer->State_Get() == STATE_ACTIVE )
	{
		if( !pPlayer->IsInBuyZone() )
		{
			GetCenterPrint()->Print( "#Cstrike_NotInBuyZone" );
		}
		else if( CSGameRules()->IsBuyTimeElapsed() )
		{
			char strBuyTime[16];
			Q_snprintf( strBuyTime, sizeof( strBuyTime ), "%d", (int)CSGameRules()->GetBuyTimeLength() );
			
			wchar_t buffer[128];
			wchar_t buytime[16];
			g_pVGuiLocalize->ConvertANSIToUnicode( strBuyTime, buytime, sizeof(buytime) );
			g_pVGuiLocalize->ConstructString( buffer, sizeof(buffer), g_pVGuiLocalize->Find("#Cstrike_TitlesTXT_Cant_buy"), 1, buytime );
			GetCenterPrint()->Print( buffer );
		}
		else
		{
			if( pPlayer->GetTeamNumber() == TEAM_CT )
			{
				OpenPanelWithCheck( PANEL_BUY_EQUIP_CT, PANEL_BUY_CT );
			}
			else if( pPlayer->GetTeamNumber() == TEAM_TERRORIST )
			{
				OpenPanelWithCheck( PANEL_BUY_EQUIP_TER, PANEL_BUY_TER );
			}
		}
	}
}

CON_COMMAND( buymenu, "Show main buy menu" )
{
	C_CSPlayer *pPlayer = C_CSPlayer::GetLocalCSPlayer();

	if( pPlayer )
	{
		if ( pPlayer->m_lifeState != LIFE_ALIVE && pPlayer->State_Get() != STATE_ACTIVE )
			return;

		if( !pPlayer->IsInBuyZone() )
		{
			GetCenterPrint()->Print( "#Cstrike_NotInBuyZone" );
		}
		else if( CSGameRules()->IsBuyTimeElapsed() )
		{
			char strBuyTime[16];
			Q_snprintf( strBuyTime, sizeof( strBuyTime ), "%d", (int)CSGameRules()->GetBuyTimeLength() );

			wchar_t buffer[128];
			wchar_t buytime[16];
			g_pVGuiLocalize->ConvertANSIToUnicode( strBuyTime, buytime, sizeof(buytime) );
			g_pVGuiLocalize->ConstructString( buffer, sizeof(buffer), g_pVGuiLocalize->Find("#Cstrike_TitlesTXT_Cant_buy"), 1, buytime );
			GetCenterPrint()->Print( buffer );
		}
		else
		{
			if( pPlayer->GetTeamNumber() == TEAM_CT )
			{
				OpenPanelWithCheck( PANEL_BUY_CT, PANEL_BUY_EQUIP_CT );
			}
			else if( pPlayer->GetTeamNumber() == TEAM_TERRORIST )
			{
				OpenPanelWithCheck( PANEL_BUY_TER, PANEL_BUY_EQUIP_TER );
			}
		}
	}
}
#endif

CON_COMMAND( chooseteam, "Choose a new team" )
{
	C_CSPlayer *pPlayer = C_CSPlayer::GetLocalCSPlayer();

	if ( pPlayer && pPlayer->CanShowTeamMenu() )
	{
		if ( developer.GetBool() )
		{
			GetViewPortInterface()->RecreatePanel( PANEL_TEAM );
		}
		GetViewPortInterface()->ShowPanel( PANEL_TEAM, true );
	}
}

CON_COMMAND( chooseclass, "Choose a new class" )
{
	C_CSPlayer *pPlayer = C_CSPlayer::GetLocalCSPlayer();

	if ( pPlayer && pPlayer->CanShowClassMenu() )
	{
		if ( pPlayer->GetTeamNumber() == TEAM_ZOMBIE )
		{
			if ( developer.GetBool() )
			{
				GetViewPortInterface()->RecreatePanel( PANEL_CLASS_ZOMBIE );
			}
			GetViewPortInterface()->ShowPanel( PANEL_CLASS_ZOMBIE, true );
		}
	}
}

CON_COMMAND( spawnmodemenu, "Show the Spawn Mode menu" )
{
	if ( developer.GetBool() )
	{
		GetViewPortInterface()->RecreatePanel( PANEL_SPAWNMODE );
	}
	GetViewPortInterface()->ShowPanel( PANEL_SPAWNMODE, true );
}

CON_COMMAND( spawnclassmenu, "Show the Spawn Mode menu" )
{
	if ( developer.GetBool() )
	{
		GetViewPortInterface()->RecreatePanel( PANEL_SPAWNCLASS );
	}
	GetViewPortInterface()->ShowPanel( PANEL_SPAWNCLASS, true );
}

CON_COMMAND_F( spec_help, "Show spectator help screen", FCVAR_CLIENTCMD_CAN_EXECUTE)
{
	if ( GetViewPortInterface() )
		GetViewPortInterface()->ShowPanel( PANEL_INFO, true );
}

CON_COMMAND_F( spec_menu, "Activates spectator menu", FCVAR_CLIENTCMD_CAN_EXECUTE)
{
	bool bShowIt = true;

	C_CSPlayer *pPlayer = C_CSPlayer::GetLocalCSPlayer();

	if ( pPlayer && !pPlayer->IsObserver() )
		return;

	if ( args.ArgC() == 2 )
	{
		 bShowIt = atoi( args[ 1 ] ) == 1;
	}
	
	if ( GetViewPortInterface() )
		GetViewPortInterface()->ShowPanel( PANEL_SPECMENU, bShowIt );
}

CON_COMMAND_F( togglescores, "Toggles score panel", FCVAR_CLIENTCMD_CAN_EXECUTE)
{
	if ( !GetViewPortInterface() )
		return;
	
	IViewPortPanel *scoreboard = GetViewPortInterface()->FindPanelByName( PANEL_SCOREBOARD );

	if ( !scoreboard )
		return;

	if ( scoreboard->IsVisible() )
	{
		GetViewPortInterface()->ShowPanel( scoreboard, false );
		GetClientVoiceMgr()->StopSquelchMode();
	}
	else
	{
		GetViewPortInterface()->ShowPanel( scoreboard, true );
	}
}

//-----------------------------------------------------------------------------
// Purpose: called when the VGUI subsystem starts up
//			Creates the sub panels and initialises them
//-----------------------------------------------------------------------------
void CounterStrikeViewport::Start( IGameUIFuncs *pGameUIFuncs, IGameEventManager2 * pGameEventManager )
{
	BaseClass::Start( pGameUIFuncs, pGameEventManager );
}

void CounterStrikeViewport::ApplySchemeSettings( vgui::IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );

	GetHud().InitColors( pScheme );

	SetPaintBackgroundEnabled( false );
}


IViewPortPanel* CounterStrikeViewport::CreatePanelByName(const char *szPanelName)
{
	IViewPortPanel* newpanel = NULL;

	// overwrite MOD specific panel creation

	if ( Q_strcmp(PANEL_SCOREBOARD, szPanelName) == 0)
	{
#ifndef TERROR
		newpanel = new CCSClientScoreBoardDialog( this );
#else
		newpanel = new CTerrorClientScoreBoardDialog( this );
#endif
	}

	else if ( Q_strcmp(PANEL_SPECGUI, szPanelName) == 0 )
	{
		newpanel = new CTerrorSpectatorGUI( this );	
	}
	else if ( Q_strcmp( PANEL_SPECMENU, szPanelName ) == 0 )
	{
		// Don't create a spectator menu
	}

#ifndef TERROR
	else if ( Q_strcmp(PANEL_CLASS_CT, szPanelName) == 0 )
	{
		newpanel = new CClassMenu_CT( this );	
	}

	else if ( Q_strcmp(PANEL_CLASS_TER, szPanelName) == 0 )
	{
		newpanel = new CClassMenu_TER( this );	
	}

	else if ( Q_strcmp(PANEL_BUY_CT, szPanelName) == 0 )
	{
		newpanel = new CCSBuyMenu_CT( this );
	}

	else if ( Q_strcmp(PANEL_BUY_TER, szPanelName) == 0 )
	{
		newpanel = new CCSBuyMenu_TER( this );
	}

	else if ( Q_strcmp(PANEL_BUY_EQUIP_CT, szPanelName) == 0 )
	{
		newpanel = new CCSBuyEquipMenu_CT( this );
	}

	else if ( Q_strcmp(PANEL_BUY_EQUIP_TER, szPanelName) == 0 )
	{
		newpanel = new CCSBuyEquipMenu_TER( this );
	}
#endif

	else if ( Q_strcmp(PANEL_TEAM, szPanelName) == 0 )
	{
		newpanel = new CTerrorTeamMenu( this );
	}

	else if ( Q_strcmp(PANEL_INFO, szPanelName) == 0 )
	{
#ifdef TERROR
		newpanel = new CTerrorTextWindow( this );
#else
		newpanel = new CCSTextWindow( this );
#endif
	}

	else if ( Q_strcmp(PANEL_CLASS_ZOMBIE, szPanelName) == 0 )
	{
		newpanel = new ZombieClassMenu( this );
	}

	else if ( Q_strcmp(PANEL_RADIAL_MENU, szPanelName) == 0 )
	{
		newpanel = new CRadialMenu( this );
	}

	else if ( Q_strcmp(PANEL_SPAWNMODE_BAR, szPanelName) == 0 )
	{
		newpanel = new CSpawnModeBar( this );	
	}

	else if ( Q_strcmp(PANEL_SPAWNMODE, szPanelName) == 0 )
	{
		newpanel = new CSpawnMenu( this, PANEL_SPAWNMODE );	
	}

	else if ( Q_strcmp(PANEL_SPAWNCLASS, szPanelName) == 0 )
	{
		newpanel = new CSpawnClassMenu( this, PANEL_SPAWNCLASS );	
	}

	else
	{
		// create a generic base panel, don't add twice
		newpanel = BaseClass::CreatePanelByName( szPanelName );
	}

	return newpanel; 
}

void CounterStrikeViewport::CreateDefaultPanels( void )
{
	AddNewPanel( CreatePanelByName( PANEL_TEAM ), "PANEL_TEAM" );
#ifndef TERROR
	AddNewPanel( CreatePanelByName( PANEL_CLASS_CT ), "PANEL_CLASS_CT" );
	AddNewPanel( CreatePanelByName( PANEL_CLASS_TER ), "PANEL_CLASS_TER" );
#endif
	AddNewPanel( CreatePanelByName( PANEL_CLASS_ZOMBIE ), "PANEL_CLASS_ZOMBIE" );

#ifndef TERROR
	AddNewPanel( CreatePanelByName( PANEL_BUY_CT ), "PANEL_BUY_CT" );
	AddNewPanel( CreatePanelByName( PANEL_BUY_TER ), "PANEL_BUY_TER" );
	AddNewPanel( CreatePanelByName( PANEL_BUY_EQUIP_CT ), "PANEL_BUY_EQUIP_CT" );
	AddNewPanel( CreatePanelByName( PANEL_BUY_EQUIP_TER ), "PANEL_BUY_EQUIP_TER" );
#endif

	AddNewPanel( CreatePanelByName( PANEL_RADIAL_MENU ), "PANEL_RADIAL_MENU" );
	AddNewPanel( CreatePanelByName( PANEL_SPAWNMODE_BAR ), "PANEL_SPAWNMODE_BAR" );
	AddNewPanel( CreatePanelByName( PANEL_SPAWNMODE ), "PANEL_SPAWNMODE" );
	AddNewPanel( CreatePanelByName( PANEL_SPAWNCLASS ), "PANEL_SPAWNCLASS" );

	BaseClass::CreateDefaultPanels();

}

int CounterStrikeViewport::GetDeathMessageStartHeight( void )
{
	int x = YRES(2);

	if ( g_pSpectatorGUI && g_pSpectatorGUI->IsVisible() )
	{
		x += g_pSpectatorGUI->GetTopBarHeight();
	}

	return x;
}

/*
==========================
HUD_ChatInputPosition

Sets the location of the input for chat text
==========================
*/
//MIKETODO: positioning of chat text (and other engine output)
/*
	#include "exports.h"

	void CL_DLLEXPORT HUD_ChatInputPosition( int *x, int *y )
	{
		RecClChatInputPosition( x, y );
		if ( GetViewPortInterface() )
		{
			GetViewPortInterface()->ChatInputPosition( x, y );
		}
	}

	EXPOSE_SINGLE_INTERFACE(CounterStrikeViewport, IClientVGUI, CLIENTVGUI_INTERFACE_VERSION);
*/
