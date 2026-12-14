// crcdump.cpp - dump an ordered SendTable list from a running Source-engine process
// and compute the same CRC that SendTable_ComputeCRC() produces (engine/dt_send_eng.cpp).
//
// Usage: crcdump.exe <pid> <module-substring>
//
// It looks for the global CUtlVector<SendTable*> g_SendTables in the module image:
//   CUtlVector: +0 m_pMemory, +4 m_nAllocationCount, +8 m_nGrowSize, +12 m_Size, +16 m_pElements
// and then reads the element array (on the heap) to get the registration order.

#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <set>

#pragma comment(lib, "psapi.lib")

static const uint32_t kPropStride = 84;
static const uint32_t kMaxTables = 4096;

static uint32_t CRCTable[256];
static void CRCInitTable()
{
	for ( uint32_t i = 0; i < 256; i++ )
	{
		uint32_t c = i;
		for ( int k = 0; k < 8; k++ )
			c = ( c & 1 ) ? ( 0xEDB88320u ^ ( c >> 1 ) ) : ( c >> 1 );
		CRCTable[i] = c;
	}
}
static uint32_t CRC32_Buf( uint32_t crc, const void *p, size_t n )
{
	const unsigned char *b = (const unsigned char *)p;
	for ( size_t i = 0; i < n; i++ )
		crc = CRCTable[( crc ^ b[i] ) & 0xFF] ^ ( crc >> 8 );
	return crc;
}

struct Reader
{
	HANDLE hProc = NULL;
	bool Read( uint32_t addr, void *dst, size_t n )
	{
		SIZE_T got = 0;
		if ( !ReadProcessMemory( hProc, (LPCVOID)(uintptr_t)addr, dst, n, &got ) || got != n )
			return false;
		return true;
	}
	bool ReadStr( uint32_t addr, std::string &out )
	{
		char buf[256] = {0};
		if ( !Read( addr, buf, sizeof(buf) - 1 ) )
			return false;
		buf[sizeof(buf) - 1] = 0;
		out = buf;
		return !out.empty();
	}
};

static bool PrintableName( const std::string &s )
{
	if ( s.size() < 2 || s.size() > 120 )
		return false;
	for ( unsigned char c : s )
		if ( c < 32 || c > 126 )
			return false;
	return true;
}

static bool g_dump = false;

struct SendTableInfo
{
	uint32_t addr = 0;
	uint32_t nProps = 0;
	uint32_t propsPtr = 0;
	std::string name;
};

// Validate one SendTable pointer (struct read from the module image if inside it,
// otherwise via ReadProcessMemory).
static bool ReadSendTable( Reader &rd, uint32_t addr, uint32_t modBase, uint32_t modSize,
						   const std::vector<uint8_t> &img, SendTableInfo &out, bool requireDT = true )
{
	uint8_t st[20] = {0};
	if ( addr >= modBase && addr + sizeof(st) <= modBase + modSize )
		memcpy( st, &img[addr - modBase], sizeof(st) );
	else if ( !rd.Read( addr, st, sizeof(st) ) )
		return false;

	memcpy( &out.propsPtr, st + 0, 4 );
	memcpy( &out.nProps, st + 4, 4 );
	uint32_t namePtr = 0;
	memcpy( &namePtr, st + 8, 4 );

	if ( out.nProps > kMaxTables || namePtr == 0 )
		return false;
	if ( !rd.ReadStr( namePtr, out.name ) || !PrintableName( out.name ) )
		return false;
	if ( requireDT && out.name.rfind( "DT_", 0 ) != 0 )
		return false;
	out.addr = addr;
	return true;
}

static bool ReadProp( Reader &rd, uint32_t addr, uint32_t modBase, uint32_t modSize,
					  const std::vector<uint8_t> &img, uint8_t *out, size_t n )
{
	if ( addr >= modBase && addr + n <= modBase + modSize )
	{
		memcpy( out, &img[addr - modBase], n );
		return true;
	}
	return rd.Read( addr, out, n );
}

