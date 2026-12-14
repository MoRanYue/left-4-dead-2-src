//====== Copyright © 1996-2003, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "asw_playeranimstate.h"
#include "base_playeranimstate.h"
#include "tier0/vprof.h"
#include "animation.h"
#include "basecombatweapon_shared.h"
#include "studio.h"
#include "apparent_velocity_helper.h"
#include "utldict.h"
 
#include "asw_weapon_ammo_bag_shared.h"
#include "asw_weapon_parse.h"
#ifdef CLIENT_DLL
	#include "c_asw_player.h"
	#include "bone_setup.h"
	#include "interpolatedvar.h"
	#include "c_asw_marine.h"
	#include "asw_marine_profile.h"
	#include "c_asw_weapon.h"
	#include "engine/ivdebugoverlay.h"
	#include "c_asw_game_resource.h"
	#include "c_asw_marine_resource.h"
#else
	#include "asw_player.h"
	#include "asw_marine.h"
	#include "asw_marine_profile.h"
	#define C_ASW_Marine CASW_Marine
	#define C_ASW_Weapon_Ammo_Bag CASW_Weapon_Ammo_Bag
#endif

#define ANIM_TOPSPEED_WALK			150
#define ANIM_TOPSPEED_RUN			300
#define ANIM_TOPSPEED_RUN_CROUCH	85
#define BASE_TOPSPEED_WALK			100
#define BASE_TOPSPEED_RUN			250
#define BASE_TOPSPEED_RUN_CROUCH	85

#define DEFAULT_IDLE_NAME "idle_upper_"
#define DEFAULT_CROUCH_IDLE_NAME "crouch_idle_upper_"
#define DEFAULT_CROUCH_WALK_NAME "crouch_walk_upper_"
#define DEFAULT_WALK_NAME "walk_upper_"
#define DEFAULT_RUN_NAME "run_upper_"

#define DEFAULT_FIRE_IDLE_NAME "idle_shoot_"
#define DEFAULT_FIRE_CROUCH_NAME "crouch_idle_shoot_"
#define DEFAULT_FIRE_CROUCH_WALK_NAME "crouch_walk_shoot_"
#define DEFAULT_FIRE_WALK_NAME "walk_shoot_"
#define DEFAULT_FIRE_RUN_NAME "run_shoot_"


#define FIRESEQUENCE_LAYER		(AIMSEQUENCE_LAYER+NUM_AIMSEQUENCE_LAYERS)
#define RELOADSEQUENCE_LAYER	(FIRESEQUENCE_LAYER + 1)
#define NUM_LAYERS_WANTED		(RELOADSEQUENCE_LAYER + 1)

ConVar asw_debuganimstate("asw_debuganimstate", "0", FCVAR_REPLICATED);
ConVar asw_walk_speed("asw_walk_speed", "175", FCVAR_REPLICATED);
ConVar asw_walk_point("asw_walk_point", "200", FCVAR_REPLICATED);
ConVar asw_run_speed("asw_run_speed", "380", FCVAR_REPLICATED, "Test of movement speed returned in animstate code");
ConVar asw_walk_fixed_blend("asw_walk_fixed_blend", "0.5", FCVAR_REPLICATED);
ConVar asw_run_fixed_blend("asw_run_fixed_blend", "0.5", FCVAR_REPLICATED);
ConVar asw_marine_speed_type("asw_marine_speed_type", "2", FCVAR_REPLICATED, "0=fixed points scaled by sequence speed, 1=fixed points, 2=just sequence speed");

ConVar asw_run_speed_scale("asw_run_speed_scale", "2.1", FCVAR_REPLICATED);		// was 2.3
ConVar asw_walk_speed_scale("asw_walk_speed_scale", "2.4", FCVAR_REPLICATED);		// was 2.6

ConVar asw_sequence_speed_cap("asw_sequence_speed_cap", "160", FCVAR_REPLICATED);
ConVar asw_walk_sequence_speed_cap("asw_walk_sequence_speed_cap", "50", FCVAR_REPLICATED);	// was 120

ConVar asw_flare_anim_speed("asw_flare_anim_speed", "1.5f", FCVAR_REPLICATED, "Playback rate of the flare throw anim");

ConVar asw_feetyawrate("asw_feetyawrate", "1200",  FCVAR_REPLICATED, "How many degrees per second that we can turn our feet or upper body." );

#define ASW_WALK_SPEED asw_walk_speed.GetFloat()
#define ASW_WALK_POINT asw_walk_point.GetFloat()
#define ASW_RUN_SPEED asw_run_speed.GetFloat()

#ifdef CLIENT_DLL
ConVar asw_prevent_ai_crouch("asw_prevent_ai_crouch", "0", FCVAR_CHEAT, "Prevents AI from crouching when they hold position");
#endif

// ------------------------------------------------------------------------------------------------ //
// CASWPlayerAnimState declaration.
// ------------------------------------------------------------------------------------------------ //

class CASWPlayerAnimState : public CBasePlayerAnimState, public IASWPlayerAnimState
{
public:
	DECLARE_CLASS( CASWPlayerAnimState, CBasePlayerAnimState );
	friend IASWPlayerAnimState* CreatePlayerAnimState( CBaseAnimatingOverlay *pEntity, IASWPlayerAnimStateHelpers *pHelpers, LegAnimType_t legAnimType, bool bUseAimSequences );

