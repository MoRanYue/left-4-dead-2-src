//========= Copyright Valve Corporation, All rights reserved. ============//
//
// veh_crashlog.cpp -- in-process crash beacon for the self-built L4D2 bin.
//
// Purpose: install a vectored exception handler very early (tier0 DllMain) so
//          that first-chance faults which a breakpad/minidump handler swallows
//          are still recorded: exception code, faulting address resolved to
//          module+offset, and the raw call stack.  A minidump is written for
//          the first few fatal-looking faults.
//
//          For fatal-looking faults the stack is additionally symbolized with
//          dbghelp (module!function+offset [file:line]) using the PDBs that
//          run_sandbox.ps1 copies next to the executable into "symbols\".
//
// The handler never swallows the exception (EXCEPTION_CONTINUE_SEARCH), so
// engine behavior is unchanged.  Everything here sticks to kernel32 APIs and
// stack buffers so it is safe to run inside a faulting thread.
//
// Output:
//   <exe dir>\veh_crash.log                 (append-only text)
//   <exe dir>\veh_crash_<pid>_<n>.dmp       (dbghelp minidump, best effort)
//
//=============================================================================//

#include "pch_tier0.h"

#if defined( _WIN32 ) && !defined( STATIC_TIER0 )

#include <windows.h>
#include <dbghelp.h>

extern "C" void VEH_Install();

namespace
{

volatile LONG g_installed  = 0;
volatile LONG g_events     = 0;
volatile LONG g_inHandler  = 0;		// reentrancy guard
volatile LONG g_symState   = 0;		// 0 = untried, 1 = ready, -1 = unavailable
const LONG kMaxEvents      = 400;

typedef USHORT (WINAPI *RtlCaptureStackBackTrace_t)(ULONG FramesToSkip, ULONG FramesToCapture, PVOID *BackTrace, PULONG BackTraceHash);
typedef BOOL (WINAPI *MiniDumpWriteDump_t)(HANDLE hProcess, DWORD ProcessId, HANDLE hFile, int DumpType,
                                           PVOID ExceptionParam, PVOID UserStreamParam, PVOID CallbackParam);

typedef BOOL (WINAPI *SymInitialize_t)(HANDLE hProcess, PCSTR UserSearchPath, BOOL fInvadeProcess);
typedef BOOL (WINAPI *SymFromAddr_t)(HANDLE hProcess, DWORD64 Address, PDWORD64 Displacement, PSYMBOL_INFO Symbol);
typedef BOOL (WINAPI *SymGetLineFromAddr64_t)(HANDLE hProcess, DWORD64 dwAddr, PDWORD pdwDisplacement, PIMAGEHLP_LINE64 Line);
typedef DWORD (WINAPI *SymSetOptions_t)(DWORD SymOptions);
typedef DWORD64 (WINAPI *SymLoadModuleEx_t)(HANDLE hProcess, HANDLE hFile, PCSTR ImageName, PCSTR ModuleName,
                                            DWORD64 BaseOfDll, DWORD DllSize, PMODLOAD_DATA Data, DWORD Flags);

RtlCaptureStackBackTrace_t g_pfnCaptureStack = NULL;
MiniDumpWriteDump_t        g_pfnMiniDump     = NULL;
SymInitialize_t            g_pfnSymInitialize = NULL;
SymFromAddr_t              g_pfnSymFromAddr   = NULL;
SymGetLineFromAddr64_t     g_pfnSymGetLine   = NULL;
SymSetOptions_t            g_pfnSymSetOptions = NULL;
SymLoadModuleEx_t          g_pfnSymLoad      = NULL;

// DbgHelp only symbolizes modules that were loaded into its own list; with
// fInvadeProcess = FALSE we must SymLoadModuleEx each image whose frames we
// print.  Keep a tiny cache so each module is registered once.
const int kMaxSymModules = 64;
void *g_symModuleBases[ kMaxSymModules ] = { 0 };
volatile LONG g_symModuleCount = 0;

const ULONG kMinidumpNormal            = 0x00000000;
const ULONG kMinidumpWithUnloaded      = 0x00000020;
const ULONG kMinidumpWithThreadInfo    = 0x00001000;

const DWORD kSymUndName        = 0x00000002;
const DWORD kSymDeferredLoads  = 0x00000004;
const DWORD kSymLoadLines      = 0x00000010;
const DWORD kSymNoPrompts      = 0x80000000;

//--------------------------------------------------------- tiny text helpers
struct TextBuf
{
	char	buf[ 16384 ];
	int		len;

