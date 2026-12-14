//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#ifndef DEFAULTGC_H
#define DEFAULTGC_H
#ifdef _WIN32
#pragma once
#endif

#include "gcsdk/gcsdk.h"
#include "gcsdk/gcbase.h"
#include "gcsdk/gcjob.h"

class CGCTerror : public GCSDK::CGCBase
{
public:
	CGCTerror( );
	virtual ~CGCTerror();

	virtual bool BInit( AppId_t unAppID, const char *pchAppPath, IGameCoordinatorHost *pHost );
	virtual void Uninit( );
	virtual bool BYieldingFinishStartup();
	virtual void YieldingGracefulShutdown();
	virtual bool BYieldingLoadSOCache( GCSDK::CSharedObjectCache *pSOCache ) { return true; }

	bool BReplyToMessage( GCSDK::CGCMsgBase &msgOut, const GCSDK::CGCMsgBase &msgIn );

	bool		 BAggregateGlobalStat( const char *pszName, int nValue );
	KeyValues	*GetKVGlobalStats() { return m_pKVMasterState; }

private:
	struct GlobalStatDef_t
	{
		const char *m_pszStatName;
		int		m_nDefault;
		int		m_nMinVal;
		int		m_nMaxVal;
		float	m_flRate;
	};

	static GlobalStatDef_t ms_GlobalStatDefs[];
	KeyValues *m_pKVMasterState;
};


//-----------------------------------------------------------------------------
// Purpose: A subclass of CGCJob that tracks the CGCTF object that the job
//			is running on
//-----------------------------------------------------------------------------
class CGCTerrorJob : public GCSDK::CGCJob
{
public:
	CGCTerrorJob( CGCTerror *pGC ) : CGCJob( pGC ), m_pGCTerror( pGC ) {}

protected:
	CGCTerror *m_pGCTerror;
};


#endif // DEFAULTGC_H
