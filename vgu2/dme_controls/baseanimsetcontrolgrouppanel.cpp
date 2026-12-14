//====== Copyright © 1996-2005, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================
#include "dme_controls/BaseAnimSetControlGroupPanel.h"
#include "vgui_controls/TreeView.h"
#include "vgui_controls/Menu.h"
#include "vgui_controls/Button.h"
#include "vgui_controls/ImageList.h"
#include "tier1/KeyValues.h"
#include "movieobjects/dmeanimationset.h"
#include "movieobjects/dmegamemodel.h"
#include "movieobjects/dmerig.h"
#include "movieobjects/dmetransformcontrol.h"
#include "dme_controls/BaseAnimSetAttributeSliderPanel.h"
#include "dme_controls/BaseAnimationSetEditor.h"
#include "dme_controls/dmecontrols_utils.h"
#include "vgui/ISystem.h"
#include "vgui/ISurface.h"
#include "vgui/IInput.h"
#include "vgui/IVGui.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

//-----------------------------------------------------------------------------
// Shows the tree view of the animation groups
//-----------------------------------------------------------------------------
class CAnimGroupTree : public TreeView
{
	DECLARE_CLASS_SIMPLE( CAnimGroupTree, TreeView );
public:
	CAnimGroupTree( Panel *parent, const char *panelName, CBaseAnimSetControlGroupPanel *groupPanel );
	virtual ~CAnimGroupTree();

	virtual bool IsItemDroppable( int itemIndex, CUtlVector< KeyValues * >& msglist );
	virtual void OnItemDropped( int itemIndex, CUtlVector< KeyValues * >& msglist );
	virtual void GenerateContextMenu( int itemIndex, int x, int y );
	virtual void GenerateChildrenOfNode(int itemIndex);

	virtual void OnTick();

	virtual void OnMousePressed( MouseCode code );

	// Item add helpers
	int AddAnimationSetToTree( CDmeAnimationSet *pAnimSet );
	int AddControlGroupToTree( int parentIndex, CDmeControlGroup *pControlGroup, CDmeControlGroup *pParentGroup, CDmeAnimationSet *pAnimSet );
	int AddControlToTree( int parentIndex, CDmElement *pControl, CDmeControlGroup *pControlGroup, CDmeAnimationSet *pAnimSet );
	void AddControlComponentsToTree( int parentIndex, CDmElement *pControl, CDmeControlGroup *pControlGroup, CDmeAnimationSet *pAnimSet );

	CDmElement *GetTreeItemData( int nTreeIndex, AnimTreeItemType_t &itemType,
								CDmeAnimationSet **ppParentAnimationSet = NULL,
								CDmeControlGroup **ppControlGroup = NULL );

	// Find the child of the specified item which has the specified element as its "handle" value
	int FindChildItemForElement( int nParentIndex, CDmElement *pElement );

	// Find the index of the the tree view item that has the specified element as its "handle" value
	int FindItemForElement( CDmElement *pElement );

	// Build the tree view items from the root down to the specified animation set
	int BuildTreeToAnimationSet( CDmeAnimationSet *pAnimationSet );

	// Build the tree view items from the root down to the specified control group
	int BuildTreeToGroup( CDmeControlGroup *pGroup, CDmeAnimationSet *pAnimationSet );

	// Build the tree view items from the root down to the specified control
	void BuildTreeToControl( CDmElement *pElement );


private:
	MESSAGE_FUNC_INT( OnSetReferenceTransform, "SetReferenceTransform", dag );
	MESSAGE_FUNC( OnClearReferenceTransform, "ClearReferenceTransform" );
	MESSAGE_FUNC( OnReferenceFrame, "OnReferenceFrame" );
	MESSAGE_FUNC_INT( OnResetTransformPivot, "OnResetTransformPivot", viewCenter );

	virtual void ApplySchemeSettings( IScheme *pScheme );

	void CleanupContextMenu();

	virtual void OnContextMenuSelection( int itemIndex );

	int AddItemToTree(
		AnimTreeItemType_t itemType, 
		const char *label, 
		int parentIndex, 
		const Color& fg, 
		DmElementHandle_t handle, 
		DmElementHandle_t hAnimSet, 
		DmElementHandle_t hControlGroup,
		bool bExpandable,
		SelectionState_t selection );

	void AddDmeControlGroup( int nParentItemIndex, CDmeAnimationSet *pAnimationSet, CDmeControlGroup *pGroup );
	bool VisibleControlsBelow_R( CDmeControlGroup *pGroup );

	vgui::DHANDLE< vgui::Menu >		m_hContextMenu;
	CBaseAnimSetControlGroupPanel	*m_pGroupPanel;

	Button							*m_pReferenceFrameButton;
	ImageList						m_Images;

	Color								m_RootColor;
};

