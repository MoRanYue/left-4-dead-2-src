//======= Copyright © 1996-2008, Valve Corporation, All rights reserved. ======
//
// Purpose:
//
//=============================================================================

#include "datamodel/dmelementfactoryhelper.h"
#include "movieobjects/dmemanipulatorsettings.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


//-----------------------------------------------------------------------------
// Wave speed preset values                Low    Med    High 
//-----------------------------------------------------------------------------
static float WAVE_ACCELERATION_TABLE[] = { 0.20f, 0.50f, 1.00f };
static float WAVE_PROPAGATION_TABLE[]  = { 0.60f, 0.65f, 0.70f };
static float WAVE_DAMPING_TABLE[]      = { 0.05f, 0.10f, 0.15f };


//-----------------------------------------------------------------------------
// Expose this class to the scene database 
//-----------------------------------------------------------------------------
IMPLEMENT_ELEMENT_FACTORY( DmeManipulatorSettings, CDmeManipulatorSettings );


//-----------------------------------------------------------------------------
// Purpose: Set the wave acceleration value to the specified preset
//-----------------------------------------------------------------------------
void CDmeManipulatorSettings::SetWaveAcceleration( WaveSpeed_t speed )
{
	Assert( speed < NUM_WAVE_SPEEDS );
	if ( speed >= NUM_WAVE_SPEEDS )
		return;
	
	m_flWaveAcceleration.Set( WAVE_ACCELERATION_TABLE[ speed ] );
}


//-----------------------------------------------------------------------------
// Purpose: Set the wave damping value to the specified preset
//-----------------------------------------------------------------------------
void CDmeManipulatorSettings::SetWaveDamping( WaveSpeed_t speed )
{
	Assert( speed < NUM_WAVE_SPEEDS );
	if ( speed >= NUM_WAVE_SPEEDS )
		return;

	m_flWaveDamping.Set( WAVE_DAMPING_TABLE[ speed ] );
}


//-----------------------------------------------------------------------------
// Purpose: Set the wave propagation value to the specified preset
//-----------------------------------------------------------------------------
void CDmeManipulatorSettings::SetWavePropagation( WaveSpeed_t speed )
{
	Assert( speed < NUM_WAVE_SPEEDS );
	if ( speed >= NUM_WAVE_SPEEDS )
		return;

	m_flWavePropagation.Set( WAVE_PROPAGATION_TABLE[ speed  ] );
}


//-----------------------------------------------------------------------------
// Purpose: Initialize the attributes within the element
//-----------------------------------------------------------------------------
void CDmeManipulatorSettings::OnConstruction()
{
	m_flWaveAcceleration.InitAndSet( this, "waveAcceleration", WAVE_ACCELERATION_TABLE[ WAVE_SPEED_MEDIUM ] );
	m_flWavePropagation.InitAndSet( this, "wavePropagation", WAVE_PROPAGATION_TABLE[ WAVE_SPEED_MEDIUM ] );
	m_flWaveDamping.InitAndSet( this, "waveDamping", WAVE_DAMPING_TABLE[ WAVE_SPEED_MEDIUM ] );
}


//-----------------------------------------------------------------------------
// Purpose: Handle any clean up operations for the manipulator settings
//-----------------------------------------------------------------------------
void CDmeManipulatorSettings::OnDestruction()
{

}