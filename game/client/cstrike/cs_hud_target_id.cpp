//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: HUD Target ID element
//
// $NoKeywords: $
//=============================================================================//
#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "c_cs_player.h"
#include "c_playerresource.h"
#include "vgui_entitypanel.h"
#include "iclientmode.h"
#include "vgui/ilocalize.h"
#include "clientterrorplayer.h"
#include "view.h"

#include "c_cs_hostage.h"

#include "transitioningplayer.h"
#include "abilities/tongue.h"
#include "debugoverlay_shared.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define PLAYER_HINT_DISTANCE	150
#define PLAYER_HINT_DISTANCE_SQ	(PLAYER_HINT_DISTANCE*PLAYER_HINT_DISTANCE)

#ifndef TERROR
extern CUtlVector< C_CHostage* > g_Hostages;
#endif

static ConVar hud_centerid( "hud_centerid", "1" );
static ConVar hud_showtargetid( "hud_showtargetid", "1" );
static ConVar hud_targetid_rangefinder( "hud_targetid_rangefinder", "0", FCVAR_CHEAT, "shows range for different masks" );

// TERROR:
Color GetColorForPlayer( int index );

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
class CTargetID : public CHudElement, public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CTargetID, vgui::Panel );

public:
	CTargetID( const char *pElementName );
	void Init( void );
	virtual void	ApplySchemeSettings( vgui::IScheme *scheme );
	virtual void	Paint( void );
	void VidInit( void );

private:
	// TERROR:
	Color			GetColorForPlayer( C_BasePlayer *player );

	vgui::HFont		m_hFont;
	int				m_iLastEntIndex;
	float			m_flLastChangeTime;

	Color			m_cCTColor;
	Color			m_cTerroristColor;
	Color			m_cHostageColor;
	Color			m_cDowngradeColor;
	Color			m_cUpgradeColor;

#ifdef _X360
	vgui::HFont		m_hButtonFont;
#endif
};

DECLARE_HUDELEMENT( CTargetID );

using namespace vgui;

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CTargetID::CTargetID( const char *pElementName ) :
	CHudElement( pElementName ), BaseClass( NULL, "TargetID" )
{
	vgui::Panel *pParent = GetClientMode()->GetViewport();
	SetParent( pParent );

	m_hFont = g_hFontTrebuchet24;
	m_flLastChangeTime = 0;
	m_iLastEntIndex = 0;
#ifdef _X360
	m_hButtonFont = 0;
#endif

	SetHiddenBits( HIDEHUD_MISCSTATUS );
}

//-----------------------------------------------------------------------------
// Purpose: Setup
//-----------------------------------------------------------------------------
void CTargetID::Init( void )
{
};

void CTargetID::ApplySchemeSettings( vgui::IScheme *scheme )
{
	BaseClass::ApplySchemeSettings( scheme );

	m_cTerroristColor = scheme->GetColor( "T_Red", Color( 255, 64, 64, 255 ) );
	m_cCTColor = scheme->GetColor( "CT_Blue", Color( 255, 64, 64, 255 ) );
	m_cHostageColor = scheme->GetColor( "Hostage_yellow", Color( 255, 160, 0, 255 ) );
	m_cUpgradeColor = scheme->GetColor( "UseUpgrade", m_cCTColor );
	m_cDowngradeColor = scheme->GetColor( "UseDowngrade", Color( 192, 192, 192, 255 ) );
	m_hFont = scheme->GetFont( "TargetID", true );

#ifdef _X360
	IScheme* buttonSceheme = g_pVGuiSchemeManager->GetIScheme(g_pVGuiSchemeManager->GetScheme("Tracker"));
	if(buttonSceheme)
	{
		m_hButtonFont = buttonSceheme->GetFont("GameUIButtons");
	}
#endif

	SetPaintBackgroundEnabled( false );
}

//-----------------------------------------------------------------------------
// Purpose: clear out string etc between levels
//-----------------------------------------------------------------------------
void CTargetID::VidInit()
{
	CHudElement::VidInit();

	m_flLastChangeTime = 0;
	m_iLastEntIndex = 0;
}

// TERROR:
Color CTargetID::GetColorForPlayer( C_BasePlayer *player )
{
	return ::GetColorForPlayer( player->entindex() );
} 