CAnimGroupTree::CAnimGroupTree( Panel *parent, const char *panelName, CBaseAnimSetControlGroupPanel *groupPanel ) : 
	BaseClass( parent, panelName ),
	m_pGroupPanel( groupPanel ),
	m_Images( false ),
	m_RootColor( 128, 128, 128, 255 )
{
	SetShowRootNode( false );

	m_pReferenceFrameButton = new Button( this, "referenceframe", "" );
	m_pReferenceFrameButton->SetVisible( false );
	m_pReferenceFrameButton->AddActionSignalTarget( this );
	m_pReferenceFrameButton->SetCommand( new KeyValues( "OnReferenceFrame" ) );
	m_pReferenceFrameButton->SetKeyBoardInputEnabled( false );

	m_Images.AddImage( scheme()->GetImage( "tools/ifm/icon_referenceframe_active", false ) );
	m_Images.AddImage( scheme()->GetImage( "tools/ifm/icon_referenceframe_active_hidden", false ) );

	ivgui()->AddTickSignal( GetVPanel(), 0 );
}

CAnimGroupTree::~CAnimGroupTree()
{
	CleanupContextMenu();
}

void CAnimGroupTree::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	m_RootColor = pScheme->GetColor( "AnimSet.RootColor", Color( 128, 128, 128, 255 ) );
	SetFont( pScheme->GetFont( "DefaultBold", IsProportional() ) );
}

int CAnimGroupTree::AddAnimationSetToTree( CDmeAnimationSet *pAnimSet )
{
	int parentIndex = GetRootItemIndex();
	SelectionState_t selection = m_pGroupPanel->m_pController->GetSelectionState( pAnimSet );
	return AddItemToTree( ANIMTREE_ITEM_ANIMSET, pAnimSet->GetName(), parentIndex, m_RootColor, pAnimSet->GetHandle(), pAnimSet->GetHandle(), DMELEMENT_HANDLE_INVALID, true, selection );
}

int CAnimGroupTree::AddControlGroupToTree( int parentIndex, CDmeControlGroup *pControlGroup, CDmeControlGroup *pParentGroup, CDmeAnimationSet *pAnimSet )
{
	SelectionState_t selection = m_pGroupPanel->m_pController->GetSelectionState( pControlGroup );
	return AddItemToTree( ANIMTREE_ITEM_GROUP, pControlGroup->GetName(), parentIndex, pControlGroup->GroupColor(), pControlGroup->GetHandle(), pAnimSet->GetHandle(), pParentGroup->GetHandle(), true, selection );
}

int CAnimGroupTree::AddControlToTree( int parentIndex, CDmElement *pControl, CDmeControlGroup *pControlGroup, CDmeAnimationSet *pAnimSet )
{
	SelectionState_t selection = m_pGroupPanel->m_pController->GetSelectionState( pControl );
	bool bExpand = IsPositionControl( pControl ) || IsOrientationControl( pControl );
	return AddItemToTree( ANIMTREE_ITEM_CONTROL, pControl->GetName(), parentIndex, pControlGroup->ControlColor(), pControl->GetHandle(), pAnimSet->GetHandle(), pControlGroup->GetHandle(), bExpand, selection );
}

void CAnimGroupTree::AddControlComponentsToTree( int parentIndex, CDmElement *pControl, CDmeControlGroup *pControlGroup, CDmeAnimationSet *pAnimSet )
{
	int nComponentFlags = m_pGroupPanel->m_pController->GetSelectionComponentFlags( pControl );
	const Color &color = pControlGroup->ControlColor();
	AddItemToTree( ANIMTREE_ITEM_COMPONENT_X, CFmtStr( "%s.x", pControl->GetName() ), parentIndex, color, pControl->GetHandle(), pAnimSet->GetHandle(), DMELEMENT_HANDLE_INVALID, false, ( nComponentFlags & LOG_COMPONENTS_POSITION_X ) != 0 ? SEL_ALL : SEL_NONE );
	AddItemToTree( ANIMTREE_ITEM_COMPONENT_Y, CFmtStr( "%s.y", pControl->GetName() ), parentIndex, color, pControl->GetHandle(), pAnimSet->GetHandle(), DMELEMENT_HANDLE_INVALID, false, ( nComponentFlags & LOG_COMPONENTS_POSITION_Y ) != 0 ? SEL_ALL : SEL_NONE );
	AddItemToTree( ANIMTREE_ITEM_COMPONENT_Z, CFmtStr( "%s.z", pControl->GetName() ), parentIndex, color, pControl->GetHandle(), pAnimSet->GetHandle(), DMELEMENT_HANDLE_INVALID, false, ( nComponentFlags & LOG_COMPONENTS_POSITION_Z ) != 0 ? SEL_ALL : SEL_NONE );
}