	TextBuf() : len( 0 ) { buf[ 0 ] = 0; }

	void Put( const char *p )
	{
		while ( p && *p && len < ( int )sizeof( buf ) - 1 )
			buf[ len++ ] = *p++;
		buf[ len ] = 0;
	}

	void PutChar( char c )
	{
		if ( len < ( int )sizeof( buf ) - 1 )
		{
			buf[ len++ ] = c;
			buf[ len ] = 0;
		}
	}

	void PutHex( DWORD v )
	{
		char tmp[ 16 ];
		int  n = 0;
		if ( !v )
		{
			Put( "0" );
			return;
		}
		while ( v && n < 16 )
		{
			DWORD d = v & 0xF;
			tmp[ n++ ] = ( char )( d < 10 ? ( '0' + d ) : ( 'a' + d - 10 ) );
			v >>= 4;
		}
		while ( n > 0 )
			PutChar( tmp[ --n ] );
	}

	void PutHex64( DWORD64 v )
	{
		PutHex( ( DWORD )( v >> 32 ) );
		// low part as 8 digits
		for ( int shift = 28; shift >= 0; shift -= 4 )
		{
			DWORD d = ( DWORD )( ( v >> shift ) & 0xF );
			PutChar( ( char )( d < 10 ? ( '0' + d ) : ( 'a' + d - 10 ) ) );
		}
	}

	void PutDec( DWORD v )
	{
		char tmp[ 16 ];
		int  n = 0;
		if ( !v )
		{
			PutChar( '0' );
			return;
		}
		while ( v && n < 16 )
		{
			tmp[ n++ ] = ( char )( '0' + ( v % 10 ) );
			v /= 10;
		}
		while ( n > 0 )
			PutChar( tmp[ --n ] );
	}
};

void AppendToFile( const char *path, const char *text, DWORD len )
{
	HANDLE h = CreateFileA( path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
	                        NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if ( h == INVALID_HANDLE_VALUE )
		return;
	DWORD written = 0;
	WriteFile( h, text, len, &written, NULL );
	CloseHandle( h );
}

void GetExeDir( char *out, DWORD cch )
{
	out[ 0 ] = 0;
	if ( !GetModuleFileNameA( NULL, out, cch ) )
		return;

	char *slash = out;
	char *p = out;
	while ( *p )
	{
		if ( *p == '\\' || *p == '/' )
			slash = p;
		++p;
	}
	if ( slash != out )
		*slash = 0;
}

void GetModuleBaseName( const void *addr, char *baseName, size_t cchBase, DWORD *pOffset )
{
	HMODULE hMod = NULL;
	char    path[ MAX_PATH ];
	baseName[ 0 ] = 0;
	if ( pOffset )
		*pOffset = 0;

	path[ 0 ] = 0;
	if ( GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                         ( LPCSTR )addr, &hMod ) && hMod )
	{
		GetModuleFileNameA( hMod, path, sizeof( path ) );
		const char *p = path;
		while ( *p )
		{
			if ( *p == '\\' || *p == '/' )
				baseName = ( char * )p + 1;
			++p;
		}
		if ( baseName[ 0 ] == 0 )
		{
			// no slash: copy whole path
			lstrcpynA( baseName, path, ( int )cchBase );
		}
		if ( pOffset )
			*pOffset = ( DWORD )( ( DWORD_PTR )addr - ( DWORD_PTR )hMod );
	}
}

void FormatModuleAndOffset( TextBuf &t, const void *addr )
{
	HMODULE hMod = NULL;
	char    path[ MAX_PATH ];
	char    baseName[ MAX_PATH ];
	DWORD   offs = 0;

	baseName[ 0 ] = 0;
	path[ 0 ] = 0;
	if ( GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                         ( LPCSTR )addr, &hMod ) && hMod )
	{
		GetModuleFileNameA( hMod, path, sizeof( path ) );
		const char *base = path;
		const char *q = path;
		while ( *q )
		{
			if ( *q == '\\' || *q == '/' )
				base = q + 1;
			++q;
		}
		lstrcpynA( baseName, base, sizeof( baseName ) );
		offs = ( DWORD )( ( DWORD_PTR )addr - ( DWORD_PTR )hMod );
		t.Put( baseName );
		t.Put( "+0x" );
		t.PutHex( offs );
	}
	else
	{
		t.Put( "<?>" );
	}
}

