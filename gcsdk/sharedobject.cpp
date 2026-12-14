//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Base class for objects that are kept in synch between client and server
//
//=============================================================================
#include "stdafx.h"


namespace GCSDK
{

//----------------------------------------------------------------------------
// Purpose: Map of all the factory functions for all CSharedObject classes
//----------------------------------------------------------------------------
CUtlMap<int, SOCreationFunc_t> CSharedObject::sm_mapFactories(DefLessFunc(int));


//----------------------------------------------------------------------------
// Purpose: Registers a new CSharedObject class
//----------------------------------------------------------------------------
void CSharedObject::RegisterFactory( int nTypeID, SOCreationFunc_t fnFactory )
{
	sm_mapFactories.InsertOrReplace( nTypeID, fnFactory );
}


//----------------------------------------------------------------------------
// Purpose: Creates a new CSharedObject instance of the specified type ID
//----------------------------------------------------------------------------
CSharedObject *CSharedObject::Create( int nTypeID )
{
	int nIndex = sm_mapFactories.Find( nTypeID );
	Assert( sm_mapFactories.IsValidIndex( nIndex ) );
	if( sm_mapFactories.IsValidIndex( nIndex ) ) 
	{
		return sm_mapFactories[nIndex]();
	}
	else
	{
		return NULL;
	}
}


//----------------------------------------------------------------------------
// Purpose: Message types for use with shared objects
//----------------------------------------------------------------------------
GCSDK::MsgInfo_t g_SOMsgInfo[] =
{
	DECLARE_GC_MSG( k_ESOMsg_Create ),
	DECLARE_GC_MSG( k_ESOMsg_Update ),
	DECLARE_GC_MSG( k_ESOMsg_Destroy ),
};

CMessageListRegistration g_SOMessageReg( g_SOMsgInfo, Q_ARRAYSIZE( g_SOMsgInfo ) );


//----------------------------------------------------------------------------
// Purpose: Sends a create message for this shared object to the specified 
//			steam ID.
//----------------------------------------------------------------------------
bool CSharedObject::BSendCreateToSteamID( const CSteamID & steamID ) const
{
	CGCMsg< SOMsgType_t > msg( k_ESOMsg_Create );
	msg.Body().m_nTypeID = GetTypeID();
	if( !BAddCreateToMessage( &msg ) )
	{
		EmitWarning( SPEW_SHAREDOBJ, SPEW_ALWAYS, "Failed to add create fields to message in create" );
		return false;
	}

	return GGCBase()->BSendGCMsgToClient( steamID, msg );
}


//----------------------------------------------------------------------------
// Purpose: Sends a destroy message for this object to the specified steam ID
//----------------------------------------------------------------------------
bool CSharedObject::BSendDestroyToSteamID( const CSteamID & steamID ) const
{
	CGCMsg< SOMsgType_t > msg( k_ESOMsg_Destroy );
	msg.Body().m_nTypeID = GetTypeID();
	if( !BAddKeyToMessage( &msg ) )
	{
		EmitWarning( SPEW_SHAREDOBJ, SPEW_ALWAYS, "Failed to add key to message in create" );
		return false;
	}

	return GGCBase()->BSendGCMsgToClient( steamID, msg );
}


//----------------------------------------------------------------------------
// Purpose: Figures out if the primary keys on these two objects are the same
//			using the subclass-defined less function
//----------------------------------------------------------------------------
bool CSharedObject::BIsKeyEqual( const CSharedObject & soRHS ) const
{
	return !BIsKeyLess( soRHS ) && !soRHS.BIsKeyLess( *this );
}


//----------------------------------------------------------------------------
// Purpose: Claims all the memory for the shared object
//----------------------------------------------------------------------------
#ifdef DBGFLAG_VALIDATE
void CSharedObject::Validate( CValidator &validator, const char *pchName )
{
	VALIDATE_SCOPE();
}


//----------------------------------------------------------------------------
// Purpose: Claims all the static memory for the shared object (i.e. the
//			factory function map.
//----------------------------------------------------------------------------
void CSharedObject::ValidateStatics( CValidator & validator )
{
	CValidateAutoPushPop validatorAutoPushPop( validator, NULL, "CSharedObject::ValidateStatics", "CSharedObject::ValidateStatics" );	
	ValidateObj( sm_mapFactories );
}

#endif


} // namespace GCSDK