int CAnimGroupTree::AddItemToTree( AnimTreeItemType_t itemType, const char *label, int parentIndex, const Color& fg, DmElementHandle_t handle, DmElementHandle_t hAnimSet, DmElementHandle_t hControlGroup, bool bExpandable, SelectionState_t selection )
{
	KeyValues *kv = new KeyValues( "item", "text", label );
	kv->SetInt( "droppable", 1 );
	kv->SetInt( "itemType", ( int )itemType );
	kv->SetInt( "handle", ( int )handle );
	kv->SetInt( "animset", ( int )hAnimSet );
	kv->SetInt( "controlgroup", (int)hControlGroup );

	kv->SetInt( "Expand", bExpandable ? 1 : 0 );
	int idx = AddItem( kv, parentIndex );
	SetItemFgColor( idx, fg );
	SetItemSelectionTextColor( idx, fg );

	SetSilentMode( true );

	if ( selection == SEL_ALL || selection == SEL_SOME )
	{
		Color color = ( selection == SEL_ALL ) ? Color( 128, 128, 128, 128 ) : Color( 128, 128, 64, 64 );
		SetItemSelectionBgColor( idx, color );
		SetItemSelectionUnfocusedBgColor( idx, color );
		AddSelectedItem( idx, false, false, true );
	}
	else
	{
		Color color( 0, 0, 0, 128 );
		SetItemSelectionBgColor( idx, color );
		SetItemSelectionUnfocusedBgColor( idx, color );
		RemoveSelectedItem( idx );
	}

	SetSilentMode( false );

	ExpandItem( idx, false );

	kv->deleteThis();

	return idx;
}

CDmElement *CAnimGroupTree::GetTreeItemData( int nTreeIndex, AnimTreeItemType_t &itemType,
											CDmeAnimationSet **ppParentAnimationSet /*= NULL*/,
											CDmeControlGroup **ppControlGroup /*= NULL*/ )
{
	KeyValues *kv = GetItemData( nTreeIndex );
	if ( !kv )
		return NULL;

	itemType = static_cast< AnimTreeItemType_t >( kv->GetInt( "itemType" ) );

	if ( ppParentAnimationSet )
	{
		*ppParentAnimationSet = GetElementKeyValue< CDmeAnimationSet >( kv, "animset" );
	}
	if ( ppControlGroup )
	{
		*ppControlGroup = GetElementKeyValue< CDmeControlGroup >( kv, "controlgroup" );
	}

	return GetElementKeyValue< CDmElement >( kv, "handle" );
}

void CAnimGroupTree::CleanupContextMenu()
{
	if ( m_hContextMenu.Get() )
	{
		delete m_hContextMenu.Get();
		m_hContextMenu = NULL;
	}
}

bool CAnimGroupTree::IsItemDroppable( int itemIndex, CUtlVector< KeyValues * >& msglist )
{
	if ( msglist.Count() != 1 )
		return false;

	KeyValues *data = msglist[ 0 ];
	if ( !data )
		return false;

	if ( !data->FindKey( "color" ) )
		return false;

	KeyValues *itemData = GetItemData( itemIndex );
	CDmElement *pElement = GetElementKeyValue< CDmElement >( itemData, "handle" );
	if ( !pElement || !pElement->GetValue< bool >( "isGroup" ) )
		return false;

	return true;
}

void CAnimGroupTree::OnItemDropped( int itemIndex, CUtlVector< KeyValues * >& msglist )
{
	if ( !IsItemDroppable( itemIndex, msglist ) )
		return;

	KeyValues *data = msglist[ 0 ];
	if ( !data )
		return;

	KeyValues *itemData = GetItemData( itemIndex );

	CDmElement *group = GetElementKeyValue< CDmElement >( itemData, "handle" );
	Assert( m_pGroupPanel );
	Color clr = data->GetColor( "color" );
	SetItemFgColor( itemIndex, clr );
	SetItemSelectionTextColor( itemIndex, clr );

	if ( group )
	{
		CAppUndoScopeGuard guard( NOTIFY_SETDIRTYFLAG, "Change Group Color" );
		group->SetValue< Color >( "treeColor", clr );
	}
}

void CAnimGroupTree::OnSetReferenceTransform( int dag )
{
	PostMessage( GetParent(), new KeyValues( "SetReferenceTransform", "dag", dag ), 0.0f );
}

void CAnimGroupTree::OnClearReferenceTransform()
{
	PostMessage( GetParent(), new KeyValues( "ClearReferenceTransform" ), 0.0f );
}



// override to open a custom context menu on a node being selected and right-clicked
void CAnimGroupTree::GenerateContextMenu( int itemIndex, int x, int y )
{
	PostMessage( GetParent(), new KeyValues( "TreeViewOpenContextMenu", "itemID", itemIndex ), 0.0f );
}

//-----------------------------------------------------------------------------
// Purpose: Override the default right click selection behavior so that the 
// clicked item becomes the first selected item.
//-----------------------------------------------------------------------------
void CAnimGroupTree::OnContextMenuSelection( int itemIndex )
{
	// Select the item, if it was already selected 
	// this should make it the first selected item.
	AddSelectedItem( itemIndex, !IsItemSelected( itemIndex ) );
	Assert( GetFirstSelectedItem() == itemIndex );
}


void CAnimGroupTree::OnReferenceFrame()
{
	OnClearReferenceTransform();
}

