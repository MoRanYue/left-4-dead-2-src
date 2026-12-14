//====== Copyright © 1996-2004, Valve Corporation, All rights reserved. =======
//
// Purpose: Miscellaneous platform-specific code
//
//=============================================================================


#ifndef MISC_H
#define MISC_H

// Random number utilities
uint32 UNRandFast();
char CHRandFast();
void SetRandSeed( uint64 ulRandSeed );
uint64 GetRandSeed();
void RandMem(void *dest, int count);

bool IsVTTAccountName( const char *szAccountName );

float SafeCalcPct( uint64 ulNumerator, uint64 ulDenominator );

bool BRejectDueToBacklog( int nBacklogCur, int nBacklogThreshold, int nBacklogLimit, int iItem );

#define SAFE_CLOSE_HANDLE( x )   if ( INVALID_HANDLE_VALUE != ( x ) ) {  CloseHandle( x ); ( x ) = INVALID_HANDLE_VALUE; }
#define SAFE_DELETE( x )		 if ( NULL != ( x ) ) { delete ( x ); ( x ) = NULL; }
#define SAFE_CLOSE_HCONNECTION( x )   if ( 0 != ( x ) ) { CNet::BClose( ( x ) ); ( x ) = 0; }
#define SAFE_RELEASE( x )		if ( NULL != ( x ) ) { ( x )->Release(); x = NULL; }

#define DECLARE_STEAM_CLASS_SIMPLE( className, baseClassName ) \
	typedef baseClassName BaseClass; \
	typedef className ThisClass;	\

#define DECLARE_STEAM_CLASS_NOBASE( className ) \
	typedef className ThisClass;	\

#endif // MISC_H