	CASWPlayerAnimState();

	virtual Activity TranslateActivity(Activity actDesired);
	virtual void DoAnimationEvent( PlayerAnimEvent_t event );
	virtual int CalcAimLayerSequence( float *flCycle, float *flAimSequenceWeight, bool bForceIdle );
	virtual void ClearAnimationState();
	virtual bool CanThePlayerMove();
	virtual float GetCurrentMaxGroundSpeed();
	virtual Activity CalcMainActivity();
	virtual void DebugShowAnimState( int iStartLine );
	virtual void ComputeSequences( CStudioHdr *pStudioHdr );
	virtual void ClearAnimationLayers();
	virtual bool ShouldResetGroundSpeed( Activity oldActivity, Activity idealActivity );

	virtual void GetOuterAbsVelocity( Vector& vel ) const;
	virtual void ComputePoseParam_BodyPitch(CStudioHdr *pStudioHdr);
	virtual float SetOuterBodyYaw( float flValue );	

	void InitASW( CBaseAnimatingOverlay *pPlayer, IASWPlayerAnimStateHelpers *pHelpers, LegAnimType_t legAnimType, bool bUseAimSequences );
	virtual bool IsAnimatingReload();
	virtual bool IsAnimatingJump();
	bool IsCarryingSuitcase();

	virtual	float GetFeetYawRate( void ) { return asw_feetyawrate.GetFloat(); }

protected:

	int CalcFireLayerSequence(PlayerAnimEvent_t event);
	void ComputeFireSequence();

	void ComputeReloadSequence();
	int CalcReloadLayerSequence();

	void ComputeWeaponSwitchSequence();
	int CalcWeaponSwitchLayerSequence();

	void ComputeMiscSequence();

	const char* GetWeaponSuffix();
	bool HandleJumping();

	void UpdateLayerSequenceGeneric( int iLayer, bool &bEnabled, float &flCurCycle,
									int &iSequence, bool bWaitAtEnd,
									float fBlendIn=0.15f, float fBlendOut=0.15f, bool bMoveBlend=false, float fPlaybackRate=1.0f);

private:

	// Current state variables.
	bool m_bJumping;			// Set on a jump event.
	float m_flJumpStartTime;
	bool m_bFirstJumpFrame;

	// Aim sequence plays reload while this is on.
	bool m_bReloading;
	float m_flReloadCycle;
	int m_iReloadSequence;
	float m_fReloadPlaybackRate;

	bool m_bWeaponSwitching;
	float m_flWeaponSwitchCycle;
	int m_iWeaponSwitchSequence;

	bool m_bPlayingMisc;
	float m_flMiscCycle, m_flMiscBlendOut, m_flMiscBlendIn;
	int m_iMiscSequence;
	bool m_bMiscOnlyWhenStill;
	bool m_bMiscNoOverride;
	float m_fMiscPlaybackRate;
	
	// This is set to true if ANY animation is being played in the fire layer.
	bool m_bFiring;						// If this is on, then it'll continue the fire animation in the fire layer
										// until it completes.
	int m_iFireSequence;				// (For any sequences in the fire layer, including grenade throw).
	float m_flFireCycle;

	IASWPlayerAnimStateHelpers *m_pHelpers;

	Vector2D			m_vLastPrevMovePose;
	Vector2D			m_vLastNextMovePose;
	float			m_flLastD;
};


IASWPlayerAnimState* CreatePlayerAnimState( CBaseAnimatingOverlay *pEntity, IASWPlayerAnimStateHelpers *pHelpers, LegAnimType_t legAnimType, bool bUseAimSequences )
{
	CASWPlayerAnimState *pRet = new CASWPlayerAnimState;
	pRet->InitASW( pEntity, pHelpers, legAnimType, bUseAimSequences );
	return pRet;
}



// ------------------------------------------------------------------------------------------------ //
// CASWPlayerAnimState implementation.
// ------------------------------------------------------------------------------------------------ //

CASWPlayerAnimState::CASWPlayerAnimState()
{
	m_pOuter = NULL;
	m_bReloading = false;
	m_bWeaponSwitching = false;
	m_flMiscBlendOut = 0.1f;
	m_flMiscBlendIn = 0.1f;
	m_fReloadPlaybackRate = 1.0f;
	m_fMiscPlaybackRate = 1.0f;
}


void CASWPlayerAnimState::InitASW( CBaseAnimatingOverlay *pEntity, IASWPlayerAnimStateHelpers *pHelpers, LegAnimType_t legAnimType, bool bUseAimSequences )
{
	CModAnimConfig config;
	config.m_flMaxBodyYawDegrees = 42;
	config.m_LegAnimType = legAnimType;
	config.m_bUseAimSequences = bUseAimSequences;

	m_pHelpers = pHelpers;
	
	BaseClass::Init( pEntity, config );
}


void CASWPlayerAnimState::ClearAnimationState()
{
	m_bJumping = false;
	m_bFiring = false;
	m_bReloading = false;
	m_bWeaponSwitching = false;
	m_bPlayingMisc = false;
	BaseClass::ClearAnimationState();
}