void CAnimGroupTree::OnResetTransformPivot( int viewCenter )
{
	PostMessage( m_pGroupPanel->GetEditor(), new KeyValues( "ResetTransformPivot", "viewCenter", viewCenter ), 0.0f );
}


void CAnimGroupTree::OnMousePressed( MouseCode code )
{
	int mx, my;
	input()->GetCursorPos( mx, my );
	ScreenToLocal( mx, my );
	int idx = FindItemUnderMouse( mx, my );

	bool ctrl = (input()->IsKeyDown(KEY_LCONTROL) || input()->IsKeyDown(KEY_RCONTROL));
	if ( !ctrl )
	{
		if ( code == MOUSE_RIGHT )
		{
			PostMessage( GetParent(), new KeyValues( "TreeViewOpenContextMenu", "itemID", idx ), 0.0f );
		}
		else
		{
			BaseClass::OnMousePressed( code );
		}
		return;
	}

	if ( IsItemIDValid( idx ) )
	{
		BaseClass::OnMousePressed( code );
		return;
	}

	if ( mx >= 20 )
	{
		BaseClass::OnMousePressed( code );
		return;
	}

	idx = FindItemUnderMouse( 21, my );
	if ( !IsItemIDValid( idx ) )
	{
		BaseClass::OnMousePressed( code );
		return;
	}

	AnimTreeItemType_t itemType;
	CDmeAnimationSet *pParentAnimSet = NULL;
	CDmeControlGroup *pElement = CastElement< CDmeControlGroup >( GetTreeItemData( idx, itemType, &pParentAnimSet ) );
	if ( pParentAnimSet && pElement && itemType == ANIMTREE_ITEM_GROUP )
	{
		CDmeDag *pDag = pParentAnimSet->FindDagByControlGroup( pElement );
		OnSetReferenceTransform( pDag ? pDag->GetHandle() : DMELEMENT_HANDLE_INVALID );
	}
}

void CAnimGroupTree::OnTick()
{
	BaseClass::OnTick();

	int nReferenceFrameButtonItem = -1;
	bool bUseParentImage = false;

	if ( CDmeDag *pReferenceFrame = m_pGroupPanel->GetReferenceFrameTransform() )
	{
		for ( int itemID = FirstItem(); itemID != InvalidItemID(); itemID = NextItem( itemID ) )
		{
			AnimTreeItemType_t itemType;
			CDmElement *pElement = GetTreeItemData( itemID, itemType );
			if ( !pElement && itemType != ANIMTREE_ITEM_GROUP )
				continue;

			CDmeTransform *pTransform = FindTransformForControlGroup( pElement );
			if ( !pTransform )
				continue;

			CDmeDag *pDag = pTransform->GetDag();
			if ( pDag == pReferenceFrame )
			{
				nReferenceFrameButtonItem = itemID;
				break;
			}
		}
	}

	m_pReferenceFrameButton->SetVisible( nReferenceFrameButtonItem != -1 );
	if ( nReferenceFrameButtonItem != -1 )
	{
		int x = 0, y = 0, w = 0, h = 0;
		GetItemBounds( nReferenceFrameButtonItem, x, y, w, h );
		m_pReferenceFrameButton->SetBounds( 1, y + 1, h - 2, h - 2 );
		m_pReferenceFrameButton->ClearImages();
		m_pReferenceFrameButton->AddImage( m_Images.GetImage( bUseParentImage ? 2 : 1 ), 0 );
	}
}

bool CAnimGroupTree::VisibleControlsBelow_R( CDmeControlGroup *pGroup )
{
	if ( !pGroup->Children().Count() &&
		!pGroup->Controls().Count() )
		return false;

	const CDmaElementArray< CDmElement > &controls = pGroup->Controls();
	int nControls = controls.Count();
	for ( int i = 0; i < nControls; ++i )
	{
		CDmElement *pControl = controls[ i ];
		if ( !m_pGroupPanel->m_pController->IsControlHidden( pControl ) )
			return true;
	}

	const CDmaElementArray< CDmeControlGroup > &subGroups = pGroup->Children();
	int nGroups = subGroups.Count();
	for ( int i = 0; i < nGroups; ++i )
	{
		CDmeControlGroup *sub = subGroups[ i ];
		if ( !sub )
			continue;
		if ( VisibleControlsBelow_R( sub ) )
			return true;
	}

	return false;
}

