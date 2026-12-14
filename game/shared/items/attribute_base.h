//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#ifndef ATTRIBUTE_BASE_H
#define ATTRIBUTE_BASE_H
#ifdef _WIN32
#pragma once
#endif

#include "keyvalues.h"
#include "attribute_creation.h"
#include "ihasattributes.h"
#include "networkvar.h"

class CAttributeManager;

// To allow an entity to have attributes, derive it from IHasAttributes and 
// contain an CAttributeManager in it. Then:
//		- Call InitializeAttributes() before your entity's Spawn()
//		- Call AddAttribute() to add attributes to the entity
//		- Call all the CAttributeManager hooks at the appropriate times in your entity.
// To get networking of the attributes to work on your entity:
//		- Add this to your entity's send table:
//			SendPropDataTable( SENDINFO_DT( m_AttributeManager ), &REFERENCE_SEND_TABLE(DT_AttributeManager) ),
//		- Call this inside your entity's OnDataChanged():
//			GetAttributeManager()->OnDataChanged( updateType );

//-----------------------------------------------------------------------------
// Attribute hook data
// These are passed into attributes as parameters in the hook function
// Damage is being applied to a target, and this attribute is on the damaging side
struct attrib_damagedone_t
{
	float	flDamage;
	int		bitsDamageType;
};
// Damage is being applied to a target, and this attribute is on the receiving end
struct attrib_damagetaken_t
{
	float flDamage;
	int		bitsDamageType;
};

// Generic attrib packager for a float modifier
struct attrib_int_modifier_t
{
	int		iValue;
};

// Generic attrib packager for a float modifier
struct attrib_float_modifier_t
{
	float	flValue;
};

//-----------------------------------------------------------------------------
// Calling methods for generic attribute modifiers
#define CALL_ATTRIB_HOOK_INT( retval, hookName )														\
	struct attrib_int_modifier_t retval##_pData;																	\
	retval##_pData.iValue = retval;																				\
	IHasAttributes *retval##_pAttribInterface = const_cast<IHasAttributes *>( (IHasAttributes *)this );			\
	retval = retval##_pAttribInterface->GetAttributeManager()->Hook_##hookName( &retval##_pData, (CBaseEntity *)this );	\

#define CALL_ATTRIB_HOOK_FLOAT( retval, hookName )														\
struct attrib_float_modifier_t retval##_pData;																\
	retval##_pData.flValue = retval;																				\
	IHasAttributes *retval##_pAttribInterface = const_cast<IHasAttributes *>( (IHasAttributes *)this );			\
	retval = retval##_pAttribInterface->GetAttributeManager()->Hook_##hookName( &retval##_pData, (CBaseEntity *)this );	\

//-----------------------------------------------------------------------------
// Purpose: Base class for attributes.
//-----------------------------------------------------------------------------
class CAttributeBase 
{
	DECLARE_CLASS_NOBASE( CAttributeBase );
public:
	DECLARE_DATADESC();
	DECLARE_EMBEDDED_NETWORKVAR();

	// memory handling
    void *operator new( size_t stAllocateBlock );
    void *operator new( size_t stAllocateBlock, int nBlockUse, const char *pFileName, int nLine );

	virtual int	Save( ISave &save );
	virtual int	Restore( IRestore &restore );
	//virtual void NetworkStateChanged( void ) { return; }

	// Return this attribute's classname
	const char *GetClassname( void ) { return STRING(m_iszClassname); }
	void		SetClassname( const char *szName );
	void		SetAttribIndex( int iIndex ) { m_iAttributeIndex = iIndex; }
	int			GetAttribIndex( void ) { return m_iAttributeIndex; }
	void		SetInstance( int iInstance ) { m_iInstanceIndex = iInstance; }
	int			GetInstance( void ) { return m_iInstanceIndex; }
	int			GetAffixPosition( void ) { return m_iAffixPosition; }
	const char	*GetAffixText( void ) { return STRING(m_iszAffixText); }

	// Return this attribute's name
	virtual string_t GetName( void );

	// Return a string describing this attribute
	virtual wchar_t *GetDescription( void ) { return NULL; }

	// Read the attribute data from the keyvalues
	virtual void ParseFromKeyValues( KeyValues *pAttributeKV );
	virtual bool KeyValue( const char *szKeyName, const char *szValue );

	// Data's been fully parsed. Setup based on the parsed values
	virtual void PostParse( CUniformRandomStream *pRandomStream = NULL ) { return; }

	// Return true if this attribute passes the specified criteria
	virtual bool PassesCriteria( randomattributecriteria_t *pCriteria, KeyValues *pKVAllowedAttribs );

	//--------------------------------------------------------
	// Attribute hooks
	// Damage is being applied to a target, and this attribute is on the damaging side
	virtual void DamageDone( struct attrib_damagedone_t *pData ) { return; }

	// Damage is being applied to a target, and this attribute is on the receiving end
	virtual void DamageTaken( struct attrib_damagetaken_t *pData ) { return; }

	// Someone wants to know the size of our weapon's clips.
	virtual void GetClipSize( struct attrib_int_modifier_t *pData ) { return; }

	// Get a weapon fire rate
	virtual void GetFireRate( struct attrib_float_modifier_t *pData ) { return; }

	// Get a weapon heal rate
	virtual void GetHealRate( struct attrib_float_modifier_t *pData ) { return; }

	// Get a weapon uber charge rate
	virtual void GetUberChargeRate( struct attrib_float_modifier_t *pData ) { return; }

	// Get a weapon overheal amount
	virtual void GetOverhealAmount( struct attrib_float_modifier_t *pData ) { return; }

	// Get a weapon overheal decay rate
	virtual void GetOverhealDecay( struct attrib_float_modifier_t *pData ) { return; }

//--------------------------------------------------------
public:
	string_t	m_iszClassname;
	
	string_t	m_iszAttribname;
	string_t	m_iszRequiredKV;
	int			m_iAffixPosition;
	string_t	m_iszAffixText;

	int			m_iMinAttributeLevel;
	int			m_iMaxAttributeLevel;

	// These are used to network Attributes.
	// This is the index of the attribute into the attributes read from the data files
	// It is used to tell the client to read the initial data for this attribute when
	// it's first created on the client.
	// UNUSED RIGHT NOW. TO BE USED, UNIQUE ITEM'S ATTRIBUTES NEED TO BE INSTANCES OF
	// PRE-REGISTERED ATTRIBUTES, OR THEY'LL HAVE NO ATTRIBUTE INDEX.
	CNetworkVar( int,	m_iAttributeIndex );
	// This is the unique index of this instance of an attribute.
	// It is used by entity's CAttributeManager's to find this attribute on the client.
	CNetworkVar( int,	m_iInstanceIndex );
};

#endif // ATTRIBUTE_BASE_H