void CASWPlayerAnimState::DoAnimationEvent( PlayerAnimEvent_t event )
{
	if ( event == PLAYERANIMEVENT_FIRE_GUN_PRIMARY || 
		 event == PLAYERANIMEVENT_FIRE_GUN_SECONDARY )
	{
		// Regardless of what we're doing in the fire layer, restart it.
		m_flFireCycle = 0;
		m_iFireSequence = CalcFireLayerSequence( event );
		m_bFiring = m_iFireSequence != -1;
	}
	else if ( event == PLAYERANIMEVENT_JUMP )
	{
		// Play the jump animation.
		if (!m_bJumping)
		{
			m_bJumping = true;
			m_bFirstJumpFrame = true;
			m_flJumpStartTime = gpGlobals->curtime;
		}
	}
	else if ( event == PLAYERANIMEVENT_RELOAD )
	{
		m_iReloadSequence = CalcReloadLayerSequence();
		if ( m_iReloadSequence != -1 )
		{
			// clear other events that might be playing in our layer
			m_bWeaponSwitching = false;
			bool bShortReloadAnim = false;

#ifdef CLIENT_DLL
			C_ASW_Marine* pMarine = dynamic_cast<C_ASW_Marine*>(GetOuter());
#else
			CASW_Marine* pMarine = dynamic_cast<CASW_Marine*>(GetOuter());
#endif			
			float fReloadTime = 2.2f;
			CASW_Weapon* pActiveWeapon = pMarine->GetActiveASWWeapon();
			if (pActiveWeapon && pActiveWeapon->GetWeaponInfo())
			{
				fReloadTime = pActiveWeapon->GetWeaponInfo()->flReloadTime;

				if (pActiveWeapon->ASW_SelectWeaponActivity(ACT_RELOAD) == ACT_RELOAD_PISTOL)
					bShortReloadAnim = true;
			}
			if (pMarine)
				fReloadTime *= MarineSkills()->GetSkillBasedValueByMarine(pMarine, ASW_MARINE_SKILL_RELOADING);
						
			// calc playback rate needed to play the whole anim in this time
			// normal weapon reload anim is 48fps and 105 frames = 2.1875 seconds
			// normal weapon reload time in script is 2.2 seconds
			// pistol weapon reload anim is 38fps and 38 frames = 1 second
			// pistol weapon reload time in script is 1.0 seconds
			if (bShortReloadAnim)
				m_fReloadPlaybackRate = 1.0f / fReloadTime; //38.0f / (fReloadTime * 38.0f);
			else
				m_fReloadPlaybackRate = 105.6f / (fReloadTime * 48.0f);

			m_bReloading = true;			
			m_flReloadCycle = 0;
		}
	}
	//else if (m_bMiscNoOverride && m_bPlayingMisc)
	//{
		// can't play the requested anim since we're in the middle of one that can't be overridden
	//}
	else if ( event == PLAYERANIMEVENT_WEAPON_SWITCH )
	{
		// weapon change actually interrupts flare throws, so we allow cancelling this special anim
		if (m_bPlayingMisc && m_iMiscSequence == m_pOuter->LookupSequence( "grenade_roll_trim" ))
			m_bMiscNoOverride = false;
		if (!m_bMiscNoOverride || !m_bPlayingMisc)	// weapon switch anim is low priority, so don't play it if we're in the middle of a more interesting animation
		{
			if (!(m_bPlayingMisc && m_iMiscSequence == m_pOuter->LookupSequence( "pickup" )))	// don't let weapon switch override pickup anim
			{
				m_iWeaponSwitchSequence = CalcWeaponSwitchLayerSequence();
				if ( m_iWeaponSwitchSequence != -1 )
				{
					// clear other events that might be playing in our layer
					m_bPlayingMisc = false;
					m_bReloading = false;

					m_bWeaponSwitching = true;
					m_flWeaponSwitchCycle = 0;
					m_flMiscBlendOut = 0.1f;
					m_flMiscBlendIn = 0.1f;
					m_bMiscNoOverride = false;
				}
			}
		}
	}
	else if ( event == PLAYERANIMEVENT_FLINCH )
	{
		m_iMiscSequence = m_pOuter->LookupSequence( "flinch_leftarm1" );
		if ( m_iMiscSequence != -1 && !m_bReloading && !m_bPlayingMisc	)	// we don't flinch if we're in the middle of reloading/switching
		{
			m_bPlayingMisc = true;
			m_flMiscCycle = 0;
			m_flMiscBlendOut = 0.1f;
			m_flMiscBlendIn = 0.1f;
			m_bMiscOnlyWhenStill = false;
			m_bMiscNoOverride = false;
			m_fMiscPlaybackRate = 1.0f;
		}
	}
	else if ( event == PLAYERANIMEVENT_GO )
	{
		m_iMiscSequence = m_pOuter->LookupSequence( "signal_advance" );
		if ( m_iMiscSequence != -1 && !m_bReloading && !m_bPlayingMisc	)	// we don't play anim if we're in the middle of reloading/switching
		{
			m_bPlayingMisc = true;
			m_flMiscCycle = 0;
			m_flMiscBlendOut = 0.275f;
			m_flMiscBlendIn = 0.1f;
			m_bMiscOnlyWhenStill = false;
			m_bMiscNoOverride = false;
			m_fMiscPlaybackRate = 1.0f;
		}
	}
	else if ( event == PLAYERANIMEVENT_HALT )
	{
		m_iMiscSequence = m_pOuter->LookupSequence( "signal_halt" );
		if ( m_iMiscSequence != -1 && !m_bReloading && !m_bPlayingMisc	)	// we don't play anim if we're in the middle of reloading/switching
		{
			m_bPlayingMisc = true;
			m_flMiscCycle = 0;
			m_flMiscBlendOut = 0.15f;
			m_flMiscBlendIn = 0.1f;
			m_bMiscOnlyWhenStill = false;
			m_bMiscNoOverride = false;
			m_fMiscPlaybackRate = 1.0f;
		}
	}
	else if ( event == PLAYERANIMEVENT_PICKUP )
	{
		m_iMiscSequence = m_pOuter->LookupSequence( "pickup" );
		if ( m_iMiscSequence != -1 && !m_bReloading && !m_bPlayingMisc	)
		{
			m_bPlayingMisc = true;
			m_flMiscCycle = 0;
			m_flMiscBlendOut = 0.15f;
			m_flMiscBlendIn = 0.1f;
			m_bMiscOnlyWhenStill = false;
			m_bMiscNoOverride = false;
			m_fMiscPlaybackRate = 1.0f;
		}
	}
	else if ( event == PLAYERANIMEVENT_HEAL )
	{
		m_iMiscSequence = m_pOuter->LookupSequence( "heal" );
		if ( m_iMiscSequence != -1 && !m_bReloading && !m_bPlayingMisc	)
		{
			m_bPlayingMisc = true;
			m_flMiscCycle = 0;
			m_flMiscBlendOut = 0.15f;
			m_flMiscBlendIn = 0.1f;
			m_bMiscOnlyWhenStill = false;
			m_bMiscNoOverride = false;
			m_fMiscPlaybackRate = 1.0f;
		}
	}
	else if ( event == PLAYERANIMEVENT_KICK )
	{
		m_iMiscSequence = m_pOuter->LookupSequence( "kick" );
		if ( m_iMiscSequence != -1	)
		{
			m_bPlayingMisc = true;
			m_bReloading = false;
			m_flMiscCycle = 0;
			m_flMiscBlendOut = 0.15f;
			m_flMiscBlendIn = 0.1f;
			m_bMiscOnlyWhenStill = false;
			m_bMiscNoOverride = true;
			m_fMiscPlaybackRate = 1.0f;
#ifdef CLIENT_DLL
			C_ASW_Marine* pMarine = dynamic_cast<C_ASW_Marine*>(GetOuter());
#else
			CASW_Marine* pMarine = dynamic_cast<CASW_Marine*>(GetOuter());
#endif		
			if (pMarine)
				m_fMiscPlaybackRate *= MarineSkills()->GetSkillBasedValueByMarine(pMarine, ASW_MARINE_SKILL_MELEE, ASW_MARINE_SUBSKILL_MELEE_SPEED);
		}
	}
	else if ( event == PLAYERANIMEVENT_BAYONET )
	{
		m_iMiscSequence = m_pOuter->LookupSequence( "bayonet_stab" );
		if ( m_iMiscSequence != -1 )
		{
			m_bPlayingMisc = true;
			m_bReloading = false;
			m_flMiscCycle = 0;
			m_flMiscBlendOut = 0.15f;
			m_flMiscBlendIn = 0.1f;
			m_bMiscOnlyWhenStill = false;
			m_bMiscNoOverride = true;
			m_fMiscPlaybackRate = 1.0f;
		}
	}
	else if ( event == PLAYERANIMEVENT_GETUP )
	{
		m_iMiscSequence = m_pOuter->LookupSequence( "StandB_1" );
		if ( m_iMiscSequence != -1 )
		{
			m_bPlayingMisc = true;
			m_flMiscCycle = 0;
			m_flMiscBlendOut = 0.15f;
			m_flMiscBlendIn = 0;
			m_bMiscOnlyWhenStill = false;
			m_bMiscNoOverride = true;
			m_fMiscPlaybackRate = 1.0f;
		}
	}
	else if ( event == PLAYERANIMEVENT_THROW_GRENADE )
	{
		m_iMiscSequence = m_pOuter->LookupSequence( "grenade_roll_trim" );
		if ( m_iMiscSequence != -1 )
		{
			m_bPlayingMisc = true;
			m_flMiscCycle = 0;
			m_flMiscBlendOut = 0.15f;
			m_flMiscBlendIn = 0.15f;
			m_bMiscOnlyWhenStill = false;
			m_bMiscNoOverride = true;
			m_fMiscPlaybackRate = asw_flare_anim_speed.GetFloat();
		}
	}
	else
	{
		Assert( !"CASWPlayerAnimState::DoAnimationEvent" );
	}
}