void CAnimGroupTree::AddDmeControlGroup( int nParentItemIndex, CDmeAnimationSet *pAnimationSet, CDmeControlGroup *pGroup )
{
	Assert( pGroup );
	Assert(pAnimationSet );

	// Add the sub-groups 
	const CDmaElementArray< CDmeControlGroup > &subGroups = pGroup->Children();
	int nGroups = subGroups.Count();
	for ( int iGroup = 0; iGroup < nGroups; ++iGroup )
	{
		CDmeControlGroup *sub = subGroups[ iGroup ];
		if ( !sub )
			continue;
		bool bExpand = VisibleControlsBelow_R( sub );
		if ( !bExpand )
			continue;
		AddControlGroupToTree( nParentItemIndex, sub, pGroup, pAnimationSet );
	}

	// Add the controls
	const CDmaElementArray< CDmElement > &controls = pGroup->Controls();
	int nControls = controls.Count();
	for ( int iControl = 0; iControl < nControls; ++iControl )
	{
		CDmElement *pControl = controls[ iControl ];
		if ( pControl )
		{
			// Skip any controls which are in a display group that is hidden
			if ( m_pGroupPanel->m_pController->IsControlHidden( pControl ) )
				continue;

			AddControlToTree( nParentItemIndex, pControl, pGroup, pAnimationSet );
		}
	}
}

void CAnimGroupTree::GenerateChildrenOfNode(int itemIndex)
{
	BaseClass::GenerateChildrenOfNode( itemIndex );

	// Make sure the children are only generated once.
	if ( GetNumChildren( itemIndex ) > 0 )
		return;

	if ( itemIndex == GetRootItemIndex() )
	{
		CDmeFilmClip *pFilmClip = m_pGroupPanel->m_pController->GetAnimationSetClip();
		CAnimSetGroupAnimSetTraversal traversal( pFilmClip );
		while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
		{
			AddAnimationSetToTree( pAnimSet );
		}
		return;
	}

	// Get type for item
	KeyValues *kv = GetItemData( itemIndex );
	if ( kv )
	{
		AnimTreeItemType_t itemType = static_cast< AnimTreeItemType_t >( kv->GetInt( "itemType" ) );

		CDmElement *pElement = GetElementKeyValue< CDmElement >( kv, "handle" );
		CDmeAnimationSet *pAnimationSet = CastElement< CDmeAnimationSet >( GetElementKeyValue< CDmElement >( kv, "animset" ) );
		CDmeControlGroup *pControlGroup = CastElement< CDmeControlGroup >( GetElementKeyValue< CDmElement >( kv, "controlgroup" ) );

		switch ( itemType )
		{
		default:
			break;
		case ANIMTREE_ITEM_ANIMSET:
			// Under anim set we get 1-N groups, expandable if they have children or controls
			{
				Assert( pAnimationSet );

				CDmeControlGroup *pGroup = pAnimationSet->GetRootControlGroup();
				AddDmeControlGroup( itemIndex, pAnimationSet, pGroup );
			}
			break;
		case ANIMTREE_ITEM_GROUP:
			// Under group we have subgroups and controls
			{
				Assert( pAnimationSet );
				Assert( pElement );
				CDmeControlGroup *pGroup = CastElement< CDmeControlGroup >( pElement );
				Assert( pGroup );
				AddDmeControlGroup( itemIndex, pAnimationSet, pGroup );
			}
			break;
		case ANIMTREE_ITEM_CONTROL:
			// Under control we have positional controls
			{
				Assert( pControlGroup );
				Assert( pAnimationSet );
				Assert( pElement );
				if ( IsPositionControl( pElement ) || IsOrientationControl( pElement) )
				{
					AddControlComponentsToTree( itemIndex, pElement, pControlGroup, pAnimationSet );
				}
			}
			break;
		case ANIMTREE_ITEM_COMPONENT_X:
		case ANIMTREE_ITEM_COMPONENT_Y:
		case ANIMTREE_ITEM_COMPONENT_Z:
			// No further expansion
			break;
		}
	}
}


//-----------------------------------------------------------------------------
// Find the child of the specified item which has the specified element as its
// "handle" value
//-----------------------------------------------------------------------------
int CAnimGroupTree::FindChildItemForElement( int nParentIndex, CDmElement *pElement )
{
	int nChildren = GetNumChildren( nParentIndex );
	for ( int iChild = 0; iChild < nChildren; ++iChild )
	{
		int nChildIndex = GetChild( nParentIndex, iChild );

		KeyValues *pItemData = GetItemData( nChildIndex );
		if ( !pItemData )
			continue;

		CDmElement *pItemElement = GetElementKeyValue< CDmElement >( pItemData, "handle" );
		if ( pItemElement == pElement )
		{
			return nChildIndex;
		}
	}

	return -1;
}


//-----------------------------------------------------------------------------
// Find the index of the the tree view item that has the specified element as
// its "handle" value
//-----------------------------------------------------------------------------
int CAnimGroupTree::FindItemForElement( CDmElement *pElement )
{
	int highest = GetHighestItemID();
	for ( int i = 0; i < highest; ++i )
	{
		if ( !IsItemIDValid( i ) )
			continue;

		KeyValues *pItemData = GetItemData( i );
		if ( !pItemData )
			continue;

		CDmElement *pItemElement = GetElementKeyValue< CDmElement >( pItemData, "handle" );
		if ( pItemElement == pElement )
		{
			return i;
		}
	}

	return -1;
}


