//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"
#include "weapon_csbasegun.h"


#if defined( CLIENT_DLL )

	#define CWeaponSG550 C_WeaponSG550
	#include "c_cs_player.h"

#else

	#include "cs_player.h"
	#include "keyvalues.h"

#endif

extern ConVar TongueVictimAccuracyPenalty;


class CWeaponSG550 : public CWeaponCSBaseGun
{
public:
	DECLARE_CLASS( CWeaponSG550, CWeaponCSBaseGun );
	DECLARE_NETWORKCLASS(); 
	DECLARE_PREDICTABLE();
	
	CWeaponSG550();

	virtual void Spawn();
	virtual void SecondaryAttack();
	virtual void PrimaryAttack();
	virtual bool Reload();
	virtual bool Deploy();
	virtual bool HasSecondaryMelee( void ) { return true; }
	virtual Activity WeaponTranslateMainActivity( Activity actDesired );
	virtual Activity GetWeaponFireActivity( PlayerAnimEvent_t animEvent, Activity mainActivity );
	virtual Activity GetWeaponReloadActivity( PlayerAnimEvent_t animEvent, Activity mainActivity );
	virtual void SetAccuracyForThisShot();

	virtual bool CanZoom(void ) const	{ return true; }	// Reacts to Zoom button
	virtual void CycleZoom( void );					// Zoom button pressed, cycle through levels.

	virtual float GetMaxSpeed() const;

	virtual CSWeaponID GetWeaponID( void ) const		{ return WEAPON_SG550; }


private:

	CWeaponSG550( const CWeaponSG550 & );

	void SG550Fire( float flSpread );

	float m_flLastFire;
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponSG550, DT_WeaponSG550 )

BEGIN_NETWORK_TABLE( CWeaponSG550, DT_WeaponSG550 )
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CWeaponSG550 )
END_PREDICTION_DATA()

LINK_ENTITY_TO_CLASS( weapon_sg550, CWeaponSG550 );
PRECACHE_WEAPON_REGISTER( weapon_sg550 );



CWeaponSG550::CWeaponSG550()
{
	m_flLastFire = gpGlobals->curtime;
}

void CWeaponSG550::Spawn()
{
	BaseClass::Spawn();
	m_flAccuracy = 0.98;
}


void CWeaponSG550::SecondaryAttack()
{
	BaseClass::SecondaryAttack();  
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponSG550::WeaponTranslateMainActivity( Activity actDesired )
{
	switch( actDesired )
	{
	case ACT_IDLE:
		return ACT_IDLE_SG550;
	case ACT_CROUCHIDLE:
		return ACT_CROUCHIDLE_SG550;
	case ACT_IDLE_INJURED:
		return ACT_IDLE_INJURED_SG550;
	case ACT_RUN:
		return ACT_RUN_SG550;
	case ACT_WALK:
		return ACT_WALK_SG550;
	case ACT_RUN_CROUCH:
		return ACT_RUN_CROUCH_SG550;
	case ACT_WALK_INJURED:
		return ACT_WALK_INJURED_SG550;
	case ACT_RUN_INJURED:
		return ACT_RUN_INJURED_SG550;
	}

	return actDesired;
}


//--------------------------------------------------------------------------------------------------------
Activity CWeaponSG550::GetWeaponFireActivity( PlayerAnimEvent_t animEvent, Activity mainActivity )
{
	return ACT_PRIMARYATTACK_SG550;
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponSG550::GetWeaponReloadActivity( PlayerAnimEvent_t animEvent, Activity mainActivity )
{
	return ACT_RELOAD_SG550;
}

void CWeaponSG550::CycleZoom()
{
#ifndef CLIENT_DLL
	CCSPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	if (pPlayer->GetFOV() == pPlayer->GetDefaultFOV())
	{
		pPlayer->SetFOV( pPlayer, 40, 0.3f );
	}
	else if (pPlayer->GetFOV() == 40)
	{
		pPlayer->SetFOV( pPlayer, 15, 0.05f );
	}
	else if (pPlayer->GetFOV() == 15)
	{
		pPlayer->SetFOV( pPlayer, pPlayer->GetDefaultFOV(), 0.1f );
	}

	pPlayer->ResetMaxSpeed();
#endif

#ifndef CLIENT_DLL
	// If this isn't guarded, the sound will be emitted twice, once by the server and once by the client.
	// Let the server play it since if only the client plays it, it's liable to get played twice cause of
	// a prediction error. joy.
	EmitSound( "Default.Zoom" ); // zoom sound.

	// let the bots hear the rifle zoom
	IGameEvent * event = gameeventmanager->CreateEvent( "weapon_zoom" );
	if( event )
	{
		event->SetInt( "userid", pPlayer->GetUserID() );
		gameeventmanager->FireEvent( event );
	}
#endif

	m_zoomFullyActiveTime = gpGlobals->curtime + 0.3; // The worst zoom time from above.  
}

void CWeaponSG550::SetAccuracyForThisShot()
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	m_flAccuracy = 0.65 + (0.35) * (gpGlobals->curtime - m_flLastFire);	

	if( pPlayer->IsTongueVictim() )
	{
		// Hard to shoot when being dragged.  In other guns, m_flaccuracy is good.
		m_flAccuracy -= TongueVictimAccuracyPenalty.GetFloat();
	}

	if (m_flAccuracy > 0.98)
		m_flAccuracy = 0.98;
}

void CWeaponSG550::PrimaryAttack()
{
	CCSPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	SetAccuracyForThisShot();

	if ( !FBitSet( pPlayer->GetFlags(), FL_ONGROUND ) )
		SG550Fire( 0.45f * (1 - m_flAccuracy) );
	else if (pPlayer->GetAbsVelocity().Length2D() > 5)
		SG550Fire( 0.15f );
	else if ( FBitSet( pPlayer->GetFlags(), FL_DUCKING ) )
		SG550Fire( 0.04f * (1 - m_flAccuracy) );
	else
		SG550Fire( 0.05f * (1 - m_flAccuracy) );
}

void CWeaponSG550::SG550Fire( float flSpread )
{
	CCSPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	// TERROR: Decrease the unzoomed penalty
	// If we are not zoomed in, or we have very recently zoomed and are still transitioning, the bullet diverts more.
	if (pPlayer->GetFOV() == pPlayer->GetDefaultFOV() || (gpGlobals->curtime < m_zoomFullyActiveTime))
		flSpread += 0.01f;  // 0.025;

	m_flLastFire = gpGlobals->curtime;

	if ( !CSBaseGunFire( flSpread, GetCSWpnData().m_flCycleTime, true ) )
		return;

	QAngle angle = pPlayer->GetPunchAngle();
	angle.x -= SharedRandomFloat("SG550PunchAngleX", 0.75, 1.25 ) + ( angle.x / 4 );
	angle.y += SharedRandomFloat("SG550PunchAngleY", -0.75, 0.75 );
	pPlayer->SetPunchAngle( angle );
}

bool CWeaponSG550::Reload()
{
	bool ret = BaseClass::Reload();
	
	m_flAccuracy = 0.98;
	
	return ret;
}

bool CWeaponSG550::Deploy()
{
	bool ret = BaseClass::Deploy();
	
	m_flAccuracy = 0.98;
	
	return ret;
}

float CWeaponSG550::GetMaxSpeed() const
{
	CCSPlayer *pPlayer = GetPlayerOwner();

	if ( !pPlayer || pPlayer->GetFOV() == 90 )
		return BaseClass::GetMaxSpeed();
	else
		return 150; // zoomed in
}
