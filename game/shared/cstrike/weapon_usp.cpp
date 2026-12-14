//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"
#include "weapons/terrorweapon.h"
#include "fx_cs_shared.h"


#if defined( CLIENT_DLL )

	#define CWeaponUSP C_WeaponUSP
	#include "c_cs_player.h"

#else

	#include "cs_player.h"
	#include "cs_ammodef.h"	// terror

#endif

// TERROR
extern ConVar ZombieSurvivorUpgradeAccuracy;
extern ConVar TongueVictimAccuracyPenalty;
extern ConVar SurvivorIncapacitatedAccuracyPenalty;
extern ConVar SurvivorIncapacitatedCycleTime;


class CWeaponUSP : public CTerrorWeapon
{
public:
	DECLARE_CLASS( CWeaponUSP, CTerrorWeapon );
	DECLARE_NETWORKCLASS(); 
	DECLARE_PREDICTABLE();
	
	CWeaponUSP();

	virtual void Spawn();
	virtual void Precache();

	virtual void PrimaryAttack();
	virtual void SecondaryAttack();
	virtual bool Deploy();
	virtual void SetAccuracyForThisShot();
	virtual bool Holster( CBaseCombatWeapon *pSwitchingTo );
	virtual bool HasSecondaryMelee( void ) { return true; }	// TERROR
	virtual Activity WeaponTranslateMainActivity( Activity actDesired );
	virtual Activity GetWeaponFireActivity( PlayerAnimEvent_t animEvent, Activity mainActivity );
	virtual Activity GetWeaponReloadActivity( PlayerAnimEvent_t animEvent, Activity mainActivity );

	virtual bool Reload();
	virtual void WeaponIdle();

	// We overload this so we can translate all weapon activities to silenced versions.
	virtual bool SendWeaponAnim( int iActivity );

	virtual CSWeaponID GetWeaponID( void ) const		{ return WEAPON_USP; }

	// return true if this weapon has a silencer equipped
	virtual bool IsSilenced( void ) const				{ return m_bSilencerOn; }

	virtual Activity GetDeployActivity( void );

	// TERROR: if a player holding a USP touches us, give him a weapon_elite instead
	virtual bool CanPlayerTouch( CCSPlayer *player );

#ifdef CLIENT_DLL
	virtual int GetMuzzleFlashStyle( void );
#endif

	virtual const char		*GetWorldModel( void ) const;
	virtual int				GetWorldModelIndex( void );

private:
	
	CWeaponUSP( const CWeaponUSP & );
	void USPFire( float flSpread );

	CNetworkVar( bool, m_bSilencerOn );
	CNetworkVar( float, m_flDoneSwitchingSilencer );	// soonest time switching the silencer will be complete
	float m_flLastFire;

	int m_silencedModelIndex;
	bool m_inPrecache;
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponUSP, DT_WeaponUSP )

BEGIN_NETWORK_TABLE( CWeaponUSP, DT_WeaponUSP )
#ifdef CLIENT_DLL
	RecvPropBool( RECVINFO( m_bSilencerOn ) ),
	RecvPropTime( RECVINFO( m_flDoneSwitchingSilencer ) ),
#else
	SendPropBool( SENDINFO( m_bSilencerOn ) ),
	SendPropTime( SENDINFO( m_flDoneSwitchingSilencer ) ),
#endif
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponUSP )
	DEFINE_PRED_FIELD( m_bSilencerOn, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE )
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_usp, CWeaponUSP );
PRECACHE_WEAPON_REGISTER( weapon_usp );


Activity g_SilencedTranslations[][2] =
{
	{ ACT_VM_RELOAD, ACT_VM_RELOAD_SILENCED },
	{ ACT_VM_PRIMARYATTACK, ACT_VM_PRIMARYATTACK_SILENCED },
	{ ACT_VM_DRAW, ACT_VM_DRAW_SILENCED },
};



CWeaponUSP::CWeaponUSP()
{
	m_flLastFire = gpGlobals->curtime;
	m_bSilencerOn = false;
	m_flDoneSwitchingSilencer = 0.0f;
	m_inPrecache = false;
}


void CWeaponUSP::Spawn()
{
	//m_iDefaultAmmo = 12;
	m_flAccuracy = 0.92;
	m_bSilencerOn = false;
	m_flDoneSwitchingSilencer = 0.0f;

	//FallInit();// get ready to fall down.
	BaseClass::Spawn();
}


