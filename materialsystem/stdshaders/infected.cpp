//========= Copyright © 1996-2008, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $Header: $
// $NoKeywords: $
//=====================================================================================//

#include "basevsshader.h"
#include "tier0/icommandline.h"
#include "shaderlib/commandbuilder.h"

#include "infected_vs20.inc"
#include "infected_ps20b.inc"

#ifndef _X360
	#include "infected_ps20.inc"
	#include "infected_vs30.inc"
	#include "infected_ps30.inc"
#endif

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"

extern ConVar mat_fullbright;

BEGIN_VS_SHADER( Infected, "Help for Infected" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PHONGTINT, SHADER_PARAM_TYPE_VEC3, "5.0", "Phong tint for local specular lights" )
		SHADER_PARAM( PHONGFRESNELRANGES, SHADER_PARAM_TYPE_VEC3, "[0  0.5  1]", "Parameters for remapping fresnel output" )
		SHADER_PARAM( PHONGBOOST, SHADER_PARAM_TYPE_FLOAT, "1.0", "Phong overbrightening factor (specular mask channel should be authored to account for this)" )

		SHADER_PARAM( BLENDTINTBYBASEALPHA, SHADER_PARAM_TYPE_BOOL, "0", "Use the base alpha to blend in the $color modulation")

		// Hack-tacular L4D only feature.  More shine where there is blood.
		SHADER_PARAM( SHINYBLOODEXPONENT, SHADER_PARAM_TYPE_FLOAT, "17.0", "HACK! Derive specmask from areas that are more red than others. Exponent for that math.")

		SHADER_PARAM( ALLOWDIFFUSEMODULATION, SHADER_PARAM_TYPE_BOOL, "1", "Allow per-instance color modulation")

		// subset of detail texturing (mod2x only supported for now)
		SHADER_PARAM( DETAIL, SHADER_PARAM_TYPE_TEXTURE, "shadertest/detail", "detail texture" )
		SHADER_PARAM( DETAILFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "frame number for $detail" )
		SHADER_PARAM( DETAILSCALE, SHADER_PARAM_TYPE_FLOAT, "4", "scale of the detail texture" )
		SHADER_PARAM( DETAILBLENDFACTOR, SHADER_PARAM_TYPE_FLOAT, "1", "blend amount for detail texture." )

		SHADER_PARAM( BURNING, SHADER_PARAM_TYPE_BOOL, "0", "enable burn detail texture" )
		SHADER_PARAM( BURNDETAILTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "shadertest/detail", "burn detail texture" )

		SHADER_PARAM( BLOODCOLOR, SHADER_PARAM_TYPE_VEC3, "[1  0  0]", "Blood color" )

		SHADER_PARAM( EYEGLOW, SHADER_PARAM_TYPE_BOOL, "0", "enable eye glows" )
		SHADER_PARAM( EYEGLOWCOLOR, SHADER_PARAM_TYPE_VEC3, "[1  1  0.5]", "Eye glowcolor" )
		SHADER_PARAM( EYEGLOWFLASHLIGHTBOOST, SHADER_PARAM_TYPE_FLOAT, "100", "Eye glow flashlight boost" )

		SHADER_PARAM( DEFAULTPHONGEXPONENT, SHADER_PARAM_TYPE_FLOAT, "5.0", "Phong exponent for local specular lights" )
		SHADER_PARAM( SKINPHONGEXPONENT, SHADER_PARAM_TYPE_FLOAT, "5.0", "Phong exponent for local specular lights" )
		SHADER_PARAM( DETAILPHONGEXPONENT, SHADER_PARAM_TYPE_FLOAT, "5.0", "Phong exponent for local specular lights" )
		SHADER_PARAM( BLOODPHONGEXPONENT, SHADER_PARAM_TYPE_FLOAT, "5.0", "Phong exponent for local specular lights" )
		SHADER_PARAM( BLOODSPECBOOST, SHADER_PARAM_TYPE_FLOAT, "1.0", "Blood specular boost" )
		SHADER_PARAM( BLOODMASKRANGE, SHADER_PARAM_TYPE_VEC2, "[0 1]", "" )
		SHADER_PARAM( GRADIENTTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "gradient tint texture" )

		SHADER_PARAM( STATICPROP, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( SKINTINTGRADIENT, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( COLORTINTGRADIENT, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( SHEETINDEX, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( BURNSTRENGTH, SHADER_PARAM_TYPE_FLOAT, "0", "" )

		SHADER_PARAM( WOUNDED, SHADER_PARAM_TYPE_BOOL, "0", "" )

		SHADER_PARAM( DEBUGELLIPSOIDS, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( ELLIPSOIDCENTER, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "" )
		SHADER_PARAM( ELLIPSOIDLOOKAT, SHADER_PARAM_TYPE_VEC3, "[1 0 0]", "" )
		SHADER_PARAM( ELLIPSOIDUP, SHADER_PARAM_TYPE_VEC3, "[0 0 1]", "" )
		SHADER_PARAM( ELLIPSOIDSCALE, SHADER_PARAM_TYPE_VEC3, "[10 10 10]", "" )
		SHADER_PARAM( ELLIPSOIDCENTER2, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "" )
		SHADER_PARAM( ELLIPSOIDLOOKAT2, SHADER_PARAM_TYPE_VEC3, "[1 0 0]", "" )
		SHADER_PARAM( ELLIPSOIDUP2, SHADER_PARAM_TYPE_VEC3, "[0 0 1]", "" )
		SHADER_PARAM( ELLIPSOIDSCALE2, SHADER_PARAM_TYPE_VEC3, "[10 10 10]", "" )
		SHADER_PARAM( ELLIPSOID2CULLTYPE, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( CUTOUTDECALMAPPINGSCALE, SHADER_PARAM_TYPE_FLOAT, "1", "" )

		SHADER_PARAM( WOUNDCUTOUTTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "cutout texture" )
		SHADER_PARAM( CUTOUTTEXTUREBIAS, SHADER_PARAM_TYPE_FLOAT, "", "" )
		SHADER_PARAM( AMBIENTOCCLUSION, SHADER_PARAM_TYPE_FLOAT, "", "optional ambient occlusion strength" )

		SHADER_PARAM( RTTSHADOWBUILD, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( TRANSLUCENT_MATERIAL, SHADER_PARAM_TYPE_MATERIAL, "", "Dummy param to make rtt shadow build code work" )

	END_SHADER_PARAMS


	SHADER_INIT_PARAMS()
	{
		params[FLASHLIGHTTEXTURE]->SetStringValue( GetFlashlightTextureFilename() );

		// This shader can be used with hw skinning
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_VERTEX_LIT );

		//InitFloatParam( PHONGEXPONENT, params, 5.0f );
		InitVecParam( PHONGTINT, params, 1.0f, 1.0f, 1.0f );
		InitVecParam( PHONGFRESNELRANGES, params, 0.0f, 0.5f, 1.0f );
		InitFloatParam( PHONGBOOST, params, 1.0f );
		InitFloatParam( SHINYBLOODEXPONENT, params, 13.0f );
		InitIntParam( ALLOWDIFFUSEMODULATION, params, 1 );
		InitIntParam( BLENDTINTBYBASEALPHA, params, 0 );
		InitFloatParam( DETAILSCALE, params, 4.0f );
		InitFloatParam( DETAILBLENDFACTOR, params, 1.0f );
		InitIntParam( DETAILFRAME, params, 0 );
		InitIntParam( BURNING, params, 0 );

		InitVecParam( BLOODCOLOR, params, 1.0f, 0.0f, 0.0f );
		
		InitIntParam( EYEGLOW, params, 0 );
		InitVecParam( EYEGLOWCOLOR, params, 1.0f, 1.0f, 0.5f );
		InitFloatParam( EYEGLOWFLASHLIGHTBOOST, params, 100.0f );

		InitFloatParam( DEFAULTPHONGEXPONENT, params, 5.0f );
		InitFloatParam( SKINPHONGEXPONENT, params, 5.0f );
		InitFloatParam( DETAILPHONGEXPONENT, params, 5.0f );
		InitFloatParam( BLOODPHONGEXPONENT, params, 5.0f );
		InitFloatParam( BLOODSPECBOOST, params, 1.0f );
		InitVecParam( BLOODMASKRANGE, params, 0.0f, 1.0f );

		InitIntParam( STATICPROP, params, 0 );
		InitIntParam( SKINTINTGRADIENT, params, 0 );
		InitIntParam( COLORTINTGRADIENT, params, 0 );
		InitIntParam( SHEETINDEX, params, 0 );
		InitFloatParam( BURNSTRENGTH, params, 0.0f );

		InitIntParam( WOUNDED, params, 0 );
		InitIntParam( DEBUGELLIPSOIDS, params, 0 );
		InitVecParam( ELLIPSOIDCENTER, params, 0.0f, 0.0f, 0.0f );
		InitVecParam( ELLIPSOIDLOOKAT, params, 1.0f, 0.0f, 0.0f );
		InitVecParam( ELLIPSOIDUP, params, 0.0f, 0.0f, 1.0f );
		InitVecParam( ELLIPSOIDSCALE, params, 10.0f, 10.0f, 10.0f );
		InitVecParam( ELLIPSOIDCENTER2, params, 0.0f, 0.0f, 0.0f );
		InitVecParam( ELLIPSOIDLOOKAT2, params, 1.0f, 0.0f, 0.0f );
		InitVecParam( ELLIPSOIDUP2, params, 0.0f, 0.0f, 1.0f );
		InitVecParam( ELLIPSOIDSCALE2, params, 10.0f, 10.0f, 10.0f );
		InitIntParam( ELLIPSOID2CULLTYPE, params, 0 );
		InitFloatParam( CUTOUTDECALMAPPINGSCALE, params, 1.0f );
		InitFloatParam( CUTOUTTEXTUREBIAS, params, 0.9f );

		InitIntParam( RTTSHADOWBUILD, params, 0 );
		InitFloatParam( AMBIENTOCCLUSION, params, 0.0f );

		SET_FLAGS( MATERIAL_VAR_VERTEXFOG );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_INIT
	{
		bool bDepthOnly = ( params[RTTSHADOWBUILD]->GetIntValue() != 0 );
		bool bBurning = ( params[BURNING]->GetIntValue() != 0 );

		if ( !bDepthOnly )
		{
			LoadTexture( FLASHLIGHTTEXTURE, TEXTUREFLAGS_SRGB );
			LoadTexture( BASETEXTURE ); // Not on this guy...this map contains masks etc
			LoadTexture( DETAIL );
			LoadTexture( GRADIENTTEXTURE, TEXTUREFLAGS_SRGB );
			if ( bBurning )
			{
				LoadTexture( BURNDETAILTEXTURE, TEXTUREFLAGS_SRGB );
			}
		}
		LoadTexture( WOUNDCUTOUTTEXTURE );
	}

	class CInfected_DX9_Context : public CBasePerMaterialContextData
	{
	public:
		CCommandBufferBuilder< CFixedCommandStorageBuffer< 800 > > m_SemiStaticCmdsOut;
	};

	SHADER_DRAW
	{
		CInfected_DX9_Context *pContextData = reinterpret_cast< CInfected_DX9_Context* >( *pContextDataPtr );

		bool bDepthOnly = ( params[RTTSHADOWBUILD]->GetIntValue() != 0 );
		bool bHasFlashlight = UsingFlashlight( params ) && !bDepthOnly;
		bool bHasSinglePassFlashlight = IsX360();
		bool bHasFlashlightOnly = bHasFlashlight && !bHasSinglePassFlashlight;
		bool bHasDetailTexture = params[DETAIL]->IsTexture();
		bool bWounded = ( params[WOUNDED]->GetIntValue() != 0 );
		bool bDebugEllipsoids = ( params[DEBUGELLIPSOIDS]->GetIntValue() != 0 );
		bool bBurning = ( params[BURNING]->GetIntValue() != 0 );
		bool bEyeGlow = ( params[EYEGLOW]->GetIntValue() != 0 );
		bool bHalfLambert = IS_FLAG_SET( MATERIAL_VAR_HALFLAMBERT );
		bool bStaticProp = ( params[STATICPROP]->GetIntValue() != 0 );

		SHADOW_STATE
		{
			if ( bWounded )
			{
				SET_FLAGS2( MATERIAL_VAR2_DONT_RENDER_IN_ZPASS );
			}

			bool bIsTranslucent = IsAlphaModulating();

			// Based upon vendor and device dependent formats
			int nShadowFilterMode = bHasFlashlight ? g_pHardwareConfig->GetShadowFilterMode() : 0;
			if( bHasFlashlightOnly )
			{
				// We want to add when we are drawing the additive flashlight-only pass.
				EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );
				pShaderShadow->EnableDepthWrites( false );

				// Be sure not to write to dest alpha
				pShaderShadow->EnableAlphaWrites( false );
			}
			else
			{
				SetBlendingShadowState( bIsTranslucent ? BT_BLEND : BT_NONE );
			}

/*
			int nShadowFilterMode = 0;
			if ( bHasFlashlight )
			{
				if ( g_pHardwareConfig->SupportsPixelShaders_2_b() )
				{
					nShadowFilterMode = g_pHardwareConfig->GetShadowFilterMode();	// Based upon vendor and device dependent formats
				}

				if ( bSinglePassFlashlight )
				{
					pShader->SetBlendingShadowState( nBlendType );
				}
				else
				{
					//doing the flashlight as a second additive pass
					if (params[info.m_nBaseTexture]->IsTexture())
					{
						pShader->SetAdditiveBlendingShadowState( info.m_nBaseTexture, true );
					}
					else
					{
						pShader->SetAdditiveBlendingShadowState( info.m_nEnvmapMask, false );
					}

					if ( bIsAlphaTested )
					{
						// disable alpha test and use the zfunc zequals since alpha isn't guaranteed to 
						// be the same on both the regular pass and the flashlight pass.
						pShaderShadow->EnableAlphaTest( false );
						pShaderShadow->DepthFunc( SHADER_DEPTHFUNC_EQUAL );
					}

					// Be sure not to write to dest alpha
					pShaderShadow->EnableAlphaWrites( false );

					pShaderShadow->EnableBlending( true );
					pShaderShadow->EnableDepthWrites( false );
				}
			}
			else
			{
				pShader->SetBlendingShadowState( nBlendType );
			}
*/

			unsigned int flags = VERTEX_POSITION | VERTEX_NORMAL;
			int userDataSize = 0;  // no tangent space since we don't have a normal map, etc.

			// Always enable...will bind white if nothing specified...
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );		// Base map
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );	// the base map just contains a bunch of masks, so no srgb correction

			if ( bHasDetailTexture )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
			}

			if( bHasFlashlight )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );	// Shadow depth map
				pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER1 );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );

				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );	// Noise map
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );

				pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );	// Flashlight cookie
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, true );
			}

			// color gradient texture
			pShaderShadow->EnableTexture( SHADER_SAMPLER5, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, true );

			pShaderShadow->EnableTexture( SHADER_SAMPLER6, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, false );

			if ( bBurning && !bDepthOnly )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER8, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER8, true );
			}

			// Always enable ambient occlusion sampler on PC on DX10 parts
			if ( IsPC() && g_pHardwareConfig->HasFastVertexTextures() )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER7, true );
			}

			pShaderShadow->EnableSRGBWrite( true );

			// texcoord0 : base texcoord
			int pTexCoordDim[1] = { 2 };
			int nTexCoordCount = 1;

			// This shader supports compressed vertices, so OR in that flag:
			// TODO: Because of VS instruction limits vertex compression is turned off on the PC for now
			if ( IsX360() )
			{
				flags |= VERTEX_FORMAT_COMPRESSED;
			}

			if ( bStaticProp )
			{
				flags |= VERTEX_COLOR_STREAM_1;
			}

			if ( bDepthOnly )
			{
				// Bias primitives when rendering into shadow map so we get slope-scaled depth bias
				// rather than having to apply a constant bias in the filtering shader later
				pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_SHADOW_BIAS );

				pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_FORMAT_COMPRESSED, 1, NULL, 0 );
			}
			else
			{
				pShaderShadow->VertexShaderVertexFormat( flags, nTexCoordCount, pTexCoordDim, userDataSize );
			}