// Compute SendTable_ComputeCRC() over the ordered list.
static bool ComputeCRC( Reader &rd, uint32_t modBase, uint32_t modSize,
						const std::vector<uint8_t> &img,
						const std::vector<uint32_t> &tables, uint32_t &crcOut )
{
	uint32_t crc = 0xFFFFFFFFu;
	std::set<std::string> names;

	for ( uint32_t taddr : tables )
	{
		SendTableInfo st;
		if ( !ReadSendTable( rd, taddr, modBase, modSize, img, st ) )
		{
			printf( "CRCDBG: ReadSendTable failed addr=0x%08X\n", taddr );
			return false;
		}
		if ( !names.insert( st.name ).second )
		{
			printf( "CRCDBG: duplicate table %s\n", st.name.c_str() );
			return false;
		}

		crc = CRC32_Buf( crc, st.name.c_str(), st.name.size() );
		uint32_t nProps = st.nProps;
		if ( g_dump ) printf( "T\t%s\t%u\n", st.name.c_str(), st.nProps );
		crc = CRC32_Buf( crc, &nProps, 4 );

		for ( uint32_t i = 0; i < st.nProps; i++ )
		{
			uint32_t paddr = st.propsPtr + i * kPropStride;
			uint8_t prop[kPropStride] = {0};
			if ( !ReadProp( rd, paddr, modBase, modSize, img, prop, kPropStride ) )
			{
				printf( "CRCDBG: ReadProp failed table=%s i=%u paddr=0x%08X propsPtr=0x%08X\n", st.name.c_str(), i, paddr, st.propsPtr );
				return false;
			}

			uint32_t type = 0, namePtr = 0, flags = 0, dtPtr = 0, excludePtr = 0, elems = 0, bits = 0;
			float low = 0.f, high = 0.f;
			memcpy( &type, prop + 8, 4 );
			memcpy( &bits, prop + 12, 4 );
			memcpy( &low, prop + 16, 4 );
			memcpy( &high, prop + 20, 4 );
			memcpy( &elems, prop + 32, 4 );
			memcpy( &excludePtr, prop + 40, 4 );
			memcpy( &namePtr, prop + 48, 4 );
			memcpy( &flags, prop + 60, 4 );
			memcpy( &dtPtr, prop + 72, 4 );

			std::string pname;
			if ( !rd.ReadStr( namePtr, pname ) || pname.empty() || pname.size() > 200 )
			{
				printf( "CRCDBG: prop name failed table=%s i=%u namePtr=0x%08X\n", st.name.c_str(), i, namePtr );
				return false;
			}

			crc = CRC32_Buf( crc, &type, 4 );
			crc = CRC32_Buf( crc, pname.c_str(), pname.size() );
			crc = CRC32_Buf( crc, &flags, 4 );

			std::string extra;
			if ( type == 6 /* DPT_DataTable */ )
			{
				SendTableInfo nested;
				if ( !ReadSendTable( rd, dtPtr, modBase, modSize, img, nested, false ) )
				{
					printf( "CRCDBG: nested failed table=%s i=%u dtPtr=0x%08X pname=%s type=%u bits=%u elems=%u excl=0x%08X low=%g high=%g\n", st.name.c_str(), i, dtPtr, pname.c_str(), type, bits, elems, excludePtr, low, high );
					return false;
				}
				crc = CRC32_Buf( crc, nested.name.c_str(), nested.name.size() );
				extra = nested.name;
			}
			else if ( excludePtr != 0 )
			{
				std::string ex;
				if ( !rd.ReadStr( excludePtr, ex ) || ex.empty() )
				{
					printf( "CRCDBG: exclude failed table=%s i=%u excludePtr=0x%08X pname=%s\n", st.name.c_str(), i, excludePtr, pname.c_str() );
					return false;
				}
				crc = CRC32_Buf( crc, ex.c_str(), ex.size() );
				extra = "EX:" + ex;
			}
			else if ( type == 5 /* DPT_Array */ )
			{
				crc = CRC32_Buf( crc, &elems, 4 );
				extra = "ARR";
			}
			else
			{
				crc = CRC32_Buf( crc, &low, 4 );
				crc = CRC32_Buf( crc, &high, 4 );
				crc = CRC32_Buf( crc, &bits, 4 );
				extra = "-";
			}
			if ( g_dump )
				printf( "P\t%s\t%u\t%u\t%u\t%u\t%.9g\t%.9g\t%s\n", pname.c_str(), type, bits, flags, elems, low, high, extra.c_str() );
		}
	}

	crcOut = crc ^ 0xFFFFFFFFu;
	return true;
}

