//====== Copyright © 1996-2008, Valve Corporation, All rights reserved. =======
//
// Declaration of the CDmeTransform control class, a helper for modifying a
// transform.
//
//=============================================================================
#ifndef DMETRANSFORMCONTROL_H
#define DMETRANSFORMCONTROL_H
#ifdef _WIN32
#pragma once
#endif

#include "datamodel/dmehandle.h"


//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------
class CDmeChannel;
class CDmeTransform;
class CDmeDag;


//-----------------------------------------------------------------------------
// The CDmeTransformControl class is a helper for modifying a transform, it is
// attached to a control CDmElement which has the transform bool set to true. 
// It stores information about how the a transform is to be modified, such as
// the relative pivot offset, manipulation transform, and rotation delta 
// information. The CDmeTransformControl class may be 
//-----------------------------------------------------------------------------
class CDmeTransformControl : public CDmElement
{
	DEFINE_ELEMENT( CDmeTransformControl, CDmElement );


public:

	// Get the manipulation transform matrix
	void GetManipulationTransform( matrix3x4_t &transform ) const;

	// Set the manipulation transform matrix
	void SetManipulationTransform( const matrix3x4_t &transform );
	
	// Get the manipulation rotation amount in the local space of the transform
	void GetManipulationRotationLocal( Quaternion &rotation ) const;

	// Set the manipulation rotation amount in the local space of the transform
	void SetManipulationRotationLocal( const Quaternion &rotation );

	// Get the manipulation rotation amount in the parent space of the transform
	void GetManipulationRotationParent( Quaternion &rotation ) const;

	// Set the manipulation rotation amount in the parent space of the transform
	void SetManipulationRotationParent( const Quaternion &rotation );

	// Get the manipulation pivot position, this may differ from the pivot offset
	void GetManipulationPivot( Vector &pivotPosition ) const;

	// Set the manipulation pivot position
	void SetManipulationPivot( const Vector &pivotPosition );
	
	// Get the current local space pivot offset
	const Vector &GetPivotOffset() const;
	
	// Set the current local space pivot offset
	void SetPivotOffset( const Vector &localOffset );

	// Get the rotation channel targeting the transform associated with the control.
	CDmeChannel *GetRotationChannel( bool forceUpdate = false );

	// Get the transform associated with the transform control
	CDmeTransform *GetTransform() const;

	// Get the dag node associated with the transform control
	CDmeDag *GetDag() const;

	// Determine if the control is a position control
	bool IsPositionControl() const;

	// Determine if the control is an orientation control
	bool IsOrientationControl() const;

	// Check to see if the element is a transform control and return the transform control pointer if it is.
	static CDmeTransformControl *GetTransformControl( CDmElement* pElement );

	// Check to see if the element is a transform control and return the transform control pointer if it is.
	static const CDmeTransformControl *GetTransformControl( const CDmElement* pElement );


private:

	// Allocate and initialize the manipulation parameters
	bool InitManipulationParams();


	struct ManipulationParams_t
	{
		matrix3x4_t Transform;		// Transform used to apply the manipulation
		Quaternion	RotationLocal;	// Rotation applied in manipulation ( Local space )
		Quaternion  RotationParent;	// Rotation applied in manipulation ( Parent space )
		Vector		Pivot;			// Pivot used in manipulation
	};

	Vector						m_PivotOffset;			// Current pivot offset to be used when manipulating the transform
	bool						m_RotationChannelValid;	// Flag indicating if the rotation channel is valid and current
	CDmeHandle< CDmeChannel >	m_hRotationChannel;		// Rotation channel associated with the transform
	ManipulationParams_t		*m_pManipulationParams;	// Parameters describing the last manipulation performed on the transform
	
};


inline bool CDmeTransformControl::IsPositionControl() const
{
	return HasAttribute( "valuePosition" );
}

inline bool CDmeTransformControl::IsOrientationControl() const
{
	return HasAttribute( "valueOrientation" );
}

#endif // DMETRANSFORMCONTROL_H