//-----------------------------------------------------------------------------
// Build the tree view items from the root down to the specified animation set 
//-----------------------------------------------------------------------------
int CAnimGroupTree::BuildTreeToAnimationSet( CDmeAnimationSet *pAnimationSet )
{
	if ( pAnimationSet == NULL )
		return -1;

	// Check to see if the animation set is already has an item, if so just return that.
	int nItemIndex = FindItemForElement( pAnimationSet );

	// If the item was not found find or create the item for the animation set group containing
	// the animation set and then create all its children, including the animation set being looked for.
	if ( nItemIndex < 0 )
	{	
		int nParentItemIndex = GetRootItemIndex();
		GenerateChildrenOfNode( nParentItemIndex );
		nItemIndex = FindChildItemForElement( nParentItemIndex, pAnimationSet );	
	}
	
	return nItemIndex;
}


//-----------------------------------------------------------------------------
// Build the tree view items from the root down to the specified control group
//-----------------------------------------------------------------------------
int CAnimGroupTree::BuildTreeToGroup( CDmeControlGroup *pGroup, CDmeAnimationSet *pAnimationSet )
{	
	if ( ( pGroup == NULL ) || ( pAnimationSet == NULL ) )
		return -1;

	// Check to see if the group is already has an item, if so just return that.
	int nItemIndex = FindItemForElement( pGroup );

	if ( nItemIndex < 0 )
	{
		int nParentItemIndex = -1;

		if ( pAnimationSet->GetRootControlGroup() == pGroup )
		{
			nParentItemIndex = BuildTreeToAnimationSet( pAnimationSet );
			return nParentItemIndex;
		}
		else
		{
			CDmeControlGroup* pParentGroup = pGroup->FindParent();
			nParentItemIndex = BuildTreeToGroup( pParentGroup, pAnimationSet );
		}
	
		if ( nParentItemIndex >= 0 )
		{	
			GenerateChildrenOfNode( nParentItemIndex );
			nItemIndex = FindChildItemForElement( nParentItemIndex, pGroup );
		}
	}

	return nItemIndex;
}


//-----------------------------------------------------------------------------
// Build the tree view items from the root down to the specified control
//-----------------------------------------------------------------------------
void CAnimGroupTree::BuildTreeToControl( CDmElement *pControl )
{
	if ( pControl == NULL )
		return;

	// Find the animation set to which the control belongs
	CDmeAnimationSet *pAnimationSet = FindAncestorReferencingElement< CDmeAnimationSet >( pControl );
	if ( pAnimationSet == NULL )
		return;

	// Check to see if the control is already has an item, if so just return that.
	int nItemIndex = FindItemForElement( pControl );

	// If the item for the control was not found, find the group containing the control
	// and make sure it has an item in the tree and the generate the children for that
	// item which will include the item for the control being looked for.
	if ( nItemIndex < 0 )
	{
		int nParentItemIndex = -1;
		CDmeControlGroup *pGroup = CDmeControlGroup::FindGroupContainingControl( pControl );
		nParentItemIndex = BuildTreeToGroup( pGroup, pAnimationSet );
		if ( nParentItemIndex >= 0 )
		{
			MakeItemVisible( nParentItemIndex );
		}
	}
	else
	{
		MakeItemVisible( nItemIndex );
	}
}


CBaseAnimSetControlGroupPanel::CBaseAnimSetControlGroupPanel( vgui::Panel *parent, const char *className, CBaseAnimationSetEditor *editor ) :
	BaseClass( parent, className ),
	m_pController( NULL )
{
	m_hEditor = editor;
	m_pController = editor->GetController();
	m_pController->AddControlSelectionChangedListener( this );

	m_hGroups = SETUP_PANEL( new CAnimGroupTree( this, "AnimSetGroups", this ) );
	m_hGroups->SetAutoResize( Panel::PIN_TOPLEFT, Panel::AUTORESIZE_DOWNANDRIGHT, 0, 0, 0, 0 );
	m_hGroups->SetAllowMultipleSelections( true );
	m_hGroups->AddItem( new KeyValues( "root" ), -1 ); // add (invisible) root
}

CBaseAnimSetControlGroupPanel::~CBaseAnimSetControlGroupPanel()
{
}

void CBaseAnimSetControlGroupPanel::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	m_FullSelectionColor		= pScheme->GetColor( "AnimSet.FullSelectionColor"		, Color( 128, 128, 128, 128 ) );
	m_PartialSelectionColor		= pScheme->GetColor( "AnimSet.PartialSelectionColor"	, Color( 128, 128, 64, 64 ) );
	m_ContextMenuHighlightColor = pScheme->GetColor( "AnimSet.ContextMenuSelectionColor", Color( 255, 153, 0, 255 ) );
}

