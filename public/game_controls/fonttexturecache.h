#define USE_NEW_VERSION_FONT_CACHE 1

#if ( USE_NEW_VERSION_FONT_CACHE )
//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#ifndef FONTTEXTURECACHE_H
#define FONTTEXTURECACHE_H
#ifdef _WIN32
#pragma once
#endif

#include "vgui_surfacelib/fontmanager.h"
#include "utlrbtree.h"
#include <vgui/isurface.h>
#include "utlmap.h"
#include "game_controls/texturepacker.h"

class ITexture;

#define MAX_COMMON_CHARS	256

//-----------------------------------------------------------------------------
// Purpose: manages texture memory for unicode fonts in vgui
//-----------------------------------------------------------------------------
class CFontTextureCache
{
public:
	CFontTextureCache();
	~CFontTextureCache();

	// returns a texture ID and a pointer to an array of 4 texture coords for the given character & font
	// generates+uploads more texture if necessary
	bool GetTextureForChar( vgui::HFont font, vgui::FontDrawType_t type, wchar_t wch, int *textureID, float **texCoords );

	// for each character in an array (not assumed to be a NULL-terminated string), returns a
	// texture ID and a pointer to an array of 4 texture coords for the given character & font
	// generates+uploads more texture if necessary
	bool GetTextureForChars( vgui::HFont font, vgui::FontDrawType_t type, wchar_t *wch, int *textureID, float **texCoords, int numChars = 1 );

	// clears the cache
	void Clear();

private:

	// hold the common characters
	struct charDetail_t
	{
		int				page;
		float			texCoords[4];
	};
	struct CommonChar_t
	{
		charDetail_t	details[MAX_COMMON_CHARS];
	};

	// a single character in the cache
	typedef unsigned short HCacheEntry;
	struct CacheEntry_t
	{
		vgui::HFont		font;
		wchar_t			wch;
		short			pad;
		int				page;
		float			texCoords[4];
	};
	
	struct CacheMapEntry_t
	{
		Rect_t			rc;
		bool			bInUse;
	};

	// a single texture page
	struct Page_t
	{
	public:
		short textureID[vgui::FONT_DRAW_TYPE_COUNT];
		CTexturePacker *pPackedFontTextureCache;	 // the character mapping cache to use for this page.
	};

	// allocates a new page for a given character
	bool AllocatePageForChar(int charWide, int charTall, int &pageIndex, int &drawX, int &drawY, int &twide, int &ttall);

	// Creates font materials
	void CreateFontMaterials( Page_t &page, ITexture *pFontTexture, bool bitmapFont = false );

	CommonChar_t*	m_CommonCharCache[256];

	static bool CacheEntryLessFunc(const CacheEntry_t &lhs, const CacheEntry_t &rhs);
	CUtlRBTree< CacheEntry_t, HCacheEntry >	m_CharCache;

	// cache
	typedef CUtlVector<Page_t>	FontPageList_t;
	FontPageList_t				m_PageList;
	
	int	m_CurrPage;
	CUtlMap< vgui::HFont, Page_t >	m_FontPages;
};


#endif // FONTTEXTURECACHE_H

#else

#include "fonttexturecache_old.h"

#endif