#ifndef _X360
			if ( !g_pHardwareConfig->HasFastVertexTextures() )
#endif
			{
				bool bUseStaticControlFlow = g_pHardwareConfig->SupportsStaticControlFlow();

				DECLARE_STATIC_VERTEX_SHADER( infected_vs20 );
				SET_STATIC_VERTEX_SHADER_COMBO( WOUNDED, bWounded );
				SET_STATIC_VERTEX_SHADER_COMBO( DEPTHONLY, bDepthOnly );
				SET_STATIC_VERTEX_SHADER_COMBO( HALFLAMBERT, bHalfLambert );
				SET_STATIC_VERTEX_SHADER_COMBO( USE_STATIC_CONTROL_FLOW, bUseStaticControlFlow );
				SET_STATIC_VERTEX_SHADER( infected_vs20 );
#ifndef _X360
				if ( g_pHardwareConfig->SupportsPixelShaders_2_b() )
#endif
				{
					DECLARE_STATIC_PIXEL_SHADER( infected_ps20b );
					SET_STATIC_PIXEL_SHADER_COMBO( FLASHLIGHT, bHasFlashlight );
					SET_STATIC_PIXEL_SHADER_COMBO( FLASHLIGHTDEPTHFILTERMODE, nShadowFilterMode );
					//SET_STATIC_PIXEL_SHADER_COMBO( BLENDTINTBYBASEALPHA, bBlendTintByBaseAlpha );
					SET_STATIC_PIXEL_SHADER_COMBO( DETAILTEXTURE,  bHasDetailTexture );
					SET_STATIC_PIXEL_SHADER_COMBO( WORLD_NORMAL, 0 );
					SET_STATIC_PIXEL_SHADER_COMBO( WOUNDED, bWounded );
					SET_STATIC_PIXEL_SHADER_COMBO( DEPTHONLY, bDepthOnly );
					SET_STATIC_PIXEL_SHADER_COMBO( BURNDETAILTEXTURE, bBurning );
					SET_STATIC_PIXEL_SHADER_COMBO( EYEGLOW, bEyeGlow );
					SET_STATIC_PIXEL_SHADER_COMBO( TRANSLUCENT, bIsTranslucent );
					SET_STATIC_PIXEL_SHADER( infected_ps20b );
				}
#ifndef _X360
				else
				{
					DECLARE_STATIC_PIXEL_SHADER( infected_ps20 );
					SET_STATIC_PIXEL_SHADER_COMBO( FLASHLIGHT, bHasFlashlight );
					SET_STATIC_PIXEL_SHADER_COMBO( FLASHLIGHTDEPTHFILTERMODE, nShadowFilterMode );
					//SET_STATIC_PIXEL_SHADER_COMBO( BLENDTINTBYBASEALPHA, bBlendTintByBaseAlpha );
					SET_STATIC_PIXEL_SHADER_COMBO( DETAILTEXTURE,  bHasDetailTexture );
					SET_STATIC_PIXEL_SHADER_COMBO( WOUNDED, bWounded );
					SET_STATIC_PIXEL_SHADER_COMBO( DEPTHONLY, bDepthOnly );
					SET_STATIC_PIXEL_SHADER_COMBO( BURNDETAILTEXTURE, bBurning );
					SET_STATIC_PIXEL_SHADER_COMBO( TRANSLUCENT, bIsTranslucent );
					SET_STATIC_PIXEL_SHADER( infected_ps20 );
				}
#endif
			}
