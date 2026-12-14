//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"

#if 0

#include "cs_playeranimstate.h"
#include "base_playeranimstate.h"
#include "tier0/vprof.h"
#include "animation.h"
#include "weapon_csbase.h"
#include "studio.h"
#include "apparent_velocity_helper.h"
#include "utldict.h"
#include "weapon_basecsgrenade.h"
#include "datacache/imdlcache.h"
#include "activitylist.h"
#include "utlmap.h"
#include "terroractivities.h"
#include "debugoverlay_shared.h"
#include "eventlist.h"
#include "weapons/terrorgun.h"
#include "weapons/firstaidkit.h"
#include "abilities/baseability.h"

extern ConVar mp_facefronttime;

#ifdef CLIENT_DLL
	#include "c_cs_player.h"
	#include "bone_setup.h"
	#include "interpolatedvar.h"
	#include "c_cs_hostage.h"
	#include "cdll_bounded_cvars.h"
	#include "convar_serverbounded.h"
	#include "prediction.h"

#ifdef TERROR
	#include "weapons/mountedgunclient.h"
	#include "clientterrorplayer.h"
	#include "input.h"
	#include "c_func_elevator.h"
#endif
#else
	#include "cs_player.h"
	#include "cs_simple_hostage.h"
#ifdef TERROR
	#include "weapons/mountedgunserver.h"
	#include "terrorplayer.h"
	#include "music.h"
	#include "func_elevator.h"
#endif
	#include "in_buttons.h"

#endif

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"


extern ConVar ZombieHunterGroundNormal;

ConVar SurvivorLean( "survivor_lean", "0", FCVAR_REPLICATED );
ConVar MinigunFireAnimSpeed( "z_minigun_fire_anim_speed", "1", FCVAR_REPLICATED, "cycle rate for main sequence when firing miniguns" );
ConVar MinigunFireAnim( "z_minigun_fire_anim", "0", FCVAR_REPLICATED, "survivors use a separate anim when firing miniguns" );
ConVar SurvivorLedgeGrabHealth( "survivor_ledge_grab_health", "300", FCVAR_REPLICATED );
#ifdef GAME_DLL
ConVar ZombieAnimIdleSpeedMin( "z_anim_idle_speed_min", "20", FCVAR_NONE, "Players moving slower than this use an ACT_IDLE variant" );
ConVar ZombieAnimIdleSpeedMax( "z_anim_idle_speed_max", "85", FCVAR_NONE, "Players moving slower than this and not pressing any movement buttons use an ACT_IDLE variant" );
#endif

#ifdef GAME_DLL
static ConVar fidget_min_interval( "fidget_min_interval", "10", 0 );
static ConVar fidget_max_interval( "fidget_max_interval", "20", 0 );
static const int FIDGET_POST_COMBAT_DELAY = 4;
#endif

#ifdef CLIENT_DLL
ConVar ShowPoseParams( "cl_showposeparams", "1", FCVAR_CHEAT );
#else
ConVar ShowPoseParams( "sv_showposeparams", "1", FCVAR_CHEAT );
#endif

#ifdef CLIENT_DLL
ConVar cl_movesetscycle( "cl_movesetscycle", "0" );
ConVar SurvivorMinLocalYaw( "survivor_min_local_yaw", "-45", FCVAR_CHEAT );
#endif
ConVar SurvivorIncapMaxYaw( "survivor_incapacitated_max_yaw", "180", FCVAR_CHEAT | FCVAR_REPLICATED );
ConVar ZombieBlendAttackLayer( "z_blend_attack_layer", "1", FCVAR_REPLICATED );

extern ConVar SurvivorLimpHealth;


// ------------------------------------------------------------------------------------------------ //
// CCSPlayerAnimState declaration.
// ------------------------------------------------------------------------------------------------ //

class CCSPlayerAnimState : public CBasePlayerAnimState, public ICSPlayerAnimState
{
public:
	DECLARE_CLASS( CCSPlayerAnimState, CBasePlayerAnimState );
	friend ICSPlayerAnimState* CreatePlayerAnimState( CBaseAnimatingOverlay *pEntity, ICSPlayerAnimStateHelpers *pHelpers, LegAnimType_t legAnimType, bool bUseAimSequences );

	CCSPlayerAnimState();

	virtual void Update( float eyeYaw, float eyePitch );

	virtual int DoAnimationEvent( PlayerAnimEvent_t event, int nData, int *newSequence, int *newLayer );
	virtual void DoAnimationEvent( int sequenceID, float rate, float holdTime ) {}
	virtual bool IsThrowingGrenade();
	virtual int CalcAimLayerSequence( float *flCycle, float *flAimSequenceWeight, bool bForceIdle );
	virtual void ClearAnimationState();
	virtual bool CanThePlayerMove();
	virtual float GetCurrentMaxGroundSpeed();
	virtual Activity CalcMainActivity();
	virtual int DebugShowAnimState( int iStartLine );
	virtual void ComputeSequences( CStudioHdr *pStudioHdr );
	virtual void ClearAnimationLayers();
	virtual Activity TranslateActivity( Activity actDesired ) const;
	virtual Activity UnTranslateActivity( Activity actTranslated ) const;
	virtual bool ShouldUpdateAnimState( void );
	virtual void OnMainSequenceChanged( int sequence );

#ifdef GAME_DLL
	virtual void OnMainActivityChanged( Activity newActivity, Activity oldActivity );
#else
	virtual Activity GetDefaultMainActivity( void );
#endif

	// TERROR:
	virtual bool IsHealing( void ) const
	{
#ifdef CLIENT_DLL
		CAnimationLayer *layer = m_pPlayer->GetAnimOverlay( FIRESEQUENCE_LAYER );
		if ( layer->GetSequence() < 0 || !layer->IsActive() )
			return false;

		MDLCACHE_CRITICAL_SECTION();
		Activity fireActivity = m_pPlayer->GetSequenceActivity( layer->GetSequence() );
		switch ( fireActivity )
		{
		case ACT_TERROR_CROUCH_HEAL_SELF:
		case ACT_TERROR_HEAL_SELF:
		case ACT_TERROR_CROUCH_HEAL_FRIEND:
		case ACT_TERROR_HEAL_FRIEND:
		case ACT_TERROR_CROUCH_HEAL_INCAPACITATED:
		case ACT_TERROR_HEAL_INCAPACITATED:
		case ACT_TERROR_HEAL_INCAPACITATED_ABOVE:
		case ACT_TERROR_CROUCH_HEAL_INCAPACITATED_ABOVE:
			return true;
		
		default:
			return false;
		}
#else
		return m_healing;
#endif
	}

	virtual bool ShouldHideWeapon( void ) const
	{
		if ( m_pPlayer->IsRevivingSomeone() )
		{
			return true;
		}

		CWeaponCSBase *weapon = m_pPlayer->GetActiveCSWeapon();

		if ( weapon )
		{
			if ( weapon->GetSlot() == WEAPON_SLOT_FIRSTAID )
			{
				CBaseBackpackItem *pBackpackItem = dynamic_cast< CBaseBackpackItem * >( weapon );
				if ( pBackpackItem && pBackpackItem->IsPerformingAction() )
				{
					return true;
				}
			}
		}

		return ( m_hideWeaponTimer.HasStarted() && !m_hideWeaponTimer.IsElapsed() );
	}

	virtual void FireEvent( const Vector& origin, const QAngle& angles, int event, const char *options );

	// TERROR:
	virtual bool IsJumping( void ) const
	{
		Activity activity = GetCurrentMainSequenceActivity();
		return ( activity == ACT_JUMP ||
			activity == ACT_TERROR_HUNTER_LUNGE ||
			activity == ACT_TERROR_HUNTER_LUNGE_WHILE_RUNNING );
	}

	virtual bool IsIncapAnimFinished( void ) const
	{
		if( GetCurrentMainSequenceActivity() == ACT_IDLE_INCAP )
			return true;

		return false;
	}

	virtual bool IsClimbingLedge( void ) const
	{
		return m_pPlayer->IsHangingFromLedge() && ( GetCurrentMainSequenceActivity() == ACT_TERROR_LEDGE_CLIMB || GetCurrentMainSequenceActivity() == ACT_TERROR_LEDGE_CLIMB_TO_CROUCH );
	}

	virtual void GetAccumulatedMotion( Vector *delta ) const
	{
		if ( delta )
		{
			*delta = m_accumulatedMotion;
		}
	}

	virtual void ClearAccumulatedMotion( void )
	{
		m_accumulatedMotion.Init();
	}

	virtual const QAngle& GetRenderAngles( void );

	virtual void OnStaggerStart( void )
	{
#ifdef GAME_DLL
		m_bFiring = false;
		m_iFireSequence = -1;
#endif
	}

	virtual bool IsPlayingGrenadeThrowAnim( void ) const
	{
#ifdef CLIENT_DLL
		return m_pPlayer->IsThrowingGrenade();
#endif
		return m_bThrowingGrenade;
	}

	void InitCS( CBaseAnimatingOverlay *pPlayer, ICSPlayerAnimStateHelpers *pHelpers, LegAnimType_t legAnimType, bool bUseAimSequences );

	virtual void OnNewModel( void );

protected:

	int CalcFireLayerSequenceWithActivities( PlayerAnimEvent_t event );// Going to make a separate one for the new method to keep separate for merging
	void ComputeFireSequence( CStudioHdr *pStudioHdr );

	int CalcReloadLayerSequenceWithActivities( PlayerAnimEvent_t event );
	void ComputeReloadSequence( CStudioHdr *pStudioHdr );
	void ComputeAltReloadSequence( CStudioHdr *pStudioHdr );

	int CalcDeployLayerSequenceWithActivities( PlayerAnimEvent_t event );

	int CalcFlinchLayerSequenceWithActivities( PlayerAnimEvent_t event );
	void ComputeFlinchSequence( CStudioHdr *pStudioHdr );

	void ComputeFidgetSequence( CStudioHdr *pStudioHdr );

	int CalcTurnLayerSequenceWithActivities( void );
	void ComputeTurnSequence( CStudioHdr *pStudioHdr );

	int CalcGrenadeHaulbackSequence( void ) const;
	int CalcGrenadeHoldSequence( void ) const;
	int CalcGrenadeThrowSequence( void ) const;
	bool IsOuterGrenadePrimed();
	void ComputeGrenadeSequence( CStudioHdr *pStudioHdr );
	int GetOuterGrenadeThrowCounter();

	bool HandleJumping();

	bool IsBeingRevived( void ) const;

	void UpdateLayerSequenceGeneric( CStudioHdr *pStudioHdr, int iLayer, bool &bEnabled, float &flCurCycle, int &iSequence, bool bWaitAtEnd, float flRate = 1.0f, bool loopsAtEnd = false, bool *firstLoop = NULL );

	// TERROR:
	virtual void		ComputePoseParam_MoveYaw( CStudioHdr *pStudioHdr );
	// virtual void		ComputePoseParam_BodyPitch( CStudioHdr *pStudioHdr );  (not different from base class, not overridden)
	virtual void		ComputePoseParam_BodyYaw( void );
	virtual void		OnFeetFixedUp( void );

	virtual void		CachePoseParameters( void );

	void DriveYawTowardsEyeYaw( const float maxDelta, const float speed );

	// Terror backport
	virtual void		UpdateFootYaws();	// For use in the BodyYaw part of computing pose param.  Handles Current and Goal foot yaw.
	virtual bool		ForceFeetToEyes() { return m_AnimConfig.m_flMinBodyYawDegrees >= -1.0f && m_AnimConfig.m_flMaxBodyYawDegrees <= 1.0f; }

	virtual bool		CanPoseParamsConverge( int leadParam, int trailParam ) const
	{
		if ( !m_pPlayer )
			return false;

		if ( m_pPlayer->IsIncapacitated() )
			return false;

		if ( m_pPlayer->GetMoveType() == MOVETYPE_LADDER )
			return false;

		if ( m_pPlayer->IsPounceVictim() )
			return false;

		if ( m_pPlayer->IsPouncing() )
			return false;

		if ( m_pPlayer->IsA( ZOMBIE_HUNTER ) && m_pPlayer->IsLunging() )
		{
			Activity mainActivity = GetCurrentMainSequenceActivity();
			if ( mainActivity == ACT_TERROR_HUNTER_LUNGE_ONTO_WALL )
			{
				return false;
			}
		}

		if ( m_pPlayer->m_grenadeLayerSequence != 0 )
			return false;

		if ( m_pPlayer->GetMinigun() != 0 )
			return false;

		return true;
	}

	void UpdateFiringLimitedMaxBodyYaw( CModAnimConfig *config )
	{
		if ( m_pPlayer->m_fireLayerStartTime > 0.0f && m_pPlayer->m_fireLayerStartTime < gpGlobals->curtime )
		{
			// Tank attacks need the feet facing in the eye direction, so we blend into/out of clamping the yaw to avoid a pop.
			const float fireFadeInDuration = 0.2f;	// fade in fire yaw clamping over this duration
			const float fireHoldDuration = 1.0f;	// hold fire yaw clamping over this duration
			const float fireFadeOutDuration = 0.2f;	// fade out fire yaw clamping over this duration

			float elapsedTime = gpGlobals->curtime - m_pPlayer->m_fireLayerStartTime;
			if ( elapsedTime < fireFadeInDuration + fireHoldDuration + fireFadeOutDuration )
			{
				float firePercent = 0.0f;
				if ( elapsedTime < fireFadeInDuration )
				{
					firePercent = elapsedTime/fireFadeInDuration;
				}
				else
				{
					elapsedTime -= fireFadeInDuration;
					if ( fireFadeInDuration < fireHoldDuration )
					{
						firePercent = 1.0f;
					}
					else
					{
						elapsedTime -= fireFadeOutDuration;
						firePercent = 1.0f - elapsedTime/fireFadeOutDuration;
					}
				}
				config->m_flMinBodyYawDegrees = -0.1f * firePercent + -90.0f * ( 1 - firePercent );
				config->m_flMaxBodyYawDegrees = -config->m_flMinBodyYawDegrees;
			}
			else
			{
				config->m_flMinBodyYawDegrees = -90.0f;
				config->m_flMaxBodyYawDegrees = 90.0f;
			}
		}
		else
		{
			config->m_flMinBodyYawDegrees = -90.0f;
			config->m_flMaxBodyYawDegrees = 90.0f;
		}
}

	virtual void UpdateAnimConfig( CModAnimConfig *config )
	{
		VPROF( "CCSPlayerAnimState::UpdateAnimConfig" );

		float playbackRate = 1.0f;

		CWeaponCSBase *currentWeapon = m_pPlayer ? m_pPlayer->GetActiveCSWeapon() : NULL;
		CSWeaponID currentWeaponID = currentWeapon ? currentWeapon->GetWeaponID() : WEAPON_NONE;
		if ( m_currentWeapon != currentWeaponID )
		{
			m_currentWeapon = currentWeaponID;
			if ( !m_hideWeaponTimer.HasStarted() || m_hideWeaponTimer.IsElapsed() )
			{
				m_hideWeaponTimer.Start( 0.2f );	// switching weapons always hides briefly
			}
		}

		if ( m_pPlayer && m_pPlayer->GetMoveType() == MOVETYPE_LADDER )
		{
			config->m_flMinBodyYawDegrees = -180.0f;
			config->m_flMaxBodyYawDegrees = 180.0f;

			Vector vel;
			GetOuterAbsVelocity( vel );

#ifdef CLIENT_DLL
			CFuncElevator *elevator = m_pPlayer->GetElevator();
			if ( elevator && !C_BasePlayer::IsLocalPlayer( m_pPlayer ) )
			{
				vel.z -= elevator->GetCurrentSpeed();
			}
#endif

			float speed = fabs( vel.z );
			const float ClimbSpeed = 100.0f;
			playbackRate = speed / ClimbSpeed;
		}
		else if ( m_pPlayer && m_pPlayer->IsIncapacitated() )
		{
			m_lastReviveTime = gpGlobals->curtime;
			config->m_flMinBodyYawDegrees = -SurvivorIncapMaxYaw.GetFloat();
			config->m_flMaxBodyYawDegrees = SurvivorIncapMaxYaw.GetFloat();
		}
		else if ( m_pPlayer && m_pPlayer->IsPounceVictim() )
		{
			config->m_flMinBodyYawDegrees = -180.0f;
			config->m_flMaxBodyYawDegrees = 180.0f;
		}
		else if ( m_pPlayer->IsA( ZOMBIE_TANK ) )
		{
			Activity mainActivity = GetCurrentMainSequenceActivity();
			if ( mainActivity == ACT_TERROR_HULK_VICTORY || mainActivity == ACT_TERROR_HULK_VICTORY_B )
			{
				config->m_flMinBodyYawDegrees = -180.0f;
				config->m_flMaxBodyYawDegrees = 180.0f;
			}
			else if ( mainActivity == ACT_TANK_OVERHEAD_THROW || mainActivity == ACT_HULK_THROW )
			{
				config->m_flMinBodyYawDegrees = -0.1f;
				config->m_flMaxBodyYawDegrees = 0.1f;
			}
			else if ( m_pPlayer->IsMotionControlledZ( mainActivity ) )
			{
				config->m_flMinBodyYawDegrees = -180.0f;
				config->m_flMaxBodyYawDegrees = 180.0f;
			}
			else
			{
				UpdateFiringLimitedMaxBodyYaw( config );
			}
		}
#ifdef CLIENT_DLL
		else if ( C_TerrorPlayer::IsLocalOrInEyeTerrorPlayer( m_pPlayer ) && 
			!input->CAM_IsThirdPerson( m_pPlayer->GetSplitScreenPlayerSlot() != -1 ? m_pPlayer->GetSplitScreenPlayerSlot() : 0 ) && 
			!m_pPlayer->IsInThirdPersonView() )
		{
			config->m_flMinBodyYawDegrees = SurvivorMinLocalYaw.GetFloat();
			config->m_flMaxBodyYawDegrees = 90.0f;
		}
#endif
		else if ( m_pPlayer->IsA( ZOMBIE_HUNTER ) && m_pPlayer->IsLunging() )
		{
			Activity mainActivity = GetCurrentMainSequenceActivity();
			if ( mainActivity == ACT_TERROR_HUNTER_LUNGE_ONTO_WALL )
			{
				config->m_flMinBodyYawDegrees = -180.0f;
				config->m_flMaxBodyYawDegrees = 180.0f;
			}
		}
		else if ( m_pPlayer->GetIdealViewDistance() != 0.0f )
		{
			config->m_flMinBodyYawDegrees = -180.0f;
			config->m_flMaxBodyYawDegrees = 180.0f;
		}
		else if ( m_pPlayer->IsA( ZOMBIE_BOOMER ) )
		{
			UpdateFiringLimitedMaxBodyYaw( config );
		}
		else
		{
			config->m_flMinBodyYawDegrees = -90.0f;
			config->m_flMaxBodyYawDegrees = 90.0f;
		}

		if ( m_pPlayer->GetMinigun() != NULL )
		{
			if ( m_pPlayer->GetTimeSinceLastFiredWeapon() < 0.3f )
			{
				playbackRate = MinigunFireAnimSpeed.GetFloat();
			}
		}

		GetOuter()->SetPlaybackRate( playbackRate );

#ifdef CLIENT_DLL
		HandleJumping();
#endif
	}

private:

