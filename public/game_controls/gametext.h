//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#ifndef GAMETEXT_H
#define GAMETEXT_H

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
#include "game_controls/animdata.h"


#include "materialsystem/materialsystemutil.h"
#include "materialsystem/imesh.h"



using namespace vgui;


//-----------------------------------------------------------------------------
// 
//-----------------------------------------------------------------------------
class CGameText : public IGameGraphic
{
	DECLARE_DMXELEMENT_UNPACK()

public:

	CGameText();
	~CGameText();

	bool Unserialize( CDmxElement *pGraphic );

	void SetFont( const char *pFontName );

	void SetText( const char *text );
	void SetText( const wchar_t *unicode, bool bClearUnlocalizedSymbol = false );

	// where text should go relative to center position.
	enum Justification_e
	{
		JUSTIFICATION_LEFT,
		JUSTIFICATION_CENTER,
		JUSTIFICATION_RIGHT,
	};
	void SetJustification( Justification_e justify );

	void SetAllCaps( bool bAllCaps )
	{
		m_bAllCaps = bAllCaps;
	}
	void GetTextSize( int &wide, int &tall );

	void Draw();

	// from IGameGraphic
	virtual void Update( DmeTime_t flCurrentTime, const Rect_t &viewport );
	virtual void GetGeometry( CUtlVector< CGeometry *> &geometry ){};
	virtual bool ScreenScale( bool bScalePosition = true, bool bScaleSize = true, bool bMaintainAspectRatio = true, float fOriginalScreenAspectRatio = 1.0 ){ return true; };
	virtual void Start( DmeTime_t ftTime );
	virtual void Stop();
	virtual void AdvanceState();
	virtual DmeTime_t GetAnimStartTime();
	virtual void DrawTexture( int xPos, int yPos );

	virtual void GetCharRenderInfo( CUtlVector< CharRenderInfo_t *> &charInfo );

	// For Testing
	void SetPosition( int x, int y );
	void SetColor( color32 c );
	void SetRotation( float rot )
	{
		m_Geometry.m_Rotation = rot;
	}
	void SetScale( float x, float y )
	{
		m_Geometry.m_Scale.x = x;
		m_Geometry.m_Scale.y = y;
	}

private:
	void SetupRenderData();

	int GetTextRenderWidth();
	int GetTextRenderHeight();

	
	void SetFont( vgui::HFont font );
	vgui::HFont GetFont();

	void GetRenderInfo( CUtlVector< CharRenderInfo > &renderInfoList );

	wchar_t *m_UnicodeText;	// unicode version of the text	
	short m_TextBufferLen;	// size of the text buffer
	short m_TextLen;		// length of the text string
	CUtlString m_CharText;	// unlocalized version of the text
	StringIndex_t m_UnlocalizedTextSymbol;

	CUtlString m_FontName;
	HFont m_Font;

	// For applying color gradients to text.
	void SetTopColor( color32 c );
	void SetBottomColor( color32 c );
	color32 m_TopColor;
	color32 m_BottomColor;

	bool m_bAllCaps;
	bool m_bMaintainAspectRatio;

	CGeometry m_Geometry;
	matrix3x4_t m_RelToScreen; 

	CUtlVector< CharRenderInfo_t > m_CharRenderInfo;
	int m_Justification;

	CUtlVector< CAnimData * > m_Anims;
	int m_CurrentState;

};




#endif // GAMETEXT_H