#ifndef _X360
			else
			{
				DECLARE_STATIC_VERTEX_SHADER( infected_vs30 );
				SET_STATIC_VERTEX_SHADER_COMBO( WOUNDED, bWounded );
				SET_STATIC_VERTEX_SHADER_COMBO( DEPTHONLY, bDepthOnly );
				SET_STATIC_VERTEX_SHADER_COMBO( HALFLAMBERT, bHalfLambert );
				SET_STATIC_VERTEX_SHADER( infected_vs30 );

				bool bWorldNormal = ( ENABLE_FIXED_LIGHTING_OUTPUTNORMAL_AND_DEPTH == ( IS_FLAG2_SET( MATERIAL_VAR2_USE_GBUFFER0 ) + 2 * IS_FLAG2_SET( MATERIAL_VAR2_USE_GBUFFER1 )));

				DECLARE_STATIC_PIXEL_SHADER( infected_ps30 );
				SET_STATIC_PIXEL_SHADER_COMBO( FLASHLIGHT, bHasFlashlight );
				SET_STATIC_PIXEL_SHADER_COMBO( FLASHLIGHTDEPTHFILTERMODE, nShadowFilterMode );
				//SET_STATIC_PIXEL_SHADER_COMBO( BLENDTINTBYBASEALPHA, bBlendTintByBaseAlpha );
				SET_STATIC_PIXEL_SHADER_COMBO( DETAILTEXTURE,  bHasDetailTexture );
				SET_STATIC_PIXEL_SHADER_COMBO( WORLD_NORMAL, bWorldNormal );
				SET_STATIC_PIXEL_SHADER_COMBO( WOUNDED, bWounded );
				SET_STATIC_PIXEL_SHADER_COMBO( DEPTHONLY, bDepthOnly );
				SET_STATIC_PIXEL_SHADER_COMBO( BURNDETAILTEXTURE, bBurning );
				SET_STATIC_PIXEL_SHADER_COMBO( EYEGLOW, bEyeGlow );
				SET_STATIC_PIXEL_SHADER_COMBO( TRANSLUCENT, bIsTranslucent );
				SET_STATIC_PIXEL_SHADER( infected_ps30 );
			}