int CASWPlayerAnimState::CalcWeaponSwitchLayerSequence()
{
	// single weapon switch anim
	int iWeaponSwitchSequence = m_pOuter->LookupSequence( "WeaponSwitch_smg1" );
	return iWeaponSwitchSequence;
}

int CASWPlayerAnimState::CalcReloadLayerSequence()
{	
	Activity idealActivity = ACT_RELOAD;
#ifdef CLIENT_DLL
	C_ASW_Marine* pMarine = dynamic_cast<C_ASW_Marine*>(GetOuter());
#else
	CASW_Marine* pMarine = dynamic_cast<CASW_Marine*>(GetOuter());
#endif
	bool bHasWeapon = (pMarine && pMarine->GetActiveASWWeapon());
	// allow our weapon to decide on the reload sequence
	if (bHasWeapon)
	{
		idealActivity = (Activity) pMarine->GetActiveASWWeapon()->ASW_SelectWeaponActivity(idealActivity);
	}
	return SelectWeightedSequence(idealActivity);
}


#ifdef CLIENT_DLL
	void CASWPlayerAnimState::UpdateLayerSequenceGeneric( int iLayer, bool &bEnabled,
						float &flCurCycle, int &iSequence, bool bWaitAtEnd,
						float fBlendIn, float fBlendOut, bool bMoveBlend, float fPlaybackRate)
	{
		if ( !bEnabled )
			return;

		CStudioHdr *hdr = GetOuter()->GetModelPtr();
		if ( !hdr )
			return;

		// Increment the fire sequence's cycle.
		flCurCycle += m_pOuter->GetSequenceCycleRate( hdr, iSequence ) * gpGlobals->frametime * fPlaybackRate;
		if ( flCurCycle > 1 )
		{
			if ( bWaitAtEnd )
			{
				flCurCycle = 1;
			}
			else
			{
				// Not firing anymore.
				bEnabled = false;
				iSequence = 0;
				return;
			}
		}

		// if this animation should blend out as we move, then check for dropping it completely since we're moving too fast
		float speed = 0;
		if (bMoveBlend)
		{
			Vector vel;
			GetOuterAbsVelocity( vel );

			float speed = vel.Length2D();

			if (speed > 50)
			{
				bEnabled = false;
				iSequence = 0;
				return;
			}
		}

		// Now dump the state into its animation layer.
		C_AnimationLayer *pLayer = m_pOuter->GetAnimOverlay( iLayer );

		pLayer->m_flCycle = flCurCycle;
		pLayer->m_nSequence = iSequence;

		pLayer->m_flPlaybackRate = fPlaybackRate;
		pLayer->m_flWeight = 1.0f;
		if (iLayer == RELOADSEQUENCE_LAYER)
		{
			// blend this layer in and out for smooth reloading
			if (flCurCycle < fBlendIn && fBlendIn>0)
			{
				pLayer->m_flWeight = clamp<float>(flCurCycle / fBlendIn,
					0.001f, 1.0f);
			}
			else if (flCurCycle >= (1.0f - fBlendOut) && fBlendOut>0)
			{
				pLayer->m_flWeight = clamp<float>((1.0f - flCurCycle) / fBlendOut,
					0.001f, 1.0f);
			}
			else
			{
				pLayer->m_flWeight = 1.0f;
			}
		}
		else
		{
			pLayer->m_flWeight = 1.0f;			
		}
		if (bMoveBlend)		
		{
			// blend the animation out as we move faster
			if (speed <= 50)			
				pLayer->m_flWeight *= (50.0f - speed) / 50.0f;
		}
		pLayer->m_nOrder = iLayer;
	}
