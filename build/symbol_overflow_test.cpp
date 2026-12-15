// Direct regression test for the "CUtlRBTree overflow!" symbol-pool bug.
// Inserts 70,000 unique strings (old 16-bit UtlSymId_t limit was 65,534) into
// CUtlSymbolTable and exercises the global CUtlSymbol table as well.
#include "tier1/utlsymbol.h"
#include <stdio.h>
#include <string.h>

int main()
{
	const int N = 70000;
	CUtlSymbolTable table( 0, 16 );
	char buf[64];
	for ( int i = 0; i < N; ++i )
	{
		sprintf( buf, "symbol_pool_test_%d", i );
		CUtlSymbol s = table.AddString( buf );
		if ( !s.IsValid() )
		{
			printf( "INVALID at %d\n", i );
			return 1;
		}
		if ( i == 0 || i == 12345 || i == 65533 || i == 65534 || i == 65535 || i == 69999 )
		{
			const char *back = table.String( s );
			if ( strcmp( back, buf ) != 0 )
			{
				printf( "MISMATCH at %d: %s\n", i, back );
				return 2;
			}
		}
	}
	printf( "table_symbols=%d\n", table.GetNumStrings() );

	CUtlSymbol g1( "global_symbol_test_one" );
	CUtlSymbol g2( "global_symbol_test_one" );
	CUtlSymbol g3( "global_symbol_test_two" );
	printf( "sizeof_CUtlSymbol=%u sizeof_UtlSymId_t=%u\n", (unsigned)sizeof(CUtlSymbol), (unsigned)sizeof(UtlSymId_t) );
	printf( "global_valid=%d global_roundtrip=%d global_dedup=%d global_distinct=%d\n",
		(int)g1.IsValid(), (int)( strcmp( g1.String(), "global_symbol_test_one" ) == 0 ),
		(int)( g1 == g2 ), (int)( g1 != g3 ) );
	return ( table.GetNumStrings() == N && g1.IsValid() && strcmp( g1.String(), "global_symbol_test_one" ) == 0 && g1 == g2 && g1 != g3 ) ? 0 : 3;
}
