//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: Attributes that modify clipsize of weaponry
//
//=============================================================================

#include "cbase.h"
#include "attribute_base.h"
#include "vgui/ilocalize.h"
#include "tier3/tier3.h"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"


//-----------------------------------------------------------------------------
// Purpose: Attribute that modifies clipsize of weaponry
//-----------------------------------------------------------------------------
class CAttributeModClipSize : public CAttributeBase
{
	typedef CAttributeBase BaseClass;
public:
	DECLARE_DATADESC();

	// Return a string describing this attribute
	virtual wchar_t *GetDescription( void ) 
	{
		return m_wszDescription;
	}

	// Data's been fully parsed. Setup based on the parsed values
	virtual void PostParse( CUniformRandomStream *pRandomStream )
	{
		if ( !m_flModifier )
		{
			m_flModifier = ClampToMsec( pRandomStream->RandomFloat( m_flMinClipSizeModifier, m_flMaxClipSizeModifier ) );
		}

		BaseClass::PostParse(pRandomStream);

		wchar_t wzValue[10];
		_snwprintf( wzValue, ARRAYSIZE( wzValue ), L"%.0f", ((m_flModifier*100)-100.0) );
		if ( m_flModifier > 1.0 )
			g_pVGuiLocalize->ConstructString( m_wszDescription,sizeof( m_wszDescription ), g_pVGuiLocalize->Find("#Attrib_ClipSize_Positive" ), 1, wzValue );
		else if ( m_flModifier < 1.0 )
			g_pVGuiLocalize->ConstructString( m_wszDescription,sizeof( m_wszDescription ), g_pVGuiLocalize->Find("#Attrib_ClipSize_Negative" ), 1, wzValue );
	}

	// Someone wants to know the size of our weapon's clips.
	virtual void GetClipSize( struct attrib_int_modifier_t *pData ) 
	{ 
		pData->iValue = ceil( m_flModifier * pData->iValue );
	}

private:
	float	m_flMinClipSizeModifier;
	float	m_flMaxClipSizeModifier;
	float	m_flModifier;
	wchar_t m_wszDescription[128];
};

LINK_ATTRIBUTE_TO_CLASS( mod_clip_size, CAttributeModClipSize )

BEGIN_DATADESC( CAttributeModClipSize )
	DEFINE_KEYFIELD( m_flMinClipSizeModifier,	FIELD_FLOAT,	"min_clipsize" ),
	DEFINE_KEYFIELD( m_flMaxClipSizeModifier,	FIELD_FLOAT,	"max_clipsize" ),
    DEFINE_KEYFIELD( m_flModifier,				FIELD_FLOAT,	"clipsize" ),
END_DATADESC()
