//====== Copyright © 1996-2006, Valve Corporation, All rights reserved. =======
//
// A class representing draw settings for Dme things
//
//=============================================================================

#ifndef DMEMANIPULATORSETTINGS_H
#define DMEMANIPULATORSETTINGS_H

#ifdef _WIN32
#pragma once
#endif

#include "datamodel/dmelement.h"


//-----------------------------------------------------------------------------
// The CDmeManipulatorSettings class provides storage and access of values 
// which control various aspects of manipulator functionality.
//-----------------------------------------------------------------------------
class CDmeManipulatorSettings : public CDmElement
{
	DEFINE_ELEMENT( CDmeManipulatorSettings, CDmElement );

public:

	enum WaveSpeed_t
	{
		WAVE_SPEED_LOW,
		WAVE_SPEED_MEDIUM,
		WAVE_SPEED_HIGH,
		NUM_WAVE_SPEEDS
	};

	float	GetWaveAcceleration() const			{ return m_flWaveAcceleration.Get();	}
	float	GetWaveDamping() const				{ return m_flWaveDamping.Get();			}
	float	GetWavePropagation() const			{ return m_flWavePropagation.Get();		}

	void	SetWaveAcceleration( WaveSpeed_t speed );
	void	SetWaveDamping( WaveSpeed_t speed );
	void	SetWavePropagation( WaveSpeed_t speed );

protected:

	CDmaVar< float > m_flWaveAcceleration;	// Acceleration rate for wave rotation mode
	CDmaVar< float > m_flWaveDamping;		// Velocity damping amount for wave rotation mode
	CDmaVar< float > m_flWavePropagation;	// Parent child rotation propagation factor for wave rotation mode

};

#endif // DMEMANIPULATORSETTINGS_H