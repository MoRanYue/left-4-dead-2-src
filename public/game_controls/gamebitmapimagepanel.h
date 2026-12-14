//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#ifndef GAMEBITMAPIMAGEPANEL_H
#define GAMEBITMAPIMAGEPANEL_H

#ifdef _WIN32
#pragma once
#endif

#include <vgui_controls/panel.h>




//-----------------------------------------------------------------------------
// A panel class that contains a texture.
//-----------------------------------------------------------------------------
class CGameBitmapImagePanel : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGameBitmapImagePanel, vgui::Panel );
	DECLARE_VGUI_UNPACK();

public:
	CGameBitmapImagePanel( vgui::Panel *parent, char const *panelName, char const *filename = NULL );

	virtual void	PaintBackground();
	virtual void	SetTexture( char const *filename );
	virtual void	ForceReload( void );

	void OnUnserialized( CDmxElement *pElement );

private:

	void			ForceUpload();

	bool			m_bUploaded;
	int				m_nTextureId;
	CUtlString		m_sTexture;
};


#endif // GAMEBITMAPIMAGEPANEL_H