void CBaseAnimSetControlGroupPanel::SelectAnimTreeItem( int itemIndex, ESelectionMode selectionMode )
{
	AnimTreeItemType_t itemType;
	CDmElement *pElement = m_hGroups->GetTreeItemData( itemIndex, itemType );
	if ( !pElement )
		return;

	switch ( itemType )
	{
	case ANIMTREE_ITEM_ANIMSET:
		if ( CDmeAnimationSet *pAnimSet = CastElement< CDmeAnimationSet >( pElement ) )
		{
			m_pController->SelectAnimationSet( pAnimSet, selectionMode );
		}
		break;
	case ANIMTREE_ITEM_GROUP:
		if ( CDmeControlGroup *pGroup = CastElement< CDmeControlGroup >( pElement ) )
		{
			m_pController->SelectControlGroup( pGroup, selectionMode );
		}
		break;
	case ANIMTREE_ITEM_CONTROL:
		m_pController->SelectControl( pElement, selectionMode );
		break;
	case ANIMTREE_ITEM_COMPONENT_X:
		m_pController->SelectControl( pElement, selectionMode, LOG_COMPONENTS_POSITION_X );
		break;
	case ANIMTREE_ITEM_COMPONENT_Y:
		m_pController->SelectControl( pElement, selectionMode, LOG_COMPONENTS_POSITION_Y );
		break;
	case ANIMTREE_ITEM_COMPONENT_Z:
		m_pController->SelectControl( pElement, selectionMode, LOG_COMPONENTS_POSITION_Z );
		break;
	}
}

void CBaseAnimSetControlGroupPanel::OnControlSelectionChanged( CDmElement *pSelection, ESelectionMode selectionMode )
{
	UpdateSelection();
}

void CBaseAnimSetControlGroupPanel::ExpandTreeToControl( CDmElement *pSelection )
{
	m_hGroups->BuildTreeToControl( pSelection );	
}

void CBaseAnimSetControlGroupPanel::OnTreeViewStartRangeSelection()
{
	m_pController->SetRangeSelectionState( true );
}

void CBaseAnimSetControlGroupPanel::OnTreeViewFinishRangeSelection()
{
	m_pController->SetRangeSelectionState( false );
}

void CBaseAnimSetControlGroupPanel::OnTreeViewItemSelected( int itemIndex, int replaceSelection )
{
	SelectAnimTreeItem( itemIndex, replaceSelection ? SELECTION_SET : SELECTION_ADD );
}

void CBaseAnimSetControlGroupPanel::OnTreeViewItemDeselected( int itemIndex )
{
	SelectAnimTreeItem( itemIndex, SELECTION_REMOVE );
}

void CBaseAnimSetControlGroupPanel::OnTreeViewItemSelectionCleared()
{
	m_pController->ClearSelection();
}

void CBaseAnimSetControlGroupPanel::ChangeAnimationSetClip( CDmeFilmClip *pFilmClip )
{
	RebuildTree( false );
}

void CBaseAnimSetControlGroupPanel::OnControlsAddedOrRemoved()
{
	RebuildTree( true );
}

//-----------------------------------------------------------------------------
// Purpose: Rebuild the tree view from the current control selection hierarchy
//-----------------------------------------------------------------------------
void CBaseAnimSetControlGroupPanel::RebuildTree( bool bRestoreExpansion )
{
	if ( bRestoreExpansion )
	{
		CUtlVector< CDmElement* > expandedNodes( 0, m_hGroups->GetItemCount() );
		CollectExpandedItems( expandedNodes, m_hGroups->GetRootItemIndex() );

		m_hGroups->SetSilentMode( true );
		m_hGroups->RemoveAll();
		m_hGroups->SetSilentMode( false );
		m_hGroups->AddItem( new KeyValues( "root" ), -1 ); // add (invisible) root
		m_hGroups->ExpandItem( m_hGroups->GetRootItemIndex(), true );

		ExpandItems( expandedNodes );

		UpdateSelection();
	}
	else
	{
		m_hGroups->SetSilentMode( true );
		m_hGroups->RemoveAll();
		m_hGroups->SetSilentMode( false );
		m_hGroups->AddItem( new KeyValues( "root" ), -1 ); // add (invisible) root

		if ( CDmeFilmClip *pFilmClip = m_pController->GetAnimationSetClip() )
		{
			CAnimSetGroupAnimSetTraversal traversal( pFilmClip );
			while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
			{
				m_hGroups->AddAnimationSetToTree( pAnimSet );
			}
			m_hGroups->ExpandItem( m_hGroups->GetRootItemIndex(), true );
		}
	}
}

// pre-order traversal so that we can ExpandItems linearly
void CBaseAnimSetControlGroupPanel::CollectExpandedItems( CUtlVector< CDmElement* > &expandedNodes, int nParentIndex )
{
	if ( nParentIndex == m_hGroups->InvalidItemID() )
		return;

	if ( !m_hGroups->IsItemExpanded( nParentIndex ) )
		return;

	AnimTreeItemType_t itemType;
	if ( CDmElement *pElement = m_hGroups->GetTreeItemData( nParentIndex, itemType ) )
	{
		expandedNodes.AddToTail( pElement );
	}

	int nChildren = m_hGroups->GetNumChildren( nParentIndex );
	for ( int i = 0; i < nChildren; ++i )
	{
		int nChildIndex = m_hGroups->GetChild( nParentIndex, i );
		CollectExpandedItems( expandedNodes, nChildIndex );
	}
}

