//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Holds the CGCSession class
//
//=============================================================================
#include "stdafx.h"
#include "gcsession.h"


namespace GCSDK
{
//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
CGCSession::CGCSession( const CSteamID & steamID, CSharedObjectCache *pSOCache )
: m_steamID( steamID ),
	m_pSOCache( pSOCache )
{

}


//-----------------------------------------------------------------------------
// Purpose: Claims all the memory for the session object
//-----------------------------------------------------------------------------
#ifdef DBGFLAG_VALIDATE
void CGCSession::Validate( CValidator &validator, const char *pchName )
{
	VALIDATE_SCOPE();
}
#endif // DBGFLAG_VALIDATE

//-----------------------------------------------------------------------------
// Purpose: Adds a user to the list of users active on the gameserver
//-----------------------------------------------------------------------------
void CGCGSSession::AddUser( CGCUserSession *pUser )
{
	if( !m_vecUsers.HasElement( pUser ) )
		m_vecUsers.AddToTail( pUser );
}


//-----------------------------------------------------------------------------
// Purpose: Removes a user from the list of users active on the gameserver
//-----------------------------------------------------------------------------
void CGCGSSession::RemoveUser( CGCUserSession *pUser )
{
	m_vecUsers.FindAndRemove( pUser );
}


//-----------------------------------------------------------------------------
// Purpose: Claims all the memory for the session object
//-----------------------------------------------------------------------------
#ifdef DBGFLAG_VALIDATE
void CGCGSSession::Validate( CValidator &validator, const char *pchName )
{
	CGCSession::Validate( validator, pchName);

	VALIDATE_SCOPE();

	ValidateObj( m_vecUsers );
}
#endif // DBGFLAG_VALIDATE

} // namespace GCSDK

