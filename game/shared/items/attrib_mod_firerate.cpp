//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: Attributes that modify firing rates of weaponry
//
//=============================================================================

#include "cbase.h"
#include "attribute_base.h"
#include "vgui/ilocalize.h"
#include "tier3/tier3.h"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"


//-----------------------------------------------------------------------------
// Purpose: Attribute that modifies firing rate of weaponry
//-----------------------------------------------------------------------------
class CAttributeModFireRate : public CAttributeBase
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
			m_flModifier = ClampToMsec( pRandomStream->RandomFloat( m_flMinFireRateModifier, m_flMaxFireRateModifier ) );
		}

		BaseClass::PostParse(pRandomStream);

		wchar_t wzValue[10];
		if ( m_flModifier > 1.0 )
		{
			_snwprintf( wzValue, ARRAYSIZE( wzValue ), L"%.0f", ((m_flModifier*100)-100.0) );
			g_pVGuiLocalize->ConstructString( m_wszDescription,sizeof( m_wszDescription ), g_pVGuiLocalize->Find("#Attrib_FireRate_Negative" ), 1, wzValue );
		}
		else if ( m_flModifier < 1.0 )
		{
			_snwprintf( wzValue, ARRAYSIZE( wzValue ), L"%.0f", ((1.0-m_flModifier)*100) );
			g_pVGuiLocalize->ConstructString( m_wszDescription,sizeof( m_wszDescription ), g_pVGuiLocalize->Find("#Attrib_FireRate_Positive" ), 1, wzValue );
		}
	}

	// Someone wants to know the size of our weapon's clips.
	virtual void GetFireRate( struct attrib_float_modifier_t *pData ) 
	{ 
		pData->flValue *= m_flModifier;
	}

private:
	float	m_flMinFireRateModifier;
	float	m_flMaxFireRateModifier;
	float	m_flModifier;
	wchar_t m_wszDescription[128];
};

LINK_ATTRIBUTE_TO_CLASS( mod_fire_rate, CAttributeModFireRate )

BEGIN_DATADESC( CAttributeModFireRate )
	DEFINE_KEYFIELD( m_flMinFireRateModifier,	FIELD_FLOAT,	"min_firerate" ),
	DEFINE_KEYFIELD( m_flMaxFireRateModifier,	FIELD_FLOAT,	"max_firerate" ),
    DEFINE_KEYFIELD( m_flModifier,			FIELD_FLOAT,	"firerate" ),
END_DATADESC()
