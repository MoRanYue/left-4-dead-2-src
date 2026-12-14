//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: Attributes that modifies the ubercharge rate of weaponry
//
//=============================================================================

#include "cbase.h"
#include "attribute_base.h"
#include "vgui/ilocalize.h"
#include "tier3/tier3.h"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"


//-----------------------------------------------------------------------------
// Purpose: Attributes that modifies the ubercharge rate of weaponry
//-----------------------------------------------------------------------------
class CAttributeModUberChargeRate : public CAttributeBase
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
			m_flModifier = ClampToMsec( pRandomStream->RandomFloat( m_flMinModifier, m_flMaxModifier ) );
		}

		BaseClass::PostParse(pRandomStream);

		wchar_t wzValue[10];
		_snwprintf( wzValue, ARRAYSIZE( wzValue ), L"%.0f", ((m_flModifier*100)-100.0) );
		if ( m_flModifier > 1.0 )
			g_pVGuiLocalize->ConstructString( m_wszDescription,sizeof( m_wszDescription ), g_pVGuiLocalize->Find("#Attrib_UberchargeRate_Positive" ), 1, wzValue );
		else if ( m_flModifier < 1.0 )
			g_pVGuiLocalize->ConstructString( m_wszDescription,sizeof( m_wszDescription ), g_pVGuiLocalize->Find("#Attrib_UberchargeRate_Negative" ), 1, wzValue );
	}

	virtual void GetUberChargeRate( struct attrib_float_modifier_t *pData ) 
	{ 
		pData->flValue *= m_flModifier;
	}

private:
	float	m_flMinModifier;
	float	m_flMaxModifier;
	float	m_flModifier;
	wchar_t m_wszDescription[128];
};

LINK_ATTRIBUTE_TO_CLASS( mod_ubercharge_rate, CAttributeModUberChargeRate )

BEGIN_DATADESC( CAttributeModUberChargeRate )
	DEFINE_KEYFIELD( m_flMinModifier,	FIELD_FLOAT,	"min_uberchargerate" ),
	DEFINE_KEYFIELD( m_flMaxModifier,	FIELD_FLOAT,	"max_uberchargerate" ),
    DEFINE_KEYFIELD( m_flModifier,		FIELD_FLOAT,	"uberchargerate" ),
END_DATADESC()