// TERROR:
bool CWeaponUSP::CanPlayerTouch( CCSPlayer *player )
{
	if ( !BaseClass::CanPlayerTouch( player ) )
		return false;

#if !defined( CLIENT_DLL )
	if ( player->GetCSWeapon( WEAPON_USP ) )
	{
		const char *weaponClassname = "weapon_elite";

		WEAPON_FILE_INFO_HANDLE	hWpnInfo = LookupWeaponInfoSlot( weaponClassname );
		if ( hWpnInfo == GetInvalidWeaponInfoHandle() )
		{
			return false;
		}

		CCSWeaponInfo *pWeaponInfo = dynamic_cast< CCSWeaponInfo* >( GetFileWeaponInfoFromHandle( hWpnInfo ) );
		if ( !pWeaponInfo )
		{
			return false;
		}

		ToTerrorPlayer(player)->RemovePistol();
		UTIL_Remove( this );

		player->GiveNamedItem( weaponClassname );
		player->GiveAmmo( GetAmmoDef()->MaxCarry(pWeaponInfo->iAmmoType), pWeaponInfo->iAmmoType );
	}
#endif

	return true;
}

void CWeaponUSP::Precache()
{
	m_inPrecache = true;
	BaseClass::Precache();

	m_silencedModelIndex = CBaseEntity::PrecacheModel( GetCSWpnData().m_szSilencerModel );
	m_inPrecache = false;
}


int CWeaponUSP::GetWorldModelIndex( void )
{
	if ( !m_bSilencerOn || m_inPrecache )
	{
		return m_iWorldModelIndex;
	}
	else
	{
		return m_silencedModelIndex;
	}
}


const char * CWeaponUSP::GetWorldModel( void ) const
{
	if ( !m_bSilencerOn || m_inPrecache )
	{
		return BaseClass::GetWorldModel();
	}
	else
	{
		return GetCSWpnData().m_szSilencerModel;
	}
}


bool CWeaponUSP::Deploy()
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if (pPlayer == NULL)
		return false;

	// TERROR: cant use weapons if terrified or incapacitated
	if (pPlayer->IsTerrified() )
		return false;

	m_flAccuracy = 0.92;
	m_flDoneSwitchingSilencer = 0.0f;

	return BaseClass::Deploy();
}

bool CWeaponUSP::Holster( CBaseCombatWeapon *pSwitchingTo )
{
	if ( m_flDoneSwitchingSilencer > 0.0f && m_flDoneSwitchingSilencer > gpGlobals->curtime )
	{
		// still switching the silencer.  Cancel the switch.
		m_bSilencerOn = !m_bSilencerOn;
		SetWeaponModelIndex( GetWorldModel() );
	}

	return BaseClass::Holster( pSwitchingTo );
}

Activity CWeaponUSP::GetDeployActivity( void )
{
	if( IsSilenced() )
	{
		return ACT_VM_DRAW_SILENCED;
	}
	else
	{
		return ACT_VM_DRAW;
	}
}

void CWeaponUSP::SecondaryAttack()
{
	// TERROR: no silencer
	BaseClass::SecondaryAttack();

	SetWeaponModelIndex( GetWorldModel() );
}


void CWeaponUSP::SetAccuracyForThisShot()
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	m_flAccuracy -= (0.275)*(0.3 - (gpGlobals->curtime - m_flLastFire));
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

	if (m_flAccuracy > 0.92)
		m_flAccuracy = 0.92;
	else if (m_flAccuracy < 0.6)
		m_flAccuracy = 0.6;
}

void CWeaponUSP::PrimaryAttack()
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	// TERROR:
	if ( !pPlayer->CanAttack()  )
		return;

	SetAccuracyForThisShot();

	if ( m_bSilencerOn )
	{
		if ( !FBitSet( pPlayer->GetFlags(), FL_ONGROUND ) )
			USPFire( 1.3f * (1 - m_flAccuracy) );
		else if (pPlayer->GetAbsVelocity().Length2D() > 5)
			USPFire( 0.25f * (1 - m_flAccuracy) );
		else if ( FBitSet( pPlayer->GetFlags(), FL_DUCKING ) )
			USPFire( 0.125f * (1 - m_flAccuracy) );
		else
			USPFire( 0.15f * (1 - m_flAccuracy) );
	}
	else
	{
		if ( !FBitSet( pPlayer->GetFlags(), FL_ONGROUND ) )
			USPFire( 1.2f * (1 - m_flAccuracy ) );
		else if (pPlayer->GetAbsVelocity().Length2D() > 5)
			USPFire( 0.225f * (1 - m_flAccuracy) );
		else if ( FBitSet( pPlayer->GetFlags(), FL_DUCKING ) )
			USPFire( 0.08f * (1 - m_flAccuracy) );
		else
			USPFire( 0.1f * (1 - m_flAccuracy) );
	}

}

