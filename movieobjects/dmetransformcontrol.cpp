//====== Copyright © 1996-2008, Valve Corporation, All rights reserved. =======
//
// Purpose: Implementation of CDmeTransformControl class, a helper for 
// modifying a transform. The CDmeTransformControl class implementation
// contains functions for setting and retrieving parameters used in transform
// manipulations, these parameters are allocated when the first value is set.
// If the manipulation parameters have not been allocated a default value will
// be returned. Additionally the CDmeTransformControl provides access to the 
// rotation channel associated with the transform, even if the transform 
// control is not directly attached to the rotation channel.
//
//=============================================================================
#include "movieobjects/dmeanimationset.h"
#include "movieobjects/dmetransformcontrol.h"
#include "movieobjects/dmechannel.h"
#include "movieobjects/dmetransform.h"
#include "movieobjects/dmerigconstraintoperators.h"
#include "datamodel/dmelementfactoryhelper.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


//-----------------------------------------------------------------------------
// Expose this class to the scene database 
//-----------------------------------------------------------------------------
IMPLEMENT_ELEMENT_FACTORY( DmeTransformControl, CDmeTransformControl );


//-----------------------------------------------------------------------------
// Purpose: Provide post construction processing.
//-----------------------------------------------------------------------------
void CDmeTransformControl::OnConstruction()
{
	m_PivotOffset = vec3_origin;
	m_RotationChannelValid = false;
	m_pManipulationParams = NULL;
}


//-----------------------------------------------------------------------------
// Purpose: Provide processing and cleanup before shutdown
//-----------------------------------------------------------------------------
void CDmeTransformControl::OnDestruction()
{
	// Destroy the manipulation parameters if they have been created.
	delete m_pManipulationParams;
	m_pManipulationParams = NULL;
}


//-----------------------------------------------------------------------------
// Purpose: Allocate and initialize the manipulation parameters
//
// Output : Returns true if the manipulation parameters were successfully 
//			initialized, false if the initialization failed.
//-----------------------------------------------------------------------------
bool CDmeTransformControl::InitManipulationParams()
{
	if ( m_pManipulationParams == NULL )
	{
		m_pManipulationParams = new ManipulationParams_t;

		if ( m_pManipulationParams )
		{
			m_pManipulationParams->Pivot = vec3_origin;
			m_pManipulationParams->RotationLocal = quat_identity;
			m_pManipulationParams->RotationParent = quat_identity;
			SetIdentityMatrix( m_pManipulationParams->Transform );
		}
	}

	return ( m_pManipulationParams != NULL );
}


//-----------------------------------------------------------------------------
// Purpose: Get the manipulation transform matrix
//
// Output : transform - The transform that will be applied by the current 
//			manipulation.
//-----------------------------------------------------------------------------
void CDmeTransformControl::GetManipulationTransform( matrix3x4_t &transform ) const
{
	if ( m_pManipulationParams )
	{
		transform = m_pManipulationParams->Transform;
	}
	else
	{
		SetIdentityMatrix( transform );
	}
}


//-----------------------------------------------------------------------------
// Purpose: Set the manipulation transform matrix
//
// Input  : transform - Matrix specifying the transform to be performed by the
//			manipulation.
//-----------------------------------------------------------------------------
void CDmeTransformControl::SetManipulationTransform( const matrix3x4_t &transform )
{
	if ( InitManipulationParams() )
	{
		m_pManipulationParams->Transform = transform;
	}
}


//-----------------------------------------------------------------------------
// Purpose: Get the manipulation rotation amount in the transform local space 
//
// Output : deltaRotation - Current rotation that will be applied in the 
//			transform manipulation
//-----------------------------------------------------------------------------
void CDmeTransformControl::GetManipulationRotationLocal( Quaternion &rotation ) const
{
	if ( m_pManipulationParams )
	{
		rotation = m_pManipulationParams->RotationLocal;
	}
	else
	{
		rotation = quat_identity;
	}
}


