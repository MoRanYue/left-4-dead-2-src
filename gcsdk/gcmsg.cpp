//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Holds function bodies for GCSDK
//
//=============================================================================

#include "stdafx.h"
#include "gcmsg.h"

namespace GCSDK
{

const char *GCMsgHdr_t::GetHeaderDescription( )
{
	char *pBuf = GetPchTempTextBuffer();
	Q_snprintf( pBuf, GetCchTempTextBuffer(), "gc msg %s, SteamID %llu", PchMsgNameFromEMsg( m_eMsg ), m_ulSteamID );
	return pBuf;
}

const char *GCMsgHdrEx_t::GetHeaderDescription( )
{
	char *pBuf = GetPchTempTextBuffer();
	Q_snprintf( pBuf, GetCchTempTextBuffer(), "gc msg %s, SteamID %llu, version %hd, job source %llu, job target %llu", PchMsgNameFromEMsg( m_eMsg ), m_ulSteamID, m_nHdrVersion, m_JobIDSource, m_JobIDTarget );
	return pBuf;
}

} // namespace GCSDK