//-----------------------------------------------------------------------------
// Purpose: Draw function for the element
//-----------------------------------------------------------------------------
void CTargetID::Paint()
{
#define MAX_ID_STRING 256
	wchar_t sIDString[ MAX_ID_STRING ];
	sIDString[0] = 0;

	Color c = m_cHostageColor;

	C_TerrorPlayer *pLocalPlayer = (C_TerrorPlayer *)C_TerrorPlayer::GetLocalPlayer();

	if ( !pLocalPlayer )
		return;

	// don't show target IDs when flashed
	if ( pLocalPlayer->m_flFlashBangTime > (gpGlobals->curtime+0.5) )
		return;

	if ( hud_targetid_rangefinder.GetBool() )
	{
		int wide, tall;
		int ypos = YRES(260);
		int xpos = XRES(10);

		trace_t tr;
		Vector vecStart, vecEnd;
		VectorMA( MainViewOrigin(), 25000, MainViewForward(), vecEnd );
		VectorMA( MainViewOrigin(), 0,     MainViewForward(), vecStart );
		unsigned int mask = MASK_L4D_VISION;
		if ( hud_targetid_rangefinder.GetInt() == 2 )
		{
			mask = MASK_SURVIVORSOLID;
		}
		else if ( hud_targetid_rangefinder.GetInt() == 3 )
		{
			mask = MASK_SURVIVORSOLID | CONTENTS_SURVIVOR;
		}
		else if ( hud_targetid_rangefinder.GetInt() == 4 )
		{
			mask = TONGUE_TARGETING_MASK;
		}
		else if ( hud_targetid_rangefinder.GetInt() == 5 )
		{
			mask = TONGUE_MAINTAINING_MASK;
		}
		else if ( hud_targetid_rangefinder.GetInt() == 6 )
		{
			mask = TONGUE_TRAVELING_MASK;
		}
		UTIL_TraceLine( vecStart, vecEnd, mask, GetLocalOrInEyeCSPlayer(), COLLISION_GROUP_NONE, &tr );
		const float range = ( tr.fraction > 0.0f ) ? (tr.endpos-tr.startpos).Length() : 0.0f;

		char rangeStr[64];
		V_snprintf( rangeStr, sizeof( rangeStr ), "%0.0f", range );
		g_pVGuiLocalize->ConvertANSIToUnicode( rangeStr, sIDString, sizeof( sIDString ) );

		vgui::surface()->GetTextSize( m_hFont, sIDString, wide, tall );

		if( hud_centerid.GetInt() == 0 )
		{
			ypos = YRES(420);
		}
		else
		{
			xpos = (ScreenWidth() - wide) / 2;
		}

		vgui::surface()->DrawSetTextFont( m_hFont );
		vgui::surface()->DrawSetTextPos( xpos, ypos );
		vgui::surface()->DrawSetTextColor( Color( 192, 192, 192, 255 ) );
		vgui::surface()->DrawPrintText( sIDString, wcslen(sIDString) );
		return;
	}

	// Get our target's ent index
	int iEntIndex = pLocalPlayer->GetIDTarget();

	int iUseEntIndex = pLocalPlayer->GetUseTarget(); // TERROR
	if ( iUseEntIndex )
	{
		iEntIndex = iUseEntIndex;
	}

	// Didn't find one?
	if ( !iEntIndex )
	{
		// Check to see if we should clear our ID
		if ( m_flLastChangeTime && (gpGlobals->curtime > (m_flLastChangeTime + 0.5)) )
		{
			m_flLastChangeTime = 0;
			sIDString[0] = 0;
			m_iLastEntIndex = 0;
		}
		else
		{
			// Keep re-using the old one
			iEntIndex = m_iLastEntIndex;
		}
	}
	else
	{
		m_flLastChangeTime = gpGlobals->curtime;
	}

	Vector centerPos( vec3_origin );

	// Is this an entindex sent by the server?
	if ( iEntIndex )
	{
		const char *printFormatString = NULL;
		wchar_t wszPlayerName[ MAX_PLAYER_NAME_LENGTH ];
		wchar_t wszHealthText[ 10 ];
		bool bShowHealth = false;
		bool bShowPlayerName = false;

		// Some entities we always want to check, cause the text may change
		// even while we're looking at it
		// Is it a player?
		if ( IsPlayerIndex( iEntIndex ) )
		{
			C_TerrorPlayer *pPlayer = static_cast<C_TerrorPlayer*>(cl_entitylist->GetEnt( iEntIndex ));

			if ( !pPlayer )
			{
				// This can happen because the object was destroyed
				sIDString[0] = 0;
				m_iLastEntIndex = 0;
			}
			else
			{
				// TERROR:
				c = GetColorForPlayer( pPlayer );

				bShowPlayerName = true;
				g_pVGuiLocalize->ConvertANSIToUnicode( pPlayer->GetPlayerName(),  wszPlayerName, sizeof(wszPlayerName) );
				
				if ( pPlayer->InSameTeam(pLocalPlayer) )
				{
					printFormatString = "#Cstrike_playerid_sameteam";
					//bShowHealth = true;
				}
				else if ( pLocalPlayer->GetTeamNumber() != TEAM_CT && pLocalPlayer->GetTeamNumber() != TEAM_TERRORIST )
				{
					printFormatString = "#Cstrike_playerid_noteam";
					//bShowHealth = true;
				}
				else
				{
					// Survivor pointing at an incap tank, or a tank pointing at an incap survivor
					return;
				}

				if ( bShowHealth )
				{
					int currentHealth = pPlayer->GetHealth() + pPlayer->GetHealthBuffer();
					float healthToDisplay = ((float)currentHealth / (float)pPlayer->GetMaxHealth() ) * 100;
					healthToDisplay = min( healthToDisplay, 100.0f );
					_snwprintf( wszHealthText, ARRAYSIZE(wszHealthText) - 1, L"%.0f%%", healthToDisplay );
					wszHealthText[ ARRAYSIZE(wszHealthText)-1 ] = '\0';
				}

				centerPos = pPlayer->GetAbsOrigin() + Vector( 0, 0, pPlayer->GetPlayerMaxs().z + 6 );
			}
		}
		else
		{
			C_BaseEntity *pEnt = cl_entitylist->GetEnt( iEntIndex );

			//Hostages!

			//"Hostage : Health 100%"

			/*
			if( long range )
			{
				m_flDisplayHistory |= DHF_HOSTAGE_SEEN_FAR;
				switch ( pLocalPlayer->GetTeamNumber() )
				{
				case TERRORIST:
					HintMessage( "#Hint_prevent_hostage_rescue", TRUE );
					break;

				case CT:
					HintMessage( "#Hint_rescue_the_hostages", TRUE );
					break;
				}
			}
			else
			{
					m_flDisplayHistory |= DHF_HOSTAGE_SEEN_NEAR;
					m_flDisplayHistory |= DHF_HOSTAGE_SEEN_FAR;		// Don't want the other msg to appear now
					HintMessage( "#Hint_press_use_so_hostage_will_follow", FALSE );
			}
			*/

#ifndef TERROR
			C_CHostage *pHostage = NULL;

			for( int i=0;i<g_Hostages.Count();i++ )
			{
				// compare entity pointers			
				if( g_Hostages[i] == pEnt )
				{
					pHostage = g_Hostages[i];
					break;
				}
			}

			if( pHostage != NULL )
			{
				c = m_cHostageColor;
				printFormatString = "#Cstrike_playerid_hostage";
				_snwprintf( wszHealthText, ARRAYSIZE(wszHealthText) - 1, L"%.0f%%",  ((float)pHostage->GetHealth() / (float)pHostage->GetMaxHealth() ) * 100 );
				wszHealthText[ ARRAYSIZE(wszHealthText)-1 ] = '\0';
				bShowHealth = true;
			}
			else
#endif
			if ( !pEnt || !pEnt->InSameTeam(pLocalPlayer) )
			{
				// This can happen because the object was destroyed
				sIDString[0] = 0;
				m_iLastEntIndex = 0;
			}
			else if ( iEntIndex == iUseEntIndex ) // TERROR
			{
				// Usable entity
				switch ( pEnt->GetUseType() )
				{
				case C_BaseEntity::USE_DUPLICATE:
				case C_BaseEntity::USE_DOWNGRADE:
					c = m_cDowngradeColor;
					break;
				case C_BaseEntity::USE_NORMAL:
					c = m_cCTColor;
					break;
				case C_BaseEntity::USE_UPGRADE:
					c = m_cUpgradeColor;
					break;
				}
				wcsncpy( sIDString, pEnt->GetUseString(), sizeof( sIDString ) / sizeof( wchar_t ) );
				m_iLastEntIndex = iEntIndex;
			}
			else
			{
				// Don't check validity if it's sent by the server
				C_TransitioningPlayer *transitioningPlayer = dynamic_cast< C_TransitioningPlayer * >(pEnt);
				if ( transitioningPlayer )
				{
					c = transitioningPlayer->GetColor();
				}
				else
				{
					c = m_cCTColor;
				}

				g_pVGuiLocalize->ConvertANSIToUnicode( pEnt->GetIDString(), sIDString, sizeof(sIDString) );
				m_iLastEntIndex = iEntIndex;
			}
		}

		if ( printFormatString )
		{
			if ( bShowPlayerName && bShowHealth )
			{
				g_pVGuiLocalize->ConstructString( sIDString, sizeof(sIDString), g_pVGuiLocalize->Find(printFormatString), 2, wszPlayerName, wszHealthText );
			}
			else if ( bShowPlayerName )
			{
				g_pVGuiLocalize->ConstructString( sIDString, sizeof(sIDString), g_pVGuiLocalize->Find(printFormatString), 1, wszPlayerName );
			}
			else if ( bShowHealth )
			{
				g_pVGuiLocalize->ConstructString( sIDString, sizeof(sIDString), g_pVGuiLocalize->Find(printFormatString), 1, wszHealthText );
			}
			else
			{
				g_pVGuiLocalize->ConstructString( sIDString, sizeof(sIDString), g_pVGuiLocalize->Find(printFormatString), 0 );
			}
			
			if( sIDString[0] == '\0' )
			{
				// Just fall back to putting up what they said.  We'll fix it later.
				g_pVGuiLocalize->ConvertANSIToUnicode( printFormatString, sIDString, sizeof(sIDString) );
			}
		}

		if ( sIDString[0] )
		{
			int wide, tall;
			int ypos = YRES(260);
			int xpos = XRES(10);

			vgui::surface()->GetTextSize( m_hFont, sIDString, wide, tall );

			if( hud_centerid.GetInt() == 0 )
			{
				ypos = YRES(420);
			}
			else
			{
				xpos = (ScreenWidth() - wide) / 2;
			}
			
			if ( !centerPos.IsZero() )
			{
				Vector screenPos;
				if ( !debugoverlay->ScreenPosition( centerPos, screenPos ) ) 
				{
					xpos = screenPos.x - wide/2;
					ypos = screenPos.y - tall/2;
				}
			}

			vgui::surface()->DrawSetTextFont( m_hFont );
			vgui::surface()->DrawSetTextPos( xpos, ypos );
			vgui::surface()->DrawSetTextColor( c );
			vgui::surface()->DrawPrintText( sIDString, wcslen(sIDString) );
#ifdef _X360
			if(m_hButtonFont && !IsPlayerIndex(iEntIndex))
			{
				sIDString[0] = 0;
				Q_wcsncpy( sIDString, L"Press ", sizeof(wchar_t) * MAX_ID_STRING );

				int msgWide, msgTall;
				vgui::surface()->GetTextSize( m_hFont, sIDString, msgWide, msgTall );

				int btnWide, btnTall;
				vgui::surface()->GetTextSize( m_hButtonFont, L"X", btnWide, btnTall );

				xpos = (ScreenWidth() / 2) - ((msgWide + btnWide) / 2);
				ypos += tall + 4;

				vgui::surface()->DrawSetTextPos( xpos, ypos );
				vgui::surface()->DrawPrintText( sIDString, Q_wcslen(sIDString) );
				xpos += msgWide + 4;

				vgui::surface()->DrawSetTextFont( m_hButtonFont );
				vgui::surface()->DrawSetTextPos( xpos, ypos - (btnTall / 4) );
				vgui::surface()->DrawPrintText( L"X", 1 );
			}
#endif
		}
	}
}