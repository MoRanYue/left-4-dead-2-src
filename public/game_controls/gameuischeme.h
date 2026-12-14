//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#ifndef GAMEUISCHEME_H
#define GAMEUISCHEME_H

#ifdef _WIN32
#pragma once
#endif


#include "materialsystem/imaterialsystem.h"
#include "vgui/isurface.h"
#include "tier3/tier3.h"
#include "vgui/ilocalize.h"
#include "vgui_controls/controls.h"
#include <ctype.h>
#include "vgui/ischeme.h"
#include "tier0/basetypes.h"
#include "game_controls/igamegraphic.h"
#include "dmxloader/dmxelement.h"
#include "tier1/utlstringmap.h"


#include "materialsystem/materialsystemutil.h"
#include "materialsystem/imesh.h"
#include "tier1/utldict.h"


class CFontTextureCache;

using namespace vgui;




//-----------------------------------------------------------------------------
// 
//-----------------------------------------------------------------------------
class CGameUIScheme 
{
public:

	CGameUIScheme();
	~CGameUIScheme(){};
	
	void SetScheme( const char *pFileName );
	HScheme GetScheme();

	KeyValues *GetSchemeData();
	
private:
	void LoadScheme( const char *pFileName, const char *pTag, int screenWide = -1, int screenTall = -1);
	
	CUtlString m_SchemeName;
	HScheme m_hScheme;
	char m_Tag[64];	 // friendly name for scheme

};



#endif // GAMEUISCHEME_H
