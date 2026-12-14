//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "attribute_base.h"
#include "attribute_manager.h"
#include "gamestringpool.h"
#include "saverestore.h"
#include "saverestore_utlvector.h"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"


// See "attribute_base.h" for details on how to use this to 
// add attributes to a new entity.

//==================================================================================================================
// BASE ATTRIBUTE
//===================================================================================================================
BEGIN_DATADESC_NO_BASE( CAttributeBase )
	DEFINE_KEYFIELD( m_iszClassname,		FIELD_STRING,	"attribute_class" ),
	DEFINE_KEYFIELD( m_iszAttribname,		FIELD_STRING,	"attribute_name" ),
	DEFINE_KEYFIELD( m_iAffixPosition,		FIELD_INTEGER,	"affix_position" ),
	DEFINE_KEYFIELD( m_iszAffixText,		FIELD_STRING,	"affix_text" ),
	DEFINE_KEYFIELD( m_iszRequiredKV,		FIELD_STRING,	"required_key" ),
	DEFINE_KEYFIELD( m_iMinAttributeLevel,	FIELD_INTEGER,	"min_alevel" ),
    DEFINE_KEYFIELD( m_iMaxAttributeLevel,	FIELD_INTEGER,	"max_alevel" ),
	DEFINE_FIELD( m_iAttributeIndex,		FIELD_INTEGER ),
	DEFINE_FIELD( m_iInstanceIndex,			FIELD_INTEGER ),
END_DATADESC()

BEGIN_NETWORK_TABLE_NOBASE( CAttributeBase, DT_AttributeBase )
#ifndef CLIENT_DLL
	SendPropInt( SENDINFO(m_iAttributeIndex), 12, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO(m_iInstanceIndex), 12, SPROP_UNSIGNED ),
#else
	RecvPropInt( RECVINFO(m_iAttributeIndex) ),
	RecvPropInt( RECVINFO(m_iInstanceIndex) ),
#endif
END_NETWORK_TABLE()

//-----------------------------------------------------------------------------
// All fields in the object are all initialized to 0.
//-----------------------------------------------------------------------------
void *CAttributeBase::operator new( size_t stAllocateBlock )
{
	// call into engine to get memory
	Assert( stAllocateBlock != 0 );
	void *pMem = malloc( stAllocateBlock );
	memset( pMem, 0, stAllocateBlock );
	return pMem;
};

void *CAttributeBase::operator new( size_t stAllocateBlock, int nBlockUse, const char *pFileName, int nLine )
{
	// call into engine to get memory
	Assert( stAllocateBlock != 0 );				
	void *pMem = malloc( stAllocateBlock );
	memset( pMem, 0, stAllocateBlock );
	return pMem;
}

//-----------------------------------------------------------------------------
// Purpose: Saves the current object out to disk, by iterating through the objects
//			data description hierarchy
// Input  : &save - save buffer which the class data is written to
// Output : int	- 0 if the save failed, 1 on success
//-----------------------------------------------------------------------------
int CAttributeBase::Save( ISave &save )
{
	return save.WriteAll( this, GetDataDescMap() );
}

//-----------------------------------------------------------------------------
// Purpose: Restores the current object from disk, by iterating through the objects
//			data description hierarchy
// Input  : &restore - restore buffer which the class data is read from
// Output : int	- 0 if the restore failed, 1 on success
//-----------------------------------------------------------------------------
int CAttributeBase::Restore( IRestore &restore )
{
	// loops through the data description list, restoring each data desc block in order
	return restore.ReadAll( this, GetDataDescMap() );
}

//-----------------------------------------------------------------------------
// Purpose: Return this attribute's name
//-----------------------------------------------------------------------------
string_t CAttributeBase::GetName( void )
{
	return m_iszAttribname;
}

//-----------------------------------------------------------------------------
// Purpose: Set this attribute's classname
//-----------------------------------------------------------------------------
void CAttributeBase::SetClassname( const char *szName ) 
{ 
	m_iszClassname = AllocPooledString(szName); 
}