#endif

			if( bHasFlashlightOnly )
			{
				// Want to fog towards adding nothing for the flashlight-only pass.
				FogToBlack();
			}
			else
			{
				DefaultFog();
			}

			// HACK HACK HACK - enable alpha writes all the time so that we have them for underwater stuff
			if ( !bHasFlashlightOnly ) // But don't enable alpha writes for flashlight pass
			{
				pShaderShadow->EnableAlphaWrites( true );
			}

			PI_BeginCommandBuffer();
			PI_SetPixelShaderLocalLighting( PSREG_LIGHT_INFO_ARRAY );
			//PI_SetPixelShaderAmbientLightCube( PSREG_AMBIENT_CUBE ); // Not using it right now, I'm hijacking the constants for something else
			PI_SetVertexShaderAmbientLightCube();

			// We don't want standard per-instance color modulation
			PI_SetModulationPixelShaderDynamicState_Identity( 1 );

			if ( !( bDepthOnly || bStaticProp ) )
			{
				// We're using the per-instance modulation color to drive special tinting
				ITexture* pGradTex = params[GRADIENTTEXTURE]->GetTextureValue();
				PI_SetInfectedPixelShaderTintParamsAndSheetOffsets( PSREG_SHADER_CONTROLS_2, pGradTex ? pGradTex->GetActualHeight() : 1 );
			}

			if ( bWounded && !bDebugEllipsoids )
			{
				ITexture* pWoundTex = params[WOUNDCUTOUTTEXTURE]->GetTextureValue();
				float flWoundTextureAspectRatio = pWoundTex ? float( pWoundTex->GetActualWidth() ) / float( pWoundTex->GetActualHeight() ) : 1.0f;
				PI_SetInfectedVertexShaderWoundConstants( params[CUTOUTDECALMAPPINGSCALE]->GetFloatValue(), flWoundTextureAspectRatio );
			}

			PI_EndCommandBuffer();
		}

		DYNAMIC_STATE
		{
			if ( !pContextData || pContextData->m_bMaterialVarsChanged )
			{
				// Update semi-static command buffer

				if ( !pContextData )								// make sure allocated
				{
					pContextData = new CInfected_DX9_Context;
					*pContextDataPtr = pContextData;
				}
				pContextData->m_bMaterialVarsChanged = false;
				pContextData->m_SemiStaticCmdsOut.Reset();
				pContextData->m_SemiStaticCmdsOut.SetPixelShaderFogParams( 21 );

				// bind the base texture
				if ( !bDepthOnly )
				{
					BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
					pContextData->m_SemiStaticCmdsOut.BindTexture( this, SHADER_SAMPLER0, BASETEXTURE, FRAME );
				}

				if ( mat_fullbright.GetInt() == 2 )
				{
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER5, TEXTURE_GREY );
				}
				else if ( !bDepthOnly )
				{
					pContextData->m_SemiStaticCmdsOut.BindTexture( this, SHADER_SAMPLER5, GRADIENTTEXTURE );
				}

				if ( bWounded )
				{
					pContextData->m_SemiStaticCmdsOut.BindTexture( this, SHADER_SAMPLER6, WOUNDCUTOUTTEXTURE );
				}
				if ( bHasDetailTexture )
				{
					pContextData->m_SemiStaticCmdsOut.BindTexture( this, SHADER_SAMPLER4, DETAIL, DETAILFRAME );
				}
				if ( bBurning )
				{
					pContextData->m_SemiStaticCmdsOut.BindTexture( this, SHADER_SAMPLER8, BURNDETAILTEXTURE );
				}

				if ( bHasDetailTexture )
				{
					pContextData->m_SemiStaticCmdsOut.SetVertexShaderTextureScaledTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, BASETEXTURETRANSFORM, DETAILSCALE );
				}

				float vParams[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

				if ( bStaticProp && !bDepthOnly )
				{
					ITexture* pGradTex = params[GRADIENTTEXTURE]->GetTextureValue();
					float32 flGradTexHeight =  pGradTex ? pGradTex->GetActualHeight() : 1.0f;

					// UV transform
					int32 nSheetIdx = params[SHEETINDEX]->GetIntValue();

					// assume 2x2 tiled texture sheet
					vParams[0] = 0.5f * float( nSheetIdx / 2 );
					vParams[1] = 0.5f * float( nSheetIdx % 2 );
					vParams[2] = ( params[SKINTINTGRADIENT]->GetFloatValue() + 0.5f ) / flGradTexHeight;
					vParams[3] = ( params[COLORTINTGRADIENT]->GetFloatValue() + 0.5f ) / flGradTexHeight;

					pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( PSREG_SHADER_CONTROLS_2, vParams );

					// Burn strength
					vParams[0] = 2.0f * params[BURNSTRENGTH]->GetFloatValue();
					vParams[1] = 0.0f;
					vParams[2] = 0.0f;
					vParams[3] = 0.0f;
					pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( 5, vParams );

					vParams[0] = 0.0f;
				}

				if ( bWounded && bDebugEllipsoids )
				{
					// Ellipsoid 1
					params[ELLIPSOIDCENTER]->GetVecValue( vParams, 3 );
					pContextData->m_SemiStaticCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_4, vParams );

					Vector vLookAt;
					params[ELLIPSOIDLOOKAT]->GetVecValue( vLookAt.Base(), 3 );
					Vector vUp;
					params[ELLIPSOIDUP]->GetVecValue( vUp.Base(), 3 );
					Vector vScale;
					params[ELLIPSOIDSCALE]->GetVecValue( vScale.Base(), 3 );
					vLookAt.NormalizeInPlace();
					vUp.NormalizeInPlace();
					Vector vSide;
					// Orthogonalize basis
					CrossProduct( vLookAt, vUp, vSide );
					CrossProduct( vSide, vLookAt, vUp );
					vSide /= vScale.x;
					vUp /= vScale.y;
					vLookAt /= vScale.z;

					vParams[0] = vLookAt.x;	vParams[1] = vLookAt.y;	vParams[2] = vLookAt.z; vParams[3] = params[CUTOUTDECALMAPPINGSCALE]->GetFloatValue();
					pContextData->m_SemiStaticCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_5, vParams );
					pContextData->m_SemiStaticCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_6, vUp.Base() );
					pContextData->m_SemiStaticCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_7, vSide.Base() );

					// Ellipsoid 2
					params[ELLIPSOIDCENTER2]->GetVecValue( vParams, 3 );
					pContextData->m_SemiStaticCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_8, vParams );

					params[ELLIPSOIDLOOKAT2]->GetVecValue( vLookAt.Base(), 3 );
					params[ELLIPSOIDUP2]->GetVecValue( vUp.Base(), 3 );
					params[ELLIPSOIDSCALE2]->GetVecValue( vScale.Base(), 3 );
					vLookAt.NormalizeInPlace();
					vUp.NormalizeInPlace();
					// Orthogonalize basis
					CrossProduct( vLookAt, vUp, vSide );
					CrossProduct( vSide, vLookAt, vUp );
					vSide /= vScale.x;
					vUp /= vScale.y;
					vLookAt /= vScale.z;

					vParams[0] = vSide.x;
					vParams[1] = vSide.y;
					vParams[2] = vSide.z;
					vParams[3] = params[ELLIPSOID2CULLTYPE]->GetIntValue() ? 1.0f : 0.0f;
					pContextData->m_SemiStaticCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_9, vLookAt.Base() );
					pContextData->m_SemiStaticCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_10, vUp.Base() );
					pContextData->m_SemiStaticCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_11, vParams );

					float32 flWoundScaleBias[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
					pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( 7, flWoundScaleBias );
					pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( 8, flWoundScaleBias );
				}

				params[EYEGLOWCOLOR]->GetVecValue( vParams, 3 );
				vParams[3] = params[BLOODSPECBOOST]->GetFloatValue();
				pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( PSREG_SELFILLUMTINT, vParams );

				if ( bEyeGlow )
				{
					vParams[0] = params[EYEGLOWFLASHLIGHTBOOST]->GetFloatValue();
					vParams[1] = 0.0f;
					vParams[2] = 0.0f;
					vParams[3] = 0.0f;
					pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( 6, vParams );
				}

				vParams[0] = params[DETAILPHONGEXPONENT]->GetFloatValue();
				vParams[1] = params[SKINPHONGEXPONENT]->GetFloatValue();
				vParams[2] = params[DEFAULTPHONGEXPONENT]->GetFloatValue();
				vParams[3] = params[BLOODPHONGEXPONENT]->GetFloatValue();
				pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( PSREG_SHADER_CONTROLS, vParams );

				float vFresnelRanges_SpecBoost[4] = {0, 0.5, 1, 1};
				float vSpecularTint[4] = {1, 1, 1, 4};
				float vRimBoost[4] = {1, 1, 1, 1};

				// Get the tint parameter
				params[PHONGTINT]->GetVecValue( vSpecularTint, 3 );
				params[PHONGFRESNELRANGES]->GetVecValue( vFresnelRanges_SpecBoost, 3 );	// Grab optional Fresnel range parameters
				vFresnelRanges_SpecBoost[3] = params[PHONGBOOST]->GetFloatValue();

				pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( PSREG_FRESNEL_SPEC_PARAMS, vFresnelRanges_SpecBoost, 1 );

				// FIXME: Any of this rim crap that we can get rid of.
				pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( PSREG_FLASHLIGHT_POSITION_RIM_BOOST, vRimBoost, 1 );	// Rim boost in w on non-flashlight pass

				pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( PSREG_SPEC_RIM_PARAMS, vSpecularTint, 1 );
				pContextData->m_SemiStaticCmdsOut.SetPixelShaderFogParams( PSREG_FOG_PARAMS );

				pContextData->m_SemiStaticCmdsOut.StoreEyePosInPixelShaderConstant( PSREG_EYEPOS_SPEC_EXPONENT );

				if ( bHasFlashlight )
				{
					CBCmdSetPixelShaderFlashlightState_t state;
					state.m_LightSampler = SHADER_SAMPLER3;
					state.m_DepthSampler = SHADER_SAMPLER1;
					state.m_ShadowNoiseSampler = SHADER_SAMPLER2;
					state.m_nColorConstant = PSREG_FLASHLIGHT_COLOR;
					state.m_nAttenConstant = PSREG_FLASHLIGHT_ATTENUATION;
					state.m_nOriginConstant = PSREG_FLASHLIGHT_POSITION_RIM_BOOST;
					state.m_nDepthTweakConstant = PSREG_ENVMAP_TINT__SHADOW_TWEAKS;
					state.m_nScreenScaleConstant = PSREG_FLASHLIGHT_SCREEN_SCALE;
					state.m_nWorldToTextureConstant = PSREG_FLASHLIGHT_TO_WORLD_TEXTURE;
					state.m_bFlashlightNoLambert = false;
					state.m_bSinglePassFlashlight = bHasSinglePassFlashlight;
					pContextData->m_SemiStaticCmdsOut.SetPixelShaderFlashlightState( state );

					if ( !IsX360() && ( g_pHardwareConfig->GetDXSupportLevel() > 92 ) )
					{
						pContextData->m_SemiStaticCmdsOut.SetPixelShaderUberLightState( 
							PSREG_UBERLIGHT_SMOOTH_EDGE_0,		PSREG_UBERLIGHT_SMOOTH_EDGE_1,
							PSREG_UBERLIGHT_SMOOTH_EDGE_OOW,	PSREG_UBERLIGHT_SHEAR_ROUND, 
							PSREG_UBERLIGHT_AABB,				PSREG_UBERLIGHT_WORLD_TO_LIGHT );
					}
				}

				pContextData->m_SemiStaticCmdsOut.End();
			}

			CCommandBufferBuilder< CFixedCommandStorageBuffer< 1000 > > DynamicCmdsOut;
			DynamicCmdsOut.Call( pContextData->m_SemiStaticCmdsOut.Base() );

			LightState_t lightState = {0, false, false};
			if ( bStaticProp || !bHasFlashlightOnly )
			{
				pShaderAPI->GetDX9LightState( &lightState );
			}

			bool bFlashlightShadows = false;
			bool bUberlight = false;
			if ( bHasFlashlight )
			{
				pShaderAPI->GetFlashlightShaderInfo( &bFlashlightShadows, &bUberlight );
				if ( IsX360() || ( g_pHardwareConfig->GetDXSupportLevel() <= 92 ) )
				{
					bUberlight = false;
				}
			}

			int numBones = pShaderAPI->GetCurrentNumBones();

