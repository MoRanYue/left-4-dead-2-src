//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"
#include "weapons/terrorweapon.h"
#include "fx_cs_shared.h"


#if defined( CLIENT_DLL )

	#define CWeaponM3 C_WeaponM3
	#include "c_cs_player.h"

#else

	#include "cs_player.h"
	#include "te_shotgun_shot.h"

#endif


class CWeaponM3 : public CTerrorWeapon
{
public:
	DECLARE_CLASS( CWeaponM3, CTerrorWeapon );
	DECLARE_NETWORKCLASS(); 
	DECLARE_PREDICTABLE();
	
	CWeaponM3();

	virtual void PrimaryAttack();
	virtual void SecondaryAttack( void );	// TERROR
	virtual bool Reload();
	virtual void WeaponIdle();
	virtual void OnSwingStart( void );

	virtual CSWeaponID GetWeaponID( void ) const		{ return WEAPON_M3; }

	virtual Activity WeaponTranslateMainActivity( Activity actDesired );
	virtual Activity GetWeaponFireActivity( PlayerAnimEvent_t animEvent, Activity mainActivity );
	virtual Activity GetWeaponReloadActivity( PlayerAnimEvent_t animEvent, Activity mainActivity );

private:

	CWeaponM3( const CWeaponM3 & );

	// TERROR
#ifdef GAME_DLL
	IntervalTimer m_reloadSoundInterval;
#endif // GAME_DLL
	float m_flPumpTime;
	CNetworkVar( int, m_fInSpecialReload );

};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponM3, DT_WeaponM3 )

BEGIN_NETWORK_TABLE( CWeaponM3, DT_WeaponM3 )

	#ifdef CLIENT_DLL
		RecvPropInt( RECVINFO( m_fInSpecialReload ) )
	#else
		SendPropInt( SENDINFO( m_fInSpecialReload ), 2, SPROP_UNSIGNED )
	#endif

END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CWeaponM3 )
END_PREDICTION_DATA()

LINK_ENTITY_TO_CLASS( weapon_m3, CWeaponM3 );
PRECACHE_WEAPON_REGISTER( weapon_m3 );



CWeaponM3::CWeaponM3()
{
	m_flPumpTime = 0;
}

void CWeaponM3::PrimaryAttack()
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	// TERROR:
	if ( pPlayer->IsTerrified() || pPlayer->IsIncapacitated() )
		return;

	// don't fire underwater
	if (pPlayer->GetWaterLevel() == 3)
	{
		PlayEmptySound( );
		m_flNextPrimaryAttack = gpGlobals->curtime + 0.15;
		return;
	}

	// Out of ammo?
	if ( m_iClip1 <= 0 )
	{
		Reload();
		if ( m_iClip1 == 0 )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = gpGlobals->curtime + 0.2;
		}

		return;
	}

	SendWeaponAnim( ACT_VM_PRIMARYATTACK );

	m_iClip1--;
	pPlayer->DoMuzzleFlash();

	// player "shoot" animation
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

#ifndef CLIENT_DLL
	// TERROR
	// Shotguns don't inherit from gun
	const CCSWeaponInfo &pCSInfo = GetCSWpnData();
	pPlayer->CreateNoise(pCSInfo.m_flNoiseFactor);
#endif

	// Dispatch the FX right away with full accuracy.
	FX_FireBullets( 
		pPlayer->entindex(),
		pPlayer->Weapon_ShootPosition(), 
		pPlayer->EyeAngles() + 2.0f * pPlayer->GetPunchAngle(), 
		GetWeaponID(),
		Primary_Mode,
		CBaseEntity::GetPredictionRandomSeed() & 255, // wrap it for network traffic so it's the same between client and server
		0.0675 );

	if (!m_iClip1 && pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) <= 0)
	{
		// HEV suit - indicate out of ammo condition
		pPlayer->SetSuitUpdate("!HEV_AMO0", false, 0);
	}

	if (m_iClip1 != 0)
		m_flPumpTime = gpGlobals->curtime + 0.5;

	m_flNextPrimaryAttack = gpGlobals->curtime + 0.875;
	m_flNextSecondaryAttack = gpGlobals->curtime + 0.875;
	if (m_iClip1 != 0)
		SetWeaponIdleTime( gpGlobals->curtime + 2.5 );
	else
		SetWeaponIdleTime( gpGlobals->curtime + 0.875 );
	m_fInSpecialReload = 0;

	// Update punch angles.
	QAngle angle = pPlayer->GetPunchAngle();

	if ( pPlayer->GetFlags() & FL_ONGROUND )
	{
		angle.x -= SharedRandomInt( "M3PunchAngleGround", 4, 6 );
	}
	else
	{
		angle.x -= SharedRandomInt( "M3PunchAngleAir", 8, 11 );
	}

	pPlayer->SetPunchAngle( angle );
}


void CWeaponM3::SecondaryAttack( void )
{
	TrySwing( ZombieGunSwingInterval.GetFloat(), ZombieGunSwingDuration.GetFloat(), ZombieGunRange.GetFloat() );
}


