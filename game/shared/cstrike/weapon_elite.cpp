//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"
#include "weapons/terrorweapon.h"
#include "fx_cs_shared.h"


#if defined( CLIENT_DLL )

	#define CWeaponElite C_WeaponElite
	#include "c_cs_player.h"
	#include "c_te_effect_dispatch.h"

#else

	#include "cs_player.h"

#endif

// TERROR
extern ConVar ZombieSurvivorUpgradeAccuracy;
extern ConVar TongueVictimAccuracyPenalty;
extern ConVar SurvivorIncapacitatedAccuracyPenalty;
extern ConVar SurvivorIncapacitatedCycleTime;

class CWeaponElite : public CTerrorWeapon
{
public:
	DECLARE_CLASS( CWeaponElite, CTerrorWeapon );
	DECLARE_NETWORKCLASS(); 
	DECLARE_PREDICTABLE();
	
	CWeaponElite();

	virtual void Spawn();
	virtual void Precache();

	virtual void PrimaryAttack();
	virtual bool HasSecondaryMelee( void ) { return true; }	// TERROR
	virtual Activity WeaponTranslateMainActivity( Activity actDesired );
	virtual Activity GetWeaponFireActivity( PlayerAnimEvent_t animEvent, Activity mainActivity );
	virtual Activity GetWeaponReloadActivity( PlayerAnimEvent_t animEvent, Activity mainActivity );
	virtual bool Deploy();
	virtual void SetAccuracyForThisShot();

	void ELITEFire( float flSpread );
	
	virtual bool Reload();

	virtual void WeaponIdle();
	
	virtual CSWeaponID GetWeaponID( void ) const		{ return WEAPON_ELITE; }

#ifdef CLIENT_DLL
	virtual int		GetMuzzleAttachment( void );
	virtual bool OnFireEvent( C_BaseViewModel *pViewModel, const Vector& origin, const QAngle& angles, int event, const char *options );
#endif

	virtual const char		*GetWorldModel( void ) const;
	virtual int				GetWorldModelIndex( void );

private:
	
	CWeaponElite( const CWeaponElite & );
	float		m_flLastFire;
	CNetworkVar( bool, m_bFireRight );

	int m_droppedModelIndex;
	bool m_inPrecache;
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponElite, DT_WeaponElite )

BEGIN_NETWORK_TABLE( CWeaponElite, DT_WeaponElite )
#ifdef CLIENT_DLL
	RecvPropBool( RECVINFO( m_bFireRight ) ),
#else
	SendPropBool( SENDINFO( m_bFireRight ) ),
#endif
END_NETWORK_TABLE()

#if defined CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponElite )
	DEFINE_PRED_FIELD( m_bFireRight, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE )
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_elite, CWeaponElite );
PRECACHE_WEAPON_REGISTER( weapon_elite );

CWeaponElite::CWeaponElite()
{
	m_flLastFire = gpGlobals->curtime;
	m_inPrecache = false;
}


void CWeaponElite::Spawn( )
{
	m_flAccuracy = 0.88;
	m_bFireRight = false;
	
	BaseClass::Spawn();
}


void CWeaponElite::Precache()
{
	m_inPrecache = true;
	BaseClass::Precache();

	PrecacheModel( "models/weapons/w_eq_eholster_elite.mdl" );
	PrecacheModel( "models/weapons/w_eq_eholster.mdl" );
	PrecacheModel( "models/weapons/w_pist_elite_single.mdl" );
	m_droppedModelIndex = CBaseEntity::PrecacheModel( GetCSWpnData().m_szDroppedModel );
	PrecacheEffect( "CS_MuzzleFlash" );
	m_inPrecache = false;
}

bool CWeaponElite::Deploy( )
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if (pPlayer == NULL)
		return false;

	// TERROR: cant use weapons if terrified or incapacitated
	if (pPlayer->IsTerrified() )
		return false;

	m_flAccuracy = 0.88;
	return BaseClass::Deploy();
}

int CWeaponElite::GetWorldModelIndex( void )
{
	if ( GetOwner() || m_inPrecache )
	{
		return m_iWorldModelIndex;
	}
	else
	{
		return m_droppedModelIndex;
	}
}