#ifndef _X360
			if ( !g_pHardwareConfig->HasFastVertexTextures() )
#endif
			{
				bool bUseStaticControlFlow = g_pHardwareConfig->SupportsStaticControlFlow();

				DECLARE_DYNAMIC_VERTEX_SHADER( infected_vs20 );
				SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, numBones > 0 );
				SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, IsX360() ? (int)vertexCompression : 0 );
				SET_DYNAMIC_VERTEX_SHADER_COMBO( STATICLIGHT, lightState.m_bStaticLight );
				SET_DYNAMIC_VERTEX_SHADER_COMBO( NUM_LIGHTS, !bUseStaticControlFlow ? lightState.m_nNumLights : 0 );	// This used to be IsOpenGL() ? lightState.m_nNumLights : 0, which doesn't match the shader skip (seems accidental that this actually worked enough to ship?)
				SET_DYNAMIC_VERTEX_SHADER( infected_vs20 );
#ifndef _X360
				if ( g_pHardwareConfig->SupportsPixelShaders_2_b() )
#endif
				{
					DECLARE_DYNAMIC_PIXEL_SHADER( infected_ps20b );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( NUM_LIGHTS, ( bDepthOnly || ( bHasFlashlight && IsPC() ) ) ? 0 : lightState.m_nNumLights );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( FLASHLIGHTSHADOWS, bFlashlightShadows );
					SET_DYNAMIC_PIXEL_SHADER( infected_ps20b );
				}