//--------------------------------------------------------------- dbghelp glue
bool EnsureSymbols()
{
	LONG state = g_symState;
	if ( state == 1 )
		return true;
	if ( state == -1 )
		return false;

	HMODULE hDbg = LoadLibraryA( "dbghelp.dll" );
	if ( !hDbg )
	{
		g_symState = -1;
		return false;
	}

	g_pfnSymInitialize = ( SymInitialize_t )GetProcAddress( hDbg, "SymInitialize" );
	g_pfnSymFromAddr   = ( SymFromAddr_t )GetProcAddress( hDbg, "SymFromAddr" );
	g_pfnSymGetLine    = ( SymGetLineFromAddr64_t )GetProcAddress( hDbg, "SymGetLineFromAddr64" );
	g_pfnSymSetOptions = ( SymSetOptions_t )GetProcAddress( hDbg, "SymSetOptions" );
	g_pfnSymLoad       = ( SymLoadModuleEx_t )GetProcAddress( hDbg, "SymLoadModuleEx" );

	if ( !g_pfnSymInitialize || !g_pfnSymFromAddr || !g_pfnSymGetLine || !g_pfnSymLoad )
	{
		g_symState = -1;
		return false;
	}

	if ( g_pfnSymSetOptions )
		g_pfnSymSetOptions( kSymUndName | kSymDeferredLoads | kSymLoadLines | kSymNoPrompts );

	// dbghelp searches PDBs through this semicolon-separated path.  The game
	// executable sits in the sandbox root while the DLLs it loads live in
	// "bin\" and "left4dead2\bin\"; run_sandbox.ps1 stages "<dir>\symbols".
	char dir[ MAX_PATH ];
	char search[ MAX_PATH * 4 ];
	GetExeDir( dir, sizeof( dir ) );
	search[ 0 ] = 0;

	char envPath[ MAX_PATH * 2 ];
	envPath[ 0 ] = 0;
	if ( GetEnvironmentVariableA( "L4D2_PDB_PATH", envPath, sizeof( envPath ) ) > 0 && envPath[ 0 ] )
	{
		lstrcpynA( search, envPath, sizeof( search ) );
		lstrcatA( search, ";" );
	}
	lstrcatA( search, dir );
	lstrcatA( search, ";" );
	lstrcatA( search, dir );
	lstrcatA( search, "\\symbols" );
	lstrcatA( search, ";" );
	lstrcatA( search, dir );
	lstrcatA( search, "\\bin\\symbols" );
	lstrcatA( search, ";" );
	lstrcatA( search, dir );
	lstrcatA( search, "\\left4dead2\\bin\\symbols" );

	// Invade the process so every loaded module gets registered with dbghelp;
	// without that SymFromAddr cannot resolve anything (we only call this on a
	// fatal-looking fault, so the upfront cost is acceptable).
	if ( !g_pfnSymInitialize( GetCurrentProcess(), search, TRUE ) )
	{
		// Fall back to a manual module list; EnsureModuleLoaded registers the
		// images we actually print.
		if ( !g_pfnSymInitialize( GetCurrentProcess(), search, FALSE ) )
		{
			g_symState = -1;
			return false;
		}
	}

	g_symState = 1;
	return true;
}

void EnsureModuleLoaded( const void *addr )
{
	HMODULE hMod = NULL;
	char    path[ MAX_PATH ];
	path[ 0 ] = 0;

	if ( !GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                          ( LPCSTR )addr, &hMod ) || !hMod )
		return;

	LONG count = g_symModuleCount;
	for ( LONG i = 0; i < count && i < kMaxSymModules; ++i )
	{
		if ( g_symModuleBases[ i ] == ( void * )hMod )
			return;
	}

	if ( count >= kMaxSymModules )
		return;

	if ( !GetModuleFileNameA( hMod, path, sizeof( path ) ) )
		return;

	// DllSize 0 lets dbghelp read the PE image and derive the extent itself.
	g_pfnSymLoad( GetCurrentProcess(), NULL, path, NULL, ( DWORD64 )( DWORD_PTR )hMod, 0, NULL, 0 );
	g_symModuleBases[ count ] = ( void * )hMod;
	InterlockedIncrement( &g_symModuleCount );
}

