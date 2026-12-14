//====== Copyright © 1996-2008, Valve Corporation, All rights reserved. =======
//
// Purpose: Contains the declaration of the CDmeControlDisplaySet class. The
// CDmeControlDisplaySet class is used to manage a set of CDmElements being used as
// animation set controls, and can be used to modify the state of all of the 
// controls it contains. 
//
//=============================================================================
#ifndef DMECONTROLDISPLAYSET_H
#define DMECONTROLDISPLAYSET_H
#ifdef _WIN32
#pragma once
#endif

#include "datamodel/dmelement.h"
#include "datamodel/dmattributevar.h"


// Forward declarations
class CDmeAnimationSet;

//-------------------------------------------------------------------------------------------------
// CDmeControlDisplaySet -- The control group is a DmElement which stores a list of other 
// DmElements which are being used as controls within an DmeAnimationSet. Controls may be added to
// and removed from the group. Additionally state changes may be made to the group which will be 
// applied to all of the controls in the group. Additionally the current state of the group will be
// applied to controls as they are added to the group.
//
//-------------------------------------------------------------------------------------------------
class CDmeControlDisplaySet : public CDmElement
{
	DEFINE_ELEMENT( CDmeControlDisplaySet, CDmElement );

public:

	// Add a control to the group if it is not already in the group.
	void AddControl( CDmElement *pControl );

	// Remove a control from the group.
	void RemoveControl( CDmElement *pControl );
	
	// Hide or show the group
	void SetHidden( bool hide );

	// Return the hidden state of the group
	bool IsHidden() const;

	// Enable or disable snapping to the controls in the group
	void SetSnap( bool snap );

	// Return the snap state of the group
	bool IsSnapEnabled() const;

	// Get the group to which the specified control belongs
	static CDmeControlDisplaySet *GetControlGroup( const CDmElement *pControl );

	// Determine if the specified control is in a hidden group.
	static bool IsControlHidden( const CDmElement *pControl );

	// Determine if the specified control may be snapped to
	static bool IsControlSnapEnabled( const CDmElement *pControl );

private:
	
	CDmaVar< bool >	m_Hidden;	// "hidden" : Flag indicating if the display set is currently hidden
	CDmaVar< bool > m_Snap;		// "snap" : Flag indicating if the controls in the display set may be snapped to
};


#endif // DMECONTROLDISPLAYSET_H

