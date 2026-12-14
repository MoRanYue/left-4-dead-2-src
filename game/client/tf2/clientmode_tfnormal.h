//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $Workfile:     $
// $Date:         $
// $NoKeywords: $
//=============================================================================//

#include <vgui/cursor.h>
#include "clientmode_tfbase.h"
#include <vgui_controls/editablepanel.h>

namespace vgui
{
	class AnimationController;
}


class ClientModeTFNormal : public ClientModeTFBase
{
DECLARE_CLASS( ClientModeTFNormal, ClientModeTFBase );

private:

	class Viewport : public CBaseViewport
	{
	typedef CBaseViewport BaseClass;
	// Panel overrides.
	public:
		Viewport();
		virtual ~Viewport() {}

		virtual void	OnThink();
		void			ReloadScheme();

		virtual void ApplySchemeSettings( vgui::IScheme *pScheme )
		{
			BaseClass::ApplySchemeSettings( pScheme );

			GetHud().InitColors( pScheme );

			SetPaintBackgroundEnabled( false );
		}

		virtual void CreateDefaultPanels( void ) { /* don't create any panels yet*/ };

	private:
		bool			m_bHumanScheme;
	};

// IClientMode overrides.
public:

	virtual void	InitViewport();
	virtual void	Update();
	virtual void	CreateMove( float flInputSampleTime, CUserCmd *cmd );
	virtual bool	ShouldDrawViewModel( void );
		
	virtual vgui::Panel *GetMinimapParent( void );

	ClientModeTFNormal();
};

extern IClientMode *GetClientModeNormal();