const char * CWeaponElite::GetWorldModel( void ) const
{
	if ( GetOwner() || m_inPrecache )
	{
		return BaseClass::GetWorldModel();
	}
	else
	{
		return GetCSWpnData().m_szDroppedModel;
	}
}

void CWeaponElite::SetAccuracyForThisShot()
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	m_flAccuracy -= (0.275)*(0.325 - (gpGlobals->curtime - m_flLastFire));
	m_flAccuracy = min( m_flAccuracy, 1.0f);

	if( pPlayer->IsTongueVictim() )
	{
		// Hard to shoot when being dragged.  In other guns, m_flaccuracy is good.
		m_flAccuracy -= TongueVictimAccuracyPenalty.GetFloat();
	}

	if( pPlayer->IsIncapacitated() )
	{
		// Hard to shoot when near dead.
		m_flAccuracy -= SurvivorIncapacitatedAccuracyPenalty.GetFloat();
	}

	if (m_flAccuracy > 0.88)
		m_flAccuracy = 0.88;
	else if (m_flAccuracy < 0.55)
		m_flAccuracy = 0.55;
}

void CWeaponElite::PrimaryAttack()
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	// TERROR:
	if ( pPlayer->IsTerrified()  )
		return;

	SetAccuracyForThisShot();

	if ( !FBitSet( pPlayer->GetFlags(), FL_ONGROUND ) )
		ELITEFire( 1.3f * (1 - m_flAccuracy) );
	
	else if (pPlayer->GetAbsVelocity().Length2D() > 5)
		ELITEFire( 0.175f * (1 - m_flAccuracy) );
	
	else if ( FBitSet( pPlayer->GetFlags(), FL_DUCKING ) )
		ELITEFire( 0.08f * (1 - m_flAccuracy) );
	
	else
		ELITEFire( 0.1f * (1 - m_flAccuracy));
}


void CWeaponElite::ELITEFire( float flSpread )
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	pPlayer->m_iShotsFired++;

	if (pPlayer->m_iShotsFired > 1)
		return;

	m_flLastFire = gpGlobals->curtime;

	if (m_iClip1 <= 0)
	{
		if (m_bFireOnEmpty)
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = gpGlobals->curtime + 0.2;
		}

		return;
	}

	m_iClip1--;
	m_bFireRight = !m_bFireRight; // flip side

	pPlayer->DoMuzzleFlash();

	//SetPlayerShieldAnim();
	
	// player "shoot" animation
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

#ifndef CLIENT_DLL
	// TERROR
	// Elites aren't guns.  Wrong baseclass like shotguns.
	const CCSWeaponInfo &pCSInfo = GetCSWpnData();
	pPlayer->CreateNoise(pCSInfo.m_flNoiseFactor);
#endif

	FX_FireBullets(
		pPlayer->entindex(),
		pPlayer->Weapon_ShootPosition(),
		pPlayer->EyeAngles() + 2.0f * pPlayer->GetPunchAngle(),
		GetWeaponID(),
		m_bFireRight?Primary_Mode:Secondary_Mode,
		CBaseEntity::GetPredictionRandomSeed() & 255,
		flSpread );
		
	float flCycleTime =  GetCSWpnData().m_flCycleTime;
	if( pPlayer->IsIncapacitated() )
		flCycleTime = SurvivorIncapacitatedCycleTime.GetFloat();

	m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime + flCycleTime;
	
	if (!m_iClip1 && pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) <= 0)
	{
		// HEV suit - indicate out of ammo condition
		pPlayer->SetSuitUpdate("!HEV_AMO0", false, 0);
	}

	SetWeaponIdleTime( gpGlobals->curtime + 2.5 );

	if ( m_bFireRight )  //even number
	{
		if ( m_iClip1 > 1 )
			 SendWeaponAnim( ACT_VM_PRIMARYATTACK );
		else
			 SendWeaponAnim( ACT_VM_DRYFIRE_LEFT );
	}
	else
	{
		if ( m_iClip1 > 0 )
			 SendWeaponAnim( ACT_VM_SECONDARYATTACK );
		else
			 SendWeaponAnim( ACT_VM_DRYFIRE );
	}

	// TERROR: Accuracy upgrade
	QAngle punchAngle = pPlayer->GetPunchAngle();
	float kick = 2.0f * (pPlayer->HasUpgrade( UPGRADE_ACCURACY ) ? ZombieSurvivorUpgradeAccuracy.GetFloat() : 1.0f);
	punchAngle.x -= kick;
	pPlayer->SetPunchAngle( punchAngle );

	//ResetPlayerShieldAnim();
}