//-----------------------------------------------------------------------------
// Purpose: Set the manipulation rotation amount in the transform local space
//
// Input  : deltaRotation - Rotation to be applied in the transform manipulation
//-----------------------------------------------------------------------------
void CDmeTransformControl::SetManipulationRotationLocal( const Quaternion &rotation )
{
	if ( InitManipulationParams() )
	{
		m_pManipulationParams->RotationLocal = rotation;
	}
}


//-----------------------------------------------------------------------------
// Get the manipulation rotation amount in the parent space of the transform
//
// Output : localRotation - Current local rotation that will be applied in the 
//			transform manipulation 
//-----------------------------------------------------------------------------
void CDmeTransformControl::GetManipulationRotationParent( Quaternion &rotation ) const
{
	if ( m_pManipulationParams )
	{
		rotation = m_pManipulationParams->RotationParent;
	}
	else
	{
		rotation = quat_identity;
	}
}


//-----------------------------------------------------------------------------
// Set the manipulation rotation amount in the parent space of the transform
//
// Input  : localRotation - Local rotation to be applied in the transform
//			manipulation.
//-----------------------------------------------------------------------------
void CDmeTransformControl::SetManipulationRotationParent( const Quaternion &rotation )
{
	if ( InitManipulationParams() )
	{
		m_pManipulationParams->RotationParent = rotation;
	}
}


//-----------------------------------------------------------------------------
// Purpose: Get the manipulation pivot position, this may differ from the pivot 
// offset
//
// Output : pivotPosition - Pivot position being used for the current transform 
//			manipulation
//-----------------------------------------------------------------------------
void CDmeTransformControl::GetManipulationPivot( Vector &pivotPosition ) const
{
	if ( m_pManipulationParams )
	{
		pivotPosition = m_pManipulationParams->Pivot;
	}
	else
	{
		pivotPosition = vec3_origin;
	}

}


//-----------------------------------------------------------------------------
// Purpose: Set the manipulation pivot position
//
// Input  : Position to be used as the pivot location for manipulations
//-----------------------------------------------------------------------------
void CDmeTransformControl::SetManipulationPivot( const Vector &pivotPosition )
{
	if ( InitManipulationParams() )
	{
		m_pManipulationParams->Pivot = pivotPosition;
	}
}


//-----------------------------------------------------------------------------
// Purpose: Get the current local space pivot offset
//
// Output : Return the current local space pivot offset
//-----------------------------------------------------------------------------
const Vector &CDmeTransformControl::GetPivotOffset() const
{
	return m_PivotOffset;
}


//-----------------------------------------------------------------------------
// Purpose: Set the current local space pivot offset
//
// Input  : localOffset - The new local offset that is to be assigned to the 
//			pivot.
//-----------------------------------------------------------------------------
void CDmeTransformControl::SetPivotOffset( const Vector &localOffset )
{
	m_PivotOffset = localOffset;
}