void CWeaponM3::OnSwingStart( void )
{
	m_fInSpecialReload = 0;
	BaseClass::OnSwingStart();
}


bool CWeaponM3::Reload()
{
	CCSPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return false;

	if (pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) <= 0 || m_iClip1 == GetMaxClip1())
		return true;

	// don't reload until recoil is done
	if (m_flNextPrimaryAttack > gpGlobals->curtime)
		return true;
		
	// check to see if we're ready to reload
	if (m_fInSpecialReload == 0)
	{
		pPlayer->SetAnimation( PLAYER_RELOAD );

		SendWeaponAnim( ACT_SHOTGUN_RELOAD_START );
		m_fInSpecialReload = 1;
		pPlayer->m_flNextAttack = gpGlobals->curtime + 0.5;
		m_flNextPrimaryAttack = gpGlobals->curtime + 0.5;
		m_flNextSecondaryAttack = gpGlobals->curtime + 0.5;
		SetWeaponIdleTime( gpGlobals->curtime + 0.5 );

#ifdef GAME_DLL
		// TERROR
		pPlayer->OnReloadStart( true, m_iClip1 );
		pPlayer->DoAnimationEvent( PLAYERANIMEVENT_RELOAD_START );
#endif

		return true;
	}
	else if (m_fInSpecialReload == 1)
	{
		if (m_flTimeWeaponIdle > gpGlobals->curtime)
			return true;
		// was waiting for gun to move to side
		m_fInSpecialReload = 2;

		SendWeaponAnim( ACT_VM_RELOAD );
		SetWeaponIdleTime( gpGlobals->curtime + 0.5 );
#ifdef GAME_DLL
		if ( m_iClip1 == 7 )
		{
			pPlayer->DoAnimationEvent( PLAYERANIMEVENT_RELOAD_END );
		}
		else
		{
			pPlayer->DoAnimationEvent( PLAYERANIMEVENT_RELOAD_LOOP );
		}
#endif
	}
	else
	{
		// Add them to the clip
		m_iClip1 += 1;
		
#ifdef GAME_DLL
		SendReloadEvents();
#endif
		
		CCSPlayer *pPlayer = GetPlayerOwner();

		if ( pPlayer )
			 pPlayer->RemoveAmmo( 1, m_iPrimaryAmmoType );

		m_fInSpecialReload = 1;
	}

	return true;
}


void CWeaponM3::WeaponIdle()
{
	CCSPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	if (m_flPumpTime && m_flPumpTime < gpGlobals->curtime)
	{
		// play pumping sound
		m_flPumpTime = 0;
	}

	if (m_flTimeWeaponIdle < gpGlobals->curtime)
	{
		if (m_iClip1 == 0 && m_fInSpecialReload == 0 && pPlayer->GetAmmoCount( m_iPrimaryAmmoType ))
		{
			Reload( );
		}
		else if (m_fInSpecialReload != 0)
		{
			if (m_iClip1 != 8 && pPlayer->GetAmmoCount( m_iPrimaryAmmoType ))
			{
				Reload( );
			}
			else
			{
				// reload debounce has timed out
				//MIKETODO: shotgun anims
				SendWeaponAnim( ACT_SHOTGUN_RELOAD_FINISH );
				
				// play cocking sound
				m_fInSpecialReload = 0;
				SetWeaponIdleTime( gpGlobals->curtime + 1.5 );
			}
		}
		else
		{
			SendWeaponAnim( ACT_VM_IDLE );
		}
	}
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponM3::WeaponTranslateMainActivity( Activity actDesired )
{
	switch( actDesired )
	{
	case ACT_IDLE:
		return ACT_IDLE_M3S90;
	case ACT_CROUCHIDLE:
		return ACT_CROUCHIDLE_M3S90;
	case ACT_IDLE_INJURED:
		return ACT_IDLE_INJURED_M3S90;
	case ACT_RUN:
		return ACT_RUN_M3S90;
	case ACT_WALK:
		return ACT_WALK_M3S90;
	case ACT_RUN_CROUCH:
		return ACT_RUN_CROUCH_M3S90;
	case ACT_WALK_INJURED:
		return ACT_WALK_INJURED_M3S90;
	case ACT_RUN_INJURED:
		return ACT_RUN_INJURED_M3S90;
	}

	return actDesired;
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponM3::GetWeaponFireActivity( PlayerAnimEvent_t animEvent, Activity mainActivity )
{
	return ACT_PRIMARYATTACK_M3S90;
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponM3::GetWeaponReloadActivity( PlayerAnimEvent_t animEvent, Activity mainActivity )
{
	switch( animEvent )
	{
		case PLAYERANIMEVENT_RELOAD_START:
			return ACT_RELOAD_M3S90_START;
		case PLAYERANIMEVENT_RELOAD_LOOP:
			return ACT_RELOAD_M3S90_LOOP;
		case PLAYERANIMEVENT_RELOAD_END:
			return ACT_RELOAD_M3S90_END;
	}

	return ACT_RELOAD_M3S90_END;
}