// assumes expandedNodes have parents before children (ie expandedNodes is a pre-order traversal)
void CBaseAnimSetControlGroupPanel::ExpandItems( const CUtlVector< CDmElement* > &expandedNodes )
{
	int nExpandedNodes = expandedNodes.Count();
	for ( int i = 0; i < nExpandedNodes; ++i )
	{
		CDmElement *pElement = expandedNodes[ i ];
		int nItemIndex = m_hGroups->FindItemForElement( pElement );
		if ( nItemIndex != m_hGroups->InvalidItemID() )
		{
			m_hGroups->ExpandItem( nItemIndex, true );
		}
	}
}

void CBaseAnimSetControlGroupPanel::UpdateSelection()
{
	if ( !m_hGroups )
		return;

	m_hGroups->SetSilentMode( true );
	m_hGroups->ClearSelection();
	m_hGroups->SetSilentMode( false );
	UpdateSelection_R( m_hGroups->GetRootItemIndex() );
}

SelectionState_t CBaseAnimSetControlGroupPanel::UpdateSelection_R( int nParentIndex )
{
	if ( nParentIndex == m_hGroups->InvalidItemID() )
		return SEL_EMPTY;

	SelectionState_t selection = SEL_EMPTY;

	int nChildren = m_hGroups->GetNumChildren( nParentIndex );
	if ( nChildren > 0 )
	{
		for ( int i = 0; i < nChildren; ++i )
		{
			int nChildIndex = m_hGroups->GetChild( nParentIndex, i );
			selection += UpdateSelection_R( nChildIndex );
		}
	}
	else
	{
		// check actual controls
		AnimTreeItemType_t itemType;
		CDmElement *pElement = m_hGroups->GetTreeItemData( nParentIndex, itemType );
		if ( !pElement )
			return SEL_EMPTY;

		switch ( itemType )
		{
		case ANIMTREE_ITEM_ANIMSET:
			if ( CDmeAnimationSet *pAnimSet = CastElement< CDmeAnimationSet >( pElement ) )
			{
				selection = m_pController->GetSelectionState( pAnimSet );
			}
			break;
		case ANIMTREE_ITEM_GROUP:
			if ( CDmeControlGroup *pGroup = CastElement< CDmeControlGroup >( pElement ) )
			{
				selection = m_pController->GetSelectionState( pGroup );
			}
			break;
		case ANIMTREE_ITEM_CONTROL:
			selection = m_pController->GetSelectionState( pElement );
			break;
		case ANIMTREE_ITEM_COMPONENT_X:
			selection = m_pController->GetSelectionState( pElement, LOG_COMPONENTS_POSITION_X );
			break;
		case ANIMTREE_ITEM_COMPONENT_Y:
			selection = m_pController->GetSelectionState( pElement, LOG_COMPONENTS_POSITION_Y );
			break;
		case ANIMTREE_ITEM_COMPONENT_Z:
			selection = m_pController->GetSelectionState( pElement, LOG_COMPONENTS_POSITION_Z );
			break;
		}
	}

	if ( selection == SEL_SOME || selection == SEL_ALL )
	{
		Color color = ( selection == SEL_ALL ) ? m_FullSelectionColor : m_PartialSelectionColor;
		m_hGroups->SetItemSelectionBgColor( nParentIndex, color );
		m_hGroups->SetItemSelectionUnfocusedBgColor( nParentIndex, color );

		m_hGroups->SetSilentMode( true );
		m_hGroups->AddSelectedItem( nParentIndex, false, false, false );
		m_hGroups->SetSilentMode( false );
	}

	return selection;
}

void CBaseAnimSetControlGroupPanel::OnClearReferenceTransform()
{
	m_pController->SetReferenceFrameTransform( NULL );
}

void CBaseAnimSetControlGroupPanel::OnSetReferenceTransform( int dag )
{
	CDmeDag *pReferenceFrame = GetElement< CDmeDag >( ( DmElementHandle_t )dag );
	m_pController->SetReferenceFrameTransform( pReferenceFrame );
}

CDmeDag *CBaseAnimSetControlGroupPanel::GetReferenceFrameTransform()
{
	return m_pController->GetReferenceFrameTransform();
}


//-----------------------------------------------------------------------------
// Purpose: Handle the request of the tree view to create a context menu
//-----------------------------------------------------------------------------
void CBaseAnimSetControlGroupPanel::OnTreeViewOpenContextMenu( int itemID )
{
	if ( itemID >= 0 )
	{
		m_hGroups->SetItemSelectionUnfocusedBgColor( itemID, m_ContextMenuHighlightColor );
	}

	KeyValues *pItemData = m_hGroups->GetItemData( itemID );
	m_hEditor->OpenTreeViewContextMenu( pItemData );
}