//-----------------------------------------------------------------------------
// Purpose: Get the rotation channel associated with the transform control, if 
// the transform control is not directly targeting a rotation, get the rotation 
// channel targeting the same element as the channel the control is targeting.
//
// Input  : forceUpdate - flag indicating if the rotation channel should be 
//			updated even if it has already been found.
//
// Output : Returns a pointer to the rotation channel associated with the 
//			transform.
//-----------------------------------------------------------------------------
CDmeChannel *CDmeTransformControl::GetRotationChannel( bool forceUpdate /*=false*/ )
{
	// If a rotation channel has already been found and the force update is not 
	// set simply return the rotation channel that was previously found.
	if ( !m_RotationChannelValid || forceUpdate )
	{
		// Get the position and rotation channel attributes, the transform will generally have only one or the other. 
		// If it has the rotation channel, then thats it, simply return it. Otherwise find the element that the 
		// position channel is targeting and search the other channels targeting that element for the rotation channel.
		CDmeChannel *pPosChannel = GetValueElement< CDmeChannel >( TRANSFORM_POSITION );
		CDmeChannel *pRotChannel = GetValueElement< CDmeChannel >( TRANSFORM_ORIENTATION );

		if ( pRotChannel == NULL && pPosChannel != NULL )
		{
			CDmElement* pToElement = pPosChannel->GetToElement();

			CUtlVector< CDmeChannel* > channels;
			FindAncestorsReferencingElement( pToElement, channels );
			
			int nChannels = channels.Count();
			for ( int iChannel = 0; iChannel < nChannels; ++iChannel )
			{
				CDmeChannel* pChannel = channels[ iChannel ];
				CDmeLog *pLog = pChannel->GetLog();

				if ( pLog && pLog->GetDataType() == AT_QUATERNION  )
				{
					pRotChannel = pChannel;
					break;
				}
			}
		}

		m_hRotationChannel = pRotChannel;
		m_RotationChannelValid = true;
	}

	return m_hRotationChannel.Get();
}



//-----------------------------------------------------------------------------
// Purpose: Get the transform associated with the transform control
//
// Output : Returns the pointer to the transform element
//-----------------------------------------------------------------------------
CDmeTransform *CDmeTransformControl::GetTransform() const
{
	CDmeTransform *pTransform = NULL;

	CDmeChannel *pChannel = GetValueElement< CDmeChannel >( TRANSFORM_POSITION );
	if ( pChannel == NULL )
	{
		pChannel = GetValueElement< CDmeChannel >( TRANSFORM_ORIENTATION );
	}
	
	if ( pChannel )
	{
		CDmElement *pToElement = pChannel->GetToElement();
		pTransform = CastElement< CDmeTransform>( pToElement );

		// If the element targeted by the channel is not a transform, 
		// see if it is a constraint slave, and get the transform from that.
		if ( pTransform == NULL )
		{	
			CDmeConstraintSlave *pConstraintSlave = CastElement< CDmeConstraintSlave >( pToElement );
			if ( pConstraintSlave )
			{
				CDmeDag *pDag = pConstraintSlave->GetDag();
				if ( pDag )
				{
					pTransform = pDag->GetTransform();
				}
			}
		}
	} 

	return pTransform;
}


//-----------------------------------------------------------------------------
// Get the dag node associated with the transform control
// 
// Output: Returns the pointer to the dag node targeted by the transform 
// control.
//-----------------------------------------------------------------------------
CDmeDag *CDmeTransformControl::GetDag() const
{
	CDmeDag *pDagNode = NULL;
	CDmeTransform *pTransform = GetTransform();

	if ( pTransform  )
	{
		pDagNode = pTransform->GetDag();
	}

	return pDagNode;
}


//-----------------------------------------------------------------------------
// Purpose: Check to see if the element is a transform control and return the
// transform control pointer if it is.
//
// Input  : pElement - Pointer to the element to be tested to determine if it
//			is actually a transform control.
//
// Output : Returns a pointer to the transform control or NULL if the provided
//			element was not actually a transform control.
//-----------------------------------------------------------------------------
CDmeTransformControl *CDmeTransformControl::GetTransformControl( CDmElement* pElement )
{
	return ( pElement && IsTransformControl( pElement ) ) ? CastElement< CDmeTransformControl >( pElement ) : NULL;
}



//-----------------------------------------------------------------------------
// Purpose: Check to see if the element is a transform control and return the
// transform control pointer if it is.
//
// Input  : pElement - Pointer to the element to be tested to determine if it
//			is actually a transform control.
//
// Output : Returns a pointer to the transform control or NULL if the provided
//			element was not actually a transform control.
//-----------------------------------------------------------------------------
const CDmeTransformControl *CDmeTransformControl::GetTransformControl( const CDmElement* pElement ) 
{	
	return IsTransformControl( pElement ) ? CastElementConst< CDmeTransformControl >( pElement ) : NULL;
}