	// Current state variables.
	bool m_bJumping;			// Set on a jump event.
	float m_flJumpStartTime;
	bool m_bFirstJumpFrame;
	bool m_bFalling;

	// TERROR:
	bool m_healing;
	IntervalTimer m_reviveTimer;
	CountdownTimer m_hideWeaponTimer;

	void ZeroHeadYawAndPitch( void );
	int m_poseParamWalkX;
	int m_poseParamWalkY;
	int m_poseParamRunX;
	int m_poseParamRunY;
	int m_poseParamCrouchWalkX;
	int m_poseParamCrouchWalkY;
	int m_poseParamTongueAngle;
	int m_poseParamDismount;
	int m_poseParamVertVel;
	int m_poseParamHorizVel;

	float m_prevVelocityTime;
	Vector m_prevVelocity;
	Vector m_accel;

	CSWeaponID m_currentWeapon;

	CountdownTimer m_surpressMainBlendTimer;

	QAngle m_hunterRenderAngles;

	bool m_bInAir;
	float m_flAirStartTime;

	// Aim sequence plays reload while this is on.
	bool m_bReloading;
	float m_flReloadCycle;
	int m_iReloadSequence;
	float m_flReloadHoldEndTime;	// Intermediate shotgun reloads get held a fraction of a second
	bool m_bAltReloading;
	float m_flAltReloadCycle;
	int m_iAltReloadSequence;
	float m_flAltReloadHoldEndTime;	// Intermediate shotgun reloads get held a fraction of a second
	void CancelReload( void );

	// This is set to true if ANY animation is being played in the fire layer.
	bool m_bFiring;						// If this is on, then it'll continue the fire animation in the fire layer
										// until it completes.
	int m_iFireSequence;				// (For any sequences in the fire layer, including grenade throw).
	PlayerAnimEvent_t m_fireEvent;		// Event that started m_iFireSequence, so we can check for changes later.
	float m_flFireCycle;
	PlayerAnimEvent_t m_delayedFire;	// if we fire while reloading, delay the fire by one frame so we can cancel the reload first
	CountdownTimer m_queuedMuzzleFlash;
	float m_flFireRateOverride;
	Activity m_fireMainActivity;		// If the main activity changes, change our fire activity

	// These control grenade animations.
	bool m_bHaulingBackGrenade;
	bool m_holdingGrenade;
	bool m_bThrowingGrenade;
	float m_flGrenadeCycle;
	int m_iGrenadeSequence;
	int m_iLastThrowGrenadeCounter;	// used to detect when the guy threw the grenade.
	Activity m_grenadeMainActivity;		// If the main activity changes, change our grenade activity

	// Flinch animations
	bool m_bFlinching;
	float m_flFlinchCycle;
	int m_iFlinchSequence;
	CountdownTimer m_flinchLoopTimer;	///< While this is not elapsed, keep our flinch going strong
	bool m_newFlinch;					///< Is this the first time through the flinch (if looping)

	// Fidget animations
	bool m_bFidgeting;
	float m_flFidgetCycle;
	int m_iFidgetSequence;
	CountdownTimer m_fidgetTimer;

	// Turn animations
	bool m_bTurning;
	float m_flTurnCycle;
	int m_iTurnSequence;

	// Incap main activity state
	bool m_beingRevived;
	float m_lastReviveTime;
	CountdownTimer m_reviveSafetyTimer; // if we haven't gotten a revive end or cancel event when this expires, maybe we missed it.

	// TERROR:
	Vector2D m_vLastWalkMovePose;
	Vector2D m_vLastRunMovePose;
	Vector2D m_vLastCrouchWalkMovePose;

	float m_lastMotionAccumulationCycle;
	Vector m_accumulatedMotion;

#ifdef CLIENT_DLL
	void ApplyQueuedMainSequence( void );
	int m_queuedMainSequence;
#else
	CountdownTimer m_runningDuration;
#endif

#ifdef TERROR
	CTerrorPlayer *m_pPlayer;
#else
	CCSPlayer *m_pPlayer;
#endif

	ICSPlayerAnimStateHelpers *m_pHelpers;
};


ICSPlayerAnimState* CreatePlayerAnimState( CBaseAnimatingOverlay *pEntity, ICSPlayerAnimStateHelpers *pHelpers, LegAnimType_t legAnimType, bool bUseAimSequences )
{
	CCSPlayerAnimState *pRet = new CCSPlayerAnimState;
	pRet->InitCS( pEntity, pHelpers, legAnimType, bUseAimSequences );
	return pRet;
}


// ------------------------------------------------------------------------------------------------ //
// CCSPlayerAnimState implementation.
// ------------------------------------------------------------------------------------------------ //

CCSPlayerAnimState::CCSPlayerAnimState() RESTRICT
{
	m_pOuter = NULL;

	// TERROR:
	m_healing = false;
	m_flFireRateOverride = 1.0f;

	m_bJumping = false;
	m_flJumpStartTime = 0.0f;
	m_bFirstJumpFrame = false;
	m_bInAir = false;
	m_flAirStartTime = 0.0f;
	m_bFalling = false;

	CancelReload();

	m_bFiring = false;
	m_iFireSequence = -1;
	m_flFireCycle = 0.0f;
	m_delayedFire = PLAYERANIMEVENT_COUNT;
	m_queuedMuzzleFlash.Invalidate();

	m_bFlinching = false;
	m_iFlinchSequence = -1;
	m_flFlinchCycle = 0.0f;

	m_bFidgeting = false;
	m_iFidgetSequence = -1;
	m_flFidgetCycle = 0.0f;

	m_bTurning = false;
	m_iTurnSequence = -1;
	m_flTurnCycle = 0.0f;

	m_bThrowingGrenade = false;
	m_bHaulingBackGrenade = false;
	m_holdingGrenade = false;
	m_flGrenadeCycle = 0.0f;
	m_iGrenadeSequence = -1;
	m_iLastThrowGrenadeCounter = 0;

	m_lastReviveTime = 0.0f;

	m_accumulatedMotion.Init();

	m_pPlayer = NULL;

	m_pHelpers = NULL;

	m_vLastWalkMovePose.Init();
	m_vLastRunMovePose.Init();
	m_vLastCrouchWalkMovePose.Init();

#ifdef CLIENT_DLL
	m_queuedMainSequence = -1;
#endif

	m_prevVelocityTime = 0.0f;

	m_poseParamWalkX = -1;
	m_poseParamWalkY = -1;
	m_poseParamRunX = -1;
	m_poseParamRunY = -1;
	m_poseParamCrouchWalkX = -1;
	m_poseParamCrouchWalkY = -1;
	m_poseParamTongueAngle = -1;
	m_poseParamDismount = -1;
	m_poseParamVertVel = -1;
	m_poseParamHorizVel = -1;

	m_hunterRenderAngles.Invalidate();
}


void CCSPlayerAnimState::InitCS( CBaseAnimatingOverlay *pEntity, ICSPlayerAnimStateHelpers *pHelpers, LegAnimType_t legAnimType, bool bUseAimSequences )
{
	CModAnimConfig config;
	config.m_flMaxBodyYawDegrees = 90;
	config.m_flMinBodyYawDegrees = -90;
	config.m_LegAnimType = legAnimType;
	config.m_bUseAimSequences = bUseAimSequences;

#ifdef TERROR
	m_pPlayer = ToTerrorPlayer( pEntity );
	Assert( m_pPlayer );
#else
	m_pPlayer = ToCSPlayer( pEntity );
#endif

	m_pHelpers = pHelpers;

	BaseClass::Init( pEntity, config );
}

//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::Update( float eyeYaw, float eyePitch )
{
	BaseClass::Update( eyeYaw, eyePitch );

#ifdef CLIENT_DLL
	bool isCrouched = ( m_pOuter->GetFlags() & FL_DUCKING ) != 0;
	bool isOnGround = ( m_pOuter->GetFlags() & FL_ONGROUND ) != 0;

	m_hunterRenderAngles.Invalidate();

	// If we're a hunter, and we're crouched on the ground, try to align our model with the ground normal
	if ( isCrouched && isOnGround && m_pPlayer && m_pPlayer->IsA( ZOMBIE_HUNTER ) )
	{
		trace_t trace;
		Vector origin = m_pOuter->GetAbsOrigin();
		UTIL_TraceEntity( m_pOuter, origin, origin + Vector( 0, 0, -32 ),
			m_pPlayer->PlayerSolidMask(), m_pOuter, COLLISION_GROUP_NONE, &trace );

		if ( !trace.startsolid && trace.fraction >= 0.0f && trace.fraction < 1.0f )
		{
			Vector groundNormal = trace.plane.normal;
			if ( groundNormal.z >= ZombieHunterGroundNormal.GetFloat() )
			{
				Vector forward, right, up;
				AngleVectors( m_angRender, &forward, &right, &up );
				up = groundNormal;
				right = forward.Cross( up );	// compute right from up and forward
				forward = up.Cross( right );	// recompute forward including pitch

				// Turn up/right/forward back into QAngles
				// Don't use VectorAngles - it's calculates left exactly backwards, so it comes
				// up with our right.  If we explicitly copy VectorAngles code and give it the
				// correct left (-right), everything works.

				float xyDist = sqrtf( forward[0] * forward[0] + forward[1] * forward[1] );

				// enough here to get angles?
				if ( xyDist > 0.001f )
				{
					// (yaw)	y = ATAN( forward.y, forward.x );		-- in our space, forward is the X axis
					m_hunterRenderAngles[1] = RAD2DEG( atan2f( forward[1], forward[0] ) );

					// The engine does pitch inverted from this, but we always end up negating it in the DLL
					// UNDONE: Fix the engine to make it consistent
					// (pitch)	x = ATAN( -forward.z, sqrt(forward.x*forward.x+forward.y*forward.y) );
					m_hunterRenderAngles[0] = RAD2DEG( atan2f( -forward[2], xyDist ) );

					// (roll)	z = ATAN( left.z, up.z );
					m_hunterRenderAngles[2] = RAD2DEG( atan2f( -right[2], up[2] ) );
				}
			}
		}
	}
#endif
}


#ifdef GAME_DLL
//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::OnMainActivityChanged( Activity newActivity, Activity oldActivity )
{
	BaseClass::OnMainActivityChanged( newActivity, oldActivity );

	if ( !m_pPlayer )
	{
		return;
	}

	if ( m_pPlayer->IsMotionControlledXY( newActivity ) )
	{
		// reset the motion extraction system
		m_pPlayer->SetCycle( 0.0f );
		RestartMainSequence();
		ClearAccumulatedMotion();
		m_lastMotionAccumulationCycle = 0.0f;
	}
	else if ( m_pPlayer->IsMotionControlledXY( oldActivity ) )
	{
		CBaseAbility *ability = m_pPlayer->GetCustomAbility();
		if ( ability )
		{
			const float staggerDelay = 1.0f;
			if ( staggerDelay > 0.0f && ability->GetActivationTimeRemaining() < staggerDelay )
			{
				ability->StartActivationTimer( staggerDelay );
			}
		}
	}
}
#endif


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::OnMainSequenceChanged( int sequence )
{
#ifdef CLIENT_DLL
	m_queuedMainSequence = sequence;
#endif
}


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL
void CCSPlayerAnimState::ApplyQueuedMainSequence( void )
{
	if ( m_queuedMainSequence < 0 )
	{
		return;
	}

	Activity oldActivity = UnTranslateActivity( m_pPlayer->GetSequenceActivity( m_pPlayer->GetSequence() ) );
	Activity newActivity = UnTranslateActivity( m_pPlayer->GetSequenceActivity( m_queuedMainSequence ) );

	m_pPlayer->SetSequence( m_queuedMainSequence );
	m_pPlayer->m_flAnimTime = gpGlobals->curtime;

	if ( cl_movesetscycle.GetBool() )
	{
		// If starting/stopping movement sets cycle, only keep cycle when going between walk and run anims
		if ( (oldActivity == ACT_WALK || oldActivity == ACT_RUN || oldActivity == ACT_RUN_CROUCH) && (newActivity == ACT_WALK || newActivity == ACT_RUN || newActivity == ACT_RUN_CROUCH) )
		{
			// Walk -> run etc don't restart cycle
		}
		else
		{
			m_pPlayer->SetCycle(0);
		}
	}
	else
	{
		// If starting/stopping movement doesn't set the cycle, only keep cycle when going into walk and run anims
		if ( newActivity == ACT_WALK || newActivity == ACT_RUN || newActivity == ACT_RUN_CROUCH )
		{
			// Walk -> run etc don't restart cycle
		}
		else
		{
			m_pPlayer->SetCycle(0);
		}
	}

	CStudioHdr *pStudioHdr = m_pPlayer->GetModelPtr();
	if ( pStudioHdr )
	{
		// if we're a PZ respawning from a boomer gib, we'll have 1 sequence until the model catches up...
		if ( m_queuedMainSequence < pStudioHdr->GetNumSeq() )
		{
			m_pPlayer->ResetSequenceInfo();
		}
	}

	m_pPlayer->SetReceivedSequence();

	// render bounds may have changed
	m_pPlayer->UpdateVisibility();

	m_queuedMainSequence = -1;
}
#endif


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::CancelReload( void )
{
	m_bReloading = false;
	m_flReloadCycle = 0.0f;
	m_iReloadSequence = -1;
	m_flReloadHoldEndTime = 0.0f;

	m_bAltReloading = false;
	m_flAltReloadCycle = 0.0f;
	m_iAltReloadSequence = -1;
	m_flAltReloadHoldEndTime = 0.0f;
}


//--------------------------------------------------------------------------------------------------------
const QAngle& CCSPlayerAnimState::GetRenderAngles( void )
{
	// If we're a hunter, and we're crouched on the ground, try to align our model with the ground normal
	if ( m_hunterRenderAngles.IsValid() )
	{
		return m_hunterRenderAngles;
	}

	return m_angRender;
}


//--------------------------------------------------------------------------------------------------------
void ComputeMovementPoseParams( CBaseAnimating *ent,
							   int iMoveX, int iMoveY,
							   float speed, float maxSpeed,
							   float yaw, Vector2D *savedParams )
{
	CStudioHdr *hdr = ent->GetModelPtr();

	if ( iMoveX < 0 || iMoveY < 0 )
		return;

	// Setup the 9-way blend parameters based on our speed and direction.
	Vector2D vCurMovePose( 0, 0 );

	bool isMoving = ( speed > MOVING_MINIMUM_SPEED );
	if ( isMoving )
	{
		float flPlaybackRate = speed / maxSpeed;
		flPlaybackRate = clamp( flPlaybackRate, 0.01, 10 );	// don't go nuts here.
		vCurMovePose.x = cos( DEG2RAD( yaw ) ) * flPlaybackRate;
		vCurMovePose.y = -sin( DEG2RAD( yaw ) ) * flPlaybackRate;
	}

	ent->SetPoseParameter( hdr, iMoveX, vCurMovePose.x );
	ent->SetPoseParameter( hdr, iMoveY, vCurMovePose.y );

	if ( savedParams )
	{
		if ( fabs(vCurMovePose.x) < 0.01 )
		{
			vCurMovePose.x = 0.0f;
		}
		if ( fabs(vCurMovePose.y) < 0.01 )
		{
			vCurMovePose.y = 0.0f;
		}
		*savedParams = vCurMovePose;
	}
}


//--------------------------------------------------------------------------------------------------------------
inline bool IsOnLadder( trace_t &trace )
{
	if ( trace.contents & CONTENTS_LADDER )
		return true;

	IPhysicsSurfaceProps *pPhysProps = MoveHelper( )->GetSurfaceProps();
	if ( pPhysProps )
	{
		surfacedata_t *pSurfaceData = pPhysProps->GetSurfaceData( trace.surface.surfaceProps );
		if ( pSurfaceData )
		{
			if ( pSurfaceData->game.climbable != 0 )
				return true;
		}
	}

	return false;
}