#ifndef _X360
				else
				{
					DECLARE_DYNAMIC_PIXEL_SHADER( infected_ps20 );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( NUM_LIGHTS, ( bDepthOnly || ( bHasFlashlight && IsPC() ) ) ? 0 : lightState.m_nNumLights );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( FLASHLIGHTSHADOWS, bFlashlightShadows );
					SET_DYNAMIC_PIXEL_SHADER( infected_ps20 );
				}
#endif

			}
#ifndef _X360
			else
			{
				DECLARE_DYNAMIC_VERTEX_SHADER( infected_vs30 );
				SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, numBones > 0 );
				SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, IsX360() ? (int)vertexCompression : 0 );
				SET_DYNAMIC_VERTEX_SHADER_COMBO( STATICLIGHT, lightState.m_bStaticLight );
				SET_DYNAMIC_VERTEX_SHADER( infected_vs30 );

				DECLARE_DYNAMIC_PIXEL_SHADER( infected_ps30 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( NUM_LIGHTS, ( bDepthOnly || ( bHasFlashlight && IsPC() ) ) ? 0 : lightState.m_nNumLights );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( FLASHLIGHTSHADOWS, bFlashlightShadows );
				SET_DYNAMIC_PIXEL_SHADER( infected_ps30 );
			}
#endif

			float vParams[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			float flAmbientOcclusionStrength = 0.0f;

			if ( IsPC() )
			{
				int nLightingPreviewMode = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_ENABLE_FIXED_LIGHTING );
				if ( ( nLightingPreviewMode == ENABLE_FIXED_LIGHTING_OUTPUTNORMAL_AND_DEPTH ) && IsPC() )
				{
					float vEyeDir[4];
					pShaderAPI->GetWorldSpaceCameraDirection( vEyeDir );

					float flFarZ = pShaderAPI->GetFarZ();
					vEyeDir[0] /= flFarZ;	// Divide by farZ for SSAO algorithm
					vEyeDir[1] /= flFarZ;
					vEyeDir[2] /= flFarZ;
					DynamicCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_12, vEyeDir );
				}

				// On PC, we sample from ambient occlusion texture
				if ( g_pHardwareConfig->HasFastVertexTextures() )
				{
					ITexture *pAOTexture = pShaderAPI->GetTextureRenderingParameter( TEXTURE_RENDERPARM_AMBIENT_OCCLUSION );

					if ( pAOTexture )
					{
						DynamicCmdsOut.BindTexture( this, SHADER_SAMPLER7, pAOTexture, 0 );
					}
					else
					{
						DynamicCmdsOut.BindStandardTexture( SHADER_SAMPLER7, TEXTURE_WHITE );
					}

					// Just turn this on all the time for now so that we don't have to run through touching lots of vmts
					flAmbientOcclusionStrength = 1.0f;//clamp( params[AMBIENTOCCLUSION]->GetFloatValue(), 0.0f, 1.0f );
					if ( bHasFlashlight )
					{
						flAmbientOcclusionStrength *= pShaderAPI->GetFlashlightAmbientOcclusion();
					}

					pShaderAPI->SetScreenSizeForVPOS();
				}
			}

			params[BLOODMASKRANGE]->GetVecValue( vParams, 2 );
			vParams[2] = params[CUTOUTTEXTUREBIAS]->GetFloatValue();
			vParams[3] = flAmbientOcclusionStrength;
			DynamicCmdsOut.SetPixelShaderConstant( PSREG_SELFILLUM_SCALE_BIAS_EXP, vParams );  // CUTOUTTEXTUREBIAS and Ambient Occlusion strength

			// Set blood color (3D vect) and flWaterFogOORange(float)
			params[BLOODCOLOR]->GetVecValue( vParams, 3 );
			float flWaterFogStart, flWaterFogEnd;
			pShaderAPI->GetWaterFogDistances( &flWaterFogStart, &flWaterFogEnd );
			float flWaterFogOORange = ( 1.0f / ( flWaterFogEnd - flWaterFogStart ) );
			vParams[3] = flWaterFogOORange;
			DynamicCmdsOut.SetPixelShaderConstant( PSREG_AMBIENT_CUBE, vParams );

			DynamicCmdsOut.End();
			pShaderAPI->ExecuteCommandBuffer( DynamicCmdsOut.Base() );
		}
		Draw( );
	}
END_SHADER