//-----------------------------------------------------------------------------
// Purpose: Return true if this attribute passes the specified criteria
//-----------------------------------------------------------------------------
bool CAttributeBase::PassesCriteria( randomattributecriteria_t *pCriteria, KeyValues *pKVAllowedAttribs )
{
	// Within the attribute level?
	if ( pCriteria->iAttributeLevel < m_iMinAttributeLevel )
		return false;
	if ( pCriteria->iAttributeLevel > m_iMaxAttributeLevel )
		return false;

	// Ensure we're allowed to attach this attribute to the target entity
	if ( m_iszRequiredKV != NULL_STRING )
	{
		bool bFound = false;

		// See if it shows in the list of allowed attributes
		if ( pKVAllowedAttribs )
		{
			KeyValues *pKVAttrib = pKVAllowedAttribs->GetFirstSubKey();
			while ( pKVAttrib )
			{
				if ( !Q_strcmp(pKVAttrib->GetName(), STRING(m_iszRequiredKV)) )
				{
					bFound = true;
					break;
				}

				pKVAttrib = pKVAttrib->GetNextKey();
			}
		}

		if ( !bFound )
			return false;
	}

	// Ensure the entity doesn't already have an attribute in the affix position.
	// Only done for Magical entities, because higher quality entities use different naming methods.
	CBaseEntity *pEntity = pCriteria->pManager->GetOuter();
	IBaseItemInterface *pItemInterface = dynamic_cast<IBaseItemInterface *>(pEntity);
	if ( pItemInterface && pItemInterface->GetItemQuality() == AE_MAGICAL )
	{
		int iAttribs = pCriteria->pManager->GetNumAttributes();
		for ( int i = 0; i < iAttribs; i++ )
		{
			if ( pCriteria->pManager->GetAttributeByIndex(i)->GetAffixPosition() == m_iAffixPosition )
				return false;
		}
	}

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Read the attribute data from the keyvalues
//-----------------------------------------------------------------------------
void CAttributeBase::ParseFromKeyValues( KeyValues *pAttributeKV )
{
	// Loop through all keys in the KV and parse them
	KeyValues *pKVKey = pAttributeKV->GetFirstSubKey();
	while ( pKVKey )
	{
		KeyValue( pKVKey->GetName(), pKVKey->GetString() );
		pKVKey = pKVKey->GetNextKey();
	}
}

//-----------------------------------------------------------------------------
// Purpose: Hack: Moved here for the client to get at.
//-----------------------------------------------------------------------------
bool ParseItemKeyvalue( void *pObject, typedescription_t *pFields, int iNumFields, const char *szKeyName, const char *szValue )
{
	int i;
	typedescription_t 	*pField;

	for ( i = 0; i < iNumFields; i++ )
	{
		pField = &pFields[i];

		int fieldOffset = pField->fieldOffset[ TD_OFFSET_NORMAL ];

		// Check the nested classes, but only if they aren't in array form.
		if ((pField->fieldType == FIELD_EMBEDDED) && (pField->fieldSize == 1))
		{
			for ( datamap_t *dmap = pField->td; dmap != NULL; dmap = dmap->baseMap )
			{
				void *pEmbeddedObject = (void*)((char*)pObject + fieldOffset);
				if ( ParseItemKeyvalue( pEmbeddedObject, dmap->dataDesc, dmap->dataNumFields, szKeyName, szValue) )
					return true;
			}
		}

		if ( (pField->flags & FTYPEDESC_KEY) && !stricmp(pField->externalName, szKeyName) )
		{
			switch( pField->fieldType )
			{
			case FIELD_MODELNAME:
			case FIELD_SOUNDNAME:
			case FIELD_STRING:
				(*(string_t *)((char *)pObject + fieldOffset)) = AllocPooledString( szValue );
				return true;

			case FIELD_TIME:
			case FIELD_FLOAT:
				(*(float *)((char *)pObject + fieldOffset)) = atof( szValue );
				return true;

			case FIELD_BOOLEAN:
				(*(bool *)((char *)pObject + fieldOffset)) = (bool)(atoi( szValue ) != 0);
				return true;

			case FIELD_CHARACTER:
				(*(char *)((char *)pObject + fieldOffset)) = (char)atoi( szValue );
				return true;

			case FIELD_SHORT:
				(*(short *)((char *)pObject + fieldOffset)) = (short)atoi( szValue );
				return true;

			case FIELD_INTEGER:
			case FIELD_TICK:
				(*(int *)((char *)pObject + fieldOffset)) = atoi( szValue );
				return true;

			case FIELD_POSITION_VECTOR:
			case FIELD_VECTOR:
				UTIL_StringToVector( (float *)((char *)pObject + fieldOffset), szValue );
				return true;

			case FIELD_VMATRIX:
			case FIELD_VMATRIX_WORLDSPACE:
				UTIL_StringToFloatArray( (float *)((char *)pObject + fieldOffset), 16, szValue );
				return true;

			case FIELD_MATRIX3X4_WORLDSPACE:
				UTIL_StringToFloatArray( (float *)((char *)pObject + fieldOffset), 12, szValue );
				return true;

			case FIELD_COLOR32:
				V_StringToColor32( (color32 *) ((char *)pObject + fieldOffset), szValue );
				return true;

			case FIELD_CUSTOM:
				{
					SaveRestoreFieldInfo_t fieldInfo =
					{
						(char *)pObject + fieldOffset,
							pObject,
							pField
					};
					pField->pSaveRestoreOps->Parse( fieldInfo, szValue );
					return true;
				}

			default:
			case FIELD_INTERVAL: // Fixme, could write this if needed
			case FIELD_CLASSPTR:
			case FIELD_MODELINDEX:
			case FIELD_MATERIALINDEX:
			case FIELD_EDICT:
				Warning( "Bad field in entity!!\n" );
				Assert(0);
				break;
			}
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Parse KV data 
//-----------------------------------------------------------------------------
bool CAttributeBase::KeyValue( const char *szKeyName, const char *szValue ) 
{
	// loop through the data description, and try and place the keys in
	for ( datamap_t *dmap = GetDataDescMap(); dmap != NULL; dmap = dmap->baseMap )
	{
		if ( ParseItemKeyvalue(this, dmap->dataDesc, dmap->dataNumFields, szKeyName, szValue) )
			return true;
	}

	// key hasn't been handled
	return false;
}