//--------------------------------------------------------------------------------------------------------------
// TERROR:
void CCSPlayerAnimState::ComputePoseParam_MoveYaw( CStudioHdr *pStudioHdr )
{
	VPROF( "CCSPlayerAnimState::ComputePoseParam_MoveYaw" );

	BaseClass::ComputePoseParam_MoveYaw( pStudioHdr );
	if ( !m_pPlayer )
	{
		return;
	}

	Vector vel;
	GetOuterAbsVelocity( vel );
	float speed = vel.Length2D();

	// Compute the walk_x and walk_y pose params
	float maxSpeed = m_pPlayer->GetWalkTopSpeed();

	float flAdjustYaw = m_flLastMoveYaw;
#ifdef CLIENT_DLL
	C_BasePlayer *pBasePlayer = ToBasePlayer( GetOuter() );
	if ( pBasePlayer && pBasePlayer->IsBehindLocalPlayer() )
	{
		flAdjustYaw = SnapYawTo( flAdjustYaw );
	}
#endif
	ComputeMovementPoseParams( GetOuter(), m_poseParamWalkX, m_poseParamWalkY, speed, maxSpeed, flAdjustYaw, &m_vLastWalkMovePose );

	// Compute the run_x and run_y pose params
	maxSpeed = m_pPlayer->GetRunTopSpeed();
	ComputeMovementPoseParams( GetOuter(), m_poseParamRunX, m_poseParamRunY, speed, maxSpeed, flAdjustYaw, &m_vLastRunMovePose );

	// Compute the crouchwalk_x and crouchwalk_y pose params
	maxSpeed = m_pPlayer->GetCrouchTopSpeed();
	ComputeMovementPoseParams( GetOuter(), m_poseParamCrouchWalkX, m_poseParamCrouchWalkY, speed, maxSpeed, flAdjustYaw, &m_vLastCrouchWalkMovePose );

	if ( SurvivorLean.GetBool() && m_pPlayer->GetTeamNumber() == TEAM_SURVIVOR )
	{
		// Track velocity and estimate accel (stairstepped - no easy way to get smooth accel)
		if ( m_prevVelocityTime + 0.1f < gpGlobals->curtime )
		{
			float deltaT = gpGlobals->curtime - m_prevVelocityTime;
			Vector deltaVel = vel - m_prevVelocity;

			m_accel = deltaVel / deltaT;

			m_prevVelocityTime = gpGlobals->curtime;
			m_prevVelocity = vel;
		}

		// Compute lean directions based on foot direction
		QAngle forwardAngles( 0, m_flCurrentFeetYaw, 0 );
		Vector forward, right;
		AngleVectors( forwardAngles, &forward, &right, NULL );

		float scaleFactor = 0.35;
		float forwardAccel = forward.Dot( m_accel ) * scaleFactor;
		float sideAccel = right.Dot( m_accel ) * scaleFactor;

		forwardAccel = clamp( forwardAccel, -45, 45 );
		sideAccel = clamp( sideAccel, -45, 45 );

		// Smooth accel by blending from the current value toward the desired (stairstepped) value.
		float percent = 0.1f;
		float currentForward = m_pPlayer->GetPoseParameter( m_poseParamMoveX ) * 90 - 45;
		forwardAccel = forwardAccel * percent + currentForward * ( 1 - percent );

		float currentSide = m_pPlayer->GetPoseParameter( m_poseParamMoveY ) * 90 - 45;
		sideAccel = sideAccel * percent + currentSide * ( 1 - percent );

		m_pPlayer->SetPoseParameter( pStudioHdr, m_poseParamMoveX, forwardAccel );
		m_pPlayer->SetPoseParameter( pStudioHdr, m_poseParamMoveY, sideAccel );
	}

	Activity currentActivity = GetCurrentMainSequenceActivity();
	switch ( currentActivity )
	{
	case ACT_CLIMB_UP:
	case ACT_CLIMB_DOWN:
		{
			trace_t trace;

			Vector forward = -m_pPlayer->GetLastLadderNormal();
//			AngleVectors( QAngle( 0, m_angRender[YAW], 0 ), &forward );

			Vector start = m_pPlayer->GetAbsOrigin();
			Vector end = start + forward * 64;

#ifdef CLIENT_DLL
			// precision issues - trace a subset of the player in case the origin get transmitted enough to nudge him into a wall...
			Vector inset( 1, 1, 0 );
			Vector mins = m_pPlayer->GetPlayerMins() + inset;
			Vector maxs = m_pPlayer->GetPlayerMaxs() - inset;
#else
			Vector mins = m_pPlayer->GetPlayerMins();
			Vector maxs = m_pPlayer->GetPlayerMaxs();
#endif

			float bottom = start.z;
			float top = start.z + maxs.z - 1.0f;

			maxs.z = 1.0f; // trace in 1 inch segments

			float testZ = top;
			while ( testZ >= bottom )
			{
				start.z = end.z = testZ;
				CTraceFilterNoNPCsOrPlayer filter( NULL, COLLISION_GROUP_NONE );
				UTIL_TraceHull( start, end, mins, maxs, (m_pPlayer->PlayerSolidMask() & ~(CONTENTS_PLAYERCLIP | CONTENTS_MONSTERCLIP)), &filter, &trace );
				if ( trace.fraction < 1.0f )
				{
					if ( IsOnLadder( trace ) )
					{
						break;
					}
				}
#ifdef CLIENT_DLL
//				NDebugOverlay::SweptBox( trace.startpos, trace.endpos, mins, maxs, vec3_angle, 255, 0, 0, 10, 0.1f );
#endif
				testZ -= 1.0f;
			}

			if ( m_poseParamDismount >= 0 )
			{
				float fraction = (top - testZ) / (top - bottom);
				m_pPlayer->SetPoseParameter( m_poseParamDismount, fraction );
			}
			break;
		}

	// Hunter Lunge and Pounce in-air poseparameter driving
	case ACT_TERROR_HUNTER_LUNGE:
	case ACT_TERROR_HUNTER_LUNGE_IDLE:
	case ACT_TERROR_HUNTER_POUNCE:
	case ACT_TERROR_HUNTER_POUNCE_IDLE:
		{
			// fwd velocity
			Vector vel;
			GetOuterAbsVelocity( vel );

			// gross attempt to get the min/max z vel for this jump, based on fwd vel...
			// the intention is to have the "vert_vel" poseparam move thru it's entire
			// local range (0-1) throughout each jump -- start near 0, cross 0.5 around apex, and 1 near landing.
			float fVelFwd = clamp( vel.Length2D(), 10.0f, 600.0f );
			float fVelZ = vel.z;
			float fZ_range = RemapVal( fVelFwd, 10.0f, 600.0f, 750.0f, 350.0f );

			// Msg("vert vel is %.2f. XY vel is %.2f. ZRange is %.2f\n", fVelZ, fVelFwd, fZ_range );

			fVelZ = RemapVal( fVelZ, fZ_range*-1, fZ_range, 0.0f, 1.0f );

			fVelFwd = clamp( fVelFwd, 0.0f, 600.0f );
			fVelFwd = RemapVal( fVelFwd, 0.0f, 500.0f, 0.0f, 1.0f );

			m_pPlayer->SetPoseParameter( m_poseParamVertVel , 1.0f - fVelZ );
			m_pPlayer->SetPoseParameter( m_poseParamHorizVel, fVelFwd );
			break;
		}

	case ACT_TERROR_DRAGGING_FROM_TONGUE:
	case ACT_TERROR_HANGING_FROM_TONGUE:
	{
		// Set the victim's tongue angle
			CTerrorPlayer *pPuller = m_pPlayer->GetTongueOwner();
			if ( pPuller && m_poseParamTongueAngle >= 0 )
			{
				Vector usToThem = m_pPlayer->GetTongueDestination( false ) - m_pPlayer->GetAbsOrigin();
				usToThem.z += VEC_VIEW.z * 0.5f; // the above line is feet to feet, and we want eyes to chest.
				usToThem.NormalizeInPlace();
				float clampMin = ( currentActivity == ACT_TERROR_DRAGGING_FROM_TONGUE ? 0.f : -0.5f );
				clamp( usToThem.z, clampMin, 1.f );
				m_pPlayer->SetPoseParameter( m_poseParamTongueAngle, usToThem.z );
			}
			break;
		}
	}
}


//--------------------------------------------------------------------------------------------------------------
// TERROR:
/*
void CCSPlayerAnimState::ComputePoseParam_BodyPitch( CStudioHdr *pStudioHdr )
{
	BaseClass::ComputePoseParam_BodyPitch( pStudioHdr );
}
*/

