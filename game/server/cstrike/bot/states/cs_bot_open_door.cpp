//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

// Author: Michael S. Booth (mike@turtlerockstudios.com), April 2005

#include "cbase.h"
#include "cs_bot.h"
#include "basepropdoor.h"
#include "doors.h"

#include "doors.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


//-------------------------------------------------------------------------------------------------
/**
 * Face the door and open it.
 * NOTE: This state assumes we are standing in range of the door to be opened, with no obstructions.
 */
void OpenDoorState::OnEnter( CCSBot *me )
{
	m_isDone = false;
	m_timeout.Start( 1.5f );
	m_ignoreSameDoor.Start( 2.0f );	// don't try to re-open the same door for this long
}


//-------------------------------------------------------------------------------------------------
bool OpenDoorState::CanOpenDoor( CBaseEntity *door ) const
{
	if ( m_ignoreSameDoor.IsElapsed() )
		return true;

	if ( door == m_funcDoor.Get() )
	{
		bool doorIsClosed = ( m_funcDoor->m_toggle_state == DOOR_CLOSED );
		return doorIsClosed == m_doorWasClosed;
	}

	if ( door == m_propDoor.Get() )
	{
		bool doorIsClosed = m_propDoor->IsDoorClosed();
		return doorIsClosed == m_doorWasClosed;
	}

	return true;
}


//-------------------------------------------------------------------------------------------------
void OpenDoorState::SetDoor( CBaseEntity *door )
{
	CBaseDoor *funcDoor = dynamic_cast< CBaseDoor * >(door);
	if ( funcDoor )
	{
		m_funcDoor = funcDoor;
		m_doorWasClosed = ( m_funcDoor->m_toggle_state == DOOR_CLOSED );
		return;
	}

	CBasePropDoor *propDoor = dynamic_cast< CBasePropDoor * >(door);
	if ( propDoor )
	{
		m_propDoor = propDoor;
		m_doorWasClosed = m_propDoor->IsDoorClosed();
		return;
	}
}


//-------------------------------------------------------------------------------------------------
void OpenDoorState::OnUpdate( CCSBot *me )
{
	me->ResetStuckMonitor();

	// wait for door to swing open before leaving state
	if ( m_timeout.IsElapsed() || ( m_propDoor.Get() == NULL && m_funcDoor.Get() == NULL ) )
	{
		m_isDone = true;
		return;
	}

	// look at the door
	Vector pos;
	bool isDoorMoving = false;
	if ( m_funcDoor )
	{
		pos = m_funcDoor->WorldSpaceCenter();
		isDoorMoving = m_funcDoor->m_toggle_state == DOOR_OPENING || m_funcDoor->m_toggle_state == DOOR_CLOSING;
	}
	else
	{
		pos = m_propDoor->WorldSpaceCenter();
		isDoorMoving = m_propDoor->IsDoorOpening() || m_propDoor->IsDoorClosing();
	}

	me->SetLookAt( "Open door", pos, PRIORITY_HIGH );

	// if we are looking at the door, "use" it and exit
	if ( me->IsLookingAtPosition( pos ) )
	{
		CBaseDoor *door = (CBaseDoor *)m_funcDoor.Get();
		if ( door && door->m_bLocked )
		{
			me->PrimaryAttack();
		}
		else
		{
			me->UseEnvironment();
		}
	}
}


//-------------------------------------------------------------------------------------------------
void OpenDoorState::OnExit( CCSBot *me )
{
	me->ClearLookAt();
	me->ResetStuckMonitor();
}