#endif



void CASWPlayerAnimState::ComputeReloadSequence()
{
#ifdef CLIENT_DLL
	UpdateLayerSequenceGeneric( RELOADSEQUENCE_LAYER, m_bReloading, m_flReloadCycle, m_iReloadSequence, false, 0.15f,0.15f, false, m_fReloadPlaybackRate );
#else
	// Server doesn't bother with different fire sequences.
#endif
}

void CASWPlayerAnimState::ComputeWeaponSwitchSequence()
{
#ifdef CLIENT_DLL
	UpdateLayerSequenceGeneric( RELOADSEQUENCE_LAYER, m_bWeaponSwitching, m_flWeaponSwitchCycle, m_iWeaponSwitchSequence, false, 0, 0.5f );
#else
	// Server doesn't bother with different fire sequences.
#endif
}

// does misc gestures if we're not firing
void CASWPlayerAnimState::ComputeMiscSequence()
{
#ifdef CLIENT_DLL
	C_ASW_Marine* pMarine = dynamic_cast<C_ASW_Marine*>(GetOuter());
	bool bFiring = pMarine && pMarine->GetActiveASWWeapon() && pMarine->GetActiveASWWeapon()->IsFiring();
	if (m_bPlayingMisc && bFiring)
		m_bPlayingMisc = false;
	UpdateLayerSequenceGeneric( RELOADSEQUENCE_LAYER, m_bPlayingMisc, m_flMiscCycle, m_iMiscSequence, false, m_flMiscBlendIn, m_flMiscBlendOut, m_bMiscOnlyWhenStill, m_fMiscPlaybackRate );	
#else
	// Server doesn't bother with different fire sequences.
#endif
}

bool CASWPlayerAnimState::ShouldResetGroundSpeed( Activity oldActivity, Activity idealActivity )
{
	// If we went from idle to walk, reset the interpolation history.
	return ( (oldActivity == ACT_CROUCHIDLE || oldActivity == ACT_IDLE || oldActivity == ACT_IDLE_RELAXED
		|| oldActivity == ACT_MP_CROUCHWALK_ITEM1 || oldActivity == ACT_MP_STAND_ITEM1) && 
		(idealActivity == ACT_WALK || idealActivity == ACT_RUN_CROUCH || idealActivity == ACT_WALK_AIM_RIFLE
		|| idealActivity == ACT_WALK_AIM_PISTOL || idealActivity == ACT_RUN || idealActivity == ACT_RUN_AIM_RIFLE
		|| idealActivity == ACT_RUN_AIM_PISTOL || idealActivity == ACT_RUN_RELAXED || idealActivity == ACT_WALK_RELAXED
		|| idealActivity == ACT_MP_RUN_ITEM1 || idealActivity == ACT_MP_WALK_ITEM1) );
}