//--------------------------------------------------------------------------------------------------------------
// Terror backport
void CCSPlayerAnimState::UpdateFootYaws()
{
	VPROF( "CCSPlayerAnimState::UpdateFootYaws" );
	// Override, not extend

	// Find out which way he's running (m_flEyeYaw is the way he's looking).
	Vector vel;
	GetOuterAbsVelocity( vel );
	bool bIsMoving = vel.Length2D() > MOVING_MINIMUM_SPEED;
	bool wasBackpedaling = m_isBackpedaling;
	m_isBackpedaling = false;

	// If he's rotated his view further than the model can turn, correct him.
	float flDiff = AngleNormalize( m_flCurrentFeetYaw - m_flEyeYaw );
	if ( flDiff > m_AnimConfig.m_flMaxBodyYawDegrees )
	{
		m_flCurrentFeetYaw = m_flEyeYaw + m_AnimConfig.m_flMaxBodyYawDegrees;
	}
	else if ( flDiff < m_AnimConfig.m_flMinBodyYawDegrees )
	{
		m_flCurrentFeetYaw = m_flEyeYaw + m_AnimConfig.m_flMinBodyYawDegrees;
	}

	if ( m_pPlayer->GetMoveType() == MOVETYPE_LADDER )
	{
		Vector ladderNormal = m_pPlayer->GetLadderNormal();
		QAngle angles;
		VectorAngles( -ladderNormal, angles );
		m_flGoalFeetYaw = AngleNormalize( angles[YAW] );
		return;
	}

	if ( m_pPlayer->GetMinigun() != NULL )
	{
		Vector dirToMinigun = m_pPlayer->GetMinigun()->GetAbsOrigin() - m_pPlayer->GetAbsOrigin();
		dirToMinigun.NormalizeInPlace();

		QAngle angles;
		VectorAngles( dirToMinigun, angles );
		m_flGoalFeetYaw = AngleNormalize( angles[YAW] );
		return;
	}

	Activity mainActivity = GetCurrentMainSequenceActivity();
	if ( m_pPlayer->IsA( ZOMBIE_HUNTER ) )
	{
		if ( mainActivity == ACT_TERROR_HUNTER_LUNGE_ONTO_WALL )
		{
			Vector ladderNormal = m_pPlayer->GetLadderNormal();
			QAngle angles;
			VectorAngles( -ladderNormal, angles );
			m_flGoalFeetYaw = AngleNormalize( angles[YAW] );
			return;
		}
	}

	if ( m_pPlayer->IsRenderYawOverridden() )
	{
		m_flGoalFeetYaw = m_pPlayer->GetOverriddenRenderYaw();
		return;
	}

	// If we just initialized this guy (maybe he just came into the PVS), then immediately
	// set his feet in the right direction, otherwise they'll spin around from 0 to the 
	// right direction every time someone switches spectator targets.
	if ( !m_bCurrentFeetYawInitialized )
	{
		m_bCurrentFeetYawInitialized = true;
		m_flGoalFeetYaw = m_flCurrentFeetYaw = m_flEyeYaw;
		m_flLastTurnTime = 0.0f;
	}
	else if ( bIsMoving )
	{
		float prevFeetYaw = m_flGoalFeetYaw;
		m_flGoalFeetYaw = RAD2DEG( atan2( vel.y, vel.x ) );

		// If he's running backwards, flip his feet backwards.
		// If he is switching strafe directions, he should also flip to prevent a 180 spin
		Vector vEyeYaw( cos( DEG2RAD( m_flEyeYaw ) ), sin( DEG2RAD( m_flEyeYaw ) ), 0 );
		Vector vFeetYaw( cos( DEG2RAD( m_flGoalFeetYaw ) ), sin( DEG2RAD( m_flGoalFeetYaw ) ), 0 );
		float lookMoveDot = vEyeYaw.Dot( vFeetYaw );
		float goalFootChange = fabs( AngleNormalize(m_flGoalFeetYaw - prevFeetYaw) );
		if ( wasBackpedaling )
		{
			goalFootChange = fabs( AngleNormalize(AngleNormalize(m_flGoalFeetYaw + 180.0f) - prevFeetYaw) );
		}

		bool shouldBackpedal = false;
		if ( lookMoveDot < -0.5f )
		{
			shouldBackpedal = true;
		}

		if ( lookMoveDot < 0.2f )
		{
			if ( wasBackpedaling )
			{
				if ( goalFootChange < 90.0f )
				{
					shouldBackpedal = true;
				}
			}
			else
			{
				if ( goalFootChange > 175.0f )
				{
					shouldBackpedal = true;
				}
			}
		}

		if( shouldBackpedal )
		{
			// So that is "If we are moving backwards, or if we are making a 180 (+/- e) change and not moving forwards."
			// The -.5 is such a large number to handle sidesteping and mousing in to the turn.
			// The 175 is that large to handle slight mouse turns while in a reversed sidestep.
			m_flGoalFeetYaw += 180;
			m_isBackpedaling = true;
		}
		else
		{
			m_isBackpedaling  = false;
		}
	}
	else if ( (gpGlobals->curtime - m_flLastTurnTime) > mp_facefronttime.GetFloat() )
	{
		// player didn't move & turn for quite some time
		if( m_flGoalFeetYaw != m_flEyeYaw )
			m_flGoalFeetYaw = m_flEyeYaw;
	}

	// If he's wants to rotate his view further than the model can turn, correct him.
	flDiff = AngleNormalize( m_flGoalFeetYaw - m_flEyeYaw );
	if ( flDiff > m_AnimConfig.m_flMaxBodyYawDegrees )
	{
		m_flGoalFeetYaw = m_flEyeYaw + m_AnimConfig.m_flMaxBodyYawDegrees;
		OnFeetFixedUp();
	}
	else if ( flDiff < m_AnimConfig.m_flMinBodyYawDegrees )
	{
		m_flGoalFeetYaw = m_flEyeYaw + m_AnimConfig.m_flMinBodyYawDegrees;
		OnFeetFixedUp();
	}
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::DriveYawTowardsEyeYaw( const float maxDelta, const float speed )
{
	m_flGoalFeetYaw = m_flEyeYaw;
	m_flGoalFeetYaw = AngleNormalize( m_flGoalFeetYaw );

	if ( m_flCurrentFeetYaw != m_flGoalFeetYaw )
	{
		ConvergeAngles( m_flGoalFeetYaw, speed, maxDelta,
			gpGlobals->frametime, m_flCurrentFeetYaw );

		m_flLastTurnTime = gpGlobals->curtime;
	}

	float flCurrentTorsoYaw = AngleNormalize( m_flEyeYaw - m_flCurrentFeetYaw );

	// Rotate entire body into position
	m_angRender[YAW] = m_flCurrentFeetYaw;
	m_angRender[PITCH] = m_angRender[ROLL] = 0;

	SetOuterBodyYaw( flCurrentTorsoYaw );
	g_flLastBodyYaw = flCurrentTorsoYaw;
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::ZeroHeadYawAndPitch( void )
{
	if ( m_poseParamHeadYaw >= 0 )
	{
		m_pPlayer->SetPoseParameter( m_poseParamHeadYaw, 0.5f );
	}

	if ( m_poseParamHeadPitch >= 0 )
	{
		m_pPlayer->SetPoseParameter( m_poseParamHeadPitch, 0.5f );
	}
}


//--------------------------------------------------------------------------------------------------------------
// TERROR:
void CCSPlayerAnimState::ComputePoseParam_BodyYaw()
{
	VPROF( "CCSPlayerAnimState::ComputePoseParam_BodyYaw" );

#ifdef TERROR
	Assert( m_pPlayer );
	if ( !m_pPlayer )
		return;

	// Zero out the head if we pick up a healthkit or gas tank/can.
	Activity actMain = GetCurrentMainSequenceActivity();
	if ( actMain == ACT_TERROR_ITEM_PICKUP )
	{
		ZeroHeadYawAndPitch();
	}

	if ( m_pPlayer->GetPlayerPositionEntity() )
	{
		ZeroHeadYawAndPitch();

		const QAngle &view = m_pPlayer->GetPlayerPositionEntity()->GetAbsAngles();
		m_flEyeYaw = view[ YAW ];

		DriveYawTowardsEyeYaw( 0, 0 );
	}
	if ( m_pPlayer->IsIncapacitated() && !m_pPlayer->IsHangingFromLedge() )
	{
		BaseClass::ComputePoseParam_BodyYaw();
	}
	else if ( m_pPlayer->IsHangingFromLedge() )
	{
		ZeroHeadYawAndPitch();

		Vector forward = vec3_origin - m_pPlayer->GetHangNormal();
		QAngle facing;
		VectorAngles( forward, facing );
		m_flEyeYaw = facing[ YAW ];

		DriveYawTowardsEyeYaw( m_AnimConfig.m_flMaxBodyYawDegrees, 270.0f );
	}
	else if ( m_pPlayer->GetReviveTarget() != NULL )
	{
		CTerrorPlayer *incap = m_pPlayer->GetReviveTarget();

		Vector forward = incap->GetAbsOrigin() - m_pPlayer->GetAbsOrigin();
		QAngle facing;
		VectorAngles( forward, facing );
		m_flEyeYaw = facing[ YAW ];

		DriveYawTowardsEyeYaw( m_AnimConfig.m_flMaxBodyYawDegrees, 270.0f );
	}
	// Look at the player we are healing.
	else if ( m_pPlayer->IsPerformingActionOnSomeoneElse() )
	{
		// Get the player we are healing.
		CTerrorPlayer *pTarget = m_pPlayer->GetPlayerIAmPerformingActionOn();
		if ( pTarget )
		{
			// Find the forward facing direction and adjust the head yaw.
			Vector vecForward = pTarget->GetAbsOrigin() - m_pPlayer->GetAbsOrigin();
			QAngle angFacing;
			VectorAngles( vecForward, angFacing );
			m_flEyeYaw = angFacing[YAW];

			DriveYawTowardsEyeYaw( m_AnimConfig.m_flMaxBodyYawDegrees, 270.0f );
		}
	}
	else if ( m_pPlayer->IsPerformingActionOnSelf() )
	{
		ZeroHeadYawAndPitch();
	}
	else if ( GetCurrentMainSequenceActivity() == ACT_TERROR_SHOVED_BACKWARD ||
			GetCurrentMainSequenceActivity() == ACT_TERROR_SHOVED_FORWARD ||
			GetCurrentMainSequenceActivity() == ACT_TERROR_SHOVED_LEFTWARD ||
			GetCurrentMainSequenceActivity() == ACT_TERROR_SHOVED_RIGHTWARD )
	{
		ZeroHeadYawAndPitch();

		if ( m_pPlayer->GetStaggerDir() )
		{
			Vector forward = *m_pPlayer->GetStaggerDir();
			QAngle facing;
			VectorAngles( forward, facing );
			m_flEyeYaw = facing[ YAW ];
			switch ( GetCurrentMainSequenceActivity() )
			{
			case ACT_TERROR_SHOVED_BACKWARD:
				m_flEyeYaw += 180;
				break;
			case ACT_TERROR_SHOVED_FORWARD:
				break;
			case ACT_TERROR_SHOVED_LEFTWARD:
				m_flEyeYaw += -90;
				break;
			case ACT_TERROR_SHOVED_RIGHTWARD:
				m_flEyeYaw += 90;
				break;
			}

			m_flEyeYaw = AngleNormalize( m_flEyeYaw );

			DriveYawTowardsEyeYaw( 0, 270.0f );
		}
	}
	else
#endif
	{
		if ( m_pPlayer->IsA( ZOMBIE_TANK ) && ( GetCurrentMainSequenceActivity() == ACT_TERROR_HULK_VICTORY || GetCurrentMainSequenceActivity() == ACT_TERROR_HULK_VICTORY_B ) )
		{
			return;
		}

		// If we can see threats, the body and head need to track (keep the gun pointed where the player is looking, since he might be about to shoot)
		if ( m_pPlayer->CanSeeThreats() )
		{
			const float snapDuration = 3.0f;
			float newPitch = m_flEyePitch;
			if ( newPitch > 180.0f )
			{
				newPitch -= 360.0f;
			}
			newPitch = clamp( newPitch, -90, 90 );
			SnapPoseParams( m_poseParamHeadPitch, m_poseParamBodyPitch, newPitch, snapDuration );
			SnapPoseParams( m_poseParamHeadYaw, m_poseParamBodyYaw, AngleNormalize( m_flEyeYaw - m_flCurrentFeetYaw ), snapDuration );
		}

		BaseClass::ComputePoseParam_BodyYaw();

		/*
		// If we're moving our feet yaw while standing still, play an ACT_TURN overlay
		if ( m_flCurrentFeetYaw != m_flGoalFeetYaw )
		{
			const float MinTurnAngle = 15.0f; // smaller angles than this don't need a turn anim
			bool turning = fabs( m_flCurrentFeetYaw - m_flGoalFeetYaw ) > MinTurnAngle;
			if ( turning )
			{
				if ( !m_bTurning )
				{
					m_flTurnCycle = 0;
					m_iTurnSequence = CalcTurnLayerSequenceWithActivities();
					m_bTurning = (m_iTurnSequence != -1);
				}
			}
		}
		*/
	}
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::OnFeetFixedUp( void )
{
	/*
	if ( !m_bTurning )
	{
		m_flTurnCycle = 0;
		m_iTurnSequence = CalcTurnLayerSequenceWithActivities();
		m_bTurning = (m_iTurnSequence != -1);
	}
	*/
}


//--------------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::OnNewModel( void )
{
	BaseClass::OnNewModel();
}


//--------------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::CachePoseParameters( void ) RESTRICT
{
	BaseClass::CachePoseParameters();
	Assert(m_pPlayer == GetOuter());
	CBaseAnimatingOverlay * const RESTRICT pOuter = GetOuter();
	m_poseParamWalkX = pOuter->LookupPoseParameter( "walk_x" );
	m_poseParamWalkY = pOuter->LookupPoseParameter( "walk_y" );
	m_poseParamRunX = pOuter->LookupPoseParameter( "run_x" );
	m_poseParamRunY = pOuter->LookupPoseParameter( "run_y" );
	m_poseParamCrouchWalkX = pOuter->LookupPoseParameter( "crouchwalk_x" );
	m_poseParamCrouchWalkY = pOuter->LookupPoseParameter( "crouchwalk_y" );
	m_poseParamTongueAngle = pOuter->LookupPoseParameter( "tongue_angle" );
	m_poseParamDismount = pOuter->LookupPoseParameter( "dismount" );
	m_poseParamVertVel = pOuter->LookupPoseParameter( "vert_vel" );
	m_poseParamHorizVel = pOuter->LookupPoseParameter( "horiz_vel" );
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::ClearAnimationState()
{
	m_bJumping = false;
	m_bFiring = false;
	m_bFlinching = false;
	m_bFidgeting = false;
	m_bTurning = false;
	m_bFalling = false;
	m_bThrowingGrenade = m_bHaulingBackGrenade = m_holdingGrenade = false;
	m_iLastThrowGrenadeCounter = GetOuterGrenadeThrowCounter();
	CancelReload();

	m_beingRevived = false;
	m_reviveSafetyTimer.Invalidate();
	m_lastReviveTime = 0.0f;
	m_lastMotionAccumulationCycle = 0.0f;
	m_accumulatedMotion.Init();

	BaseClass::ClearAnimationState();
}


//--------------------------------------------------------------------------------------------------------
bool CCSPlayerAnimState::IsBeingRevived( void ) const
{
	if ( !m_pPlayer || !m_pPlayer->IsIncapacitatedRevivable() )
	{
		return false;
	}

	const float GracePeriod = 1.0f; // still play the incap main activity for this long for the revive to blend in
	if ( m_reviveTimer.HasStarted() && m_reviveTimer.IsGreaterThen( GracePeriod ) )
	{
		return true;
	}

	return false;
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::FireEvent( const Vector& origin, const QAngle& angles, int event, const char *options )
{
	switch ( event )
	{
	case AE_HIDE_WEAPON:
		{
			if ( !options )
				break;

			float duration = atof( options );
			m_hideWeaponTimer.Start( duration );
			break;
		}

	case AE_ATTACK_START:
		{
			m_flFireRateOverride = 1.0f;
			break;
		}
	}
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::DoAnimationEvent( PlayerAnimEvent_t event, int nData, int *newSequence, int *newLayer )
{
	Assert( event != PLAYERANIMEVENT_THROW_GRENADE );

	if ( m_bFidgeting )
	{
		m_flFidgetCycle = 0;
		m_bFidgeting = false;
		m_iFidgetSequence = -1;
	}

	MDLCACHE_CRITICAL_SECTION();
	switch ( event )
	{
	case PLAYERANIMEVENT_REVIVE_START:
		m_beingRevived = true;
		m_lastMotionAccumulationCycle = 0.0f;
		m_accumulatedMotion.Init();
		m_reviveSafetyTimer.Start( 5.5f ); // if we go this long without a cancel or revive event, fake a cancel.
		break;

	case PLAYERANIMEVENT_REVIVE_CANCEL:
		if ( m_beingRevived )
		{
			m_beingRevived = false;
			m_reviveSafetyTimer.Invalidate();
		}
		break;

	case PLAYERANIMEVENT_REVIVE_END:
		m_beingRevived = false;
		m_lastReviveTime = gpGlobals->curtime;
		m_reviveSafetyTimer.Invalidate();
		break;

	case PLAYERANIMEVENT_GESTURE:
#ifdef CLIENT_DLL
		{
			C_AnimationLayer *layer = m_pPlayer->GetAnimOverlay( GESTURESEQUENCE_LAYER );
			{
				m_pPlayer->SetOverlayPrevEventCycle( GESTURESEQUENCE_LAYER, -0.01 );
				layer->m_flLayerAnimtime = gpGlobals->curtime;
				layer->SetSequence( nData );
				layer->SetCycle( 0.0f );

				if ( layer->GetSequence() > 0 )
				{
					layer->SetWeight( 1.0f );
					layer->SetOrder( GESTURESEQUENCE_LAYER );
				}
				else
				{
					layer->SetWeight( 0.0f );
					layer->SetOrder( CBaseAnimatingOverlay::MAX_OVERLAYS );
				}
			}
		}
#endif
		break;

	case PLAYERANIMEVENT_GRENADE_HAULBACK:
#ifndef CLIENT_DLL
		m_iGrenadeSequence = CalcGrenadeHaulbackSequence();
		m_grenadeMainActivity = GetCurrentMainSequenceActivity();
		m_bThrowingGrenade = false;
		m_holdingGrenade = false;
		if ( m_iGrenadeSequence != -1 )
		{
			m_bHaulingBackGrenade = true;
			m_flGrenadeCycle = 0;
			if ( newSequence )
			{
				*newSequence = m_iGrenadeSequence;
			}

			if ( newLayer )
			{
				*newLayer = GRENADESEQUENCE_LAYER;
			}
		}
		else
		{
			m_bHaulingBackGrenade = false;
		}
#endif
		break;

	case PLAYERANIMEVENT_GRENADE_HOLD_LOOP:
#ifndef CLIENT_DLL
		m_iGrenadeSequence = CalcGrenadeHaulbackSequence();
		m_grenadeMainActivity = GetCurrentMainSequenceActivity();
		m_bThrowingGrenade = false;
		m_bHaulingBackGrenade = false;
		if ( m_iGrenadeSequence != -1 )
		{
			m_holdingGrenade = true;
			m_flGrenadeCycle = 0;
			if ( newSequence )
			{
				*newSequence = m_iGrenadeSequence;
			}

			if ( newLayer )
			{
				*newLayer = GRENADESEQUENCE_LAYER;
			}
		}
		else
		{
			m_holdingGrenade = false;
		}
#endif
		break;

	case PLAYERANIMEVENT_GRENADE_TOSS:
#ifndef CLIENT_DLL
		m_iGrenadeSequence = CalcGrenadeThrowSequence();
		m_grenadeMainActivity = GetCurrentMainSequenceActivity();
		m_bHaulingBackGrenade = false;
		m_holdingGrenade = false;
		if ( m_iGrenadeSequence != -1 )
		{
			m_bThrowingGrenade = true;
			m_flGrenadeCycle = 0;
			if ( newSequence )
			{
				*newSequence = m_iGrenadeSequence;
			}

			if ( newLayer )
			{
				*newLayer = GRENADESEQUENCE_LAYER;
			}
		}
		else
		{
			m_bThrowingGrenade = false;
		}
#endif
		break;

	case PLAYERANIMEVENT_GRENADE_CANCEL:
#ifndef CLIENT_DLL
		m_bHaulingBackGrenade = false;
		m_bThrowingGrenade = false;
		m_holdingGrenade = false;
		m_iGrenadeSequence = -1;
		if ( newSequence )
		{
			*newSequence = m_iGrenadeSequence;
		}

		if ( newLayer )
		{
			*newLayer = GRENADESEQUENCE_LAYER;
		}
#endif
		break;

	case PLAYERANIMEVENT_ATTACK_CANCEL:
		m_bFiring = false;
		m_iFireSequence = -1;
		if ( newSequence )
		{
			*newSequence = m_iFireSequence;
		}

		if ( newLayer )
		{
			*newLayer = FIRESEQUENCE_LAYER;
		}
		break;

	case PLAYERANIMEVENT_FIRE_GUN_PRIMARY:
	case PLAYERANIMEVENT_FIRE_GUN_SECONDARY:
	case PLAYERANIMEVENT_MELEE:
	case PLAYERANIMEVENT_MELEE_SWEEP:
	case PLAYERANIMEVENT_MELEE_SHOVE:
	case PLAYERANIMEVENT_MELEE_STRAIGHT:
	case PLAYERANIMEVENT_MELEE_STOMP:
	case PLAYERANIMEVENT_HEAL_SELF_START:
	case PLAYERANIMEVENT_HEAL_FRIEND_START:
	case PLAYERANIMEVENT_HEAL_INCAPACITATED_START:
	case PLAYERANIMEVENT_HEAL_INCAPACITATED_ABOVE_START:
	case PLAYERANIMEVENT_HEAL_END:
	case PLAYERANIMEVENT_PICKUP_ITEM:
	case PLAYERANIMEVENT_TUG:
	case PLAYERANIMEVENT_HULK_THROW:
	case PLAYERANIMEVENT_POUNCE_ATTACK:
		if ( event == PLAYERANIMEVENT_FIRE_GUN_PRIMARY || event == PLAYERANIMEVENT_FIRE_GUN_SECONDARY )
		{
			const float snapDuration = 3.0f;
			float newPitch = m_flEyePitch;
			if ( newPitch > 180.0f )
			{
				newPitch -= 360.0f;
			}
			newPitch = clamp( newPitch, -90, 90 );
			float pitchDiff = SnapPoseParams( m_poseParamHeadPitch, m_poseParamBodyPitch, newPitch, snapDuration );
			float yawDiff = SnapPoseParams( m_poseParamHeadYaw, m_poseParamBodyYaw, AngleNormalize( m_flEyeYaw - m_flCurrentFeetYaw ), snapDuration );

			if ( m_pPlayer->GetMinigun() != NULL )
			{
				return -1; // don't play these when we're using a mounted gun...
			}

			if ( fabs( pitchDiff ) > 20.0f || fabs( yawDiff ) > 20.0f )
			{
				if ( m_iFireSequence <= 0 )
				{
					m_surpressMainBlendTimer.Start( 0.5f );
				}
			}
		}

		if ( m_pPlayer && m_pPlayer->IsIncapacitated() && event == PLAYERANIMEVENT_FIRE_GUN_PRIMARY )
		{
#ifdef CLIENT_DLL
			m_pPlayer->ProcessMuzzleFlashEvent();
#endif
			return -1;
		}

		// Regardless of what we're doing in the fire layer, restart it.
		m_flFireCycle = 0;

		if ( nData > 0 )
		{
			// CalcFireLayerSequence has side effects - do it first, then override
			m_iFireSequence = CalcFireLayerSequenceWithActivities( event );
			m_iFireSequence = nData;
		}
		else
		{
			m_iFireSequence = CalcFireLayerSequenceWithActivities( event );
		}
		m_fireEvent = event;
		m_bFiring = m_iFireSequence != -1;
		m_fireMainActivity = GetCurrentMainSequenceActivity();

		// If we are interrupting a (shotgun) reload, cancel the reload, and fire next frame.
		if ( m_bFiring && (m_bReloading || m_bAltReloading) )
		{
			CancelReload();

			m_delayedFire = event;
			m_bFiring = false;
			m_iFireSequence = -1;

			m_bReloading = false;
			m_bAltReloading = false;

			// Firing cancels reload anim...
#ifndef CLIENT_DLL
			CAnimationLayer *pLayer = m_pOuter->GetAnimOverlay( RELOADSEQUENCE_LAYER );
			if ( pLayer )
			{
				pLayer->m_flWeight = 0.0f;
				pLayer->m_nOrder = 15;
			}

			pLayer = m_pOuter->GetAnimOverlay( RELOADALTSEQUENCE_LAYER );
			if ( pLayer )
			{
				pLayer->m_flWeight = 0.0f;
				pLayer->m_nOrder = 15;
			}

			// ...and grenade throw anim.
			pLayer = m_pOuter->GetAnimOverlay( GRENADESEQUENCE_LAYER );
			if ( pLayer )
			{
				pLayer->m_flWeight = 0.0f;
				pLayer->m_nOrder = 15;
			}
#endif
		}

#ifdef CLIENT_DLL
		if ( m_bFiring && !(m_bReloading || m_bAltReloading) && ( event == PLAYERANIMEVENT_FIRE_GUN_PRIMARY || event == PLAYERANIMEVENT_FIRE_GUN_SECONDARY ) )
		{
			bool bLocalPlayer = C_BasePlayer::IsLocalPlayer( m_pPlayer );
			bool bFirstPrediction = prediction->InPrediction() && prediction->IsFirstTimePredicted(); // By definition local

			if ( !bLocalPlayer || bFirstPrediction )
			{
				// Force gpGlobals->curtime to be what prediction will set it to
				CCurTimeScopeGuard guard( m_pPlayer->GetFinalPredictedTime(), bFirstPrediction );

				if ( m_queuedMuzzleFlash.HasStarted() && !m_queuedMuzzleFlash.IsElapsed() )
				{
					m_pPlayer->ProcessMuzzleFlashEvent();
				}
				m_queuedMuzzleFlash.Start( 0.1f );		
			}
		}
#endif

		m_flFireRateOverride = 1.0f;

		if ( newSequence )
		{
			*newSequence = m_iFireSequence;
		}

		if ( newLayer )
		{
			*newLayer = FIRESEQUENCE_LAYER;
		}

		return m_iFireSequence;

	case PLAYERANIMEVENT_FLINCH_FRONT:
	case PLAYERANIMEVENT_FLINCH_BACK:
		{
			if( m_pPlayer && m_pPlayer->IsA( ZOMBIE_TANK ) )
			{
				if ( m_pPlayer->IsIncapacitated() )
					break;

				if ( m_bFiring && m_fireEvent == PLAYERANIMEVENT_MELEE_SWEEP )
					break; // don't flinch while pounding the ground

				if ( GetCurrentMainSequenceActivity() == ACT_TERROR_SHOVED_BACKWARD ||
					GetCurrentMainSequenceActivity() == ACT_TERROR_SHOVED_FORWARD ||
					GetCurrentMainSequenceActivity() == ACT_TERROR_SHOVED_LEFTWARD ||
					GetCurrentMainSequenceActivity() == ACT_TERROR_SHOVED_RIGHTWARD )
					break; // don't flinch while staggering

				// Hulks don't restart their flinch.
				if( m_flinchLoopTimer.IsElapsed() )
				{
					m_newFlinch = true;// We are not flinching now, so we need to fade in to it.
					if( m_flFlinchCycle > 1.0f )
						m_flFlinchCycle = 0;// Last flinch left this at 1.02.  Litterbug.  Need to be 0 to handle first fade in.
				}

				m_flinchLoopTimer.Start( 2.0f );// Keep flinch going for at least this long.  New events will restart this timer.
			}
			else
			{
				if ( m_bFlinching && m_flFlinchCycle < 0.5f )
				{
					// don't restart flinches that are less than 1/2 done (DougW)
					return -1;
				}

				// Every flinch starts over normally
				m_flFlinchCycle = 0;
				m_flinchLoopTimer.Invalidate();
				
#ifdef  CLIENT_DLL
				m_pPlayer->OnFlinch();
#endif
			}
			m_iFlinchSequence = CalcFlinchLayerSequenceWithActivities( event );
			m_bFlinching = m_iFlinchSequence != -1;

			if ( newSequence )
			{
				*newSequence = m_iFlinchSequence;
			}

			if ( newLayer )
			{
				*newLayer = FLINCHSEQUENCE_LAYER;
			}
		}
		break;

	case PLAYERANIMEVENT_FIDGET:
		{
			m_flFidgetCycle = 0;

			m_iFidgetSequence = SelectWeightedSequence( ACT_TERROR_FIDGET );
			m_bFidgeting = m_iFidgetSequence != -1;

			if ( newSequence )
			{
				*newSequence = m_iFidgetSequence;
			}

			if ( newLayer )
			{
				*newLayer = FIDGETSEQUENCE_LAYER;
			}
		}
		break;

	case PLAYERANIMEVENT_JUMP:
		// Play the jump animation.
		if ( !m_bJumping )
		{
			m_bFalling = false;
			m_bJumping = true;
			m_bFirstJumpFrame = true;
			m_flJumpStartTime = gpGlobals->curtime;

#ifdef CLIENT_DLL
			if ( m_pPlayer )
			{
				m_pPlayer->QueueJumpStartEffects();
			}
#endif // CLIENT_DLL
		}
		break;

	case PLAYERANIMEVENT_DEPLOY:
		{
			const float DeployReviveDelay = 2.0f; // don't deploy within this time after being revived
			if ( IsBeingRevived() || m_lastReviveTime + DeployReviveDelay > gpGlobals->curtime )
			{
				m_lastReviveTime = 0.0f; // only skip one deploy
				break;
			}

			// don't cancel a deploy in favor of a new one
			if ( m_bReloading && m_iReloadSequence > 0 )
			{
				Activity reloadActivity = m_pPlayer->GetSequenceActivity( m_iReloadSequence );
				if ( reloadActivity == ACT_DEPLOY_GREN ||
					reloadActivity == ACT_DEPLOY_RIFLE ||
					reloadActivity == ACT_DEPLOY_SHOTGUN ||
					reloadActivity == ACT_DEPLOY_PISTOL ||
					reloadActivity == ACT_DEPLOY_ELITES )
				{
					break;
				}
			}

			// Just re-use the reload layer for deploys, since fire will clear it out etc.
			m_iReloadSequence = CalcDeployLayerSequenceWithActivities( event );
			if ( m_iReloadSequence != -1 )
			{
				if ( newSequence )
				{
					*newSequence = m_iReloadSequence;
				}

				if ( newLayer )
				{
					*newLayer = RELOADSEQUENCE_LAYER;
				}

				m_bReloading = true;
				m_flReloadCycle = 0;

				// Look up the AE_HIDE_WEAPON manually, since it isn't playing
				CStudioHdr *pStudioHdr = GetOuter()->GetModelPtr();
				if ( pStudioHdr && pStudioHdr->GetVirtualModel() )
				{
					mstudioseqdesc_t &seqdesc = pStudioHdr->pSeqdesc( m_iReloadSequence );
					if ( seqdesc.numevents > 0 )
					{
						for ( int index = 0; index < (int)seqdesc.numevents; index++ )
						{
							mstudioevent_t *pevent = seqdesc.pEvent( index );

							if ( !pevent )
								continue;

							if ( pevent->type & AE_TYPE_NEWEVENTSYSTEM )
							{
								if ( pevent->event == AE_HIDE_WEAPON )
								{
									FireEvent( vec3_origin, vec3_angle, pevent->event, pevent->pszOptions() );
								}
							}
						}
					}
				}
			}
		}
		break;

	case PLAYERANIMEVENT_RELOAD:
		{
#ifdef GAME_DLL
			// ignore normal reload events for shotguns - they get sent to trigger sounds etc only
			CWeaponCSBase *pWeapon = m_pHelpers->CSAnim_GetActiveWeapon();
			if ( pWeapon && pWeapon->GetCSWpnData().m_WeaponType != WEAPONTYPE_SHOTGUN )
			{
				m_iReloadSequence = CalcReloadLayerSequenceWithActivities( event );
				if ( m_iReloadSequence != -1 )
				{
					m_bReloading = true;
					m_flReloadCycle = 0;
					if ( newSequence )
					{
						*newSequence = m_iReloadSequence;
					}

					if ( newLayer )
					{
						*newLayer = RELOADSEQUENCE_LAYER;
					}
				}
				else
				{
					m_bReloading = false;
				}
			}
#endif // GAME_DLL
		}
		break;

	case PLAYERANIMEVENT_RELOAD_START:
	case PLAYERANIMEVENT_RELOAD_LOOP:
	case PLAYERANIMEVENT_RELOAD_END:
		{
#ifdef GAME_DLL
			bool altReload = (m_pPlayer->m_reloadLayerStartTime >= m_pPlayer->m_reloadAltLayerStartTime) && event != PLAYERANIMEVENT_RELOAD_START;
			float *reloadHoldEndTime = &m_flReloadHoldEndTime;
			int *reloadSequence = &m_iReloadSequence;
			float *reloadCycle = &m_flReloadCycle;
			bool *reloading = &m_bReloading;
			if ( altReload )
			{
				reloadHoldEndTime = &m_flAltReloadHoldEndTime;
				reloadSequence = &m_iAltReloadSequence;
				reloadCycle = &m_flAltReloadCycle;
				reloading = &m_bAltReloading;
			}

			if ( event == PLAYERANIMEVENT_RELOAD_START || event == PLAYERANIMEVENT_RELOAD_LOOP )
			{
				// Set the hold time for _start and _loop anims, then fall through to the _end case
				*reloadHoldEndTime = gpGlobals->curtime + 0.75f;
			}

			// ignore shotgun reload events for non-shotguns
			CWeaponCSBase *pWeapon = m_pHelpers->CSAnim_GetActiveWeapon();
			if ( pWeapon && pWeapon->GetCSWpnData().m_WeaponType != WEAPONTYPE_SHOTGUN )
			{
				*reloadHoldEndTime = 0.0f;  // clear this out in case we set it in _START or _LOOP above
			}
			else
			{
				*reloadSequence = CalcReloadLayerSequenceWithActivities( event );
				if ( *reloadSequence != -1 )
				{
					if ( newSequence )
					{
						*newSequence = *reloadSequence;
					}

					if ( newLayer )
					{
						if ( altReload )
						{
							*newLayer = RELOADALTSEQUENCE_LAYER;
						}
						else
						{
							*newLayer = RELOADSEQUENCE_LAYER;
						}
					}
					*reloading = true;
					*reloadCycle = 0;
				}
				else
				{
					*reloading = false;
				}
			}
#endif // GAME_DLL
		}
		break;

	default:
		Assert( !"CCSPlayerAnimState::DoAnimationEvent" );
	}

	return -1;
}


float g_flThrowGrenadeFraction = 0.25;
bool CCSPlayerAnimState::IsThrowingGrenade()
{
	if ( m_bThrowingGrenade )
	{
		// An animation event would be more appropriate here.
		return m_flGrenadeCycle < g_flThrowGrenadeFraction;
	}
	else
	{
		bool bThrowPending = (m_iLastThrowGrenadeCounter != GetOuterGrenadeThrowCounter());
		return bThrowPending || IsOuterGrenadePrimed();
	}
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::CalcReloadLayerSequenceWithActivities( PlayerAnimEvent_t event )
{
	if ( m_delayedFire != PLAYERANIMEVENT_COUNT )
		return -1;

	CWeaponCSBase *pWeapon = m_pHelpers->CSAnim_GetActiveWeapon();
	if ( !pWeapon )
		return -1;

	Activity mainActivity = UnTranslateActivity( GetCurrentMainSequenceActivity() );
	Activity reloadActivity = pWeapon->GetWeaponReloadActivity( event, mainActivity );

	return SelectWeightedSequence( reloadActivity );
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::CalcDeployLayerSequenceWithActivities( PlayerAnimEvent_t event )
{
	CWeaponCSBase *pWeapon = m_pHelpers->CSAnim_GetActiveWeapon();
	if ( !pWeapon )
		return -1;

	Activity mainActivity = UnTranslateActivity( GetCurrentMainSequenceActivity() );
	Activity deployActivity = pWeapon->GetWeaponDeployActivity( event, mainActivity );

	return SelectWeightedSequence( deployActivity );
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::UpdateLayerSequenceGeneric( CStudioHdr *pStudioHdr, int iLayer, bool &bEnabled, float &flCurCycle, int &iSequence, bool bWaitAtEnd, float flRate, bool loopsAtEnd, bool *firstLoop )
{
	if ( !bEnabled || iSequence < 0 )
	{
		return;
	}

	// Increment the fire sequence's cycle.
	flCurCycle += m_pOuter->GetSequenceCycleRate( pStudioHdr, iSequence ) * gpGlobals->frametime * flRate;
	if ( flRate > 0.0f )
	{
		if ( flCurCycle > 1 )
		{
			if ( bWaitAtEnd )
			{
				flCurCycle = 1;
			}
			else if( loopsAtEnd )
			{
				flCurCycle = 0;
				if( firstLoop )
					*firstLoop = false;
			}
			else
			{
				// Not firing anymore.
				bEnabled = false;
				iSequence = 0;
				return;
			}
		}
	}
	else
	{
		if ( flCurCycle < 0 )
		{
			if ( bWaitAtEnd )
			{
				flCurCycle = 0;
			}
			else if( loopsAtEnd )
			{
				flCurCycle = 0;
				if( firstLoop )
					*firstLoop = false;
			}
			else
			{
				// Not firing anymore.
				bEnabled = false;
				iSequence = 0;
				return;
			}
		}
	}

#ifdef CLIENT_DLL
	if ( iLayer == FIRESEQUENCE_LAYER || iLayer == GRENADESEQUENCE_LAYER || iLayer == FLINCHSEQUENCE_LAYER || iLayer == RELOADSEQUENCE_LAYER || iLayer == RELOADALTSEQUENCE_LAYER || iLayer == FIDGETSEQUENCE_LAYER )
		return;
#endif

	// Now dump the state into its animation layer.
	CAnimationLayer *pLayer = m_pOuter->GetAnimOverlay( iLayer );

	pLayer->SetCycle( flCurCycle );
	pLayer->SetSequence( iSequence );
	pLayer->SetPlaybackRate( flRate );
	pLayer->SetWeight( 1.0f );

	// Blend in/out fire sequences not marked as "snap"
	mstudioseqdesc_t &seqdesc = pStudioHdr->pSeqdesc( iSequence );
	if ( !(seqdesc.flags & STUDIO_SNAP) )
	{
		float duration = m_pOuter->SequenceDuration( pStudioHdr, iSequence );
		float elapsed = duration * flCurCycle;

		if ( (firstLoop == NULL || *firstLoop == true)  &&  elapsed < seqdesc.fadeintime )
		{
			// initial ramp up
			pLayer->SetWeight( 1.0f - ( seqdesc.fadeintime - elapsed ) / seqdesc.fadeintime );
		}
		else if ( !loopsAtEnd  &&  duration - elapsed < seqdesc.fadeouttime )
		{
			// fade out
			pLayer->SetWeight( 1.0f - ( seqdesc.fadeouttime - duration + elapsed ) / seqdesc.fadeouttime );
		}
	}

	pLayer->SetOrder( iLayer );
#ifdef GAME_DLL
	pLayer->m_fFlags |= ANIM_LAYER_ACTIVE; 
#endif
}

bool CCSPlayerAnimState::IsOuterGrenadePrimed()
{
	CBaseCombatCharacter *pChar = m_pOuter->MyCombatCharacterPointer();
	if ( pChar )
	{
		CBaseCSGrenade *pGren = dynamic_cast<CBaseCSGrenade*>( pChar->GetActiveWeapon() );
		return pGren && ( pGren->IsPinPulled() || pGren->IsBeingThrown() );
	}
	else
	{
		return NULL;
	}
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::ComputeGrenadeSequence( CStudioHdr *pStudioHdr )
{
	VPROF( "CCSPlayerAnimState::ComputeGrenadeSequence" );

	// Check if the sequence changed due to a main activity change
	if ( ( m_bHaulingBackGrenade || m_bThrowingGrenade || m_holdingGrenade ) && m_grenadeMainActivity != GetCurrentMainSequenceActivity() )
	{
		m_grenadeMainActivity = GetCurrentMainSequenceActivity();
		int grenadeSequence = (m_bHaulingBackGrenade) ? CalcGrenadeHaulbackSequence() : (m_holdingGrenade) ? CalcGrenadeHoldSequence() : CalcGrenadeThrowSequence();
		if ( grenadeSequence > 0 && grenadeSequence != m_iGrenadeSequence )
		{
			m_iGrenadeSequence = grenadeSequence;
		}
	}

	if ( m_bHaulingBackGrenade )
	{
		UpdateLayerSequenceGeneric( pStudioHdr, GRENADESEQUENCE_LAYER, m_bHaulingBackGrenade, m_flGrenadeCycle, m_iGrenadeSequence, true );
	}
	else if ( m_holdingGrenade )
	{
		UpdateLayerSequenceGeneric( pStudioHdr, GRENADESEQUENCE_LAYER, m_holdingGrenade, m_flGrenadeCycle, m_iGrenadeSequence, false, 1.0f, true );
	}
	else
	{
		UpdateLayerSequenceGeneric( pStudioHdr, GRENADESEQUENCE_LAYER, m_bThrowingGrenade, m_flGrenadeCycle, m_iGrenadeSequence, false );
	}
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::CalcGrenadeHaulbackSequence( void ) const
{
	CWeaponCSBase *pWeapon = m_pHelpers->CSAnim_GetActiveWeapon();
	if ( !pWeapon )
		return -1;

	// Grenades handle their fire events separately
	if ( pWeapon->GetWeaponID() != WEAPON_PIPE_BOMB && pWeapon->GetWeaponID() != WEAPON_MOLOTOV )
	{
		return -1;
	}

	CBaseCSGrenade *weaponAsGrenade = dynamic_cast<CBaseCSGrenade *>(pWeapon);
	if( weaponAsGrenade == NULL )
		return -1;

	Activity primeActivity = weaponAsGrenade->GetGrenadePrimeActivity( UnTranslateActivity( GetCurrentMainSequenceActivity() ) );

	return SelectWeightedSequence(primeActivity);
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::CalcGrenadeHoldSequence( void ) const
{
	CWeaponCSBase *pWeapon = m_pHelpers->CSAnim_GetActiveWeapon();
	if ( !pWeapon )
		return -1;

	// Grenades handle their fire events separately
	if ( pWeapon->GetWeaponID() != WEAPON_PIPE_BOMB && pWeapon->GetWeaponID() != WEAPON_MOLOTOV )
	{
		return -1;
	}

	CBaseCSGrenade *weaponAsGrenade = dynamic_cast<CBaseCSGrenade *>(pWeapon);
	if( weaponAsGrenade == NULL )
		return -1;

	Activity primeActivity = weaponAsGrenade->GetGrenadePrimeActivity( UnTranslateActivity( GetCurrentMainSequenceActivity() ) );

	return SelectWeightedSequence(primeActivity);
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::CalcGrenadeThrowSequence( void ) const
{
	CWeaponCSBase *pWeapon = m_pHelpers->CSAnim_GetActiveWeapon();
	if ( !pWeapon )
		return -1;

	// Grenades handle their fire events separately
	if ( pWeapon->GetWeaponID() != WEAPON_PIPE_BOMB && pWeapon->GetWeaponID() != WEAPON_MOLOTOV )
	{
		return -1;
	}

	CBaseCSGrenade *weaponAsGrenade = dynamic_cast<CBaseCSGrenade *>(pWeapon);
	if( weaponAsGrenade == NULL )
		return -1;

	Activity throwActivity = weaponAsGrenade->GetGrenadeThrowActivity( UnTranslateActivity( GetCurrentMainSequenceActivity() ) );

	return SelectWeightedSequence(throwActivity);
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::GetOuterGrenadeThrowCounter( void )
{
	if ( m_pPlayer )
		return m_pPlayer->m_iThrowGrenadeCounter;
	else
		return 0;
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::CalcFlinchLayerSequenceWithActivities( PlayerAnimEvent_t event )
{
	if( m_pPlayer && m_pPlayer->IsA( ZOMBIE_TANK ) )
		return SelectWeightedSequence( ACT_TERROR_GUARD );

	if ( m_pPlayer && m_pPlayer->IsHangingFromLedge() )
		return SelectWeightedSequence( ACT_TERROR_FLINCH_LEDGE );

	int sequence = -1;
#ifdef GAME_DLL
	if ( m_pPlayer->IsA( ZOMBIE_HUNTER ) && m_pPlayer->IsDucked() )
	{
		switch ( m_pPlayer->LastHitGroup() )
		{
		case HITGROUP_HEAD:
		case HITGROUP_CHEST:
		case HITGROUP_STOMACH:
			if ( event == PLAYERANIMEVENT_FLINCH_FRONT )
			{
				sequence = SelectWeightedSequence( ACT_FLINCH_CROUCH_FRONT );
			}
			else
			{
				sequence = SelectWeightedSequence( ACT_FLINCH_CROUCH_BACK );
			}
			break;
		case HITGROUP_LEFTARM:
		case HITGROUP_LEFTLEG:
			sequence = SelectWeightedSequence( ACT_FLINCH_CROUCH_LEFT );
			break;
		case HITGROUP_RIGHTARM:
		case HITGROUP_RIGHTLEG:
			sequence = SelectWeightedSequence( ACT_FLINCH_CROUCH_RIGHT );
			break;
		}
	}
	else
	{
		switch ( m_pPlayer->LastHitGroup() )
		{
		case HITGROUP_HEAD:
			if ( event == PLAYERANIMEVENT_FLINCH_FRONT )
			{
				sequence = SelectWeightedSequence( ACT_FLINCH_HEAD );
			}
			else
			{
				sequence = SelectWeightedSequence( ACT_FLINCH_HEAD_BACK );
			}
			break;
		case HITGROUP_CHEST:
		case HITGROUP_STOMACH:
			if ( event == PLAYERANIMEVENT_FLINCH_FRONT )
			{
				sequence = SelectWeightedSequence( ACT_FLINCH_CHEST );
			}
			else
			{
				sequence = SelectWeightedSequence( ACT_FLINCH_CHEST_BACK );
			}
			break;
		case HITGROUP_LEFTARM:
			sequence = SelectWeightedSequence( ACT_FLINCH_LEFTARM );
			break;
		case HITGROUP_RIGHTARM:
			sequence = SelectWeightedSequence( ACT_FLINCH_RIGHTARM );
			break;
		case HITGROUP_LEFTLEG:
			sequence = SelectWeightedSequence( ACT_FLINCH_LEFTLEG );
			break;
		case HITGROUP_RIGHTLEG:
			sequence = SelectWeightedSequence( ACT_FLINCH_RIGHTLEG );
			break;
		}
	}
#endif

	if ( sequence >= 0 )
		return sequence;

	return SelectWeightedSequence( ACT_TERROR_FLINCH );
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::CalcTurnLayerSequenceWithActivities( void )
{
	Activity mainActivity = UnTranslateActivity( GetCurrentMainSequenceActivity() );
	if ( mainActivity == ACT_IDLE )
	{
		return SelectWeightedSequence( ACT_TURN );
	}

	return -1;
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::ComputeReloadSequence( CStudioHdr *pStudioHdr )
{
	VPROF( "CCSPlayerAnimState::ComputeReloadSequence" );
	bool hold = m_flReloadHoldEndTime > gpGlobals->curtime;
	UpdateLayerSequenceGeneric( pStudioHdr, RELOADSEQUENCE_LAYER, m_bReloading, m_flReloadCycle, m_iReloadSequence, hold );
	if ( !m_bReloading )
	{
		m_flReloadHoldEndTime = 0.0f;
	}
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::ComputeAltReloadSequence( CStudioHdr *pStudioHdr )
{
	VPROF( "CCSPlayerAnimState::ComputeAltReloadSequence" );
	bool hold = m_flAltReloadHoldEndTime > gpGlobals->curtime;
	UpdateLayerSequenceGeneric( pStudioHdr, RELOADALTSEQUENCE_LAYER, m_bAltReloading, m_flAltReloadCycle, m_iAltReloadSequence, hold );
	if ( !m_bAltReloading )
	{
		m_flAltReloadHoldEndTime = 0.0f;
	}
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::CalcAimLayerSequence( float *flCycle, float *flAimSequenceWeight, bool bForceIdle )
{
	return 0;
}


//--------------------------------------------------------------------------------------------------------
int CCSPlayerAnimState::CalcFireLayerSequenceWithActivities( PlayerAnimEvent_t event )
{
	CWeaponCSBase *pWeapon = m_pHelpers->CSAnim_GetActiveWeapon();
	if ( !pWeapon )
		return -1;

	// Grenades handle their fire events separately
	if ( event == PLAYERANIMEVENT_THROW_GRENADE )
	{
		return -1;
	}

	Activity mainActivity = UnTranslateActivity( GetCurrentMainSequenceActivity() );

	// Infected models don't have the fire activities in place yet
	if ( m_pPlayer && m_pPlayer->GetTeamNumber() == TEAM_ZOMBIE )
	{
		if ( event == PLAYERANIMEVENT_POUNCE_ATTACK && m_pPlayer->IsPouncing() )
		{
			return SelectWeightedSequence( ACT_TERROR_HUNTER_POUNCE_MELEE );
		}

		if ( event == PLAYERANIMEVENT_MELEE_SWEEP && m_pPlayer->IsA( ZOMBIE_TANK ) )
		{
			m_bFlinching = false;
			m_flinchLoopTimer.Invalidate();
			m_iFlinchSequence = -1;
			return SelectWeightedSequence( ACT_HULK_ATTACK_LOW );
		}

		switch ( event )
		{
		case PLAYERANIMEVENT_HULK_THROW:
			return SelectWeightedSequence( ACT_TANK_OVERHEAD_THROW );
		case PLAYERANIMEVENT_FIRE_GUN_SECONDARY:
			if ( m_pPlayer->IsA( ZOMBIE_SMOKER ) )
			{
				return SelectWeightedSequence( ACT_SECONDARYATTACK );
			}
			else if ( m_pPlayer->IsA( ZOMBIE_BOOMER ) )
			{
				return SelectWeightedSequence( ACT_SECONDARYATTACK );
			}
			break;
		}

		if ( m_pPlayer->IsA( ZOMBIE_TANK ) )
		{
			return SelectWeightedSequence( ACT_TERROR_ATTACK_MOVING );
		}

		return SelectWeightedSequence( ACT_TERROR_ATTACK );
	}

	bool isCrouching = ( mainActivity == ACT_CROUCHIDLE || mainActivity == ACT_RUN_CROUCH );
	switch ( event )
	{
	case PLAYERANIMEVENT_HEAL_SELF_START:
		if ( m_pPlayer->GetFlags() & FL_ONGROUND )
		{
			m_healing = true;
			return SelectWeightedSequence( ( isCrouching ) ? ACT_TERROR_CROUCH_HEAL_SELF : ACT_TERROR_HEAL_SELF );
		}
		return -1;
	case PLAYERANIMEVENT_HEAL_FRIEND_START:
		if ( m_pPlayer->GetFlags() & FL_ONGROUND )
		{
			m_healing = true;
			return SelectWeightedSequence( ( isCrouching ) ? ACT_TERROR_CROUCH_HEAL_INCAPACITATED_ABOVE : ACT_TERROR_HEAL_INCAPACITATED_ABOVE );
			//return SelectWeightedSequence( ( isCrouching ) ? ACT_TERROR_CROUCH_HEAL_FRIEND : ACT_TERROR_HEAL_FRIEND );
		}
		return -1;
	case PLAYERANIMEVENT_HEAL_INCAPACITATED_START:
		if ( m_pPlayer->GetFlags() & FL_ONGROUND )
		{
			m_healing = true;
			return SelectWeightedSequence( ( isCrouching ) ? ACT_TERROR_CROUCH_HEAL_INCAPACITATED : ACT_TERROR_HEAL_INCAPACITATED );
		}
		return -1;
	case PLAYERANIMEVENT_HEAL_INCAPACITATED_ABOVE_START:
		if ( m_pPlayer->GetFlags() & FL_ONGROUND )
		{
			m_healing = true;
			return SelectWeightedSequence( ( isCrouching ) ? ACT_TERROR_CROUCH_HEAL_INCAPACITATED_ABOVE : ACT_TERROR_HEAL_INCAPACITATED_ABOVE );
		}
		return -1;
	case PLAYERANIMEVENT_HEAL_END:
		return -1;
	case PLAYERANIMEVENT_PICKUP_ITEM:
		return SelectWeightedSequence( ACT_TERROR_ITEM_PICKUP );
	case PLAYERANIMEVENT_TUG:
		return SelectWeightedSequence( ACT_TERROR_TUG );
	}

	Activity fireActivity = pWeapon->GetWeaponFireActivity( event, mainActivity );
	if ( fireActivity == ACT_INVALID )
		return -1;

	if ( !ZombieBlendAttackLayer.GetBool() )
	{
		switch ( fireActivity )
		{
		case ACT_MELEE_SWEEP_RIFLE_IDLE:
			fireActivity = ACT_MELEE_SWEEP_RIFLE_RUN;
			break;
		case ACT_MELEE_STRAIGHT_RIFLE_IDLE:
			fireActivity = ACT_MELEE_STRAIGHT_RIFLE_RUN;
			break;
		case ACT_MELEE_SHOVE_RIFLE_IDLE:
			fireActivity = ACT_MELEE_SHOVE_RIFLE_RUN;
			break;
		case ACT_MELEE_STOMP_RIFLE_IDLE:
			fireActivity = ACT_MELEE_STOMP_RIFLE_WALK;
			break;
		}
	}

	return SelectWeightedSequence( fireActivity );
}


bool CCSPlayerAnimState::CanThePlayerMove()
{
	return m_pHelpers->CSAnim_CanMove();
}


float CCSPlayerAnimState::GetCurrentMaxGroundSpeed()
{
	Activity currentActivity = 	m_pOuter->GetSequenceActivity( m_pOuter->GetSequence() );
	currentActivity = UnTranslateActivity(currentActivity);// Need to be thinking about the original activity, not how we interpreted it.

	switch ( currentActivity )
	{
	case ACT_IDLE:
	case ACT_WALK:
		return m_pPlayer->GetWalkTopSpeed();

	case ACT_JUMP:
	case ACT_RUN:
		return m_pPlayer->GetRunTopSpeed();

	case ACT_RUN_CROUCH:
		return m_pPlayer->GetCrouchTopSpeed();
	}

	return 0.0f;
}


bool CCSPlayerAnimState::HandleJumping( void )
{
	bool wasInAir = m_bInAir;
	m_bInAir = ( m_pOuter->GetFlags() & FL_ONGROUND ) == 0;
	if ( !wasInAir && m_bInAir )
	{
		m_flAirStartTime = gpGlobals->curtime;
	}

	if ( m_bJumping )
	{
		if ( m_bFirstJumpFrame )
		{
			m_bFirstJumpFrame = false;
#ifdef GAME_DLL
			RestartMainSequence();	// Reset the animation.
#endif
		}

		// Don't check if he's on the ground for a sec.. sometimes the client still has the
		// on-ground flag set right when the message comes in.
		if ( gpGlobals->curtime - m_flJumpStartTime > 0.2f )
		{
			if ( m_pOuter->GetFlags() & FL_ONGROUND )
			{
				m_bJumping = false;
#ifdef CLIENT_DLL
				if ( m_pPlayer )
				{
					m_pPlayer->QueueJumpLandingEffects();
				}
#endif // CLIENT_DLL
#ifdef GAME_DLL
				RestartMainSequence();	// Reset the animation.
#endif
			}
		}
	}
	else if ( m_bInAir && gpGlobals->curtime > m_flAirStartTime + 0.2f )
	{
		m_bFalling = true;
		m_bJumping = true;
		m_bFirstJumpFrame = true;
		m_flJumpStartTime = gpGlobals->curtime;
	}

	// Are we still jumping? If so, keep playing the jump animation.
	return m_bJumping;
}


bool CCSPlayerAnimState::ShouldUpdateAnimState( void )
{
	if ( GetOuter()->IsAlive() )
		return true;

#ifdef CLIENT_DLL
	if ( m_pPlayer && !m_pPlayer->IsAlive() && m_pPlayer->GetSurvivorRescue() )
		return true;
#endif

	return false;
}


Activity CCSPlayerAnimState::CalcMainActivity( void )
{
	VPROF( "CCSPlayerAnimState::CalcMainActivity" );

#ifndef GAME_DLL
	return ACT_INVALID;
#else
	Activity mainActivity = m_pPlayer->UpdateMainActivity();
	if ( mainActivity != ACT_INVALID )
		return mainActivity;

	Activity currentMainActivity = GetCurrentMainSequenceActivity();
	if ( !m_pPlayer )
		return currentMainActivity;

	const Vector *staggerDir = m_pPlayer->GetStaggerDir();
	if ( staggerDir != NULL )
	{
		if ( currentMainActivity != ACT_TERROR_SHOVED_BACKWARD &&
			currentMainActivity != ACT_TERROR_SHOVED_FORWARD &&
			currentMainActivity != ACT_TERROR_SHOVED_LEFTWARD &&
			currentMainActivity != ACT_TERROR_SHOVED_RIGHTWARD )
		{
			m_pPlayer->SetCycle( 0.0f );
			RestartMainSequence();
			ClearAccumulatedMotion();
			m_lastMotionAccumulationCycle = 0.0f;
		}

		if ( m_pPlayer->GetCycle() > 0.99f )
		{
			m_pPlayer->CancelStagger();
		}
		else
		{
			// once we start a stagger, keep it
			if ( currentMainActivity == ACT_TERROR_SHOVED_BACKWARD ||
				currentMainActivity == ACT_TERROR_SHOVED_FORWARD ||
				currentMainActivity == ACT_TERROR_SHOVED_LEFTWARD ||
				currentMainActivity == ACT_TERROR_SHOVED_RIGHTWARD )
			{
				return GetCurrentMainSequenceActivity();
			}

			QAngle staggerAngles;
			VectorAngles( *staggerDir, staggerAngles );

			float yawDelta = AngleNormalize( m_angRender[YAW] - staggerAngles[YAW] );
			if ( yawDelta <= 45 && yawDelta >= -45 )
				return ACT_TERROR_SHOVED_FORWARD;

			if ( yawDelta > 45 && yawDelta < 135 )
				return ACT_TERROR_SHOVED_RIGHTWARD;

			if ( yawDelta < -45 && yawDelta > -135 )
				return ACT_TERROR_SHOVED_LEFTWARD;

			return ACT_TERROR_SHOVED_BACKWARD;
		}
	}

	const Vector *tugDir = m_pPlayer->GetTugDir();
	if ( tugDir != NULL )
	{
		Activity currentMainActivity = GetCurrentMainSequenceActivity();
		if ( currentMainActivity != ACT_TERROR_TUGGED_BACKWARD &&
			currentMainActivity != ACT_TERROR_TUGGED_FORWARD &&
			currentMainActivity != ACT_TERROR_TUGGED_LEFTWARD &&
			currentMainActivity != ACT_TERROR_TUGGED_RIGHTWARD )
		{
			m_pPlayer->SetCycle( 0.0f );
			RestartMainSequence();
			ClearAccumulatedMotion();
			m_lastMotionAccumulationCycle = 0.0f;
		}

		// once we've been tugged, keep it
		if ( currentMainActivity == ACT_TERROR_TUGGED_BACKWARD ||
			currentMainActivity == ACT_TERROR_TUGGED_FORWARD ||
			currentMainActivity == ACT_TERROR_TUGGED_LEFTWARD ||
			currentMainActivity == ACT_TERROR_TUGGED_RIGHTWARD )
		{
			return GetCurrentMainSequenceActivity();
		}

		QAngle tugAngles;
		VectorAngles( *tugDir, tugAngles );

		float yawDelta = AngleNormalize( tugAngles[YAW] - m_angRender[YAW] );
		Msg( "animstate yawDelta: %f\n", yawDelta );
		if ( yawDelta <= 45 && yawDelta >= -45 )
			return ACT_TERROR_TUGGED_FORWARD;
		else if ( yawDelta > 45 && yawDelta < 135 )
			return ACT_TERROR_TUGGED_LEFTWARD;
		else if ( yawDelta < -45 && yawDelta > -135 )
			return ACT_TERROR_TUGGED_RIGHTWARD;
		else
			return ACT_TERROR_TUGGED_BACKWARD;
	}

	if ( m_pPlayer->IsHangingFromLedge() )
	{
		// grab ledge first
		if ( currentMainActivity != ACT_TERROR_LEDGE_CLIMB &&
			currentMainActivity != ACT_TERROR_LEDGE_CLIMB_TO_CROUCH && 
			currentMainActivity != ACT_TERROR_FALL_GRAB_LEDGE &&
			currentMainActivity != ACT_TERROR_LEDGE_HANG_FIRM &&
			currentMainActivity != ACT_TERROR_LEDGE_HANG_WEAK &&
			currentMainActivity != ACT_TERROR_LEDGE_HANG_DANGLE )
			return ACT_TERROR_FALL_GRAB_LEDGE;

		if ( m_beingRevived )
		{
			if ( currentMainActivity != ACT_TERROR_LEDGE_CLIMB && currentMainActivity != ACT_TERROR_LEDGE_CLIMB_TO_CROUCH )
			{
				m_pPlayer->SetCycle( 0.0f );
				RestartMainSequence();
			}

			if ( currentMainActivity == ACT_TERROR_LEDGE_CLIMB_TO_CROUCH || currentMainActivity == ACT_TERROR_LEDGE_CLIMB )
			{
				return currentMainActivity;
			}

			return ( m_pPlayer->IsDucked() ? ACT_TERROR_LEDGE_CLIMB_TO_CROUCH : ACT_TERROR_LEDGE_CLIMB );
		}
		else if ( currentMainActivity == ACT_TERROR_LEDGE_CLIMB || currentMainActivity == ACT_TERROR_LEDGE_CLIMB_TO_CROUCH )
		{
			m_pPlayer->SetCycle( 0.0f );
			RestartMainSequence();
			return ACT_TERROR_FALL_GRAB_LEDGE;
		}

		// maintain the collapse
		if( currentMainActivity == ACT_TERROR_FALL_GRAB_LEDGE && m_pPlayer->GetCycle() < 0.999f )
		{
			return ACT_TERROR_FALL_GRAB_LEDGE;
		}

		Activity newActivity = ACT_TERROR_LEDGE_HANG_FIRM;
		float duration = SurvivorLedgeGrabHealth.GetFloat();
		float elapsed = m_pPlayer->GetHealth();
		if ( elapsed / duration < 0.33f )
			newActivity =  ACT_TERROR_LEDGE_HANG_DANGLE;
		else if ( elapsed / duration < 0.67f )
			newActivity = ACT_TERROR_LEDGE_HANG_WEAK;

		if ( currentMainActivity != newActivity )
		{
			if ( newActivity == ACT_TERROR_LEDGE_HANG_WEAK )
			{
				m_pPlayer->GetMusic()->OnLedgeHangOneHand();
				m_pPlayer->SpeakIfAllowed( "PlayerLedgeHangMiddle", SPEECH_PRIORITY_NORMAL );
			}
			else if ( newActivity == ACT_TERROR_LEDGE_HANG_DANGLE )
			{
				m_pPlayer->GetMusic()->OnLedgeHangFingers();
				m_pPlayer->SpeakIfAllowed( "PlayerLedgeHangEnd", SPEECH_PRIORITY_NORMAL );
			}
		}

		return newActivity;
	}

	if ( m_pPlayer->IsFallingFromLedge() )
	{
		return ACT_TERROR_FALL;
	}

	if (  m_pPlayer->IsPounceVictim() )
	{
		return ACT_IDLE_POUNCED;
	}

	if ( m_pPlayer->IsTongueVictim() )
	{
		if ( m_pPlayer->IsHangingFromTongue() )
		{
			// Maintain all hanging activities
			return currentMainActivity;
		}
		
		if ( m_pPlayer->GetGroundEntity() == NULL )
		{
			return ACT_TERROR_HANGING_FROM_TONGUE;
		}

		// Player is getting pulled
		if ( m_pPlayer->IsProneTongueDrag() && m_pPlayer->GetTongueTimer().IsGreaterThen( TongueDragParalyzeTime ) )
		{
			 return ACT_TERROR_DRAGGING_FROM_TONGUE;
		}
		else
		{
			return ACT_TERROR_PULLED_RUN_RIFLE;
		}
	}

	// Incapacitated has a simple state machine to flow between main activities
	if ( m_pPlayer->IsIncapacitated() )
	{
		if ( m_beingRevived && m_reviveSafetyTimer.HasStarted() && m_reviveSafetyTimer.IsElapsed() )
		{
			m_beingRevived = false;
			m_reviveSafetyTimer.Invalidate();
		}

		Activity mainActivity = GetCurrentMainSequenceActivity();
		if ( m_beingRevived )
		{
			if ( mainActivity == ACT_IDLE_INCAP_PISTOL ||
				mainActivity == ACT_IDLE_INCAP_ELITES ||
				mainActivity == ACT_DIESIMPLE )
			{
				// First time playing incap stand up anim; blast cycle so we can play the whole thing
				m_pPlayer->SetCycle( 0.0f );
				RestartMainSequence();
			}

			if ( mainActivity == ACT_TERROR_INCAP_TO_CROUCH || mainActivity == ACT_TERROR_INCAP_TO_STAND )
			{
				return mainActivity;
			}

			return ( m_pPlayer->IsDucked() ? ACT_TERROR_INCAP_TO_CROUCH : ACT_TERROR_INCAP_TO_STAND );
		}

		if ( m_pPlayer->IsCrawling() )
		{
			return ACT_TERROR_INCAP_CRAWL;
		}

		if ( mainActivity != ACT_IDLE_INCAP_PISTOL &&
			mainActivity != ACT_IDLE_INCAP_ELITES &&
			mainActivity != ACT_TERROR_INCAP_CRAWL &&
			mainActivity != ACT_IDLE_INCAP &&
			mainActivity != ACT_DIESIMPLE &&
			mainActivity != ACT_TERROR_IDLE_FALL_FROM_TONGUE &&
			mainActivity != ACT_TERROR_INCAP_FROM_TONGUE &&
			mainActivity != ACT_TERROR_TUGGED_BACKWARD &&
			mainActivity != ACT_TERROR_TUGGED_FORWARD &&
			mainActivity != ACT_TERROR_TUGGED_LEFTWARD &&
			mainActivity != ACT_TERROR_TUGGED_RIGHTWARD )
		{
			// First time playing incap idle; play a collapse
			if ( mainActivity == ACT_TERROR_INCAP_TO_STAND || mainActivity == ACT_TERROR_INCAP_TO_CROUCH )
			{
				m_pPlayer->SetCycle( 0.4f );
			}
			else
			{
				m_pPlayer->SetCycle( 0.0f );
				RestartMainSequence();
			}

			return ACT_DIESIMPLE;
		}

		// maintain the collapse
		if( mainActivity == ACT_DIESIMPLE && m_pPlayer->GetCycle() < 0.999f )
		{
			return ACT_DIESIMPLE;
		}

		CTerrorGun *currentWeapon = ToTerrorGun(m_pPlayer->GetActiveCSWeapon());
		if ( currentWeapon && currentWeapon->IsDualWielding() )
		{
			return ACT_IDLE_INCAP_ELITES;
		}

		if( m_pPlayer->GetTeamNumber() == TEAM_SURVIVOR )
		{
			return ACT_IDLE_INCAP_PISTOL;
		}
		else
		{
			return ACT_IDLE_INCAP;
		}
	}
	else //!m_pPlayer->IsIncapacitated()
	{
		m_reviveTimer.Invalidate();
	}

	float flOuterSpeed = GetOuterXYSpeed();
	if ( m_pPlayer->GetMoveType() == MOVETYPE_LADDER )
	{
		Vector vel;
		GetOuterAbsVelocity( vel );
		if ( vel.z > 0.0f )
		{
			return ACT_CLIMB_UP;
		}
		else if ( vel.z == 0.0f )
		{
			return (m_pPlayer->GetMainActivity() == ACT_CLIMB_DOWN) ? ACT_CLIMB_DOWN : ACT_CLIMB_UP;
		}

		return ACT_CLIMB_DOWN;
	}

	if ( HandleJumping() )
	{
		if ( GetOuter()->GetTeamNumber() == TEAM_ZOMBIE )
		{
			if ( m_pPlayer->IsLunging() )
			{
				return ACT_TERROR_HUNTER_LUNGE;
			}
			else
			{
				return ACT_JUMP;
			}
		}

		if ( m_bFalling )
		{
			return ACT_FALL;
		}

		return ACT_JUMP;
	}
	else
	{
		Activity idealActivity = ACT_IDLE;
		bool tryingToMove = (m_pPlayer->m_nButtons & IN_FORWARD) != 0 ||
			(m_pPlayer->m_nButtons & IN_BACK) != 0 ||
			(m_pPlayer->m_nButtons & IN_MOVELEFT) != 0 ||
			(m_pPlayer->m_nButtons & IN_MOVERIGHT) != 0;
		bool isTryingToStartMoving = (m_pPlayer->m_afButtonPressed & IN_FORWARD) != 0 ||
			(m_pPlayer->m_afButtonPressed & IN_BACK) != 0 ||
			(m_pPlayer->m_afButtonPressed & IN_MOVELEFT) != 0 ||
			(m_pPlayer->m_afButtonPressed & IN_MOVERIGHT) != 0;
		const int movementMask = IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT;
		if ( isTryingToStartMoving )
		{
			if ( (m_pPlayer->m_nButtons & movementMask) != (m_pPlayer->m_afButtonPressed & movementMask) )
			{
				isTryingToStartMoving = false;
			}
			else
			{
				if ( m_pPlayer->IsA( ZOMBIE_TANK ) )
				{
					m_runningDuration.Start( 2.0f );
				}
				else if ( flOuterSpeed > 50.0f )
				{
					m_runningDuration.Start( 1.0f );
				}
			}
		}

		bool crouched = m_pPlayer->IsDucked() || m_pPlayer->IsDucking();
		if ( m_pPlayer->IsDucking() && !(m_pPlayer->m_nButtons & IN_DUCK) && m_pPlayer->GetViewOffset().z > VEC_DUCK_VIEW.z )
		{
			crouched = false;	// uncrouching
		}

		if ( crouched )
		{
			float crouchSpeed = m_pPlayer->GetCrouchTopSpeed();
			if ( tryingToMove && flOuterSpeed > MOVING_MINIMUM_SPEED )
			{
				idealActivity = ACT_RUN_CROUCH;
			}
			else if ( !tryingToMove && flOuterSpeed < crouchSpeed * 0.8f )
			{
				// trying to stop, and slowing down
				idealActivity = ACT_CROUCHIDLE;
			}
			else
			{
				// !tryingToMove, but speed is near crouchSpeed
				idealActivity = ACT_RUN_CROUCH;
			}
		}
		else
		{
			if ( ZombieAnimIdleSpeedMax.GetBool() )
			{
				float walkSpeed = m_pPlayer->GetWalkTopSpeed();
				if ( ZombieAnimIdleSpeedMax.GetFloat() > 1.0f )
				{
					if ( flOuterSpeed > walkSpeed + 10.0f )
					{
						idealActivity = ACT_RUN;
					}
					else if ( (!tryingToMove && flOuterSpeed < ZombieAnimIdleSpeedMax.GetFloat()) || flOuterSpeed < ZombieAnimIdleSpeedMin.GetFloat() )
					{
						idealActivity = ACT_IDLE;
					}
					else
					{
						idealActivity = ACT_WALK;
					}
				}
				else
				{
					if ( flOuterSpeed < MOVING_MINIMUM_SPEED )
					{
						idealActivity = ACT_IDLE;
					}
					else if ( flOuterSpeed < walkSpeed + 10.0f )
					{
						idealActivity = ACT_WALK;
					}
					else
					{
						idealActivity = ACT_RUN;
					}
				}
			}
			else
			{
				bool tryingToWalk = (m_pPlayer->m_nButtons & IN_SPEED) != 0;
				if ( m_pPlayer->GetOtherResponsibleForMovement() != NULL )
				{
					tryingToWalk = false;
				}

				float walkSpeed = m_pPlayer->GetWalkTopSpeed();
				float slowdownSpeed = walkSpeed * 0.8f;
				if ( m_runningDuration.HasStarted() && !m_runningDuration.IsElapsed() )
				{
					slowdownSpeed = m_pPlayer->IsA( ZOMBIE_TANK ) ? -1.0f : 0.0f;	// Short taps want to stay at the moving activity
				}
				if ( tryingToMove )
				{
					if ( flOuterSpeed > MOVING_MINIMUM_SPEED )
					{
						idealActivity = (tryingToWalk) ? ACT_WALK : ACT_RUN;
					}
					else
					{
						idealActivity = ACT_IDLE;
					}
				}
				else if ( !tryingToMove && flOuterSpeed <= slowdownSpeed )
				{	
					// trying to stop, and slowing down
					idealActivity = ACT_IDLE;
					/*
					if ( UnTranslateActivity( GetCurrentMainSequenceActivity() ) != ACT_IDLE )
					{
						DevMsg( "Going to ACT_IDLE at speed %f\n", flOuterSpeed );
					}
					*/
				}
				else
				{
					// !tryingToMove, but speed is near crouchSpeed
					idealActivity = (tryingToWalk) ? ACT_WALK : ACT_RUN;
				}
			}
		}

		if ( idealActivity == ACT_IDLE && m_pPlayer->IsActivityFinished() && m_pPlayer->GetTeamNumber() == TEAM_ZOMBIE )
		{
			m_pPlayer->SetMainActivity( ACT_IDLE ); // choose a new one
		}

		if ( m_pPlayer->GetPushEntity() != NULL )
		{
			return ACT_PUSH;
		}

		if ( m_pPlayer->GetMinigun() != NULL )
		{
			if ( m_pPlayer->GetTimeSinceLastFiredWeapon() < 0.3f && MinigunFireAnim.GetBool() )
			{
				return ACT_PRIMARYATTACK_MINIGUN;
			}
			return ACT_IDLE_MINIGUN;
		}

		if ( m_pPlayer->GetUseEntity() != NULL )
		{
			switch ( idealActivity )
			{
			case ACT_RUN_CROUCH:
				return ACT_RUN_CROUCH_ELITES;

			case ACT_CROUCHIDLE:
				return ACT_CROUCHIDLE_ELITES;

			case ACT_IDLE:
				return ACT_IDLE_ELITES;

			case ACT_WALK:
				return ACT_WALK_ELITES;

			case ACT_RUN:
				return ACT_RUN_ELITES;
			}
		}

		return idealActivity;
	}
#endif
}

#ifdef CLIENT_DLL
Activity CCSPlayerAnimState::GetDefaultMainActivity( void )
{
	if ( !m_pPlayer )
		return ACT_IDLE_CALM_PISTOL;

	CTerrorWeapon *currentWeapon = m_pPlayer->GetActiveTerrorWeapon();
	if( currentWeapon == NULL )
		return ACT_IDLE_CALM_PISTOL;

	return currentWeapon->WeaponTranslateMainActivity( ACT_IDLE_CALM );
}
#endif

Activity CCSPlayerAnimState::TranslateActivity( Activity actDesired ) const
{
	if( m_pPlayer == NULL )
	{
		return BaseClass::TranslateActivity( actDesired );
	}

	if( m_pPlayer->GetVariantType() == VARIANT_BOOMER_LEAKER )
	{
		if( actDesired == ACT_RUN )
		{
			return ACT_TERROR_RUN_LEAKER;
		}
		else if( actDesired == ACT_RUN_CROUCH )
		{
			return ACT_TERROR_CROUCH_LEAKER;
		}
		else if( actDesired == ACT_CROUCHIDLE )
		{
			return ACT_TERROR_CROUCHIDLE_LEAKER;
		}
	}

	CWeaponCSBase *currentWeapon = m_pPlayer->GetActiveCSWeapon();
	if( currentWeapon == NULL )
	{
		// Players can have no weapon for the first Update after being transitioned.  We need to pick something
		// useful here, because they'll be in that pose for a second or two.
		if ( m_pPlayer->GetTeamNumber() == TEAM_SURVIVOR )
		{
			if ( actDesired == ACT_IDLE )
			{
				return ACT_IDLE_CALM_PISTOL;
			}
		}
		return BaseClass::TranslateActivity( actDesired );
	}

	// First, we translate some activities based on our health state.
	// IsGoingToDie means no red health.
	// IsOnFumes means no red or blue health, and therefore includes IsGoingToDie.
	Activity translatedActivity = actDesired;
	float combinedHealth = m_pPlayer->GetHealth() + m_pPlayer->GetHealthBuffer();
	if( m_pPlayer->IsOnFumes() && m_pPlayer->GetTeamNumber() == TEAM_SURVIVOR )
	{
		if( actDesired == ACT_IDLE )
			translatedActivity = ACT_IDLE_INJURED;
		else if( actDesired == ACT_WALK || actDesired == ACT_RUN )
			translatedActivity = ACT_WALK_INJURED;
	}
	else if( combinedHealth < SurvivorLimpHealth.GetFloat() && m_pPlayer->GetTeamNumber() == TEAM_SURVIVOR )
	{
		if( actDesired == ACT_IDLE )
			translatedActivity = ACT_IDLE_INJURED;
		else if( actDesired == ACT_WALK )
			translatedActivity = ACT_WALK_INJURED;
		else if( actDesired == ACT_RUN )
			translatedActivity = ACT_RUN_INJURED;
	}
	else if ( m_pPlayer->IsCalm() && m_pPlayer->GetTeamNumber() == TEAM_SURVIVOR )
	{
		if( actDesired == ACT_IDLE )
			translatedActivity = ACT_IDLE_CALM;
		else if( actDesired == ACT_WALK )
			translatedActivity = ACT_WALK_CALM;
		else if( actDesired == ACT_RUN )
			translatedActivity = ACT_RUN_CALM;
	}

	// We translate some activities in to weapon-specific activities, so ask the weapon for its version if this is one of those.
	switch( translatedActivity )
	{
		case ACT_IDLE:
		case ACT_CROUCHIDLE:
		case ACT_IDLE_INJURED:
		case ACT_RUN:
		case ACT_WALK:
		case ACT_RUN_CROUCH:
		case ACT_WALK_INJURED:
		case ACT_RUN_INJURED:
		case ACT_IDLE_CALM:
		case ACT_WALK_CALM:
		case ACT_RUN_CALM:
		case ACT_JUMP:
			return currentWeapon->WeaponTranslateMainActivity( translatedActivity );
	}
	
	// Otherwise, just pass the original on (not our half-fiddled one)
	return BaseClass::TranslateActivity( actDesired );
}

Activity CCSPlayerAnimState::UnTranslateActivity( Activity actTranslated ) const
{
	switch( actTranslated )
	{
	case ACT_IDLE_CALM_PISTOL:
	case ACT_IDLE_CALM_RIFLE:
	case ACT_IDLE_CALM_PUMPSHOTGUN:
	case ACT_IDLE_CALM_SNIPER:

	case ACT_IDLE_PISTOL:
	case ACT_IDLE_ELITES:
	case ACT_IDLE_RIFLE:
	case ACT_IDLE_PUMPSHOTGUN:
	case ACT_IDLE_SHOTGUN:
	case ACT_IDLE_SNIPER:
	case ACT_IDLE_SNIPER_ZOOMED:
	case ACT_IDLE_GREN:
	case ACT_IDLE_GREN_PULL_BACK:
	case ACT_IDLE_INJURED_GREN_PULL_BACK:
	case ACT_IDLE_FIRSTAIDKIT:
	case ACT_IDLE_MINIGUN:
	case ACT_PRIMARYATTACK_MINIGUN:

	case ACT_TERROR_HANGING_FROM_TONGUE:
	case ACT_TERROR_STANDING_CHOKE_FROM_TONGUE:
	case ACT_TERROR_DRAGGING_FROM_TONGUE:
	case ACT_TERROR_CHOKING_TONGUE_GROUND:

	case ACT_IDLE_INJURED_PISTOL:
	case ACT_IDLE_INJURED_ELITES:
	case ACT_IDLE_INJURED_RIFLE:
	case ACT_IDLE_INJURED_PUMPSHOTGUN:
	case ACT_IDLE_INJURED_SNIPER:
	case ACT_IDLE_INJURED_SNIPER_ZOOMED:
	case ACT_IDLE_INJURED_GREN:
	case ACT_IDLE_INJURED_FIRSTAIDKIT:

	case ACT_TERROR_LEDGE_CLIMB:
	case ACT_TERROR_LEDGE_CLIMB_TO_CROUCH:
	case ACT_TERROR_FALL_GRAB_LEDGE:
	case ACT_TERROR_LEDGE_HANG_FIRM:
	case ACT_TERROR_LEDGE_HANG_WEAK:
	case ACT_TERROR_LEDGE_HANG_DANGLE:
	case ACT_TERROR_FALL:

	case ACT_TERROR_HEAL_SELF:
	case ACT_TERROR_HEAL_FRIEND:
	case ACT_TERROR_HEAL_INCAPACITATED:
	case ACT_TERROR_HEAL_INCAPACITATED_ABOVE:

		return ACT_IDLE;

	case ACT_WALK_CALM_PISTOL:
	case ACT_WALK_CALM_RIFLE:
	case ACT_WALK_CALM_PUMPSHOTGUN:
	case ACT_WALK_CALM_SNIPER:

	case ACT_WALK_PISTOL:
	case ACT_WALK_ELITES:
	case ACT_WALK_RIFLE:
	case ACT_WALK_PUMPSHOTGUN:
	case ACT_WALK_SHOTGUN:
	case ACT_WALK_SNIPER:
	case ACT_WALK_GREN:
	case ACT_WALK_GREN_PULL_BACK:
	case ACT_WALK_INJURED_GREN_PULL_BACK:
	case ACT_WALK_FIRSTAIDKIT:

	case ACT_WALK_INJURED_PISTOL:
	case ACT_WALK_INJURED_ELITES:
	case ACT_WALK_INJURED_RIFLE:
	case ACT_WALK_INJURED_PUMPSHOTGUN:
	case ACT_WALK_INJURED_SNIPER:
	case ACT_WALK_INJURED_GREN:
	case ACT_WALK_INJURED_FIRSTAIDKIT:

		return ACT_WALK;

	case ACT_RUN_CALM_PISTOL:
	case ACT_RUN_CALM_RIFLE:
	case ACT_RUN_CALM_PUMPSHOTGUN:
	case ACT_RUN_CALM_SNIPER:

	case ACT_RUN_PISTOL:
	case ACT_RUN_ELITES:
	case ACT_RUN_RIFLE:
	case ACT_RUN_PUMPSHOTGUN:
	case ACT_RUN_SHOTGUN:
	case ACT_RUN_SNIPER:
	case ACT_RUN_GREN:
	case ACT_RUN_GREN_PULL_BACK:
	case ACT_RUN_FIRSTAIDKIT:

	case ACT_RUN_INJURED_PISTOL:
	case ACT_RUN_INJURED_ELITES:
	case ACT_RUN_INJURED_RIFLE:
	case ACT_RUN_INJURED_PUMPSHOTGUN:
	case ACT_RUN_INJURED_SNIPER:
	case ACT_RUN_INJURED_GREN:
	case ACT_RUN_INJURED_GREN_PULL_BACK:
	case ACT_RUN_INJURED_FIRSTAIDKIT:

	case ACT_TERROR_PULLED_RUN_RIFLE:

	case ACT_TERROR_RUN_LEAKER:
	case ACT_TERROR_CHARGER_CHARGE:

		return ACT_RUN;

	case ACT_JUMP_SHOTGUN:
	case ACT_JUMP_RIFLE:
	case ACT_JUMP_SMG:
	case ACT_JUMP_PISTOL:
	case ACT_JUMP_DUAL_PISTOL:
	case ACT_JUMP_ITEM:

		return ACT_JUMP;

	case ACT_CROUCHIDLE_PISTOL:
	case ACT_CROUCHIDLE_ELITES:
	case ACT_CROUCHIDLE_RIFLE:
	case ACT_CROUCHIDLE_PUMPSHOTGUN:
	case ACT_CROUCHIDLE_SHOTGUN:
	case ACT_CROUCHIDLE_SNIPER:
	case ACT_CROUCHIDLE_SNIPER_ZOOMED:
	case ACT_CROUCHIDLE_GREN:
	case ACT_CROUCHIDLE_GREN_PULL_BACK:
	case ACT_CROUCHIDLE_FIRSTAIDKIT:

	case ACT_TERROR_CROUCH_HEAL_SELF:
	case ACT_TERROR_CROUCH_HEAL_FRIEND:
	case ACT_TERROR_CROUCH_HEAL_INCAPACITATED:
	case ACT_TERROR_CROUCH_HEAL_INCAPACITATED_ABOVE:

		return ACT_CROUCHIDLE;

	case ACT_RUN_CROUCH_PISTOL:
	case ACT_RUN_CROUCH_ELITES:
	case ACT_RUN_CROUCH_RIFLE:
	case ACT_RUN_CROUCH_PUMPSHOTGUN:
	case ACT_RUN_CROUCH_SHOTGUN:
	case ACT_RUN_CROUCH_SNIPER:
	case ACT_RUN_CROUCH_GREN:
	case ACT_RUN_CROUCH_GREN_PULL_BACK:
	case ACT_RUN_CROUCH_FIRSTAIDKIT:

		return ACT_RUN_CROUCH;
	}

	return BaseClass::UnTranslateActivity( actTranslated );
}


int CCSPlayerAnimState::DebugShowAnimState( int iStartLine )
{
	/*
	AnimStatePrintf( iStartLine++, "calm: %s", m_pPlayer->IsCalm() ? "[calm]" : "[not calm]" );
	AnimStatePrintf( iStartLine++, "heal  : %s", m_healing ? "[healing]" : "[not healing]" );
	AnimStatePrintf( iStartLine++, "throw : %s", m_bThrowingGrenade ? "[throwing]" : "[not throwing]" );
	AnimStatePrintf( iStartLine++, "fire  : %s, cycle: %.2f", m_bFiring ? GetSequenceName( m_pOuter->GetModelPtr(), m_iFireSequence ) : "[not firing]", m_flFireCycle );
	AnimStatePrintf( iStartLine++, "reload: %s, cycle: %.2f", m_bReloading ? GetSequenceName( m_pOuter->GetModelPtr(), m_iReloadSequence ) : "[not reloading]", m_flReloadCycle );
	AnimStatePrintf( iStartLine++, "flinch: %s, cycle: %.2f", m_bFlinching ? GetSequenceName( m_pOuter->GetModelPtr(), m_iFlinchSequence ) : "[not flinching]", m_flFlinchCycle );
	AnimStatePrintf( iStartLine++, "turn: %s, cycle: %.2f", m_bTurning ? GetSequenceName( m_pOuter->GetModelPtr(), m_iTurnSequence ) : "[not turning]", m_flTurnCycle );
	*/
	if ( ShowPoseParams.GetBool() )
	{
		CStudioHdr *pStudioHdr = m_pOuter->GetModelPtr();
		if ( pStudioHdr )
		{
			for( int i=0; i < pStudioHdr->GetNumPoseParameters(); ++i )
			{
				const mstudioposeparamdesc_t &Pose = pStudioHdr->pPoseParameter( i );
				AnimStatePrintf( iStartLine++, "pose_param %s: %.2f",
					Pose.pszName(), m_pOuter->GetPoseParameter( i ) );
			}
		}
	}
	iStartLine = BaseClass::DebugShowAnimState( iStartLine );

	AnimStatePrintf( iStartLine++, "walk_x: %.2f, walk_y: %.2f, run_x: %.2f, run_y: %.2f, crouchwalk_x: %.2f, crouchwalk_y: %.2f", 
		m_vLastWalkMovePose.x, m_vLastWalkMovePose.y,
		m_vLastRunMovePose.x, m_vLastRunMovePose.y,
		m_vLastCrouchWalkMovePose.x, m_vLastCrouchWalkMovePose.y );

	return iStartLine;
}

void CCSPlayerAnimState::ComputeSequences( CStudioHdr *pStudioHdr )
{
#ifdef CLIENT_DLL
	ApplyQueuedMainSequence();
#endif

	BaseClass::ComputeSequences( pStudioHdr );

	VPROF( "CCSPlayerAnimState::ComputeSequences" );

    ComputeFireSequence( pStudioHdr );
    ComputeReloadSequence( pStudioHdr );
	ComputeAltReloadSequence( pStudioHdr );
    ComputeGrenadeSequence( pStudioHdr );
	ComputeFlinchSequence( pStudioHdr );
	ComputeFidgetSequence( pStudioHdr );
	ComputeTurnSequence( pStudioHdr );

	// Accumulate motion
	float currentCycle = GetOuter()->GetCycle();
	Activity mainActivity = GetCurrentMainSequenceActivity();
	bool isClimbing = m_pPlayer->IsMotionControlledZ( mainActivity );
	bool accumulate = m_pPlayer->IsMotionControlledXY( mainActivity ) || isClimbing;
	int mainSequence = GetOuter()->GetSequence();
	if ( accumulate && m_lastMotionAccumulationCycle <= currentCycle && mainSequence >= 0 && mainSequence < pStudioHdr->GetNumSeq() )
	{
		Vector deltaPosition( vec3_origin );
		QAngle deltaAngles( vec3_angle );
		GetOuter()->GetSequenceMovement( mainSequence,
			m_lastMotionAccumulationCycle, currentCycle,
			deltaPosition, deltaAngles );

		float movementYaw = (isClimbing) ? m_pPlayer->GetOverriddenRenderYaw() : m_angRender[YAW];
		VectorYawRotate( deltaPosition, movementYaw, deltaPosition );
		m_accumulatedMotion += deltaPosition;
		m_lastMotionAccumulationCycle = currentCycle;
	}
	else
	{
		ClearAccumulatedMotion();
		m_lastMotionAccumulationCycle = 0.0f;
	}
}


void CCSPlayerAnimState::ClearAnimationLayers()
{
	VPROF( "CCSPlayerAnimState::ClearAnimationLayers" );

	if ( !m_pOuter )
		return;

	m_pOuter->SetNumAnimOverlays( NUM_LAYERS_WANTED );
	for ( int i=0; i < m_pOuter->GetNumAnimOverlays(); i++ )
	{
		// Client obeys Order of CBaseAnimatingOverlay::MAX_OVERLAYS (15), but server trusts only the ANIM_LAYER_ACTIVE flag.
		m_pOuter->GetAnimOverlay( i )->SetOrder( CBaseAnimatingOverlay::MAX_OVERLAYS );
#ifndef CLIENT_DLL
		m_pOuter->GetAnimOverlay( i )->m_fFlags = 0;
#endif
	}
}


void CCSPlayerAnimState::ComputeFireSequence( CStudioHdr *pStudioHdr )
{
	VPROF( "CCSPlayerAnimState::ComputeFireSequence" );

	if ( m_delayedFire != PLAYERANIMEVENT_COUNT )
	{
#ifdef GAME_DLL
		m_pPlayer->DoAnimationEvent( m_delayedFire, 0 );
#endif
		m_delayedFire = PLAYERANIMEVENT_COUNT;
	}

	if ( ZombieBlendAttackLayer.GetBool() )
	{
		// Check if the sequence changed due to a main activity change
		if ( m_bFiring && m_fireMainActivity != GetCurrentMainSequenceActivity() )
		{
			m_fireMainActivity = GetCurrentMainSequenceActivity();
			int fireSequence = CalcFireLayerSequenceWithActivities( m_fireEvent );
			if ( fireSequence > 0 )
			{
				if ( fireSequence != m_iFireSequence )
				{
					Activity fireActivity = (Activity)GetSequenceActivity( pStudioHdr, fireSequence );
					Activity currentFireActivity = (Activity)GetSequenceActivity( pStudioHdr, m_iFireSequence );
					if ( fireActivity != currentFireActivity )
					{
						/*
						if ( fireSequence != m_iFireSequence )
						{
							DevMsg( "Switching fire sequence from %d to %d\n", m_iFireSequence, fireSequence );
						}
						*/
						m_iFireSequence = fireSequence;
					}
				}
			}
		}
	}

	// Cancel any throw/bash anims the tank has going when he goes incap
	if ( m_bFiring && m_pPlayer && m_pPlayer->IsIncapacitated() && m_pPlayer->IsA( ZOMBIE_TANK ) )
	{
		m_bFiring = false;
		m_iFireSequence = -1;
	}

	UpdateLayerSequenceGeneric( pStudioHdr, FIRESEQUENCE_LAYER, m_bFiring, m_flFireCycle, m_iFireSequence, false, m_flFireRateOverride );
	if ( !m_bFiring )
	{
		// if we finish our heal sequence, show our gun again
		m_healing = false;
		m_queuedMuzzleFlash.Invalidate();
	}
#ifdef CLIENT_DLL
	else
	{
		// Force gpGlobals->curtime to be what prediction will set it to if we are alocal player
		CCurTimeScopeGuard guard( m_pPlayer->GetFinalPredictedTime(), C_BasePlayer::IsLocalPlayer( m_pPlayer ) );
		if ( m_queuedMuzzleFlash.HasStarted() && m_queuedMuzzleFlash.IsElapsed() )
		{
			m_pPlayer->ProcessMuzzleFlashEvent();
			m_queuedMuzzleFlash.Invalidate();
		}
	}

	if ( m_surpressMainBlendTimer.HasStarted() && !m_surpressMainBlendTimer.IsElapsed() )
	{
		// If we're firing, reach into our main sequence's Sequence Transitioner, and make it transition
		// faster by removing all transitions.  This skips blends from calm -> normal, so you don't
		// shoot into the ground.
		CSequenceTransitioner &transitioner = GetOuter()->m_SequenceTransitioner;
		transitioner.RemoveAll();
	}
#endif
}


void CCSPlayerAnimState::ComputeFlinchSequence( CStudioHdr *pStudioHdr )
{
	VPROF( "CCSPlayerAnimState::ComputeFlinchSequence" );

	bool holdsFlinches = false;
	if( m_flinchLoopTimer.HasStarted() && !m_flinchLoopTimer.IsElapsed() )
		holdsFlinches = true;

	if( m_pPlayer && m_pPlayer->IsA( ZOMBIE_TANK ) )
	{
		if ( m_bFlinching && m_pPlayer->GetCustomAbility() && m_pPlayer->GetCustomAbility()->IsActive() )
		{
			m_bFlinching = false;
			m_iFlinchSequence = -1;
			m_flFlinchCycle = 0.0f;
		}
	}

	// Cancel any throw/bash anims the tank has going when he goes incap
	if ( m_bFlinching && m_pPlayer && m_pPlayer->IsIncapacitated() && m_pPlayer->IsA( ZOMBIE_TANK ) )
	{
		m_bFlinching = false;
		m_iFlinchSequence = -1;
	}

	UpdateLayerSequenceGeneric( pStudioHdr, FLINCHSEQUENCE_LAYER, m_bFlinching, m_flFlinchCycle, m_iFlinchSequence, false, 1.0f, holdsFlinches, &m_newFlinch );
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::ComputeTurnSequence( CStudioHdr *pStudioHdr )
{
	VPROF( "CCSPlayerAnimState::ComputeTurnSequence" );
	UpdateLayerSequenceGeneric( pStudioHdr, TURNSEQUENCE_LAYER, m_bTurning, m_flTurnCycle, m_iTurnSequence, false );
}


//--------------------------------------------------------------------------------------------------------
void CCSPlayerAnimState::ComputeFidgetSequence( CStudioHdr *pStudioHdr )
{
	VPROF( "CCSPlayerAnimState::ComputeFidgetSequence" );
#ifdef GAME_DLL
	if ( !m_bFidgeting && m_fidgetTimer.IsElapsed() )
	{
		m_fidgetTimer.Start( RandomInt( fidget_min_interval.GetInt(), fidget_max_interval.GetInt() ) );

		CTerrorWeapon *currentWeapon = m_pPlayer->GetActiveTerrorWeapon();
		if ( currentWeapon && !currentWeapon->CanFidget() )
		{
			return;
		}

		if ( m_pPlayer->GetTimeSinceLastFiredWeapon() < FIDGET_POST_COMBAT_DELAY )
		{
			return;
		}

		// Check for activities we can fidget over.
		int currentActivity = UnTranslateActivity( GetCurrentMainSequenceActivity() );
		switch ( currentActivity )
		{
		case ACT_IDLE:
		case ACT_WALK:
			m_pPlayer->DoAnimationEvent( PLAYERANIMEVENT_FIDGET, 0 );
			break;
		}
	}
	UpdateLayerSequenceGeneric( pStudioHdr, FIDGETSEQUENCE_LAYER, m_bFidgeting, m_flFidgetCycle, m_iFidgetSequence, false, 1.0f, false );
#endif
}

#endif