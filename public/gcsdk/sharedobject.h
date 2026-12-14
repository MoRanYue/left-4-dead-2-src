//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Base class for objects that are kept in synch between client and server
//
//=============================================================================

#ifndef SHAREDOBJECT_H
#define SHAREDOBJECT_H
#ifdef _WIN32
#pragma once
#endif

namespace GCSDK
{

class CSharedObject;
typedef CSharedObject *(*SOCreationFunc_t)( );
class CSharedObjectCache;

//----------------------------------------------------------------------------
// Purpose: Abstract base class for objects that are shared between the GC and
//			a gameserver/client. These can also be stored in the database.
//----------------------------------------------------------------------------
class CSharedObject
{
	friend class CSharedObjectCache;
public:
	virtual ~CSharedObject() {}

	virtual int GetTypeID() const = 0;
	virtual bool BIsDatabaseDirty() const = 0;
	virtual bool BIsNetworkDirty() const = 0;
	virtual bool BYieldingAddToDatabase() = 0;
	virtual bool BYieldingReadFromDatabase() = 0;
	virtual bool BYieldingWriteToDatabase() = 0;
	virtual bool BYieldingRemoveFromDatabase() = 0;
	virtual bool BAddKeyToMessage( CGCMsgBase *pMsg )  const = 0;
	virtual bool BAddCreateToMessage( CGCMsgBase *pMsg ) const = 0;
	virtual bool BParseKeyFromMessage( CGCMsgBase *pMsgBase ) = 0;
	virtual bool BParseCreateFromMessage( CGCMsgBase *pMsg ) = 0;
	virtual bool BAddUpdateToMessage( CGCMsgBase *pMsg ) const = 0;
	virtual bool BParseUpdateFromMessage( CGCMsgBase *pMsg ) = 0;
	virtual bool BIsKeyLess( const CSharedObject & soRHS ) const = 0;

	bool BIsKeyEqual( const CSharedObject & soRHS ) const;

	bool BSendCreateToSteamID( const CSteamID & steamID ) const;
	bool BSendDestroyToSteamID( const CSteamID & steamID ) const;

	static void RegisterFactory( int nTypeID, SOCreationFunc_t fnFactory );
	static CSharedObject *Create( int nTypeID );

#ifdef DBGFLAG_VALIDATE
	virtual void Validate( CValidator &validator, const char *pchName );
	static void ValidateStatics( CValidator & validator );
#endif

protected:
	// Dirty bit modification. Do not call these directly on SharedObjects. Call them
	// on the cache that owns the object so they can be added/removed from the right lists.
	virtual void DirtyField( int nField ) = 0;
	virtual void MakeDatabaseClean() = 0;
	virtual void MakeNetworkClean() = 0;

private:
	static CUtlMap<int, SOCreationFunc_t> sm_mapFactories;
};

typedef CUtlVector<CSharedObject *> CSharedObjectVec;

enum ESOMsg
{
	k_ESOMsg_Base =				20,
	k_ESOMsg_Create =			k_ESOMsg_Base+1,
	k_ESOMsg_Update =			k_ESOMsg_Base+2,
	k_ESOMsg_Destroy =			k_ESOMsg_Base+3,
};

extern GCSDK::MsgInfo_t g_SOMsgInfo[];
extern size_t g_cSOMsgInfo;


// k_ESOMsg_Create
struct SOMsgType_t
{
	int m_nTypeID;
	// Var data:
	//	 class index fields
	//   class fixed fields (minus index fields)
	//   size of var data (uint32)
	//   class var fields
};


} // namespace GCSDK


#endif //SHAREDOBJECT_H
