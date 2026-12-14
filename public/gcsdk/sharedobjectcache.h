//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Base class for objects that are kept in synch between client and server
//
//=============================================================================

#ifndef SHAREDOBJECTCACHE_H
#define SHAREDOBJECTCACHE_H
#ifdef _WIN32
#pragma once
#endif

#include "schemasharedobject.h"

namespace GCSDK
{

//----------------------------------------------------------------------------
// Purpose: The part of a shared object cache that handles all objects of a 
//			single type.
//----------------------------------------------------------------------------
class CSharedObjectTypeCache
{
public:
	CSharedObjectTypeCache( int nTypeID, const CUtlVector<CSteamID> & vecSubscribers );
	virtual ~CSharedObjectTypeCache();

	uint32 GetCount() const { return m_vecObjects.Count(); }
	CSharedObject *GetObject( uint32 nObj ) { return m_vecObjects[nObj]; }
	const CSharedObject *GetObject( uint32 nObj ) const { return m_vecObjects[nObj]; }

	void AddObject( CSharedObject *pObject );
	bool BDestroyObject( const CSharedObject & soIndex );
	void RemoveObject( const CSharedObject & soIndex );

	void SendAllCreateToSubscriber( const CSteamID & steamID );
	void SendAllDestroyToSubscriber( const CSteamID & steamID );

	bool BCreateFromMsg( CGCMsgBase *pMsg );
	bool BDestroyFromMsg( CGCMsgBase *pMsg );
	bool BUpdateFromMsg( CGCMsgBase *pMsg );

	CSharedObject *FindSharedObject( const CSharedObject & soIndex );

#ifdef DBGFLAG_VALIDATE
	virtual void Validate( CValidator &validator, const char *pchName );
#endif

private:
	int FindSharedObjectIndex( const CSharedObject & soIndex ) const;

	CSharedObjectVec m_vecObjects;
	const CUtlVector<CSteamID> & m_vecSubscribers;
	int m_nTypeID;
};


//----------------------------------------------------------------------------
// Purpose: A cache of a bunch of shared objects of different types. This class
//			is shared between clients, gameservers, and the GC and is 
//			responsible for sending messages from the GC to cause object 
//			creation/destruction/updating on the clients/gameservers.
//----------------------------------------------------------------------------
class CSharedObjectCache
{
public:
	CSharedObjectCache( const CSteamID & steamIDOwner = CSteamID() );
	virtual ~CSharedObjectCache();

	virtual bool BSendMessage( CGCMsgBase *pMsg ) { return false; }

	const CSteamID & GetOwner() const { return m_steamIDOwner; }

	void AddObject( CSharedObject *pSharedObject );
	bool BDestroyObject( const CSharedObject & soIndex );

	CSharedObjectTypeCache *GetTypeCache( int nClassID, bool bCreateIfMissing = false );

	template< typename SchClass_t >
	bool BYieldingLoadSchObjects( IGCSQLResultSet *pResultSet, const CColumnSet & csRead, const SchClass_t & schDefaults );

	void AddSubscriber( const CSteamID & steamID );
	void RemoveSubscriber( const CSteamID & steamID );

	bool BCreateFromMsg( int nTypeID, CGCMsgBase *pMsg );
	bool BDestroyFromMsg( int nTypeID, CGCMsgBase *pMsg );
	bool BUpdateFromMsg( int nTypeID, CGCMsgBase *pMsg );

	CSharedObject *FindSharedObject( const CSharedObject & soIndex );

	void DirtyObjectField( CSharedObject *pObj, int nFieldIndex );
	void SendNetworkUpdates( CSharedObject *pObj );
	void SendAllNetworkUpdates();
	void YieldingWriteToDatabase( CSharedObject *pObj );
	void YieldingWriteAllToDatabase();

#ifdef DBGFLAG_VALIDATE
	virtual void Validate( CValidator &validator, const char *pchName );
#endif

protected:
private:
	void SendNetworkUpdateInternal( CSharedObject * pObj );

	CSteamID m_steamIDOwner;

	CUtlMap<int, CSharedObjectTypeCache *> m_mapObjects;
	CUtlVector<CSteamID> m_vecSubscribers;
	CUtlVector<CSharedObject *> m_vecNetworkDirty;
	CUtlVector<CSharedObject *> m_vecDatabaseDirty;
};


//----------------------------------------------------------------------------
// Purpose: Loads a list of CSchemaSharedObjects from a result list from a
//			query.
// Inputs:	pResultSet - The result set from the SQL query
//			schDefaults - A schema object that defines the values to set in
//				the new objects for fields that were not read in the query.
//				Typically this will be whatever fields were in the WHERE
//				clause of the query.
//			csRead - A columnSet defining the fields that were read in the query.
//----------------------------------------------------------------------------
template< typename SchClass_t >
bool CSharedObjectCache::BYieldingLoadSchObjects( IGCSQLResultSet *pResultSet, const CColumnSet & csRead, const SchClass_t & schDefaults )
{
	CSharedObjectTypeCache *pTypeCache = GetTypeCache( SchClass_t::k_iTable, true );
	for( CSQLRecord record( 0, pResultSet ); record.IsValid(); record.NextRow() )
	{
		CSchemaSharedObject<SchClass_t> *pObj = new CSchemaSharedObject<SchClass_t>();
		pObj->Obj() = schDefaults;
		record.BWriteToRecord( &pObj->Obj(), csRead );
		pTypeCache->AddObject( pObj );
	}

	return true;
}

} // namespace GCSDK


#endif //SHAREDOBJECTCACHE_H