void FormatSymbolized( TextBuf &t, const void *addr )
{
	if ( !g_pfnSymFromAddr )
		return;

	EnsureModuleLoaded( addr );

	char buf[ sizeof( SYMBOL_INFO ) + MAX_SYM_NAME * sizeof( char ) ];
	SYMBOL_INFO *pSym = ( SYMBOL_INFO * )buf;
	ZeroMemory( pSym, sizeof( buf ) );
	pSym->SizeOfStruct = sizeof( SYMBOL_INFO );
	pSym->MaxNameLen   = MAX_SYM_NAME;

	DWORD64 disp = 0;
	if ( g_pfnSymFromAddr( GetCurrentProcess(), ( DWORD64 )( DWORD_PTR )addr, &disp, pSym ) )
	{
		t.Put( "  " );
		FormatModuleAndOffset( t, addr );
		t.Put( "  " );
		t.Put( pSym->Name );
		if ( disp )
		{
			t.Put( "+0x" );
			t.PutHex64( disp );
		}

		if ( g_pfnSymGetLine )
		{
			IMAGEHLP_LINE64 line;
			ZeroMemory( &line, sizeof( line ) );
			line.SizeOfStruct = sizeof( line );
			DWORD lineDisp = 0;
			if ( g_pfnSymGetLine( GetCurrentProcess(), ( DWORD64 )( DWORD_PTR )addr, &lineDisp, &line ) && line.FileName )
			{
				t.Put( " [" );
				t.Put( line.FileName );
				t.PutChar( ':' );
				t.PutDec( line.LineNumber );
				t.PutChar( ']' );
			}
		}
	}
}

void WriteMinidumpBestEffort( EXCEPTION_POINTERS *pInfo, DWORD eventNo )
{
	if ( !g_pfnMiniDump )
		return;

	char dir[ MAX_PATH ];
	char path[ MAX_PATH + 64 ];
	GetExeDir( dir, sizeof( dir ) );

	TextBuf t;
	t.Put( dir );
	t.PutChar( '\\' );
	t.Put( "veh_crash_" );
	t.PutDec( GetCurrentProcessId() );
	t.PutChar( '_' );
	t.PutDec( eventNo );
	t.Put( ".dmp" );

	HANDLE hFile = CreateFileA( t.buf, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS,
	                            FILE_ATTRIBUTE_NORMAL, NULL );
	if ( hFile == INVALID_HANDLE_VALUE )
		return;

	int type = ( int )( kMinidumpNormal | kMinidumpWithUnloaded | kMinidumpWithThreadInfo );
	g_pfnMiniDump( GetCurrentProcess(), GetCurrentProcessId(), hFile, type, pInfo, NULL, NULL );
	CloseHandle( hFile );
}

bool IsFatalLooking( DWORD code )
{
	switch ( code )
	{
	case 0xC0000005:	// access violation
	case 0xC000001D:	// illegal instruction
	case 0xC0000094:	// integer divide by zero
	case 0xC00000FD:	// stack overflow
	case 0xC0000096:	// privileged instruction
	case 0xC0000409:	// stack buffer overrun / fast fail
		return true;
	}
	return false;
}