int CASWPlayerAnimState::CalcAimLayerSequence( float *flCycle, float *flAimSequenceWeight, bool bForceIdle )
{
	return m_pOuter->LookupSequence( "run_aiming_all" );
}


const char* CASWPlayerAnimState::GetWeaponSuffix()
{
	return 0;
}


int CASWPlayerAnimState::CalcFireLayerSequence(PlayerAnimEvent_t event)
{
	return SelectWeightedSequence( TranslateActivity(ACT_RANGE_ATTACK1) );
}


bool CASWPlayerAnimState::CanThePlayerMove()
{
	return m_pHelpers->ASWAnim_CanMove();
}

// NOTE: CalcMovementPlaybackRate compares the current speed of the marine entity to this value
//   and sets the playbackrate accordingly.  i.e. if marine is moving at the same speed as this,
//   the playback rate will be 1.  If marine is actually moving at half this speed, then playback
//   rate will be 0.5.
float CASWPlayerAnimState::GetCurrentMaxGroundSpeed()
{
	// find the speed of currently playing directional sequences when full blended in
	CStudioHdr *pStudioHdr = GetOuter()->GetModelPtr();

	if ( pStudioHdr == NULL )
		return 1.0f;

	int iMoveX = GetOuter()->LookupPoseParameter( pStudioHdr, "move_x" );
	int iMoveY = GetOuter()->LookupPoseParameter( pStudioHdr, "move_y" );
	if ( iMoveX < 0 || iMoveY < 0 )
			return 1.0f;

	float prevX = m_vLastMovePose.x; //GetOuter()->GetPoseParameter( iMoveX );
	float prevY = m_vLastMovePose.y; //GetOuter()->GetPoseParameter( iMoveY );

	float d = sqrt( prevX * prevX + prevY * prevY );
	float newX, newY;
	if ( d == 0.0 )
	{ 
		newX = 1.0;
		newY = 0.0;
	}
	else
	{
		newX = prevX / d;
		newY = prevY / d;
	}	

	m_vLastPrevMovePose.x = prevX;
	m_vLastPrevMovePose.y = prevY;
	m_vLastNextMovePose.x = newX;
	m_vLastNextMovePose.y = newY;
	m_flLastD = d;

	GetOuter()->SetPoseParameter( pStudioHdr, iMoveX, newX );
	GetOuter()->SetPoseParameter( pStudioHdr, iMoveY, newY );

	float flSequenceSpeed = GetOuter()->GetSequenceGroundSpeed( GetOuter()->GetSequence() );

	GetOuter()->SetPoseParameter( pStudioHdr, iMoveX, prevX );		// restore pose params
	GetOuter()->SetPoseParameter( pStudioHdr, iMoveY, prevY );

	if (asw_marine_speed_type.GetInt() == 2)	// just using the sequence speed
	{
		float flOuterSpeed = GetOuterXYSpeed();
		if (flOuterSpeed < ASW_WALK_POINT)
		{
			if (flSequenceSpeed > asw_walk_sequence_speed_cap.GetFloat())
				flSequenceSpeed = asw_walk_sequence_speed_cap.GetFloat();
			return flSequenceSpeed * asw_walk_speed_scale.GetFloat();
		}
		if (flSequenceSpeed > asw_sequence_speed_cap.GetFloat())
			flSequenceSpeed = asw_sequence_speed_cap.GetFloat();
		return flSequenceSpeed * asw_run_speed_scale.GetFloat();
	}

	if (asw_marine_speed_type.GetInt() == 1)	// just using fixed points
	{
		float flOuterSpeed = GetOuterXYSpeed();
		if (flOuterSpeed < ASW_WALK_POINT)
		{
			return ASW_WALK_SPEED;
		}
		return ASW_RUN_SPEED ;
	}

	// blend between fixed points and the sequence speed
	float flOuterSpeed = GetOuterXYSpeed();
	if (flOuterSpeed < ASW_WALK_POINT)
	{		
		return (ASW_WALK_SPEED * asw_walk_fixed_blend.GetFloat())
			+ (flSequenceSpeed * asw_walk_speed_scale.GetFloat() * (1.0f - asw_walk_fixed_blend.GetFloat()) );
	}
	return (ASW_RUN_SPEED * asw_run_fixed_blend.GetFloat())
			+ (flSequenceSpeed * asw_run_speed_scale.GetFloat() * (1.0f - asw_run_fixed_blend.GetFloat()) );
}


bool CASWPlayerAnimState::HandleJumping()
{
	if ( m_bJumping )
	{
		if ( m_bFirstJumpFrame )
		{
			m_bFirstJumpFrame = false;
			RestartMainSequence();	// Reset the animation.
		}

		// Don't check if he's on the ground for a sec.. sometimes the client still has the
		// on-ground flag set right when the message comes in.
		if (m_flJumpStartTime > gpGlobals->curtime)
			m_flJumpStartTime = gpGlobals->curtime;
		if ( gpGlobals->curtime - m_flJumpStartTime > 0.2f)
		{
			if ( m_pOuter->GetFlags() & FL_ONGROUND || GetOuter()->GetGroundEntity() != NULL)
			{
				m_bJumping = false;
				RestartMainSequence();	// Reset the animation.				
			}
		}
	}

	// Are we still jumping? If so, keep playing the jump animation.
	return m_bJumping;
}