void CWeaponUSP::USPFire( float flSpread )
{
	CTerrorPlayer *pPlayer = GetPlayerOwner();
	if ( !pPlayer )
		return;

	float flCycleTime =  GetCSWpnData().m_flCycleTime;
	if( pPlayer->IsIncapacitated() )
		flCycleTime = SurvivorIncapacitatedCycleTime.GetFloat();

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

	m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime + flCycleTime;

	m_iClip1--;

	SendWeaponAnim( ACT_VM_PRIMARYATTACK );

	// player "shoot" animation
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

	
	if ( !m_bSilencerOn )
	{
		pPlayer->DoMuzzleFlash();
	}
	
#ifndef CLIENT_DLL
	// TERROR
	// Usp isn't a gun.  Wrong baseclass like shotguns.
	const CCSWeaponInfo &pCSInfo = GetCSWpnData();
	pPlayer->CreateNoise(pCSInfo.m_flNoiseFactor);
#endif

	FX_FireBullets(
		pPlayer->entindex(),
		pPlayer->Weapon_ShootPosition(),
		pPlayer->EyeAngles() + 2.0f * pPlayer->GetPunchAngle(),
		GetWeaponID(),
		m_bSilencerOn?Secondary_Mode:Primary_Mode,
		CBaseEntity::GetPredictionRandomSeed() & 255,
		flSpread );

	if (!m_iClip1 && pPlayer->GetAmmoCount( GetPrimaryAmmoType() ) <= 0)
	{
		// HEV suit - indicate out of ammo condition
		pPlayer->SetSuitUpdate("!HEV_AMO0", false, 0);
	}
 
	SetWeaponIdleTime( gpGlobals->curtime + 2 );

	// TERROR: Accuracy upgrade
	QAngle punchAngle = pPlayer->GetPunchAngle();
	float kick = 2.0f * (pPlayer->HasUpgrade( UPGRADE_ACCURACY ) ? ZombieSurvivorUpgradeAccuracy.GetFloat() : 1.0f);
	punchAngle.x -= kick;
	pPlayer->SetPunchAngle( punchAngle );
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponUSP::WeaponTranslateMainActivity( Activity actDesired )
{
	switch( actDesired )
	{
	case ACT_IDLE:
		return ACT_IDLE_PISTOL;
	case ACT_CROUCHIDLE:
		return ACT_CROUCHIDLE_PISTOL;
	case ACT_IDLE_INJURED:
		return ACT_IDLE_INJURED_PISTOL;
	case ACT_RUN:
		return ACT_RUN_PISTOL;
	case ACT_WALK:
		return ACT_WALK_PISTOL;
	case ACT_RUN_CROUCH:
		return ACT_RUN_CROUCH_PISTOL;
	case ACT_WALK_INJURED:
		return ACT_WALK_INJURED_PISTOL;
	case ACT_RUN_INJURED:
		return ACT_RUN_INJURED_PISTOL;
	}

	return actDesired;
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponUSP::GetWeaponFireActivity( PlayerAnimEvent_t animEvent, Activity mainActivity )
{
	return ACT_PRIMARYATTACK_PISTOL;
}

//--------------------------------------------------------------------------------------------------------
Activity CWeaponUSP::GetWeaponReloadActivity( PlayerAnimEvent_t animEvent, Activity mainActivity )
{
	return ACT_RELOAD_PISTOL;
}

//--------------------------------------------------------------------------------------------------------
bool CWeaponUSP::Reload()
{
	if ( !DefaultPistolReload() )
		return false;
	
	m_flAccuracy = 0.92;
	return true;
}

void CWeaponUSP::WeaponIdle()
{
	if (m_flTimeWeaponIdle > gpGlobals->curtime)
		return;

	// only idle if the slid isn't back
	if (m_iClip1 != 0)
	{
		SetWeaponIdleTime( gpGlobals->curtime + 6.0 );
	}
}

bool CWeaponUSP::SendWeaponAnim( int iActivity )
{
	// Translate the activity?
	if ( m_bSilencerOn )
	{
		for ( int i=0; i < ARRAYSIZE( g_SilencedTranslations ); i++ )
		{
			if ( g_SilencedTranslations[i][0] == iActivity )
			{
				iActivity = g_SilencedTranslations[i][1];
				break;
			}
		}
	}
	
	return BaseClass::SendWeaponAnim( iActivity );
}


#ifdef CLIENT_DLL
int CWeaponUSP::GetMuzzleFlashStyle( void )
{
	if( m_bSilencerOn )
	{
		return CS_MUZZLEFLASH_NONE;
	}
	else
	{
		return CS_MUZZLEFLASH_NORM;
	}
}
#endif
