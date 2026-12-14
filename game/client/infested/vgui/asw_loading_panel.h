//========= Copyright © 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#ifndef TF_STATSSUMMARY_H
#define TF_STATSSUMMARY_H
#ifdef _WIN32
#pragma once
#endif

#include "gameeventlistener.h"

class CASW_Loading_Panel : public vgui::EditablePanel
{
private:
	DECLARE_CLASS_SIMPLE( CASW_Loading_Panel, vgui::EditablePanel );

public:
	CASW_Loading_Panel();	 
	CASW_Loading_Panel( vgui::Panel *parent );
	virtual ~CASW_Loading_Panel();	 

	void Init( void );

	virtual void ApplySchemeSettings(vgui::IScheme *pScheme);
	virtual void PerformLayout();

private:
	void GetLoadingScreenSize(int &w, int &t, int &xoffset);

	vgui::ImagePanel* m_pBackdrop;
	vgui::Panel* m_pBlackBar[2];
	char m_szLoadingPic[256];
};


CASW_Loading_Panel *GASWLoadingPanel();
void DestroyASWLoadingPanel();

#endif // TF_STATSSUMMARY_H