bool CASWPlayerAnimState::IsCarryingSuitcase()
{
	C_ASW_Marine* pMarine = dynamic_cast<C_ASW_Marine*>(GetOuter());
	if (pMarine)
	{
		C_ASW_Weapon_Ammo_Bag *pAmmoBag = dynamic_cast<C_ASW_Weapon_Ammo_Bag*>(pMarine->GetActiveASWWeapon());
		if (pAmmoBag)
		{
			return true;
		}
	}
	return false;
}

Activity CASWPlayerAnimState::CalcMainActivity()
{
	float flOuterSpeed = GetOuterXYSpeed();

	if ( HandleJumping() )
	{
		return ACT_JUMP;
	}
	else
	{
		Activity idealActivity = ACT_IDLE; // was ACT_IDLE

		// asw - commented out crouching for now
		//if ( m_pOuter->GetFlags() & FL_DUCKING )
		//{
			//if ( flOuterSpeed > 0.1f )
				//idealActivity = ACT_RUN_CROUCH;
			//else
				//idealActivity = ACT_CROUCHIDLE;
		//}
		//else
		{
			if ( flOuterSpeed > 0.1f )
			{
				if ( flOuterSpeed > ASW_WALK_POINT )
				{
					idealActivity = ACT_RUN;
				}
				else
				{
					idealActivity = ACT_WALK;					
				}
			}
			else
			{
				CASW_Marine *pMarine = dynamic_cast<CASW_Marine*>(GetOuter());
				if (pMarine && pMarine->GetASWOrders() == ASW_ORDER_HOLD_POSITION && !pMarine->IsInhabited())
				{
#ifdef CLIENT_DLL
					if (asw_prevent_ai_crouch.GetBool() && ASWGameResource())
					{
						C_ASW_Game_Resource *pGameResource = ASWGameResource();
						int iMarineResourceIndex = -1;
						for (int m=0;m<pGameResource->GetMaxMarineResources();m++)
						{
							if (pGameResource->GetMarineResource(m) && pGameResource->GetMarineResource(m)->GetMarineEntity() == GetOuter())
							{
								iMarineResourceIndex = m;
								break;
							}
						}

						// find which marine info is ours
						if (iMarineResourceIndex!=-1 && ((1<<iMarineResourceIndex) & asw_prevent_ai_crouch.GetInt()))
						{
							// leave anim as standing idle
						}
						else
						{
							idealActivity = ACT_CROUCHIDLE;
						}
					}
					else
					{
						idealActivity = ACT_CROUCHIDLE;
					}
#else
					idealActivity = ACT_CROUCHIDLE;
#endif
				}
				// special animations for carrying a suitcase style weapon (sentry gun case, med satchel, ammo bag)
				//if (IsCarryingSuitcase())
					//idealActivity = ACT_WALK_PACKAGE;
			}
		}
		return idealActivity;
	}
}


void CASWPlayerAnimState::DebugShowAnimState( int iStartLine )
{
	engine->Con_NPrintf( iStartLine++, "fire  : %s, cycle: %.2f eyepitch:%f\n", m_bFiring ? GetSequenceName( m_pOuter->GetModelPtr(), m_iFireSequence ) : "[not firing]", m_flFireCycle, m_flEyePitch);
	Vector estimatedv(0,0,0), absv(0,0,0);	
#ifdef CLIENT_DLL
	GetOuter()->EstimateAbsVelocity(estimatedv);
#endif
	absv = GetOuter()->GetAbsVelocity();
	engine->Con_NPrintf( iStartLine++, "estv = %f absv = %f\n",
		VectorLength(estimatedv),
		VectorLength(absv));
	engine->Con_NPrintf( iStartLine++, "Clientonground = %d (%s) Flags: %d \n",
		( GetOuter()->GetFlags() & FL_ONGROUND ), GetOuter()->GetGroundEntity() ? GetOuter()->GetGroundEntity()->GetClassname() : "NULL", GetOuter()->GetFlags() );
	bool bMoving;
	//engine->Con_NPrintf( iStartLine++, "interpgroundspeed=%f calcmovementplaybackrate=%f\n", GetInterpolatedGroundSpeed(), CalcMovementPlaybackRate(&bMoving));
	engine->Con_NPrintf( iStartLine++, "calcmovementplaybackrate=%f\n", CalcMovementPlaybackRate(&bMoving));
	engine->Con_NPrintf( iStartLine++, "curmaxgroundspeed=%f\n", GetCurrentMaxGroundSpeed());	
	engine->Con_NPrintf( iStartLine++, "d=%f newX=%f newY=%f\n", m_flLastD, m_vLastNextMovePose.x, m_vLastNextMovePose.y);	
	engine->Con_NPrintf( iStartLine++, "prevX=%f prevY=%f\n", m_vLastPrevMovePose.x, m_vLastPrevMovePose.y);	
	BaseClass::DebugShowAnimState( iStartLine );	

	// Draw a green triangle on the ground for the feet yaw.
	float flBaseSize = 10;
	float flHeight = 80;
	Vector vBasePos = GetOuter()->GetAbsOrigin() + Vector( 0, 0, 5 );
	QAngle angles( 0, 0, 0 );
	Vector vForward, vRight, vUp;
	angles[YAW] = m_flCurrentFeetYaw;
	AngleVectors( angles, &vForward, &vRight, &vUp );
	debugoverlay->AddTriangleOverlay( vBasePos+vRight*flBaseSize/2, vBasePos-vRight*flBaseSize/2, vBasePos+vForward*flHeight, 0, 255, 0, 255, false, 0.01 );
}