LONG WINAPI VEH_Handler( EXCEPTION_POINTERS *pInfo )
{
	if ( !pInfo || !pInfo->ExceptionRecord )
		return EXCEPTION_CONTINUE_SEARCH;

	// A fault inside the handler itself must never recurse.
	if ( InterlockedExchange( &g_inHandler, 1 ) != 0 )
		return EXCEPTION_CONTINUE_SEARCH;

	const DWORD eventNo = ( DWORD )InterlockedIncrement( &g_events );
	if ( eventNo > ( DWORD )kMaxEvents )
	{
		InterlockedExchange( &g_inHandler, 0 );
		return EXCEPTION_CONTINUE_SEARCH;
	}

	EXCEPTION_RECORD *rec = pInfo->ExceptionRecord;

	char dir[ MAX_PATH ];
	char path[ MAX_PATH + 32 ];
	GetExeDir( dir, sizeof( dir ) );
	TextBuf t;
	t.Put( dir );
	t.PutChar( '\\' );
	t.Put( "veh_crash.log" );
	lstrcpynA( path, t.buf, sizeof( path ) );

	TextBuf e;
	e.Put( "[veh] #" );
	e.PutDec( eventNo );
	e.Put( " thread=0x" );
	e.PutHex( GetCurrentThreadId() );
	e.Put( " code=0x" );
	e.PutHex( rec->ExceptionCode );
	e.Put( " flags=0x" );
	e.PutHex( rec->ExceptionFlags );
	e.Put( " addr=0x" );
	e.PutHex( ( DWORD )( DWORD_PTR )rec->ExceptionAddress );
	e.Put( " at " );
	FormatModuleAndOffset( e, rec->ExceptionAddress );

	if ( rec->ExceptionCode == 0xC0000005 && rec->NumberParameters >= 2 )
	{
		e.Put( " av_type=" );
		e.PutDec( ( DWORD )rec->ExceptionInformation[ 0 ] );
		e.Put( " av_addr=0x" );
		e.PutHex( ( DWORD )( DWORD_PTR )rec->ExceptionInformation[ 1 ] );
	}
	e.PutChar( '\n' );

	if ( g_pfnCaptureStack )
	{
		void *frames[ 32 ];
		USHORT n = g_pfnCaptureStack( 0, 32, frames, NULL );
		for ( USHORT i = 0; i < n && i < 32; ++i )
		{
			e.Put( "  #" );
			e.PutDec( i );
			e.Put( " 0x" );
			e.PutHex( ( DWORD )( DWORD_PTR )frames[ i ] );
			e.Put( " " );
			FormatModuleAndOffset( e, frames[ i ] );
			e.PutChar( '\n' );
		}
	}
	e.PutChar( '\n' );

	AppendToFile( path, e.buf, ( DWORD )e.len );

	const bool fatal = IsFatalLooking( rec->ExceptionCode );

	// Symbolized view, only for fatal-looking faults (dbghelp allocates and is
	// too slow to run for every debugger print event).
	if ( fatal && EnsureSymbols() )
	{
		TextBuf s;
		s.Put( "[veh] #" );
		s.PutDec( eventNo );
		s.Put( " symbols:\n" );

		{
			HMODULE hDbg = GetModuleHandleA( "dbghelp.dll" );
			char dbgPath[ MAX_PATH ];
			dbgPath[ 0 ] = 0;
			if ( hDbg )
				GetModuleFileNameA( hDbg, dbgPath, sizeof( dbgPath ) );
			s.Put( "  dbghelp: " );
			s.Put( dbgPath[ 0 ] ? dbgPath : "(not loaded)" );
			s.Put( " g_symState=" );
			s.PutDec( ( DWORD )g_symState );
			s.PutChar( '\n' );
		}

		TextBuf line;
		line.Put( "  * " );
		line.PutHex( ( DWORD )( DWORD_PTR )rec->ExceptionAddress );
		FormatSymbolized( line, rec->ExceptionAddress );
		line.PutChar( '\n' );
		if ( line.len > 4 )
		{
			s.Put( line.buf );
			line.len = 0;
			line.buf[ 0 ] = 0;
		}
		else
		{
			line.len = 0;
			line.buf[ 0 ] = 0;
		}

		if ( g_pfnCaptureStack )
		{
			void *frames[ 32 ];
			USHORT n = g_pfnCaptureStack( 0, 32, frames, NULL );
			for ( USHORT i = 0; i < n && i < 32; ++i )
			{
				line.Put( "  #" );
				line.PutDec( i );
				line.Put( " 0x" );
				line.PutHex( ( DWORD )( DWORD_PTR )frames[ i ] );
				FormatSymbolized( line, frames[ i ] );
				line.PutChar( '\n' );
				s.Put( line.buf );
				line.len = 0;
				line.buf[ 0 ] = 0;
			}
		}
		s.PutChar( '\n' );
		AppendToFile( path, s.buf, ( DWORD )s.len );
	}

	if ( eventNo <= 3 && fatal )
	{
		if ( !g_pfnMiniDump )
		{
			HMODULE hDbg = LoadLibraryA( "dbghelp.dll" );
			if ( hDbg )
				g_pfnMiniDump = ( MiniDumpWriteDump_t )GetProcAddress( hDbg, "MiniDumpWriteDump" );
		}
		WriteMinidumpBestEffort( pInfo, eventNo );
	}

	InterlockedExchange( &g_inHandler, 0 );
	return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

extern "C" void VEH_Install()
{
	if ( InterlockedCompareExchange( &g_installed, 1, 0 ) != 0 )
		return;

	// Resolve the stack walker once; ntdll is always mapped.
	HMODULE hNtdll = GetModuleHandleA( "ntdll.dll" );
	if ( hNtdll )
		g_pfnCaptureStack = ( RtlCaptureStackBackTrace_t )GetProcAddress( hNtdll, "RtlCaptureStackBackTrace" );

	AddVectoredExceptionHandler( 1 /* first chance */, VEH_Handler );
}

#endif // _WIN32 && !STATIC_TIER0
