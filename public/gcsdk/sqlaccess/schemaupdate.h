//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Contains the job that's responsible for updating the database schema
//
//=============================================================================
#ifndef UPDATESCHEMA_H
#define UPDATESCHEMA_H
#ifdef _WIN32
#pragma once
#endif

namespace GCSDK
{
typedef CUtlMap<const char *,CRecordInfo *> CMapPRecordInfo;

enum EConversionMode
{
	k_EConversionModeInspectOnly,
	k_EConversionModeConvertSafe,
	k_EConversionModeConvertIrreversible
};

class CSchemaUpdate : public CRefCount
{
public:
	CSchemaUpdate();

	void AddRecordInfoDesired( CRecordInfo *pRecordInfo );
	void AddFTSInfo( const CFTSCatalogInfo &refFTSInfo );
	void AddTriggerInfos( const CUtlVector< CTriggerInfo > &refTriggerInfo );

	// input parameters
	CMapPRecordInfo m_mapPRecordInfoDesired;
	EConversionMode m_eConversionMode;
	CUtlLinkedList< CFTSCatalogInfo > m_listFTSCatalogInfo;
	CUtlVector< CTriggerInfo > m_vecTriggerInfo;

	// output parameters
	bool m_bConversionNeeded;
	bool m_bSkippedAChange;
	int	 m_cTablesDesiredMissing;
	int	 m_cTablesActualDifferent;
	int	 m_cTablesActualUnknown;
	int	 m_cTablesNeedingChange;
	int	 m_cColumnsDesiredMissing;
	int	 m_cColumnsActualDifferent;
	int	 m_cColumnsActualUnknown;

	CFmtStr1024 m_sDetail;

private:
	virtual ~CSchemaUpdate();
};

// --------------------------------------------------------------------------

class CJobUpdateSchema : public CGCJob
{
public:
	CJobUpdateSchema( CGCBase *pGC, int iTableCount ) : CGCJob( pGC ), m_mapSQLTypeToEType( DefLessFunc(int) ), m_iTableCount( iTableCount ) { }
	bool BYieldingRunJob( void * );
private:
	bool BYieldingUpdateSchema( ESchemaCatalog eCatalog );
	SQLRETURN YieldingEnsureDatabaseSchemaCorrect( ESchemaCatalog eSchemaCatalog, CSchemaUpdate *pSchemaUpdate );


	EGCSQLType GetEGCSQLTypeForMSSQLType( int nType );
	bool YieldingBuildTypeMap();
	SQLRETURN YieldingGetSchemaID( int *pSchemaID );
	SQLRETURN YieldingGetRecordInfoForAllTables( int nSchemaID, CMapPRecordInfo &mapPRecordInfo );
	SQLRETURN YieldingGetColumnInfoForTable( CMapPRecordInfo &mapPRecordInfo, int nTableID, const char *pchTableName );
	SQLRETURN YieldingGetTableFKConstraints( CRecordInfo *pRecordInfo );
	SQLRETURN YieldingGetColumnIndexes( CRecordInfo *pRecordInfo );
	SQLRETURN YieldingGetTriggers( ESchemaCatalog eSchemaCatalog, int nSchemaID, CUtlVector< CTriggerInfo > &vecTriggerInfo );
	SQLRETURN YieldingCreateTable( CRecordInfo *pRecordInfo );
	SQLRETURN YieldingAddIndex( CRecordInfo *pRecordInfo, const CColumnInfo *pColumnInfo );
	SQLRETURN YieldingAddIndex( CRecordInfo *pRecordInfo, const FieldSet_t &refFields );
	SQLRETURN YieldingRemoveIndex( CRecordInfo *pRecordInfo, const CColumnInfo *pColumnInfo );
	SQLRETURN YieldingAlterTableAddColumn( CRecordInfo *pRecordInfo, const CColumnInfo *pColumnInfo );
	SQLRETURN YieldingAddConstraint( CRecordInfo *pRecordInfo, const CColumnInfo *pColumnInfo, int nColFlagConstraint );
	SQLRETURN YieldingRemoveConstraint( CRecordInfo *pRecordInfo, const CColumnInfo *pColumnInfo, int nColFlagConstraint );
	SQLRETURN YieldingChangeColumnTypeOrLength( CRecordInfo *pRecordInfo, const CColumnInfo *pColumnInfoDesired );
	SQLRETURN YieldingChangeColumnProperties( CRecordInfo *pRecordInfo, const CColumnInfo *pColumnInfoActual, const CColumnInfo *pColumnInfoDesired );
	SQLRETURN YieldingCreateTrigger( CTriggerInfo &refTriggerInfo );
	SQLRETURN YieldingDropTrigger( CTriggerInfo &refTriggerInfo );

	CUtlMap<int,EGCSQLType> m_mapSQLTypeToEType;
	int m_iTableCount;
};


} // namespace GCSDK
#endif // UPDATESCHEMA_H