bool CWeaponElite::Reload()
{
	if ( !DefaultPistolReload() )
		return false;

	m_flAccuracy = 0.88;
	m_bFireRight = false;
	return true;
}

void CWeaponElite::WeaponIdle()
{
	CCSPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	if (m_flTimeWeaponIdle > gpGlobals->curtime)
		return;

	if ( pPlayer->HasShield() )
	{
		SetWeaponIdleTime( gpGlobals->curtime + 20 );
		
		//MIKETODO: shields
		//if ( FBitSet(m_iWeaponState, WPNSTATE_SHIELD_DRAWN) )
		//	 SendWeaponAnim( GLOCK18_SHIELD_IDLE, UseDecrement() ? 1:0 );
	}
	else
	{
		// only idle if the slid isn't back
		if (m_iClip1 != 0)
		{
			if ( m_iClip1 == 1 )
				SendWeaponAnim( ACT_VM_IDLE_EMPTY_LEFT );
			else
				SendWeaponAnim( ACT_VM_IDLE );
		}
	}
}

#ifdef CLIENT_DLL

    bool CWeaponElite::OnFireEvent( C_BaseViewModel *pViewModel, const Vector& origin, const QAngle& angles, int event, const char *options )
	{
		if( event == 5001 )
		{
			C_CSPlayer *pPlayer = ToCSPlayer( GetOwner() );
			if( pPlayer && pPlayer->GetFOV() < pPlayer->GetDefaultFOV() && HideViewModelWhenZoomed() )
				return true;
			
			CEffectData data;
			data.m_fFlags = 0;
			data.m_hEntity = pViewModel->GetRefEHandle();
			data.m_nAttachmentIndex = m_bFireRight?2:1; // toggle muzzle flash
			data.m_flScale = GetCSWpnData().m_flMuzzleScale;
		
			DispatchEffect( "CS_MuzzleFlash", data );

			return true;
		}

		return BaseClass::OnFireEvent( pViewModel, origin, angles, event, options );
	}

	int CWeaponElite::GetMuzzleAttachment( void )
	{
		if ( m_bFireRight )  //even number
		{
			return LookupAttachment( "muzzle_flash_r" );
		}
		else
		{
			return LookupAttachment( "muzzle_flash_l" );	
		}
	}

#endif

//--------------------------------------------------------------------------------------------------------
Activity CWeaponElite::WeaponTranslateMainActivity( Activity actDesired )
{
	switch( actDesired )
	{
	case ACT_IDLE:
		return ACT_IDLE_ELITES;
	case ACT_CROUCHIDLE:
		return ACT_CROUCHIDLE_ELITES;
	case ACT_IDLE_INJURED:
		return ACT_IDLE_INJURED_ELITES;
	case ACT_RUN:
		return ACT_RUN_ELITES;
	case ACT_WALK:
		return ACT_WALK_ELITES;
	case ACT_RUN_CROUCH:
		return ACT_RUN_CROUCH_ELITES;
	case ACT_WALK_INJURED:
		return ACT_WALK_INJURED_ELITES;
	case ACT_RUN_INJURED:
		return ACT_RUN_INJURED_ELITES;
	}

	return actDesired;
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponElite::GetWeaponFireActivity( PlayerAnimEvent_t animEvent, Activity mainActivity )
{
	if( animEvent == PLAYERANIMEVENT_FIRE_GUN_PRIMARY )
		return ACT_PRIMARYATTACK_ELITES_R;

	return ACT_PRIMARYATTACK_ELITES_L;
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponElite::GetWeaponReloadActivity( PlayerAnimEvent_t animEvent, Activity mainActivity )
{
	return ACT_RELOAD_ELITES;
}
