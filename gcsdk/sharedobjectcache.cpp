//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: A cache of a bunch of CSharedObjects
//
//=============================================================================

#include "stdafx.h"


namespace GCSDK
{

//----------------------------------------------------------------------------
// Purpose: Constructor
//----------------------------------------------------------------------------
CSharedObjectTypeCache::CSharedObjectTypeCache( int nTypeID, const CUtlVector<CSteamID> & vecSubscribers )
: m_nTypeID( nTypeID ),
	m_vecSubscribers( vecSubscribers )
{

}


//----------------------------------------------------------------------------
// Purpose: Destructor
//----------------------------------------------------------------------------
CSharedObjectTypeCache::~CSharedObjectTypeCache()
{
	m_vecObjects.PurgeAndDeleteElements();
}


//----------------------------------------------------------------------------
// Purpose: Adds a shared object of the appropriate type to this type cache.
//----------------------------------------------------------------------------
void CSharedObjectTypeCache::AddObject( CSharedObject *pObject )
{
	Assert( m_nTypeID == pObject->GetTypeID() );
	if( !m_vecObjects.HasElement( pObject ) )
		m_vecObjects.AddToTail( pObject );
}


//----------------------------------------------------------------------------
// Purpose: Destroys the object matching the one passed in. This could be the
//			same one or simply one with matching index fields.
//----------------------------------------------------------------------------
bool CSharedObjectTypeCache::BDestroyObject( const CSharedObject & soIndex )
{
	int nIndex = FindSharedObjectIndex( soIndex );
	if( m_vecObjects.IsValidIndex( nIndex ) )
	{
		CSharedObject *pObj = m_vecObjects[nIndex];
		FOR_EACH_VEC( m_vecSubscribers, nSub )
		{
			pObj->BSendDestroyToSteamID( m_vecSubscribers[nSub] );
		}

		bool bRet = pObj->BYieldingRemoveFromDatabase();
		if( !bRet )
			return false;

		delete pObj;
		m_vecObjects.Remove( nIndex );
		return true;
	}
	else
	{
		return false;
	}
}


//----------------------------------------------------------------------------
// Purpose: Sends a create message for each object of this type to the 
//			specified steam ID.
//----------------------------------------------------------------------------
void CSharedObjectTypeCache::SendAllCreateToSubscriber( const CSteamID & steamID )
{
	FOR_EACH_VEC( m_vecObjects, nObject )
	{
		CSharedObject *pObj = m_vecObjects[nObject];
		pObj->BSendCreateToSteamID( steamID );
	}
}


//----------------------------------------------------------------------------
// Purpose: Sends a destroy message for each object of this type to the 
//			specified steam ID
//----------------------------------------------------------------------------
void CSharedObjectTypeCache::SendAllDestroyToSubscriber( const CSteamID & steamID )
{
	FOR_EACH_VEC( m_vecObjects, nObject )
	{
		CSharedObject *pObj = m_vecObjects[nObject];
		pObj->BSendDestroyToSteamID( steamID );
	}
}


//----------------------------------------------------------------------------
// Purpose: Processes a received create message for an object of this type on
//			the client/gameserver
//----------------------------------------------------------------------------
bool CSharedObjectTypeCache::BCreateFromMsg( CGCMsgBase *pMsg )
{
	CSharedObject *pNewObj = CSharedObject::Create( m_nTypeID );
	if( pNewObj->BParseCreateFromMessage( pMsg ) )
	{
		m_vecObjects.AddToTail( pNewObj );
		return true;
	}
	else
	{
		return false;
	}
}


//----------------------------------------------------------------------------
// Purpose: Processes a received destroy message for an object of this type on
//			the client/gameserver
//----------------------------------------------------------------------------
bool CSharedObjectTypeCache::BDestroyFromMsg( CGCMsgBase *pMsg )
{
	CSharedObject *pIndexObj = CSharedObject::Create( m_nTypeID );
	if( !pIndexObj->BParseKeyFromMessage( pMsg ) )
		return false;

	RemoveObject( *pIndexObj );
	delete pIndexObj;
	return true;
}


//----------------------------------------------------------------------------
// Purpose: Removes an object from the cache without destroying it. This 
//			doesn't send any kind of notification to clients, so if you are
//			calling this on the server you may want Destroy instead. The object
//			will be freed, so all outstanding pointers are about to be invalid.
//----------------------------------------------------------------------------
void CSharedObjectTypeCache::RemoveObject( const CSharedObject & soIndex )
{
	int nIndex = FindSharedObjectIndex( soIndex );
	if( m_vecObjects.IsValidIndex( nIndex ) )
	{
		delete m_vecObjects[nIndex];
		m_vecObjects.Remove( nIndex );
	}
}


//----------------------------------------------------------------------------
// Purpose: Processes a received destroy message for an object of this type on
//			the client/gameserver
//----------------------------------------------------------------------------
bool CSharedObjectTypeCache::BUpdateFromMsg( CGCMsgBase *pMsg )
{
	CSharedObject *pIndexObj = CSharedObject::Create( m_nTypeID );
	if( !pIndexObj->BParseKeyFromMessage( pMsg ) )
		return false;

	CSharedObject *pObj = FindSharedObject( *pIndexObj );
	bool bRet = false;
	if( pObj )
	{
		bRet = pObj->BParseUpdateFromMessage( pMsg );
	}

	delete pIndexObj;
	return bRet;
}


//----------------------------------------------------------------------------
// Purpose: Searches the object list for an object that matches the provided
//			object on its index fields.
//----------------------------------------------------------------------------
CSharedObject *CSharedObjectTypeCache::FindSharedObject( const CSharedObject & soIndex )
{
	int nIndex = FindSharedObjectIndex( soIndex );
	if( m_vecObjects.IsValidIndex( nIndex ) )
		return m_vecObjects[nIndex];
	else
		return NULL;
}


//----------------------------------------------------------------------------
// Purpose: Searches the object list for an object that matches the provided
//			object on its index fields.
//----------------------------------------------------------------------------
int CSharedObjectTypeCache::FindSharedObjectIndex( const CSharedObject & soIndex ) const
{
	FOR_EACH_VEC( m_vecObjects, nObj )
	{
		if( m_vecObjects[nObj]->BIsKeyEqual( soIndex ) )
			return nObj;
	}

	return -1;
}


//----------------------------------------------------------------------------
// Purpose: Claims all the memory for the cache and its objects
//----------------------------------------------------------------------------
#ifdef DBGFLAG_VALIDATE
void CSharedObjectTypeCache::Validate( CValidator &validator, const char *pchName )
{
	VALIDATE_SCOPE();
	ValidateObj( m_vecObjects );

	FOR_EACH_VEC( m_vecObjects, nIndex )
	{
		m_vecObjects[nIndex]->Validate( validator, "m_vecObjects[n]" );
	}
}
#endif


//----------------------------------------------------------------------------
// Purpose: Constructor
//----------------------------------------------------------------------------
CSharedObjectCache::CSharedObjectCache( const CSteamID & steamIDOwner ) 
: m_steamIDOwner( steamIDOwner ),
	m_mapObjects( DefLessFunc(int) )
{

}


//----------------------------------------------------------------------------
// Purpose: Destructor
//----------------------------------------------------------------------------
CSharedObjectCache::~CSharedObjectCache()
{
	FOR_EACH_MAP( m_mapObjects, nTypeIndex )
	{
		delete m_mapObjects[nTypeIndex];
	}
	m_mapObjects.Purge();
}


//----------------------------------------------------------------------------
// Purpose: Returns the type cache for the specified type ID, optionally 
//			creating it if requested.
//----------------------------------------------------------------------------
CSharedObjectTypeCache *CSharedObjectCache::GetTypeCache( int nClassID, bool bCreateIfMissing )
{
	int nIndex = m_mapObjects.Find( nClassID );
	CSharedObjectTypeCache *pTypeCache = NULL;
	if( m_mapObjects.IsValidIndex( nIndex ) )
	{
		pTypeCache = m_mapObjects[nIndex];
	}
	else
	{
		if( bCreateIfMissing )
		{
			pTypeCache = new CSharedObjectTypeCache( nClassID, m_vecSubscribers );
			m_mapObjects.Insert( nClassID, pTypeCache );
		}
	}

	return pTypeCache;
}


//----------------------------------------------------------------------------
// Purpose: Adds a shared object to the cache.
//----------------------------------------------------------------------------
void CSharedObjectCache::AddObject( CSharedObject *pSharedObject )
{
	CSharedObjectTypeCache *pTypeCache = GetTypeCache( pSharedObject->GetTypeID(), true );
	pTypeCache->AddObject( pSharedObject );

	FOR_EACH_VEC( m_vecSubscribers, nSub )
	{
		pSharedObject->BSendCreateToSteamID( m_vecSubscribers[nSub] );
	}
}


//----------------------------------------------------------------------------
// Purpose: Destroys the object matching the one passed in. This could be the
//			same one or simply one with matching index fields.
//----------------------------------------------------------------------------
bool CSharedObjectCache::BDestroyObject( const CSharedObject & soIndex )
{
	CSharedObjectTypeCache *pTypeCache = GetTypeCache( soIndex.GetTypeID() );
	if( pTypeCache )
		return pTypeCache->BDestroyObject( soIndex );
	else
		return false;
}


//----------------------------------------------------------------------------
// Purpose: Adds a new subscriber to the cache. All objects in the cache will
//			be sent as create messages to the new subscriber
//----------------------------------------------------------------------------
void CSharedObjectCache::AddSubscriber( const CSteamID & steamID )
{
	if( m_vecSubscribers.HasElement( steamID ) )
		return;

	m_vecSubscribers.AddToTail( steamID );

	FOR_EACH_MAP( m_mapObjects, nTypeIndex )
	{
		m_mapObjects[nTypeIndex]->SendAllCreateToSubscriber( steamID );
	}
}


//----------------------------------------------------------------------------
// Purpose: Removes a subscriber from the cache. All objects in the cache
//			will have destroy messages sent for them to the new subscriber.
//----------------------------------------------------------------------------
void CSharedObjectCache::RemoveSubscriber( const CSteamID & steamID )
{
	if( !m_vecSubscribers.HasElement( steamID ) )
		return;

	m_vecSubscribers.FindAndRemove( steamID );

	FOR_EACH_MAP( m_mapObjects, nTypeIndex )
	{
		m_mapObjects[nTypeIndex]->SendAllDestroyToSubscriber( steamID );
	}
}


//----------------------------------------------------------------------------
// Purpose: Process an incoming create message on a client/gameserver.
//----------------------------------------------------------------------------
bool CSharedObjectCache::BCreateFromMsg( int nTypeID, CGCMsgBase *pMsg )
{
	CSharedObjectTypeCache *pTypeCache = GetTypeCache( nTypeID, true );
	return pTypeCache->BCreateFromMsg( pMsg );
}


//----------------------------------------------------------------------------
// Purpose: Processes an incoming destroy message on a client/gameserver.
//----------------------------------------------------------------------------
bool CSharedObjectCache::BDestroyFromMsg( int nTypeID, CGCMsgBase *pMsg )
{
	CSharedObjectTypeCache *pTypeCache = GetTypeCache( nTypeID );
	if( pTypeCache )
	{
		return pTypeCache->BDestroyFromMsg( pMsg );
	}
	else
	{
		return false;
	}	
}

//----------------------------------------------------------------------------
// Purpose: Processes an incoming update message on a client/gameserver.
//----------------------------------------------------------------------------
bool CSharedObjectCache::BUpdateFromMsg( int nTypeID, CGCMsgBase *pMsg )
{
	CSharedObjectTypeCache *pTypeCache = GetTypeCache( nTypeID );
	if( pTypeCache )
	{
		return pTypeCache->BUpdateFromMsg( pMsg );
	}
	else
	{
		return false;
	}	
}


//----------------------------------------------------------------------------
// Purpose: Searches the object list for an object that matches the provided
//			object on its index fields.
//----------------------------------------------------------------------------
CSharedObject *CSharedObjectCache::FindSharedObject( const CSharedObject & soIndex )
{
	CSharedObjectTypeCache *pTypeCache = GetTypeCache( soIndex.GetTypeID() );
	if( pTypeCache )
		return pTypeCache->FindSharedObject( soIndex );
	else
		return NULL;
}


//----------------------------------------------------------------------------
// Purpose: Remembers that this field and this object are dirty
//----------------------------------------------------------------------------
void CSharedObjectCache::DirtyObjectField( CSharedObject *pObj, int nFieldIndex )
{
	// add it to our dirty list if it wasn't already dirty
	if( !pObj->BIsNetworkDirty() )
		m_vecNetworkDirty.AddToTail( pObj );
	if( !pObj->BIsDatabaseDirty() )
		m_vecDatabaseDirty.AddToTail( pObj );

	pObj->DirtyField( nFieldIndex );
}


//----------------------------------------------------------------------------
// Purpose: Sends all network updates for this object and forgets it was dirty.
//			If the object was not dirty, do nothing.
//----------------------------------------------------------------------------
void CSharedObjectCache::SendNetworkUpdates( CSharedObject *pObj )
{
	if( !pObj->BIsNetworkDirty() )
		return;

	SendNetworkUpdateInternal(pObj);

	pObj->MakeNetworkClean();
	m_vecNetworkDirty.FindAndRemove( pObj );
}


//----------------------------------------------------------------------------
// Purpose: Sends network updates for all network-dirty objects
//----------------------------------------------------------------------------
void CSharedObjectCache::SendAllNetworkUpdates()
{
	FOR_EACH_VEC( m_vecNetworkDirty, nIndex )
	{
		SendNetworkUpdateInternal( m_vecNetworkDirty[nIndex] );
		m_vecNetworkDirty[nIndex]->MakeNetworkClean();
	}
	m_vecNetworkDirty.RemoveAll();
}


//----------------------------------------------------------------------------
// Purpose: Sends network updates for all network-dirty objects
//----------------------------------------------------------------------------
void CSharedObjectCache::SendNetworkUpdateInternal( CSharedObject * pObj )
{
	CGCMsg<SOMsgType_t> msg( k_ESOMsg_Update );
	msg.Body().m_nTypeID = pObj->GetTypeID();
	pObj->BAddKeyToMessage( &msg );
	pObj->BAddUpdateToMessage( &msg );

	FOR_EACH_VEC( m_vecSubscribers, nSub )
	{
		GGCBase()->BSendGCMsgToClient( m_vecSubscribers[nSub], msg );
	}
}


//----------------------------------------------------------------------------
// Purpose: Saves the object to the database if it is dirty.
//----------------------------------------------------------------------------
void CSharedObjectCache::YieldingWriteToDatabase( CSharedObject *pObj )
{
	if( !pObj->BIsDatabaseDirty() )
		return;

	pObj->BYieldingWriteToDatabase();

	pObj->MakeDatabaseClean();
	m_vecDatabaseDirty.FindAndRemove( pObj );
}


//----------------------------------------------------------------------------
// Purpose: Saves all dirty objects to the database
//----------------------------------------------------------------------------
void CSharedObjectCache::YieldingWriteAllToDatabase()
{
	FOR_EACH_VEC( m_vecDatabaseDirty, nIndex )
	{
		m_vecDatabaseDirty[nIndex]->BYieldingWriteToDatabase();
		m_vecDatabaseDirty[nIndex]->MakeDatabaseClean();
	}
	m_vecDatabaseDirty.RemoveAll();
}


//----------------------------------------------------------------------------
// Purpose: Claims all the memory for the cache
//----------------------------------------------------------------------------
#ifdef DBGFLAG_VALIDATE
void CSharedObjectCache::Validate( CValidator &validator, const char *pchName )
{
	VALIDATE_SCOPE();

	ValidateObj( m_mapObjects );
	FOR_EACH_MAP( m_mapObjects, nTypeIndex )
	{
		m_mapObjects[nTypeIndex]->Validate( validator, "m_mapObjects[n]" );
	}
	ValidateObj( m_vecNetworkDirty );
	ValidateObj( m_vecDatabaseDirty );
}
#endif


}  // namespace GCSDK
