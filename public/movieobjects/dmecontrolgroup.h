//====== Copyright © 1996-2008, Valve Corporation, All rights reserved. =======
//
// Purpose: Contains the declaration of the CDmeControlGroup class. The
// CDmeControlGroup class is a grouping of animation controls that is used for
// selection.
//
//=============================================================================

#ifndef DMECONTROLGROUP_H
#define DMECONTROLGROUP_H
#ifdef _WIN32
#pragma once
#endif

#include "datamodel/dmattributevar.h"

class CDmeTransform;

//-----------------------------------------------------------------------------
// CDmeControlGroup: A class representing a grouping of controls used for 
// selection. Contains a list of controls as well as a list of child groups
// which are used to for a group hierarchy. 
//-----------------------------------------------------------------------------
class CDmeControlGroup : public CDmElement
{
	DEFINE_ELEMENT( CDmeControlGroup, CDmElement );

public:


	//---------------------------------
	// Control functions 
	//---------------------------------

	// Add a control to the group
	void AddControl( CDmElement *pControl );

	// Remove a control from the group
	bool RemoveControl( const CDmElement *pControl );
	
	// Get a flat list of all of the controls in the group 
	void GetControlsInGroup( CUtlVector< CDmElement* > &controlList, bool recursive ) const;

	// Find a control with the specified name within the group
	CDmElement *FindControlByName( const char *pchName, bool recursive, CDmeControlGroup **pParentGroup = NULL );

	// Find the group to which the specified control belongs, if any.
	static CDmeControlGroup *FindGroupContainingControl( const CDmElement* pControl );


	//---------------------------------
	// Group functions 
	//---------------------------------
	
	// Make the specified group a child of this group 
	void AddChild( CDmeControlGroup *pGroup );

	// Remove the specified child group 
	bool RemoveChild( const CDmeControlGroup *pGroup );

	// Move the specified child group to the top of the list
	void MoveChildToTop( const CDmeControlGroup *pGroup );

	// Move the specified child group to the bottom of the list
	void MoveChildToBottom( const CDmeControlGroup *pGroup );

	// Sore the children by name
	void SortChildrenByName( bool bAscending );

	// Determine if the group has child of the specified name
	bool HasChildGroup( const char *pchName, bool recursive );

	// Find the child group with the specified name
	CDmeControlGroup *FindChildByName( const char *pchName, bool recursive, CDmeControlGroup **pParentGroup = NULL );

	// Find the parent of the group
	CDmeControlGroup *FindParent() const;

	// Create a control group with the provided name and make it a child of this group
	CDmeControlGroup *CreateControlGroup( const char *pchName );

	// Get a flat list of all of the groups in sub-tree of the group
	void GetAllChildren( CUtlVector< CDmeControlGroup* > &childGroupList ) const;

	// Destroy all of the empty children of the group, will not destroy this group even it is empty.
	void DestroyEmptyChildren();

	// Destroy the control group, moving all of its children and controls into this node
	static void DestroyGroup( CDmeControlGroup *pGroup, CDmeControlGroup *pRecipient, bool recursive );

	// Set the color of the group
	void SetGroupColor( const Color &groupColor, bool recursive );

	// Set the color to be used on the controls of the group
	void SetControlColor( const Color &controlColor, bool recursive );
		
	// Determine if there are any controls or children in the group
	bool IsEmpty() const;

	// Compare the two groups by name for an ascending sort
	static int CompareByNameAscending( CDmeControlGroup * const *pGroupA, CDmeControlGroup * const *pGroupB );

	// Compare the two groups by name for a descending sort
	static int CompareByNameDecending( CDmeControlGroup * const *pGroupA, CDmeControlGroup * const *pGroupB );

	// Accessors
	const CDmaElementArray< CDmeControlGroup > &Children() const	{ return m_Children;		}
	const CDmaElementArray< CDmElement > &Controls() const			{ return m_Controls;		}
	const Color &GroupColor() const									{ return m_GroupColor;		}
	const Color &ControlColor() const								{ return m_ControlColor;	}

private:
	
	// Recursively destroy the children of the specified group which have no controls or sub groups
	static bool DestroyEmptyChildren_R( CDmeControlGroup *pGroup );

	// Recursively destroy the child groups of the specified group and and the controls to the specified recipient group
	static void DestroyGroup_R( CDmeControlGroup *pGroup, CDmeControlGroup *pRecipient, bool recursive );

	CDmaElementArray< CDmeControlGroup > m_Children;	// "children"		: Child groups of this control group
	CDmaElementArray< CDmElement >		 m_Controls;	// "controls"		: Controls within the group
	CDmaVar< Color >					 m_GroupColor;	// "groupColor"		: Color which the group is to be displayed with
	CDmaVar< Color >					 m_ControlColor;// "controlColor"	: Color in which the controls of the group are to be displayed 
};


//-----------------------------------------------------------------------------
// Purpose: Find the transform associated with the control group. A control 
// group is considered to be associated with a transform if all of the controls
// within the group are transform controls which refer to the same transform.
//-----------------------------------------------------------------------------
CDmeTransform *FindTransformForControlGroup( CDmElement *pElement );


#endif // DMECONTROLGROUP_H

