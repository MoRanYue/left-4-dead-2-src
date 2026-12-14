//====== Copyright © 1996-2008, Valve Corporation, All rights reserved. =======
//
// Purpose: Implementation of the CDmeControlDisplaySet class, used to manage a set 
// of CDmElements being used as animation set controls, and can be used to 
// modify the state of all of the controls it contains. 
//
//=============================================================================
#include "movieobjects/dmecontroldisplayset.h"
#include "movieobjects/dmeanimationset.h"
#include "datamodel/dmelementfactoryhelper.h"


// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

const char CONTROL_DISPLAY_SET_ATTR[] = "displaySet";

//-------------------------------------------------------------------------------------------------
// Expose this class to the scene database 
//-------------------------------------------------------------------------------------------------
IMPLEMENT_ELEMENT_FACTORY( DmeControlDisplaySet, CDmeControlDisplaySet );


//-------------------------------------------------------------------------------------------------
// Purpose: Provide post construction processing.
//-------------------------------------------------------------------------------------------------
void CDmeControlDisplaySet::OnConstruction()
{
	m_Hidden.InitAndSet( this, "hidden", false );
	m_Snap.InitAndSet( this, "snap", true );
}


//-------------------------------------------------------------------------------------------------
// Purpose: Provide processing and cleanup before shutdown
//-------------------------------------------------------------------------------------------------
void CDmeControlDisplaySet::OnDestruction()
{

}


//-------------------------------------------------------------------------------------------------
// Purpose: Add a control to the group if it is not already in the group.
//-------------------------------------------------------------------------------------------------
void CDmeControlDisplaySet::AddControl( CDmElement* pControl )
{
	if ( pControl == NULL )
		return;

	// Add the control to this group by setting the group attribute
	pControl->SetValue< CDmElement >( CONTROL_DISPLAY_SET_ATTR, this );
}


//-------------------------------------------------------------------------------------------------
// Purpose: Remove a control from the group.
//-------------------------------------------------------------------------------------------------
void CDmeControlDisplaySet::RemoveControl( CDmElement* pControl )
{
	// Only remove controls that belong to this group, do not remove controls from other groups.
	if ( GetControlGroup( pControl ) != this )
		return;

	// Remove the display group attribute from the control. The display group attribute is first
	// set to null so that the reference to the display group will be removed immediately, as 
	// removing the attribute will not immediately remove the reference if undo is enabled.
	pControl->SetValue< CDmElement >( CONTROL_DISPLAY_SET_ATTR, NULL );
	pControl->RemoveAttribute( CONTROL_DISPLAY_SET_ATTR );
}


//-------------------------------------------------------------------------------------------------
// Purpose: Hide or show the group
//-------------------------------------------------------------------------------------------------
void CDmeControlDisplaySet::SetHidden( bool hide )
{
	m_Hidden = hide;
}


//-------------------------------------------------------------------------------------------------
// Purpose: Return the hidden state of the group ( true == hidden, false == visible )
//-------------------------------------------------------------------------------------------------
bool CDmeControlDisplaySet::IsHidden() const
{
	return m_Hidden;
}


//-------------------------------------------------------------------------------------------------
// Purpose: Enable or disable snapping to the controls in the group
//-------------------------------------------------------------------------------------------------
void CDmeControlDisplaySet::SetSnap( bool bSnap )
{
	m_Snap = bSnap;
}


//-------------------------------------------------------------------------------------------------
// Purpose: Return the snap state of the group
//-------------------------------------------------------------------------------------------------
bool CDmeControlDisplaySet::IsSnapEnabled() const
{
	return m_Snap;
}


//-------------------------------------------------------------------------------------------------
// Purpose: Get the group to which the specified control belongs
//-------------------------------------------------------------------------------------------------
CDmeControlDisplaySet *CDmeControlDisplaySet::GetControlGroup( const CDmElement *pControl )
{
	return pControl->GetValueElement< CDmeControlDisplaySet >( CONTROL_DISPLAY_SET_ATTR );
}


//-------------------------------------------------------------------------------------------------
// Purpose: Determine if the specified control or selection group is in a hidden group.
//-------------------------------------------------------------------------------------------------
bool CDmeControlDisplaySet::IsControlHidden( const CDmElement *pControl )
{
	if ( pControl == NULL )
		return false;

	CDmeControlDisplaySet *pGroup = GetControlGroup( pControl );

	if ( pGroup )
	{
		return pGroup->IsHidden();
	}

	return false;
}


//-------------------------------------------------------------------------------------------------
// Purpose: Determine if the specified control may be snapped to
//-------------------------------------------------------------------------------------------------
bool CDmeControlDisplaySet::IsControlSnapEnabled( const CDmElement *pControl )
{
	if ( pControl == NULL )
		return false;

	CDmeControlDisplaySet *pGroup = GetControlGroup( pControl );

	if ( pGroup )
	{
		return pGroup->IsSnapEnabled();
	}

	// Snap is enabled unless explicitly disabled.
	return true;
}

