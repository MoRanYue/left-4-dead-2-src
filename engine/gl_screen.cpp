//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: master for refresh, status bar, console, chat, notify, etc
//
//=====================================================================================//

#include "render_pch.h"
#include "client.h"
#include "console.h"
#include "screen.h"
#include "sound.h"
#include "sbar.h"
#include "debugoverlay.h"
#include "cdll_int.h"
#include "gl_matsysiface.h"
#include "cdll_engine_int.h"
#include "demo.h"
#include "cl_main.h"
#include "vgui_baseui_interface.h"
#include "tier0/vcrmode.h"
#include "con_nprint.h"
#include "sys_mainwind.h"
#include "ivideomode.h"
#include "lightcache.h"
#include "toolframework/itoolframework.h"
#include "datacache/idatacache.h"
#include "sys_dll.h"
#include "host.h"
#include "mapreslistgenerator.h"
#include "tier1/callqueue.h"
#include "tier0/icommandline.h"
#include "matchmaking/imatchframework.h"
#include "tier0/vprof.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar g_cv_miniprofiler_dump( "miniprofiler_dump", "0" );
#if defined( _X360 )
ConVar g_cv_frame_pcm( "frame_pcm", "0" );
bool g_started_frame_pcm = false;
#endif
DLL_IMPORT void PublishAllMiniProfilers(int nHistoryMax);

// In other C files.
extern bool V_CheckGamma( void );
extern void	V_RenderView( void );
extern void V_RenderVGuiOnly( void );

extern bool HostState_IsTransitioningToLoad();

bool		scr_initialized;		// ready to draw
bool		scr_disabled_for_loading;
bool		scr_drawloading;
int			scr_nextdrawtick;		// A hack to let things settle on reload/reconnect
float		scr_loadingStartTime;

