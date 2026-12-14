//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Shared object based on a CBaseRecord subclass
//
//=============================================================================
#include "stdafx.h"
namespace GCSDK
{

//--------------------------------------------------------------------------------
// Purpose: Constructor
//--------------------------------------------------------------------------------
CSchemaSharedObjectBase::CSchemaSharedObjectBase( CRecordInfo *pRecordInfo )
: m_csDatabaseDirty( pRecordInfo ),
	m_csNetworkDirty( pRecordInfo )
{

}


//--------------------------------------------------------------------------------
// Purpose: Destructor
//--------------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BIsDatabaseDirty() const 
{
	return !m_csDatabaseDirty.IsEmpty();
}


//----------------------------------------------------------------------------
// Purpose: Returns true if the object needs to be resent to subscribers
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BIsNetworkDirty() const 
{
	return !m_csNetworkDirty.IsEmpty();
}


//----------------------------------------------------------------------------
// Purpose: Mark that the field is dirty
//----------------------------------------------------------------------------
void CSchemaSharedObjectBase::DirtyField( int nField )
{
	m_csDatabaseDirty.BAddColumn( nField );
	m_csNetworkDirty.BAddColumn( nField );
}


//----------------------------------------------------------------------------
// Purpose: Marks that the object no longer needs to be sent to clients
//----------------------------------------------------------------------------
void CSchemaSharedObjectBase::MakeNetworkClean()
{
	m_csNetworkDirty.MakeEmpty();
}


//----------------------------------------------------------------------------
// Purpose: Marks that the object no longer needs to be saved to the database
//----------------------------------------------------------------------------
void CSchemaSharedObjectBase::MakeDatabaseClean()
{
	m_csDatabaseDirty.MakeEmpty();
}


//----------------------------------------------------------------------------
// Purpose: Returns true if the object needs to be saved to the database
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BYieldingAddToDatabase() 
{
	CSQLAccess sqlAccess;
	if( GetPObject()->GetPSchema()->GetRecordInfo()->BHasIdentity() )
		return sqlAccess.BYieldingInsertWithIdentity( GetPObject() );
	else
		return sqlAccess.BYieldingInsertRecord( GetPObject() );
}


//----------------------------------------------------------------------------
// Purpose: Reads the object from the database via its primary key. Initialize
//			the primary key fields before you call this.
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BYieldingReadFromDatabase() 
{
	CSQLAccess sqlAccess;
	CColumnSet csPK( GetPObject()->GetPSchema()->GetRecordInfo() );
	csPK.MakePrimaryKey();
	CColumnSet csReadFields( GetPObject()->GetPSchema()->GetRecordInfo() );
	csReadFields.MakeInverse( csPK );
	return sqlAccess.BYieldingReadRecordWithWhereColumns( GetPObject(), csReadFields, csPK );
}


//----------------------------------------------------------------------------
// Purpose: Writes the non-PK fields on the object to the database
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BYieldingWriteToDatabase() 
{
	CSQLAccess sqlAccess;
	CColumnSet csPK( GetPObject()->GetPSchema()->GetRecordInfo() );
	csPK.MakePrimaryKey();

	if(	!sqlAccess.BYieldingUpdateRecord( *GetPObject(), csPK, m_csDatabaseDirty ) )
		return false;

	m_csDatabaseDirty.MakeEmpty();
	return true;
}


//----------------------------------------------------------------------------
// Purpose: Adds the primary key for this object to the network message
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BYieldingRemoveFromDatabase()
{
	CSQLAccess sqlAccess;
	CColumnSet csPK( GetPObject()->GetPSchema()->GetRecordInfo() );
	csPK.MakePrimaryKey();

	if(	!sqlAccess.BYieldingDeleteRecord( *GetPObject(), csPK ) )
		return false;

	m_csDatabaseDirty.MakeEmpty();
	return true;
}


//----------------------------------------------------------------------------
// Purpose: Adds the primary key for this object to the network message
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BAddKeyToMessage( CGCMsgBase *pMsg ) const
{
	CColumnSet csPK( GetPObject()->GetPSchema()->GetRecordInfo() );
	csPK.MakePrimaryKey();
	return BAddFieldsToMessage( pMsg, csPK );
}


//----------------------------------------------------------------------------
// Purpose: Adds the primary key for this object to the network message
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BParseKeyFromMessage( CGCMsgBase *pMsg )
{
	CColumnSet csPK( GetPObject()->GetPSchema()->GetRecordInfo() );
	csPK.MakePrimaryKey();
	return BParseFieldsFromMessage( pMsg, csPK );
}


//----------------------------------------------------------------------------
// Purpose: Adds the specified fields to the message. This method assumes that
//			whoever is parsing the message will know what columns to expect.
// Inputs:	pMsg - The message to add field data to
//			csFields - the fields to add to that message
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BAddFieldsToMessage( CGCMsgBase *pMsg, const CColumnSet & csFields ) const
{
	FOR_EACH_COLUMN_IN_SET( csFields, unColumn )
	{
		// get the field data out of the object
		uint8 *pubData;
		uint32 cubData;
		if( !GetPObject()->BGetField( csFields.GetColumn( unColumn ), &pubData, &cubData ) )
			return false;

		// for variable length fields, prefix the data with the length
		const CColumnInfo & colInfo = csFields.GetColumnInfo( unColumn );
		if( colInfo.BIsVariableLength() )
		{
			pMsg->AddUintData( cubData );
		}

		// write the actual data to the message
		pMsg->AddVariableLenData( pubData, cubData );
	}

	return true;
}


//----------------------------------------------------------------------------
// Purpose: Parses the specified fields from the message. 
// Inputs:	pMsg - The message to parse field data from
//			csFields - the fields to parse from that message
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BParseFieldsFromMessage( CGCMsgBase *pMsg, const CColumnSet & csFields )
{
	FOR_EACH_COLUMN_IN_SET( csFields, unColumn )
	{
		// for variable length fields, prefix the data with the length
		const CColumnInfo & colInfo = csFields.GetColumnInfo( unColumn );
		uint32 cubData = colInfo.GetFixedSize();
		if( colInfo.BIsVariableLength() )
		{
			if( !pMsg->BReadUintData( &cubData ) )
				return false;
		}

		if( cubData > pMsg->CubReadRemaining() )
			return false;

		uint8 *pubData = pMsg->PubReadCur();
		if( !GetPObject()->BSetField( csFields.GetColumn( unColumn ), pubData, cubData ) )
			return false;

		pMsg->AdvanceReadPtr( cubData );
	}

	return true;
}


//----------------------------------------------------------------------------
// Purpose: Adds the relevant message bits to create this object to the
//			message. This will be called whenever a subscriber is added.
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BAddCreateToMessage( CGCMsgBase *pMsg )  const
{
	pMsg->AddVariableLenData( GetPObject()->PubRecordFixed(), GetPObject()->CubRecordFixed() );
	const uint8 *pubVarBlock = GetPObject()->PubRecordVarBlock();
	if( pubVarBlock )
	{
		uint32 cubVarBlock = GetPObject()->CubRecordVarBlock();
		pMsg->AddUintData( cubVarBlock );
		pMsg->AddVariableLenData( pubVarBlock, cubVarBlock );
	}
	return true;
}


//----------------------------------------------------------------------------
// Purpose: Parses the message bits for creating this object from the message.
//			This will be called on the client/gameserver when it first learns
//			about the item.
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BParseCreateFromMessage( CGCMsgBase *pMsg ) 
{
	if( !pMsg->BReadVariableLenData( GetPObject()->PubRecordFixed(), GetPObject()->CubRecordFixed() ) )
	{
		EmitWarning( SPEW_GC, SPEW_ALWAYS, "Unable to read fixed data in create for %s", GetPObject()->GetPSchema()->GetPchName() );
		return false;
	}
	if( GetPObject()->PubRecordVarBlock() )
	{
		uint32 cubVarSize = 0;
		if( !pMsg->BReadUintData( &cubVarSize ) )
		{
			EmitWarning( SPEW_GC, SPEW_ALWAYS, "Unable to read var data size in create for %s", GetPObject()->GetPSchema()->GetPchName() );
			return false;
		}
		if( !GetPObject()->BAssureRecordVarStorage( cubVarSize ) )
		{
			EmitWarning( SPEW_GC, SPEW_ALWAYS, "Unable to assure %d bytes for var data in create for %s", cubVarSize, GetPObject()->GetPSchema()->GetPchName() );
			return false;
		}
		if( !pMsg->BReadVariableLenData( GetPObject()->PubRecordVarBlock(), cubVarSize ) )
		{
			EmitWarning( SPEW_GC, SPEW_ALWAYS, "Unable to assure %d bytes for var data in create for %s", cubVarSize, GetPObject()->GetPSchema()->GetPchName() );
			return false;
		}
	}
	return true;
}


//----------------------------------------------------------------------------
// Purpose: Adds the relevant bits to update this object to the message. This
//			must include any relevant information about which fields are being
//			updated. This is called once for all subscribers.
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BAddUpdateToMessage( CGCMsgBase *pMsg ) const
{
	m_csNetworkDirty.AddToMessage( pMsg );
	return BAddFieldsToMessage( pMsg, m_csNetworkDirty );
}


//----------------------------------------------------------------------------
// Purpose: Reads the bits for an update of this object from the message. This
//			is called on the client/gameserver when an object has changed on 
//			the GC and the update is being broadcast to all subscribers.
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BParseUpdateFromMessage( CGCMsgBase *pMsg ) 
{
	CColumnSet csUpdated( GetRecordInfo() );
	if( !csUpdated.BParseFromMessage( pMsg ) )
		return false;
	return BParseFieldsFromMessage( pMsg, csUpdated );
}


//----------------------------------------------------------------------------
// Purpose: Returns true if this is less than than the object in soRHS. This
//			comparison is deterministic, but it may not be pleasing to a user
//			since it is just going to compare raw memory. If you need a sort 
//			that is user-visible you will need to do it at a higher level that
//			actually knows what the data in these objects means.
//----------------------------------------------------------------------------
bool CSchemaSharedObjectBase::BIsKeyLess( const CSharedObject & soRHS ) const
{
	Assert( GetTypeID() == soRHS.GetTypeID() );
	const CSchemaSharedObjectBase & soSchemaRHS = (const CSchemaSharedObjectBase &)soRHS;

	CColumnSet csPK( GetPObject()->GetPSchema()->GetRecordInfo() );
	csPK.MakePrimaryKey();

	FOR_EACH_COLUMN_IN_SET( csPK, unColumnIndex )
	{
		uint8 *pubMyData, *pubTheirData;
		uint32 cubMyData, cubTheirData;
		int nColumn = csPK.GetColumn( unColumnIndex );
		DbgVerify( GetPObject()->BGetField( nColumn, &pubMyData, &cubMyData ) );
		DbgVerify( soSchemaRHS.GetPObject()->BGetField( nColumn, &pubTheirData, &cubTheirData ) );

		int nCmp = Q_memcmp( pubMyData, pubTheirData, MIN( cubMyData, cubTheirData ) );

		// longer chunks of memory are greater
		if( nCmp == 0 )
		{
			nCmp = cubTheirData > cubMyData;
		}

		if( nCmp != 0 )
			return nCmp < 0;
	}

	return false;
}


//----------------------------------------------------------------------------
// Purpose: Returns the record info object for this type of schema object
//----------------------------------------------------------------------------
const CRecordInfo * CSchemaSharedObjectBase::GetRecordInfo() const
{
	return GetPObject()->GetPRecordInfo();
}


//----------------------------------------------------------------------------
// Purpose: Claims all memory for the object.
//----------------------------------------------------------------------------
#ifdef DBGFLAG_VALIDATE
void CSchemaSharedObjectBase::Validate( CValidator &validator, const char *pchName )
{
	CSharedObject::Validate( validator, pchName );

	// these are INSIDE the function instead of outside so the interface 
	// doesn't change
	VALIDATE_SCOPE();

	ValidateObj( m_csDatabaseDirty );
	ValidateObj( m_csNetworkDirty );
}
#endif


} // namespace GCSDK