void CASWPlayerAnimState::ComputeSequences( CStudioHdr *pStudioHdr )
{
	BaseClass::ComputeSequences(pStudioHdr);

	ComputeFireSequence();
	ComputeMiscSequence();
	ComputeReloadSequence();
	ComputeWeaponSwitchSequence();	
}


void CASWPlayerAnimState::ClearAnimationLayers()
{
	if ( !m_pOuter )
		return;

	m_pOuter->SetNumAnimOverlays( NUM_LAYERS_WANTED );
	for ( int i=0; i < m_pOuter->GetNumAnimOverlays(); i++ )
	{
		m_pOuter->GetAnimOverlay( i )->SetOrder( CBaseAnimatingOverlay::MAX_OVERLAYS );
	}
}


void CASWPlayerAnimState::ComputeFireSequence()
{
#ifdef CLIENT_DLL
	UpdateLayerSequenceGeneric( FIRESEQUENCE_LAYER, m_bFiring, m_flFireCycle, m_iFireSequence, false );
#else
	// Server doesn't bother with different fire sequences.
#endif
}


void CASWPlayerAnimState::GetOuterAbsVelocity( Vector& vel ) const
{
#if defined( CLIENT_DLL )
	C_ASW_Marine* pMarine = dynamic_cast<C_ASW_Marine*>(GetOuter());
	// for inhabited, predicted marines, just grab their actual velocity rather than
	//  relying on (the seemingly broken?) estimateabsvelocity
	if (pMarine != NULL && pMarine->IsInhabited() && pMarine->GetCommander() == C_BasePlayer::GetLocalPlayer())
		vel = pMarine->GetAbsVelocity();
	else
		GetOuter()->EstimateAbsVelocity( vel );
#else
	vel = GetOuter()->GetAbsVelocity();
#endif
}

float CASWPlayerAnimState::SetOuterBodyYaw( float flValue )
{
	C_ASW_Marine* pMarine = dynamic_cast<C_ASW_Marine*>(GetOuter());	
	int body_yaw = GetOuter()->LookupPoseParameter( "aim_yaw" );
	if ( body_yaw < 0 )
	{
		return 0;
	}
	if (pMarine && !pMarine->IsInhabited())
	{
		// let the ai_basenpc do this
	}

	SetOuterPoseParameter( body_yaw, flValue );
	return flValue;
}

void CASWPlayerAnimState::ComputePoseParam_BodyPitch(CStudioHdr *pStudioHdr)
{
	// Get pitch from v_angle
	float flPitch = m_flEyePitch;
	if ( flPitch > 180.0f )
	{
		flPitch -= 360.0f;
	}
	flPitch = clamp( flPitch, -90, 90 );

	// See if we have a blender for pitch
	int pitch = GetOuter()->LookupPoseParameter( "aim_pitch" );
	if ( pitch < 0 )
	{
		Msg("Couldn't find pitch pose parameter to set to %f\n", flPitch);
		return;
	}

	SetOuterPoseParameter( pitch, flPitch );
//	m_flLastBodyPitch = flPitch;
}

bool CASWPlayerAnimState::IsAnimatingReload()
{
	return m_bReloading;
}

bool CASWPlayerAnimState::IsAnimatingJump()
{
	return m_bJumping;
}

Activity CASWPlayerAnimState::TranslateActivity(Activity actDesired)
{
	Activity idealActivity = actDesired;
#ifdef CLIENT_DLL
	C_ASW_Marine* pMarine = dynamic_cast<C_ASW_Marine*>(GetOuter());
#else
	CASW_Marine* pMarine = dynamic_cast<CASW_Marine*>(GetOuter());
#endif
	bool bHasWeapon = (pMarine && pMarine->GetActiveASWWeapon());
	
	// todo? use relaxed anims if marine is in follow mode. And not play any special animations?
	//   (layered animations and firing while in follow mode cause problems with this)

	/*if (pMarine->GetASWOrders() == ASW_ORDER_FOLLOW)
	{
		
		switch( idealActivity )
		{			
			case ACT_WALK:			idealActivity = ACT_WALK_RELAXED; return idealActivity; break;
			case ACT_RUN:			idealActivity = ACT_RUN_RELAXED; return idealActivity; break;
			case ACT_IDLE:			idealActivity = ACT_IDLE_RELAXED; return idealActivity; break;
			default: break;
		}
	}*/

	if (bHasWeapon)
	{
		// allow the weapon to decide which type of animation to play
		idealActivity = (Activity) pMarine->GetActiveASWWeapon()->ASW_SelectWeaponActivity(idealActivity);
	}

	// comments left here in case we put the luggage anims back in (_SUITCASE is running, _PACKAGE is walking)
	//if (IsCarryingSuitcase())
		//idealActivity = ACT_WALK_SUITCASE;
	//if (IsCarryingSuitcase())
		//idealActivity = ACT_WALK_PACKAGE;	

	return idealActivity;
}