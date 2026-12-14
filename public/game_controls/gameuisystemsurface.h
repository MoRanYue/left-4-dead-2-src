//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#ifndef GAMEUISYSTEMSURFACE_H
#define GAMEUISYSTEMSURFACE_H

#ifdef _WIN32
#pragma once
#endif


#include "materialsystem/imaterialsystem.h"
#include "vgui_surfacelib/ifontsurface.h"
#include "vgui/ilocalize.h"
#include "vgui_controls/controls.h"	 // has system()
#include <ctype.h>
#include "vgui/ischeme.h"
#include "game_controls/igamegraphic.h"
#include "dmxloader/dmxelement.h"
#include "tier1/utlstringmap.h"
#include "materialsystem/materialsystemutil.h"
#include "materialsystem/imesh.h"
#include "tier1/utldict.h"
#include "vgui/ischeme.h"



class CFontTextureCache;

using namespace vgui;

//-----------------------------------------------------------------------------
// 
//-----------------------------------------------------------------------------
class CGameUISystemSurface : IFontSurface  
{
public:

	CGameUISystemSurface();
	~CGameUISystemSurface(){};

	void Init();

	virtual void PrecacheFontCharacters( HFont font, wchar_t *pCharacterString = NULL );

	virtual bool AddCustomFontFile( const char *fontFileName );
	virtual int GetFontTall( HFont font );
	virtual void GetCharABCwide( HFont font, int ch, int &a, int &b, int &c );
	virtual int GetCharacterWidth( HFont font, int ch );
	virtual const char *GetFontName( HFont font );
	HFont GetFont( const char *fontName, bool proportional = false );

	// Helper fxns for loading bitmap fonts
	virtual bool AddBitmapFontFile( const char *fontFileName );
	virtual void SetBitmapFontName( const char *pName, const char *pFontFilename );
	virtual const char *GetBitmapFontName( const char *pName );
	virtual void ClearTemporaryFontCache( void );

	// Causes fonts to get reloaded, etc.
	virtual void ResetFontCaches();

	// returns true if the surface supports minimize & maximize capabilities
	virtual bool SupportsFeature( SurfaceFeature_e feature );

	void DrawSetTextureRGBA( int id, const unsigned char* rgba, int wide, int tall );
	void DrawSetTextureRGBAEx( int id, const unsigned char* rgba, int wide, int tall, ImageFormat format );


	bool GetUnicodeCharRenderPositions( CharRenderInfo& info, Vector2D *pPositions );
 	IMaterial *GetTextureForChar( CharRenderInfo &info, float **texCoords );

	// Used for debugging.
	void DrawFontTexture( int textureId, int xPos, int yPos );
	
	IMaterial *GetMaterial( int textureId );


	// SCHEME FONT LOADING 
	// Font to use int the editor depends on the menu's stage size
	void LoadFontDataFromScheme( vgui::HScheme hScheme, const char *pLanguage, int screenTall = -1 );


private:
	
	// Custom font loading
	void LoadCustomFonts( KeyValues *pSchemeData, const char *pLanguage );
	bool GetFontRange( const char *fontname, int &nMin, int &nMax );
	void SetFontRange( const char *fontname, int nMin, int nMax );

	CUtlVector< IScheme::fontrange_t > m_FontRanges;
	
	// Bitmap font loading.
	void LoadBitmapFonts( KeyValues *pSchemeData );
	
	
	void CreateFonts( KeyValues *pSchemeData );
	void ReloadFontGlyphs( vgui::HScheme hScheme, int inScreenTall = -1, const char *pLanguage = NULL );

	CUtlVector< IScheme::fontalias_t > m_FontAliases;
	HFont FindFontInAliasList( const char *fontName );

	int GetMinimumFontHeightForCurrentLanguage( const char *pLanguage = NULL );
	
	bool m_bIsInitialized;

	// Meshbuilder used for drawing
	IMesh* m_pMesh;
	CMeshBuilder meshBuilder;
	
	char m_Tag[64];	 // friendly name for scheme


	CUtlVector< CUtlSymbol >	m_CustomFontFileNames;
	CUtlVector< CUtlSymbol >	m_BitmapFontFileNames;
	CUtlDict< int, int >		m_BitmapFontFileMapping;

};

extern CGameUISystemSurface g_GameUISystemSurface;




#endif // GAMEUISYSTEMSURFACE_H
