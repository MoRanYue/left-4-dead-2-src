//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Shared object based on a CBaseRecord subclass
//
//=============================================================================

#ifndef SCHEMASHAREDOBJECT_H
#define SCHEMASHAREDOBJECT_H
#ifdef _WIN32
#pragma once
#endif

namespace GCSDK
{

//----------------------------------------------------------------------------
// Purpose: Base class for CSchemaSharedObject. This is where all the actual
//			code lives.
//----------------------------------------------------------------------------
class CSchemaSharedObjectBase : public CSharedObject
{
public:
	CSchemaSharedObjectBase( CRecordInfo *pRecordInfo );

	virtual bool BIsDatabaseDirty() const ;
	virtual bool BIsNetworkDirty() const ;
	virtual bool BYieldingAddToDatabase();
	virtual bool BYieldingReadFromDatabase() ;
	virtual bool BYieldingWriteToDatabase() ;
	virtual bool BYieldingRemoveFromDatabase();
	virtual bool BAddKeyToMessage( CGCMsgBase *pMsg ) const;
	virtual bool BAddCreateToMessage( CGCMsgBase *pMsg )  const;
	virtual bool BParseCreateFromMessage( CGCMsgBase *pMsg ) ;
	virtual bool BParseKeyFromMessage( CGCMsgBase *pMsg );
	virtual bool BAddUpdateToMessage( CGCMsgBase *pMsg )  const;
	virtual bool BParseUpdateFromMessage( CGCMsgBase *pMsg ) ;
	virtual bool BIsKeyLess( const CSharedObject & soRHS ) const;
	
	const CRecordInfo * GetRecordInfo() const;

	bool BIsFieldDatabaseDirty( int nField ) const;
	bool BIsFieldNetworkDirty( int nField ) const;

#ifdef DBGFLAG_VALIDATE
	virtual void Validate( CValidator &validator, const char *pchName );
#endif
protected:
	virtual CRecordBase *GetPObject() = 0;
	const CRecordBase *GetPObject() const { return const_cast<CSchemaSharedObjectBase *>(this)->GetPObject(); }
	bool BAddFieldsToMessage( CGCMsgBase *pMsg, const CColumnSet & csFields ) const;
	bool BParseFieldsFromMessage( CGCMsgBase *pMsg, const CColumnSet & csFields );

	// Dirty bit modification. Do not call these directly on SharedObjects. Call them
	// on the cache that owns the object so they can be added/removed from the right lists.
	virtual void DirtyField( int nField );
	virtual void MakeDatabaseClean();
	virtual void MakeNetworkClean();

private:

	CColumnSet m_csDatabaseDirty;
	CColumnSet m_csNetworkDirty;
};


//----------------------------------------------------------------------------
// Purpose: Template for making a shared object that uses a specific Schema
//			class for its data store.
//----------------------------------------------------------------------------
template< typename SchObject_t >
class CSchemaSharedObject : public CSchemaSharedObjectBase
{
public:
	CSchemaSharedObject() : CSchemaSharedObjectBase( GCSDK::GSchemaFull().GetSchema( SchObject_t::k_iTable ).GetRecordInfo() ) {}

	virtual int GetTypeID() const { return SchObject_t::k_iTable; }

	SchObject_t & Obj() { return m_schObject; }
	const SchObject_t & Obj() const { return m_schObject; }


protected:
	CRecordBase *GetPObject() { return &m_schObject; }

private:
	SchObject_t m_schObject;
};


//----------------------------------------------------------------------------
// Purpose: Templatized function to use as a factory method for 
//			CSchemaSharedObject
//----------------------------------------------------------------------------
template<typename SchObject_t>
CSharedObject *CreateSchemaSharedObject()
{
	return new CSchemaSharedObject<SchObject_t>();
}
#define REG_SCHEMA_SHARED_OBJECT( schClass ) GCSDK::CSharedObject::RegisterFactory( schClass::k_iTable, GCSDK::CreateSchemaSharedObject<schClass> )

} // namespace GCSDK


#endif //SCHEMASHAREDOBJECT_H
