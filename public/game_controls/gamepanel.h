//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#ifndef GAMEPANEL_H
#define GAMEPANEL_H
#ifdef _WIN32
#pragma once
#endif

#include <vgui_controls/panel.h>

// A game panel is a colored rectangle that does not take any input or use any scheme.

namespace vgui
{

class CGamePanel : public Panel
{
	DECLARE_CLASS_SIMPLE( CGamePanel, Panel );
	DECLARE_DMXELEMENT_UNPACK_NAMESPACE(vgui);

public:
	CGamePanel( Panel *parent, char const *panelName );
	~CGamePanel();

private:
	void Init();

};

}

#endif // GAMEPANEL_H