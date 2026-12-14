//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: To accomplish X360 TCR 22, we need to call present ever 66msec
// at least during loading screens.	This amazing hack will do it
// by overriding the allocator to tick it every so often.
//
// $NoKeywords: $
//===========================================================================//

#include "loadscreenupdate.h"
#include "tier0/memalloc.h"
#include "tier1/delegates.h"
#include "tier0/threadtools.h"
#include "tier2/tier2.h"
#include "materialsystem/imaterialsystem.h"
#include "tier0/dbg.h"
#include "utlbuffer.h"
#include "stacktools.h"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"

#ifdef _X360

#define LOADING_UPDATE_INTERVAL 0.015f
#define UNINITIALIZED_LAST_TIME -1000.0f

//-----------------------------------------------------------------------------
// Used to tick the loading screen every so often
//-----------------------------------------------------------------------------
class CLoaderMemAlloc : public IMemAlloc
{
	// Methods of IMemAlloc
public:
	virtual void *Alloc( size_t nSize );
	virtual void *Realloc( void *pMem, size_t nSize );
	virtual void Free( void *pMem );
	DELEGATE_TO_OBJECT_2( void *,	Expand_NoLongerSupported, void *, size_t, m_pMemAlloc );
	virtual void *Alloc( size_t nSize, const char *pFileName, int nLine );
	virtual void *Realloc( void *pMem, size_t nSize, const char *pFileName, int nLine );
	virtual void  Free( void *pMem, const char *pFileName, int nLine );
	DELEGATE_TO_OBJECT_4( void*,	Expand_NoLongerSupported, void *, size_t, const char *, int, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1( size_t,	GetSize, void *, m_pMemAlloc );
	DELEGATE_TO_OBJECT_2V(			PushAllocDbgInfo, const char *, int, m_pMemAlloc );
	DELEGATE_TO_OBJECT_0V(			PopAllocDbgInfo, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1( int32,	CrtSetBreakAlloc, int32, m_pMemAlloc );
	DELEGATE_TO_OBJECT_2( int,		CrtSetReportMode, int, int, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1( int,		CrtIsValidHeapPointer, const void *, m_pMemAlloc );
	DELEGATE_TO_OBJECT_3( int,		CrtIsValidPointer, const void *, unsigned int, int, m_pMemAlloc );
	DELEGATE_TO_OBJECT_0( int,		CrtCheckMemory, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1( int,		CrtSetDbgFlag, int, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1V(			CrtMemCheckpoint, _CrtMemState *, m_pMemAlloc );
	DELEGATE_TO_OBJECT_0V(			DumpStats, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1V(			DumpStatsFileBase, const char *, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1( size_t,	ComputeMemoryUsedBy, const char *, m_pMemAlloc );
	DELEGATE_TO_OBJECT_2( void*,	CrtSetReportFile, int, void*, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1( void*,	CrtSetReportHook, void*, m_pMemAlloc );
	DELEGATE_TO_OBJECT_5( int,		CrtDbgReport, int, const char *, int, const char *, const char *, m_pMemAlloc );
	DELEGATE_TO_OBJECT_0( int,		heapchk, m_pMemAlloc );
	DELEGATE_TO_OBJECT_0( bool,		IsDebugHeap, m_pMemAlloc );
	DELEGATE_TO_OBJECT_2V(			GetActualDbgInfo, const char *&, int &, m_pMemAlloc );
	DELEGATE_TO_OBJECT_5V(			RegisterAllocation, const char *, int, size_t, size_t, unsigned, m_pMemAlloc );
	DELEGATE_TO_OBJECT_5V(			RegisterDeallocation, const char *, int, size_t, size_t, unsigned, m_pMemAlloc );
	DELEGATE_TO_OBJECT_0( int,		GetVersion, m_pMemAlloc );
	DELEGATE_TO_OBJECT_0V(			CompactHeap, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1( MemAllocFailHandler_t, SetAllocFailHandler, MemAllocFailHandler_t, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1V(			DumpBlockStats, void *, m_pMemAlloc );
#if defined( _MEMTEST )	
	DELEGATE_TO_OBJECT_2V(			SetStatsExtraInfo, const char *, const char *, m_pMemAlloc );
#endif
	DELEGATE_TO_OBJECT_0(size_t,	MemoryAllocFailed, m_pMemAlloc );
	DELEGATE_TO_OBJECT_0V(			CompactIncremental, m_pMemAlloc );
	DELEGATE_TO_OBJECT_1V(			OutOfMemory, size_t, m_pMemAlloc );

	virtual void *RegionAlloc( int region, size_t nSize );
	virtual void *RegionAlloc( int region, size_t nSize, const char *pFileName, int nLine );

	DELEGATE_TO_OBJECT_2V(			GlobalMemoryStatus, size_t *, size_t *, m_pMemAlloc );

	// Other public methods
public:
	CLoaderMemAlloc();
	void Start( MaterialNonInteractiveMode_t mode );
	void Stop();
	void Pause( bool bPause );

	// Check if we need to call swap. Do so if necessary.
	void CheckSwap( );

private:
	IMemAlloc	*m_pMemAlloc;
	bool		m_bPaused;
};


//-----------------------------------------------------------------------------
// Activate, deactivate loadermemalloc
//-----------------------------------------------------------------------------
static CLoaderMemAlloc s_LoaderMemAlloc;

void BeginLoadingUpdates( MaterialNonInteractiveMode_t mode )
{
	if ( IsX360() )
	{
		s_LoaderMemAlloc.Start( mode );
	}
}

void RefreshScreenIfNecessary()
{
	if ( IsX360() )
	{
		s_LoaderMemAlloc.CheckSwap();
	}
}

void PauseLoadingUpdates( bool bPause )
{
	if ( IsX360() )
	{
		s_LoaderMemAlloc.Pause( bPause );
	}
}

void EndLoadingUpdates()
{
	if ( IsX360() )
	{
		s_LoaderMemAlloc.Stop();
	}
}

static int LoadLibraryThreadFunc()
{
	RefreshScreenIfNecessary();
	return 15;
}


//-----------------------------------------------------------------------------
// Used to tick the loading screen every so often
//-----------------------------------------------------------------------------
CLoaderMemAlloc::CLoaderMemAlloc() 
{
	m_pMemAlloc = 0;
	m_bPaused = false;
}

void CLoaderMemAlloc::Start( MaterialNonInteractiveMode_t mode )
{
	AssertFatal( ThreadInMainThread() );
	if ( g_pMemAlloc == this || ( mode == MATERIAL_NON_INTERACTIVE_MODE_NONE ) )
		return;

	CMatRenderContextPtr pRenderContext( g_pMaterialSystem );
	pRenderContext->EnableNonInteractiveMode( mode );

	if ( mode == MATERIAL_NON_INTERACTIVE_MODE_STARTUP )
	{
		SetThreadedLoadLibraryFunc( LoadLibraryThreadFunc );
	}

	// NOTE: This is necessary to avoid a one-frame black flash
	// since Present is what copies the back buffer into the temp buffer
	if ( mode == MATERIAL_NON_INTERACTIVE_MODE_LEVEL_LOAD )
	{
		extern void V_RenderVGuiOnly( void );
		V_RenderVGuiOnly();
	}

	m_pMemAlloc = g_pMemAlloc;
	g_pMemAlloc = this;
	m_bPaused = false;
}

void CLoaderMemAlloc::Stop()
{
	AssertFatal( ThreadInMainThread() );

	if ( g_pMemAlloc != this )
		return;

	g_pMemAlloc = m_pMemAlloc;
	m_bPaused = false;

	CMatRenderContextPtr pRenderContext( g_pMaterialSystem );
	pRenderContext->EnableNonInteractiveMode( MATERIAL_NON_INTERACTIVE_MODE_NONE );
	SetThreadedLoadLibraryFunc( NULL );
}

void CLoaderMemAlloc::Pause( bool bPause )
{
	if ( g_pMemAlloc != this )
		return;

	m_bPaused = bPause;
}

//-----------------------------------------------------------------------------
// Check if we need to call swap. Do so if necessary.
//-----------------------------------------------------------------------------
void CLoaderMemAlloc::CheckSwap( )
{
	if ( g_pMemAlloc != this || m_bPaused )
		return;

	g_pMaterialSystem->RefreshFrontBufferNonInteractive();
}

//-----------------------------------------------------------------------------
// emergency jury rig printing to log call stacks and causes of allocations
//-----------------------------------------------------------------------------
#define EMERGENCY_MEMLOG_SIZE 32768

static char s_JuryRigMemLogRAM[EMERGENCY_MEMLOG_SIZE];
class CJuryRigMemLog : public CUtlBuffer
{
public:
	CJuryRigMemLog( const void* pBuffer, int size, int nFlags = 0 );

	bool PutOverflowThenLog( int nSize );

	void Excrete();

	static void DumpStackInfo();

	static CThreadFastMutex s_Mutex;
};

CThreadFastMutex CJuryRigMemLog::s_Mutex;

void CJuryRigMemLog::Excrete()
{
	int charsLeft = TellPut();
	int charsWrit = 0;
	while ( charsLeft > 0 )
	{
		int toWrite = min( 256, charsLeft );
		Msg( "%256s", static_cast<const char *>( Base() ) + charsWrit  );
		charsLeft -= toWrite;
		charsWrit += toWrite;
	}
	
	Clear();
}

bool CJuryRigMemLog::PutOverflowThenLog( int nSize )
{
	Excrete();
	return ( GetBytesRemaining() >= nSize );
}

CJuryRigMemLog g_JuryRigMemLog( s_JuryRigMemLogRAM, EMERGENCY_MEMLOG_SIZE,
						   CUtlBuffer::TEXT_BUFFER | CUtlBuffer::CONTAINS_CRLF | CUtlBuffer::AUTO_TABS_DISABLED );


void __cdecl FlushJuryRigMemLog() 
{
	g_JuryRigMemLog.Excrete();
}


CJuryRigMemLog::CJuryRigMemLog( const void* pBuffer, int size, int nFlags  )
	: CUtlBuffer( pBuffer, size, nFlags ) 
{
	SetUtlBufferOverflowFuncs( &CJuryRigMemLog::GetOverflow,
		&CJuryRigMemLog::PutOverflowThenLog );

	g_pMemAlloc->CrtSetDbgFlag( reinterpret_cast<int>(&FlushJuryRigMemLog) );
}

void CJuryRigMemLog::DumpStackInfo()
{
	void *pStackPointers[16];
	const int nStackDepth = GetCallStack( pStackPointers, 16, 1 );
	char buf[4096];
	TranslateStackInfo( pStackPointers, nStackDepth, buf, 4096, "\n", (TranslateStackInfo_StyleFlags_t)(TSISTYLEFLAG_MODULENAME | TSISTYLEFLAG_SYMBOLNAME | TSISTYLEFLAG_SHORTPATH | TSISTYLEFLAG_LINEANDOFFSET) );
	g_JuryRigMemLog.PutString( buf );
	g_JuryRigMemLog.PutChar( '\n' );
	g_JuryRigMemLog.PutChar( '\n' );
}


//-----------------------------------------------------------------------------
// Hook allocations, render when appropriate
//-----------------------------------------------------------------------------
void *CLoaderMemAlloc::Alloc( size_t nSize )
{
	CheckSwap();
	void *pRet = m_pMemAlloc->IndirectAlloc( nSize );
	AUTO_LOCK_FM( CJuryRigMemLog::s_Mutex );
	if ( CJuryRigMemLog::s_Mutex.GetDepth() < 2 )
	{
		g_JuryRigMemLog.Printf( "CLoaderMemAlloc::Alloc( %d ) returned %p\n", nSize, pRet );
		CJuryRigMemLog::DumpStackInfo();
	}
	return pRet;
}

void *CLoaderMemAlloc::Realloc( void *pMem, size_t nSize )
{
	CheckSwap();
	void *pRet = m_pMemAlloc->Realloc( pMem, nSize );
	AUTO_LOCK_FM( CJuryRigMemLog::s_Mutex );
	if ( CJuryRigMemLog::s_Mutex.GetDepth() < 2 )
	{
		g_JuryRigMemLog.Printf( "CLoaderMemAlloc::Realloc( %p, %d ) returned %p\n", 
			pMem, nSize, pRet );
		CJuryRigMemLog::DumpStackInfo();
	}
	return pRet;
}

void CLoaderMemAlloc::Free( void *pMem )
{
	CheckSwap();
	AUTO_LOCK_FM( CJuryRigMemLog::s_Mutex );
	if ( CJuryRigMemLog::s_Mutex.GetDepth() < 2 )
	{
		g_JuryRigMemLog.Printf( "CLoaderMemAlloc::Free( %p )\n", 
			pMem );
		CJuryRigMemLog::DumpStackInfo();
	}
	m_pMemAlloc->Free( pMem );
}

void *CLoaderMemAlloc::Alloc( size_t nSize, const char *pFileName, int nLine )
{
	CheckSwap();
	void *pRet = m_pMemAlloc->IndirectAlloc( nSize, pFileName, nLine );
	AUTO_LOCK_FM( CJuryRigMemLog::s_Mutex );
	if ( CJuryRigMemLog::s_Mutex.GetDepth() < 2 )
	{
		g_JuryRigMemLog.Printf( "CLoaderMemAlloc::Alloc( %d, %s, %d ) returned %p\n", 
			nSize, pFileName, nLine, pRet );
		CJuryRigMemLog::DumpStackInfo();
	}
	return pRet;
}

void *CLoaderMemAlloc::Realloc( void *pMem, size_t nSize, const char *pFileName, int nLine )
{
	CheckSwap();
	void *pRet = m_pMemAlloc->Realloc( pMem, nSize, pFileName, nLine );
	AUTO_LOCK_FM( CJuryRigMemLog::s_Mutex );
	if ( CJuryRigMemLog::s_Mutex.GetDepth() < 2 )
	{
		g_JuryRigMemLog.Printf( "CLoaderMemAlloc::Realloc( %p, %s, %d ) returned %p\n", 
			pMem, nSize, pFileName, nLine, pRet );
		CJuryRigMemLog::DumpStackInfo();
	}
	return pRet;
}

void  CLoaderMemAlloc::Free( void *pMem, const char *pFileName, int nLine )
{
	CheckSwap();
	AUTO_LOCK_FM( CJuryRigMemLog::s_Mutex );
	if ( CJuryRigMemLog::s_Mutex.GetDepth() < 2 )
	{
		g_JuryRigMemLog.Printf( "CLoaderMemAlloc::Free( %d, %s, %d )\n", 
			pMem, pFileName, nLine );
		CJuryRigMemLog::DumpStackInfo();
	}
	m_pMemAlloc->Free( pMem, pFileName, nLine );
}

void *CLoaderMemAlloc::RegionAlloc( int region, size_t nSize )
{
	CheckSwap();
	void *pRet = m_pMemAlloc->RegionAlloc( region, nSize );
	AUTO_LOCK_FM( CJuryRigMemLog::s_Mutex );
	if ( CJuryRigMemLog::s_Mutex.GetDepth() < 2 )
	{
		g_JuryRigMemLog.Printf( "CLoaderMemAlloc::RegionAlloc( %d, %d ) returned %p\n", 
			region, nSize, pRet );
		CJuryRigMemLog::DumpStackInfo();
	}
	return pRet;
}

void *CLoaderMemAlloc::RegionAlloc( int region, size_t nSize, const char *pFileName, int nLine )
{
	CheckSwap();
	void *pRet = m_pMemAlloc->RegionAlloc( region, nSize, pFileName, nLine );
	AUTO_LOCK_FM( CJuryRigMemLog::s_Mutex );
	if ( CJuryRigMemLog::s_Mutex.GetDepth() < 2 )
	{
		g_JuryRigMemLog.Printf( "CLoaderMemAlloc::RegionAlloc( %d, %d, %s, %d ) returned %p\n", 
			region, nSize, pFileName, nLine, pRet );
		CJuryRigMemLog::DumpStackInfo();
	}
	return pRet;
}

#endif // _X360

