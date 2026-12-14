//===== Copyright © 1996-2009, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
// $NoKeywords: $
//===========================================================================//

#ifndef BITTOOLS_H
#define BITTOOLS_H
#ifdef _WIN32
#pragma once
#endif

namespace bittools
{
	template<int N, int C = 0>
	struct RecurseBit
	{
		enum {result = RecurseBit<N/2, C+1>::result};
	};
	
	template<int C>
	struct RecurseBit<0, C>
	{
		enum {result = C};
	};
	
	template<int N, int C = 1>
	struct RecursePow2
	{
		enum {result = RecursePow2<N/2, C*2>::result};
	};

	template<int C>
	struct RecursePow2<0, C>
	{
		enum {result = C};
	};
	
}

// At compile time
#define ROUND_TO_POWER_OF_2( n ) ( bittools::RecursePow2< (n) - 1 >::result )
#define MINIMUM_BITS_NEEDED( n ) ( bittools::RecurseBit< (n) - 1 >::result )

// At run time
inline unsigned RoundToPowerOf2( unsigned v )
{
	// compute the next highest power of 2 of 32-bit v

	v--;
	v |= v >> 1;
	v |= v >> 2;
	v |= v >> 4;
	v |= v >> 8;
	v |= v >> 16;
	v++;

	v += (v == 0); // 0 returns 1

	return v;
}

#endif //BITTOOLS_H