static bool	scr_engineevent_loadingstarted;	// whether OnEngineLevelLoadingStarted has been fired

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void SCR_Init (void)
{
	scr_initialized = true;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void SCR_Shutdown( void )
{
	scr_initialized = false;
}

//-----------------------------------------------------------------------------
// Purpose: starts loading
//-----------------------------------------------------------------------------
void SCR_BeginLoadingPlaque( const char *levelName /*= NULL*/ )
{
	if ( !scr_drawloading )
	{
		MEM_ALLOC_CREDIT();

#if defined( _DEMO ) && defined( _X360 )
		// disable demo timeouts during loading
		Host_EnableDemoTimeout( false );
#endif

		scr_loadingStartTime = Plat_FloatTime();

		// make sure game UI is allowed to show (gets disabled if chat window is up)
		EngineVGui()->SetNotAllowedToShowGameUI( false );

		// force QMS to serialize during loading
		Host_AllowQueuedMaterialSystem( false );

		scr_drawloading = true;

		S_StopAllSounds( true );
		S_PreventSound( true ); //this will stop audio from reaching the mixer until SCR_EndLoadingPlaque is called.
		S_OnLoadScreen( true );

		g_pFileSystem->AsyncFinishAll();
		g_pMDLCache->FinishPendingLoads();

		// redraw with no console and the loading plaque
		Con_ClearNotify();
		
		// NULL HudText clears HudMessage system
		if ( g_ClientDLL )
		{
			g_ClientDLL->CenterStringOff();
			g_ClientDLL->HudText( NULL );
			g_ClientDLL->OnLevelLoadingStarted();
		}

		// let everybody know we're starting loading
		EngineVGui()->OnLevelLoadingStarted( levelName, HostState_IsTransitioningToLoad() );
		scr_engineevent_loadingstarted = true;
		g_pMatchFramework->GetEventsSubscription()->BroadcastEvent( new KeyValues(
			"OnEngineLevelLoadingStarted", "name", levelName ) );

		// Don't run any more simulation on the client!!!
		g_ClientGlobalVariables.frametime = 0.0f;

		host_framecount++;
		g_ClientGlobalVariables.framecount = host_framecount;
		// Ensure the screen is painted to reflect the loading state
		SCR_UpdateScreen();
		host_framecount++;
		g_ClientGlobalVariables.framecount = host_framecount;
		SCR_UpdateScreen();

		g_ClientGlobalVariables.frametime = GetBaseLocalClient().GetFrameTime();

		scr_disabled_for_loading = true;
	}
}

//-----------------------------------------------------------------------------
// Purpose: finished loading
//-----------------------------------------------------------------------------
void SCR_EndLoadingPlaque( void )
{
	if ( scr_drawloading )
	{
		if ( !g_ClientDLL || g_ClientDLL->ShouldHideLoadingPlaque() )
		{
#if defined( _DEMO ) && defined( _X360 )
			// allow demo timeouts
			Host_EnableDemoTimeout( true );
#endif

			scr_engineevent_loadingstarted = false;
			EngineVGui()->HideLoadingPlaque();

			KeyValues *kv = new KeyValues( "OnEngineLevelLoadingFinished" );
			if ( gfExtendedError )
			{
				kv->SetInt( "error", gfExtendedError );
				kv->SetString( "reason", gszDisconnectReason );
			}

#ifndef NO_TOOLFRAMEWORK
			if ( toolframework->InToolMode() )
			{				
				// Make a copy of the message to send to the tools framework
				KeyValues *pToolMsg = kv->MakeCopy();

				// Notify the active tool that the level has finished loading
				toolframework->PostMessage( pToolMsg );
				pToolMsg->deleteThis();
			}
#endif

#ifndef DEDICATED
			// keep the spinner going.
			EngineVGui()->UpdateProgressBar( PROGRESS_READYTOPLAY );
#endif
			g_pMatchFramework->GetEventsSubscription()->BroadcastEvent( kv );

#ifndef DEDICATED
			// keep the spinner going.
			EngineVGui()->UpdateProgressBar( PROGRESS_READYTOPLAY );
#endif

			DevMsg( "Loading: %.2f seconds\n", Plat_FloatTime() );
			return;
		}
	}
	else if ( gfExtendedError )
	{
		if ( IsPC() )
		{
			EngineVGui()->ShowErrorMessage();
		}
	}

	if ( scr_engineevent_loadingstarted )
	{
		// Keep firing Tick event only between LoadingStarted and LoadingFinished
		g_pMatchFramework->GetEventsSubscription()->BroadcastEvent( new KeyValues( "OnEngineLevelLoadingTick" ) );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
inline void SCR_ShowVCRPlaybackAmount()
{
	if ( VCRGetMode() != VCR_Playback || !g_bShowVCRPlaybackDisplay )
		return;

	con_nprint_t info;
	info.index = 20;
	info.time_to_live = 0.01;
	info.color[0] = info.color[1] = info.color[2] = 1;
	info.fixed_width_font = false;

	double flCurPercent = VCRGetPercentCompleted();
	Con_NXPrintf( &info, "VCR Playback: %.2f percent, frame %d", flCurPercent * 100.0, host_framecount );
	info.index++;

	Con_NXPrintf( &info, "'+' to speed up, '-' to slow down [current sleep: %d]", g_iVCRPlaybackSleepInterval );
	info.index++;
	
	Con_NXPrintf( &info, "'p' to pause, 's' to single step, 'r' to resume" );
	info.index++;
	
	Con_NXPrintf( &info, "'d' to toggle this display" );
	info.index++;
	
	Con_NXPrintf( &info, "'q' to quit" );
}

//-----------------------------------------------------------------------------
// Purpose: This is called every frame, and can also be called explicitly to flush
//  text to the screen.
//-----------------------------------------------------------------------------
void SCR_UpdateScreen( void )
{
    tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "%s", __FUNCTION__ );

	R_StudioCheckReinitLightingCache();
	
	// Always force the Gamma Table to be rebuilt. Otherwise,
	// we'll load textures with an all white gamma lookup table.
	V_CheckGamma();

	// This is a HACK to let things settle for a bit on level start
	// NOTE: If you remove scr_nextdrawtick, remove it from enginetool.cpp too
	if ( scr_nextdrawtick != 0 )
	{
		if ( host_tickcount < scr_nextdrawtick )
			return;

		scr_nextdrawtick = 0;
	}

	if ( scr_disabled_for_loading )
	{
		if ( !Host_IsSinglePlayerGame() )
		{
			V_RenderVGuiOnly();
		}
		return;
	}

	if ( !scr_initialized || !con_initialized )
	{
		// not initialized yet
		return;				
	}

	SCR_ShowVCRPlaybackAmount();

	// Let demo system overwrite view origin/angles during playback
	if ( demoplayer->IsPlayingBack() )
	{
		demoplayer->InterpolateViewpoint();
	}

	materials->BeginFrame( host_frametime );

	CMatRenderContextPtr pRenderContext;
	pRenderContext.GetFrom( materials );
	if ( pRenderContext->GetCallQueue() )
	{
        tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "QueueCall" );
		pRenderContext->GetCallQueue()->QueueCall( g_pMDLCache, &IMDLCache::BeginCoarseLock );
	}
	pRenderContext.SafeRelease();

    {
        tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "EngineVGui_Simulate" );
        EngineVGui()->Simulate();
    }

	ClientDLL_FrameStageNotify( FRAME_RENDER_START );

	Host_BeginThreadedSound();

	// Simulation meant to occur before any views are rendered
	// This needs to happen before the client DLL is called because the client DLL depends on 
	// some of the setup in FRAME_RENDER_START.
    {
        tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "FrameBegin" );

        g_EngineRenderer->FrameBegin();
        toolframework->RenderFrameBegin();
    }

	GetBaseLocalClient().UpdateAreaBits_BackwardsCompatible();
	
	Shader_BeginRendering();
				
	// Draw world, etc.
	V_RenderView();

	CL_TakeSnapshotAndSwap();	   
	
	ClientDLL_FrameStageNotify( FRAME_RENDER_END );

    {
        tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "FrameEnd" );

        toolframework->RenderFrameEnd();
        g_EngineRenderer->FrameEnd();
    }

	pRenderContext.GetFrom( materials );
	if ( pRenderContext->GetCallQueue() )
	{
        tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "QueueCall2", __FUNCTION__ );

		pRenderContext->GetCallQueue()->QueueCall( g_pMDLCache, &IMDLCache::EndCoarseLock );
	}
	pRenderContext.SafeRelease();

    {
        tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "materials_EndFrame" );

        materials->EndFrame();
    }

