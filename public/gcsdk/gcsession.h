//====== Copyright ©, Valve Corporation, All rights reserved. =======
//
// Purpose: Holds the CGCSession class
//
//=============================================================================

#ifndef GCSESSION_H
#define GCSESSION_H
#ifdef _WIN32
#pragma once
#endif

namespace GCSDK
{

class CGCGSSession;

//-----------------------------------------------------------------------------
// Purpose: Base class for sessions in the GC
//-----------------------------------------------------------------------------
class CGCSession
{
public:
	CGCSession( const CSteamID & steamID, CSharedObjectCache *pCache );

	const CSteamID & GetSteamID() const { return m_steamID; }

	const CSharedObjectCache *GetSOCache() const { return m_pSOCache; }
	CSharedObjectCache *GetSOCache() { return m_pSOCache; }

#ifdef DBGFLAG_VALIDATE
	virtual void Validate( CValidator &validator, const char *pchName );
#endif // DBGFLAG_VALIDATE

private:
	CSteamID m_steamID;
	CSharedObjectCache *m_pSOCache;
};


//-----------------------------------------------------------------------------
// Purpose: Base class for user sessions in the GC
//-----------------------------------------------------------------------------
class CGCUserSession : public CGCSession
{
public:
	CGCUserSession( const CSteamID & steamID, CSharedObjectCache *pCache ) : CGCSession( steamID, pCache ), m_pGSSession(NULL)	{	}

	CGCGSSession *GetGSSession() { return m_pGSSession; }
	const CGCGSSession *GetGSSession() const { return m_pGSSession; }
	void SetGSSession( CGCGSSession *pGSSession ) { m_pGSSession = pGSSession; }
private:
	CGCGSSession *m_pGSSession;
};


//-----------------------------------------------------------------------------
// Purpose: Base class for gameserver sessions in the GC
//-----------------------------------------------------------------------------
class CGCGSSession : public CGCSession
{
public:
	CGCGSSession( const CSteamID & steamID, CSharedObjectCache *pCache ) : CGCSession( steamID, pCache )	{	}

	int GetUserCount() const { return m_vecUsers.Count(); }
	const CGCUserSession *GetUser( int nIndex ) const { return m_vecUsers[nIndex]; }
	CGCUserSession *GetUser( int nIndex ) { return m_vecUsers[nIndex]; }

	void AddUser( CGCUserSession *pUser );
	void RemoveUser( CGCUserSession *pUser );

#ifdef DBGFLAG_VALIDATE
	virtual void Validate( CValidator &validator, const char *pchName );
#endif // DBGFLAG_VALIDATE
private:
	CUtlVector<CGCUserSession *> m_vecUsers;
};


} // namespace GCSDK

#endif // GCSESSION_H
