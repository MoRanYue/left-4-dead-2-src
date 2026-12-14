//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"
#include "hudelement.h"
#include <vgui_controls/panel.h>
#include <vgui/isurface.h>
#include "c_cs_player.h"
#include "clientmode_csnormal.h"
#include "weapon_c4.h"

ConVar cl_drawprogressbar( "cl_drawprogressbar", "1", 0, "Draw progress bar when healing" );

class ProgressBarPanel : public vgui::Panel
{
public:
	ProgressBarPanel( vgui::Panel *parent, const char *panelName ) : vgui::Panel( parent, panelName )
	{
	}
	virtual void Paint( void );
};

class CHudProgressBar : public vgui::EditablePanel, public CHudElement
{
public:
	DECLARE_CLASS_SIMPLE( CHudProgressBar, vgui::EditablePanel );

	CHudProgressBar( const char *name );

	// vgui overrides
	virtual void Paint();
	virtual bool ShouldDraw();

	CPanelAnimationVar( Color, m_clrProgress, "ProgressBarFg", "ProgressBar.FgColor" );

	virtual void ApplySchemeSettings( vgui::IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );

		Color background = pScheme->GetColor( "ProgressBar.BgColor", Color( 0, 0, 0, 127 ) );	// TERROR: picking up the ProgressBar.BgColor that already existed in ClientScheme.res
		SetBgColor( background );
	}

private:
	vgui::Label *m_barLabel;
	ProgressBarPanel *m_bar;

};


DECLARE_HUDELEMENT( CHudProgressBar );


CHudProgressBar::CHudProgressBar( const char *name ) :
	BaseClass( NULL, "HudProgressBar" ), CHudElement( name )
{
	vgui::Panel *pParent = GetClientMode()->GetViewport();
	SetParent( pParent );

	SetHiddenBits( HIDEHUD_PLAYERDEAD | HIDEHUD_WEAPONSELECTION );

	m_barLabel = new vgui::Label( this, "BarLabel", "" );
	m_bar = new ProgressBarPanel( this, "Bar" );

	LoadControlSettings( "Resource/UI/HUD/ProgressBar.res" );
}

void CHudProgressBar::Paint()
{
	C_CSPlayer *pPlayer = C_CSPlayer::GetLocalCSPlayer();
	if( pPlayer && pPlayer->GetObserverMode() == OBS_MODE_IN_EYE )
	{
		C_BaseEntity *pTarget = pPlayer->GetObserverTarget();

		if( pTarget && pTarget->IsPlayer() )
		{
			pPlayer = ToCSPlayer( pTarget );
		}
	}

	if(pPlayer)
		m_barLabel->SetText(pPlayer->m_progressBarText);
}


bool CHudProgressBar::ShouldDraw()
{
	C_CSPlayer *pPlayer = C_CSPlayer::GetLocalCSPlayer();

	if( pPlayer && pPlayer->GetObserverMode() == OBS_MODE_IN_EYE )
	{
		C_BaseEntity *pTarget = pPlayer->GetObserverTarget();

		if( pTarget && pTarget->IsPlayer() )
		{
			pPlayer = ToCSPlayer( pTarget );

			if( !pPlayer->IsAlive() )
				return false;
		}
		else
			return false;
	}

	if( !pPlayer || !pPlayer->IsProgressBarActive() || pPlayer->m_lifeState == LIFE_DEAD )
	{
		return false;
	}

	return cl_drawprogressbar.GetBool();
}

//////////////////////////////////////////////////////////////////////////
void ProgressBarPanel::Paint( void )
{
	C_CSPlayer *pPlayer = C_CSPlayer::GetLocalCSPlayer();

	if( pPlayer && pPlayer->GetObserverMode() == OBS_MODE_IN_EYE )
	{
		C_BaseEntity *pTarget = pPlayer->GetObserverTarget();

		if( pTarget && pTarget->IsPlayer() )
		{
			pPlayer = ToCSPlayer( pTarget );

			if( !pPlayer->IsAlive() )
				return;
		}
		else
			return;
	}

	if ( !pPlayer )
		return;

	int wide, tall;
	GetSize( wide, tall );

	int xOffset = 2;
	int yOffset = 0;

	CHudProgressBar *parent = (CHudProgressBar*)GetParent();
	Color clr = parent->m_clrProgress;

	clr[3] = 160;
	vgui::surface()->DrawSetColor( clr );
	vgui::surface()->DrawOutlinedRect( xOffset, yOffset, wide - 2*xOffset, tall - 2*yOffset );

	if( pPlayer->m_iProgressBarDuration > 0 )
	{
		// ProgressBarStartTime is now with respect to m_flSimulationTime rather than local time
		float percent = (pPlayer->m_flSimulationTime - pPlayer->m_flProgressBarStartTime) / (float)pPlayer->m_iProgressBarDuration;
		percent = clamp( percent, 0, 1 );

		clr[3] = 240;
		vgui::surface()->DrawSetColor( clr );
		vgui::surface()->DrawFilledRect( xOffset + 2, yOffset + 2, xOffset + (int)(percent*wide) - 4, yOffset + tall - 2 );

	}
}