#if !defined( _CERT )
	PublishAllMiniProfilers( g_cv_miniprofiler_dump.GetInt() );
#if defined( _X360 )
	if ( g_started_frame_pcm )
	{
		g_started_frame_pcm = false;
		PMCStopAndReport();
	}
	if ( g_cv_frame_pcm.GetInt() )
	{
		g_cv_frame_pcm.SetValue("0");
		g_started_frame_pcm = true;
		PMCInstallAndStart(ePMCSetup(PMC_SETUP_OVERVIEW_PB0T0 + GetCurrentProcessorNumber()));
	}
#endif
#endif

	// NOTE: It isn't super awesome to do this here, but it has to occur after
	// the client DLL where it knows its read in all entities, which happens in
	// ClientDLL_FrameStageNotify( FRAME_RENDER_START )
#ifndef SWDS
	if ( IsPC() )
	{
		static bool s_bTestedBuildCubemaps = false;
		CClientState &cl = GetBaseLocalClient();
		if ( !s_bTestedBuildCubemaps && cl.IsActive() )
		{
			s_bTestedBuildCubemaps = true;

			int i;
			if( (i = CommandLine()->FindParm( "-buildcubemaps" )) != 0 )
			{
				int numIterations = 1;
				if( CommandLine()->ParmCount() > i + 1 )
				{
					numIterations = atoi( CommandLine()->GetParm(i+1) );
				}
				if( numIterations == 0 )
				{
					numIterations = 1;
				}
				void R_BuildCubemapSamples( int numIterations );
				R_BuildCubemapSamples( numIterations );
				Cbuf_AddText( Cbuf_GetCurrentPlayer(), "quit\n" );
			}
			else if( CommandLine()->FindParm( "-navanalyze" ) )
			{
				Cbuf_AddText( Cbuf_GetCurrentPlayer(), "nav_edit 1;nav_analyze_scripted\n" );
			}
			else if( CommandLine()->FindParm( "-navforceanalyze" ) )
			{
				Cbuf_AddText( Cbuf_GetCurrentPlayer(), "nav_edit 1;nav_analyze_scripted force\n" );
			}
			else if ( CommandLine()->FindParm("-exit") )
			{
				Cbuf_AddText( Cbuf_GetCurrentPlayer(), "quit\n" );
			}
		}
	}
#endif
}