int main( int argc, char **argv )
{
	for ( int a = 1; a < argc; a++ ) if ( strcmp( argv[a], "--dump" ) == 0 ) g_dump = true;
	if ( argc < 3 )
	{
		printf( "usage: %s <pid> <module-substring>\n", argv[0] );
		return 2;
	}
	CRCInitTable();

	uint32_t pid = (uint32_t)atoi( argv[1] );
	const char *want = argv[2];

	HANDLE snap = CreateToolhelp32Snapshot( TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid );
	if ( snap == INVALID_HANDLE_VALUE )
	{
		printf( "snapshot failed\n" );
		return 3;
	}
	MODULEENTRY32 me = { sizeof(me) };
	uint32_t modBase = 0, modSize = 0;
	std::string modName;
	if ( Module32First( snap, &me ) )
	{
		do
		{
			std::string name = me.szModule;
			for ( auto &c : name ) c = (char)tolower( (unsigned char)c );
			if ( name.find( want ) != std::string::npos )
			{
				modBase = (uint32_t)(uintptr_t)me.modBaseAddr;
				modSize = me.modBaseSize;
				modName = me.szModule;
				break;
			}
		} while ( Module32Next( snap, &me ) );
	}
	CloseHandle( snap );
	if ( !modBase )
	{
		printf( "module '%s' not found in pid %u\n", want, pid );
		return 3;
	}

	HANDLE hProc = OpenProcess( PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid );
	if ( !hProc )
	{
		printf( "OpenProcess failed %lu\n", GetLastError() );
		return 3;
	}

	Reader rd;
	rd.hProc = hProc;

	std::vector<uint8_t> img( modSize );
	{
		size_t done = 0;
		while ( done < modSize )
		{
			size_t chunk = (modSize - done > 0x10000) ? 0x10000 : (modSize - done);
			SIZE_T got = 0;
			if ( !ReadProcessMemory( hProc, (LPCVOID)(uintptr_t)(modBase + done), &img[done], chunk, &got ) || got == 0 )
				memset( &img[done], 0, chunk );
			else if ( got < chunk )
				memset( &img[done + got], 0, chunk - got );
			done += chunk;
		}
	}

	printf( "pid=%u module=%s base=0x%08X size=0x%X\n", pid, modName.c_str(), modBase, modSize );

	int found = 0;
	int nFiltered = 0, bestValid = 0; uint32_t bestOff = 0;
	for ( uint32_t off = 0; off + 20 <= modSize; off += 4 )
	{
		uint32_t pMem = 0, alloc = 0, grow = 0, size = 0, pElems = 0;
		memcpy( &pMem, &img[off + 0], 4 );
		memcpy( &alloc, &img[off + 4], 4 );
		memcpy( &grow, &img[off + 8], 4 );
		memcpy( &size, &img[off + 12], 4 );
		memcpy( &pElems, &img[off + 16], 4 );

		if ( off == 0x692230 )
		{
			printf( "DBG off=0x692230 pMem=0x%08X alloc=%u size=%u pElems=0x%08X\n", pMem, alloc, size, pElems );
			uint32_t first = 0;
			bool okr = rd.Read( pElems, &first, 4 );
			printf( "  readFirst=%d first=0x%08X\n", okr ? 1 : 0, first );
			uint8_t st[20] = {0};
			bool ok2 = rd.Read( first, st, 20 );
			uint32_t np = 0, nptr = 0;
			if ( ok2 ) { memcpy( &np, st + 4, 4 ); memcpy( &nptr, st + 8, 4 ); }
			std::string nm;
			bool ok3 = ok2 ? rd.ReadStr( nptr, nm ) : false;
			printf( "  readStruct=%d nProps=%u namePtr=0x%08X readName=%d name=%s\n", ok2 ? 1 : 0, np, nptr, ok3 ? 1 : 0, nm.c_str() );
		}
		if ( size < 100 || size > kMaxTables || alloc < size || alloc > 100000 )
			continue;
		if ( pElems == 0 || pMem == 0 )
			continue;

		nFiltered++;
		std::vector<uint32_t> tables( size );
		if ( !rd.Read( pElems, tables.data(), size * 4 ) )
			continue;

		if ( off == 0x692230 )
			printf( "DBG2 vecOk=1 size=%u tables0=0x%08X tables1=0x%08X\n", size, tables[0], tables[1] );
		uint32_t valid = 0;
		std::set<std::string> names;
		bool ok = true;
		for ( uint32_t i = 0; i < size; i++ )
		{
			SendTableInfo st;
			if ( off == 0x692230 && i < 3 ) { SendTableInfo dd; bool dok = ReadSendTable( rd, tables[i], modBase, modSize, img, dd ); printf( "DBG3 i=%u addr=0x%08X ok=%d name=%s\n", i, tables[i], dok ? 1 : 0, dd.name.c_str() ); } if ( ReadSendTable( rd, tables[i], modBase, modSize, img, st ) && names.insert( st.name ).second )
				valid++;
			else
			{
				if ( valid >= 20 )
				{
					for ( uint32_t k = 20; k < size && k < 44; k++ )
					{
						uint8_t raw[20] = {0};
						bool rr = rd.Read( tables[k], raw, sizeof(raw) );
						uint32_t np = 0, nptr = 0;
						if ( rr ) { memcpy( &np, raw + 4, 4 ); memcpy( &nptr, raw + 8, 4 ); }
						std::string nm;
						rd.ReadStr( nptr, nm );
						printf( "    [%u] ptr=0x%08X read=%d nProps=%u name=%s\n", k, tables[k], rr ? 1 : 0, np, nm.c_str() );
					}
				}
				if ( valid >= 20 )
					printf( "  fail i=%u ptr=0x%08X\n", i, tables[i] );
				ok = false;
				break;
			}
		}
		if ( off == 0x692230 ) printf( "DBG4 off=0x692230 valid=%u ok=%d names=%u\n", valid, ok ? 1 : 0, (unsigned)names.size() );
		if ( !ok )
		{
			if ( valid > (uint32_t)bestValid ) { bestValid = (int)valid; bestOff = off; }
			if ( valid >= 3 && found < 40 )
				printf( "  miss off=0x%06X size=%u valid=%u pMem=0x%08X pElems=0x%08X\n",
						off, size, valid, pMem, pElems );
			continue;
		}

		uint32_t crc = 0;
		if ( !ComputeCRC( rd, modBase, modSize, img, tables, crc ) )
			continue;

		SendTableInfo first, last;
		ReadSendTable( rd, tables.front(), modBase, modSize, img, first );
		ReadSendTable( rd, tables.back(), modBase, modSize, img, last );

		printf( "candidate off=0x%06X size=%u crc=0x%08X first=%s last=%s\n",
				off, size, crc, first.name.c_str(), last.name.c_str() );
		found++;
	}

	CloseHandle( hProc );
	if ( !found )
	{
		printf( "no g_SendTables candidate found (filtered=%d bestValid=%d bestOff=0x%06X)\n", nFiltered, bestValid, bestOff );
		return 1;
	}
	return 0;
}
