//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//


#include <stdio.h>
#include <assert.h>
#include <UtlVector.h>
#include <vstdlib/IKeyValuesSystem.h>

#include <vgui/IBorder.h>
#include <vgui/IInput.h>
#include <vgui/IPanel.h>
#include <vgui/IScheme.h>
#include <vgui/ISurface.h>
#include <vgui/ISystem.h>
#include <vgui/ILocalize.h>
#include <vgui/IVGui.h>
#include <KeyValues.h>
#include <vgui/MouseCode.h>

#include <game_controls/GamePanel.h>


// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>

using namespace vgui;


// DMX serializer fields.
BEGIN_DMXELEMENT_UNPACK_NAMESPACE_SIMPLE( vgui, CGamePanel )
END_DMXELEMENT_UNPACK_NAMESPACE( vgui, CGamePanel, s_pUnpackParams )


DECLARE_BUILD_FACTORY( CGamePanel );


//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
CGamePanel::CGamePanel( Panel *parent, const char *panelName)
{
	SetName(panelName);
	SetBuildModeEditable(false);
	Init();
}


//-----------------------------------------------------------------------------
// Purpose: Setup
//-----------------------------------------------------------------------------
void CGamePanel::Init()
{
	//m_bUseSchemeColors = false;
	SetSilentMode( true );
	SetMouseInputEnabled( false );
	SetKeyBoardInputEnabled( false );
}


//-----------------------------------------------------------------------------
// Purpose: Destructor
//-----------------------------------------------------------------------------
CGamePanel::~CGamePanel()
{
}

