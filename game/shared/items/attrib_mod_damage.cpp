//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: Attributes that modify damage done/taken by this target
//
//=============================================================================

#include "cbase.h"
#include "attribute_base.h"
#include "vgui/ilocalize.h"
#include "tier3/tier3.h"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"


//-----------------------------------------------------------------------------
// Purpose: Attribute that modifies damage done
//-----------------------------------------------------------------------------
class CAttributeModDamageDone : public CAttributeBase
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
			m_flModifier = ClampToMsec( pRandomStream->RandomFloat( m_flMinDamageModifier, m_flMaxDamageModifier ) );
		}

		BaseClass::PostParse(pRandomStream);

		wchar_t wzValue[10];
		_snwprintf( wzValue, ARRAYSIZE( wzValue ), L"%.0f", ((m_flModifier*100)-100.0) );
		if ( m_flModifier > 1.0 )
			g_pVGuiLocalize->ConstructString( m_wszDescription,sizeof( m_wszDescription ), g_pVGuiLocalize->Find("#Attrib_DamageDone_Positive" ), 1, wzValue );
		else if ( m_flModifier < 1.0 )
			g_pVGuiLocalize->ConstructString( m_wszDescription,sizeof( m_wszDescription ), g_pVGuiLocalize->Find("#Attrib_DamageDone_Negative" ), 1, wzValue );
	}

	// Damage is being applied to a target, and this attribute is on the damaging side
	virtual void DamageDone( struct attrib_damagedone_t *pData )
	{
		pData->flDamage *= m_flModifier;
	}

private:
	float	m_flMinDamageModifier;
	float	m_flMaxDamageModifier;
	float	m_flModifier;
	wchar_t m_wszDescription[128];
};

LINK_ATTRIBUTE_TO_CLASS( mod_damage_done, CAttributeModDamageDone )

BEGIN_DATADESC( CAttributeModDamageDone )
	DEFINE_KEYFIELD( m_flMinDamageModifier,		FIELD_FLOAT,	"min_damage" ),
	DEFINE_KEYFIELD( m_flMaxDamageModifier,		FIELD_FLOAT,	"max_damage" ),
    DEFINE_KEYFIELD( m_flModifier,				FIELD_FLOAT,	"damage" ),
END_DATADESC()
