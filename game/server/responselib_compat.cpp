//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: ABI compatibility shim for the VS2010-built prebuilt library
//			lib/public/responselib.lib.
//
//=============================================================================//

#include "cbase.h"

#include <typeinfo>

//-----------------------------------------------------------------------------
// lib/public/responselib.lib is a Visual Studio 2010 build.  rr2::ICriterionFunctor::
// TypeError() inside it calls the VS2010 spelling of type_info::name():
//
//		char const * __thiscall type_info::name( __type_info_node * ) const
//		decorated: ?name@type_info@@QBEPBDPAU__type_info_node@@@Z
//
// That overload was removed when type_info moved into the UCRT (VS2015+); the current
// header only advertises the standard zero-argument name().  Without this shim the link
// fails with
//
//		error LNK2019: unresolved external symbol
//			"char const * __thiscall type_info::name(struct __type_info_node *)const "
//		referenced in
//			"bool __thiscall rr2::ICriterionFunctor::TypeError(unsigned char const &)"
//
// The removed overload was __thiscall, took one 4-byte pointer and cleaned the stack, which
// is exactly this shim's calling convention, so the existing call site keeps a valid stack
// layout.  The body forwards to the current name(), which is inline in vcruntime_typeinfo.h
// and returns __std_type_info_name( &_Data, &__type_info_root_node ) -- the implementation
// the removed overload had -- so the returned string is identical.
//
// /alternatename, injected through the pragma below, resolves the stale decorated name from
// responselib.obj to the shim.  Only responselib.lib references this symbol, so no other
// prebuilt library is affected.
//-----------------------------------------------------------------------------

class TypeInfoNameCompat
{
public:
	const char *name( void *pNode ) const;
};

const char *TypeInfoNameCompat::name( void * /*pNode*/ ) const
{
	return reinterpret_cast< const type_info * >( this )->name();
}

#pragma comment( linker, "/alternatename:?name@type_info@@QBEPBDPAU__type_info_node@@@Z=?name@TypeInfoNameCompat@@QBEPBDPAX@Z" )
