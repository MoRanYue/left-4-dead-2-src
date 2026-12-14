//========= Copyright © 1996-2009, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#ifndef PHYSICS2PANEL_H
#define PHYSICS2PANEL_H
#ifdef _WIN32
#pragma once
#endif

namespace vgui
{
	class Panel;
};

class CEnginePhysics2Tools 
{
public:
	virtual void		Init( void );
	virtual void		Shutdown( void );

	virtual void		InstallPhysics2ToolsUI( vgui::Panel *parent );
	virtual bool		ShouldPause() const;
};

extern CEnginePhysics2Tools g_EnginePhysics2Tools;

#endif // ENGINEPERFTOOLS_H
