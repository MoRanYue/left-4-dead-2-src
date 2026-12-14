//====== Copyright © 1996-2006, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#include "dme_controls/BaseAnimationSetEditorController.h"
#include "tier1/fmtstr.h"
#include "tier1/KeyValues.h"
#include "tier2/fileutils.h"
#include "vgui_controls/FileOpenDialog.h"
#include "vgui_controls/MessageBox.h"
#include "vgui_controls/perforcefilelistframe.h"
#include "dme_controls/BaseAnimationSetEditor.h"
#include "dme_controls/BaseAnimSetAttributeSliderPanel.h"
#include "dme_controls/BaseAnimSetPresetFaderPanel.h"
#include "dme_controls/attributeslider.h"
#include "movieobjects/dmechannel.h"
#include "movieobjects/dmeanimationset.h"
#include "movieobjects/dmeanimationlist.h"
#include "movieobjects/dmeclip.h"
#include "movieobjects/dmegamemodel.h"
#include "movieobjects/dmetransformcontrol.h"
#include "movieobjects/dmecontroldisplayset.h"

#include "vgui/IInput.h"

#include <windows.h>
#undef PostMessage
#undef MessageBox

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

//-----------------------------------------------------------------------------
// Blends flex values in left-right space instead of balance/value space
//-----------------------------------------------------------------------------
void BlendValues( bool bTransform, AttributeValue_t *pResult, const AttributeValue_t &src, const AttributeValue_t &dest, float flBlend, float flBalanceFilter = 0.5f );


DEFINE_FIXEDSIZE_ALLOCATOR( SelectionInfo_t, 256, CUtlMemoryPool::GROW_SLOW );


// TODO - we really need to create a solid way of notifying panels when things they care about changes
// right now, we sometimes send vgui messages, sometimes call methods, sometimes use NotifyDataChanged, OnPreviewChanged, FireXXXChangedListeners, etc.
class CNotifyAnimationSetControlSelectionChangedScopeGuard
{
public:
	CNotifyAnimationSetControlSelectionChangedScopeGuard( CBaseAnimationSetControl *pControl )
		: m_pControl( pControl ), m_pSelection( NULL ), m_selectionMode( SELECTION_REMOVE )
	{
	}
	CNotifyAnimationSetControlSelectionChangedScopeGuard( CBaseAnimationSetControl *pControl, CDmElement *pSelection, ESelectionMode selectionMode )
		: m_pControl( pControl ), m_pSelection( pSelection ), m_selectionMode( selectionMode )
	{
		++m_nDepth;
	}
	~CNotifyAnimationSetControlSelectionChangedScopeGuard()
	{
		Finish();
	}

	void Start( CDmElement *pSelection, ESelectionMode selectionMode )
	{
		m_pSelection = pSelection;
		m_selectionMode = selectionMode;
		++m_nDepth;
	}
	void Finish()
	{
		if ( --m_nDepth == 0 )
		{
			m_pControl->FireControlSelectionChangedListeners( m_pSelection, m_selectionMode );
		}
	}

private:
	CBaseAnimationSetControl *m_pControl;
	CDmElement *m_pSelection;
	ESelectionMode m_selectionMode;
	static int m_nDepth;
};
int CNotifyAnimationSetControlSelectionChangedScopeGuard::m_nDepth = 0;



CBaseAnimationSetControl::CBaseAnimationSetControl() :
	m_pEditor( NULL ),
	m_bShowHiddenControls( false ),
	m_PreviousPresetSlider( "" ),
	m_flPreviousPresetAmount( 0.0f ),
	m_bPresetPreviouslyDragged( false ),
	m_bPreviouslyHoldingPresetPreviewKey( false ),
	m_bPresetSliderChanged( false ),
	m_nDominantSlider( -1 )
{
}

CBaseAnimationSetControl::~CBaseAnimationSetControl()
{
	m_ReferenceFrameChangedListeners.RemoveAll();
	m_ControlSelectionChangedListeners.RemoveAll();

	ChangeAnimationSetClip( NULL );
}

void CBaseAnimationSetControl::ChangeAnimationSetClip( CDmeFilmClip *pFilmClip )
{
	m_hFilmClip = pFilmClip;

	// Force recomputation
	m_nDominantSlider = -1;

	if ( pFilmClip )
	{
		CUndoScopeGuard guard( "Auto-create Procedural Presets" );
		CAnimSetGroupAnimSetTraversal ast( pFilmClip );
		while ( CDmeAnimationSet *pAnimSet = ast.Next() )
		{
			pAnimSet->EnsureProceduralPresets();
		}
	}

	SetReferenceFrameTransform( NULL );
	ClearSelection();

	PopulatePresetList( true );
}

void CBaseAnimationSetControl::OnControlsAddedOrRemoved()
{
	// Force recomputation
	m_nDominantSlider = -1;

	if ( m_hFilmClip )
	{
		CUndoScopeGuard guard( "Auto-create Procedural Presets" );
		CAnimSetGroupAnimSetTraversal ast( m_hFilmClip );
		while ( CDmeAnimationSet *pAnimSet = ast.Next() )
		{
			pAnimSet->EnsureProceduralPresets();
		}
	}

	bool bSelectionChanged = false;
	for ( int i = m_SelectionHistory.Head(); i != m_SelectionHistory.InvalidIndex(); )
	{
		SelectionInfo_t *psi = m_SelectionHistory[ i ];
		int iCurr = i;
		i = m_SelectionHistory.Next( i );

		CDmElement *pControl = psi->m_hControl.Get();
		if ( pControl && !IsControlHidden( pControl ) )
			continue;

		psi->m_nComponentFlags = 0;
		m_SelectionHistory.Remove( iCurr );
		bSelectionChanged = true;
	}

	if ( bSelectionChanged )
	{
		CNotifyAnimationSetControlSelectionChangedScopeGuard sg( this, NULL, SELECTION_REMOVE );
	}

	PopulatePresetList( false );
}

class CUndoSetReferenceFrame : public CUndoElement
{
	typedef CUndoElement BaseClass;

public:
	CUndoSetReferenceFrame( CBaseAnimationSetControl *controller, CDmeDag *pOld, CDmeDag *pNew ) : 
	  BaseClass( "Set reference frame" ),
		  m_pController( controller ), m_hOldReferenceFrameTransform( pOld ), m_hNewReferenceFrameTransform( pNew )
	  {
	  }

	  virtual void Undo()
	  {
		  m_pController->SetReferenceFrameTransform( m_hOldReferenceFrameTransform );
	  }

	  virtual void Redo()
	  {
		  m_pController->SetReferenceFrameTransform( m_hNewReferenceFrameTransform );
	  }

private:
	CDmeHandle< CDmeDag > m_hOldReferenceFrameTransform;
	CDmeHandle< CDmeDag > m_hNewReferenceFrameTransform;
	CBaseAnimationSetControl *m_pController;
};

void CBaseAnimationSetControl::SetReferenceFrameTransform( CDmeDag *pReferenceFrame )
{
	if ( pReferenceFrame == m_hReferenceFrameTransform.Get() )
		return;

	CAppUndoScopeGuard guard( 0, "Set reference frame" );

	if ( g_pDataModel->IsUndoEnabled() )
	{
		CUndoSetReferenceFrame *pUndo = new CUndoSetReferenceFrame( this, m_hReferenceFrameTransform, pReferenceFrame );
		g_pDataModel->AddUndoElement( pUndo );
	}

	m_hReferenceFrameTransform = pReferenceFrame;
	g_pChannelRecordingMgr->SetReferenceFrame( pReferenceFrame );
	FireReferenceFrameChangedListeners( pReferenceFrame );
}

CDmeDag *CBaseAnimationSetControl::GetReferenceFrameTransform()
{
	return m_hReferenceFrameTransform;
}

void CBaseAnimationSetControl::AddReferenceFrameChangedListener( IReferenceFrameChangedListener *listener )
{
	if ( m_ReferenceFrameChangedListeners.Find( listener ) == m_ReferenceFrameChangedListeners.InvalidIndex() )
	{
		m_ReferenceFrameChangedListeners.AddToTail( listener );
	}
}

void CBaseAnimationSetControl::RemoveReferenceFrameChangedListener( IReferenceFrameChangedListener *listener )
{
	m_ReferenceFrameChangedListeners.FindAndRemove( listener );
}

void CBaseAnimationSetControl::FireReferenceFrameChangedListeners( CDmeDag *pReferenceFrame )
{
	for ( int i = 0; i < m_ReferenceFrameChangedListeners.Count(); ++i )
	{
		m_ReferenceFrameChangedListeners[ i ]->OnReferenceFrameChanged( pReferenceFrame );
	}
}

void CBaseAnimationSetControl::AddControlSelectionChangedListener( IAnimationSetControlSelectionChangedListener *listener )
{
	if ( m_ControlSelectionChangedListeners.Find( listener ) == m_ControlSelectionChangedListeners.InvalidIndex() )
	{
		m_ControlSelectionChangedListeners.AddToTail( listener );
	}
}

void CBaseAnimationSetControl::RemoveControlSelectionChangedListener( IAnimationSetControlSelectionChangedListener *listener )
{
	m_ControlSelectionChangedListeners.FindAndRemove( listener );
}

void CBaseAnimationSetControl::FireControlSelectionChangedListeners( CDmElement *pSelection, ESelectionMode selectionMode )
{
	for ( int i = 0; i < m_ControlSelectionChangedListeners.Count(); ++i )
	{
		m_ControlSelectionChangedListeners[ i ]->OnControlSelectionChanged( pSelection, selectionMode );
	}
}


CDmeFilmClip *CBaseAnimationSetControl::GetAnimationSetClip()
{
	return m_hFilmClip;
}

bool CBaseAnimationSetControl::IsControlSelected( CDmElement *pControl ) const
{
	return GetSelectionComponentFlags( pControl ) != 0;
}

void CBaseAnimationSetControl::ClearSelection()
{
	CNotifyAnimationSetControlSelectionChangedScopeGuard sg( this, NULL, SELECTION_REMOVE );

	for ( int i = m_SelectionHistory.Tail(); i != m_SelectionHistory.InvalidIndex(); i = m_SelectionHistory.Previous( i ) )
	{
		m_SelectionHistory[ i ]->m_nComponentFlags = 0;
	}

	m_SelectionHistory.RemoveAll();
}

bool CBaseAnimationSetControl::SelectControl( CDmElement *pControl, ESelectionMode selectionMode /*= SELECTION_ADD*/, uint componentFlags /*= LOG_COMPONENTS_ALL*/, bool bExpandTree /*= false*/ )
{
	CNotifyAnimationSetControlSelectionChangedScopeGuard sg( this, pControl, selectionMode );

	if ( !pControl )
		return false;

	// Check to see if the control is hidden, if it is hidden it may not be selected.
	if ( IsControlHidden( pControl ) )
		return false;

	SelectionInfo_t *psi = FindSelectionInfoForControl( pControl );
	Assert( psi );
	if ( !psi )
		return false;

	if ( selectionMode == SELECTION_SET )
	{
		ClearSelection();
		psi->m_nComponentFlags = componentFlags;
	}
	else
	{
		if ( psi->m_nComponentFlags != 0 )
		{
			m_SelectionHistory.FindAndRemove( psi );
		}

		switch ( selectionMode )
		{
		case SELECTION_ADD:    psi->m_nComponentFlags |=  componentFlags; break;
		case SELECTION_REMOVE: psi->m_nComponentFlags &= ~componentFlags; break;
		case SELECTION_TOGGLE: psi->m_nComponentFlags ^=  componentFlags; break;
		}
	}

	if ( psi->m_nComponentFlags != 0 )
	{
		m_SelectionHistory.AddToTail( psi );

		if ( bExpandTree )
		{
			for ( int i = 0; i < m_ControlSelectionChangedListeners.Count(); ++i )
			{
				m_ControlSelectionChangedListeners[ i ]->ExpandTreeToControl( pControl );
			}
		}
	}
	
	return true;
}

void CBaseAnimationSetControl::SelectControlGroup( CDmeControlGroup *pGroup, ESelectionMode selectionMode /*= SELECTION_ADD*/ )
{
	CNotifyAnimationSetControlSelectionChangedScopeGuard sg( this, pGroup, selectionMode );

	if ( !pGroup )
		return;

	CUtlVector< CDmElement * > list( 0, 32 );
	pGroup->GetControlsInGroup( list, true );

	for ( int j = list.Count() - 1; j >= 0 ; --j )
	{
		// Only set selection on the first control which was actually selected,
		// otherwise we'll de-select everything but the last control
		if ( SelectControl( list[ j ], selectionMode ) && ( selectionMode == SELECTION_SET ) )
		{
			selectionMode = SELECTION_ADD;
		}
	}
}

void CBaseAnimationSetControl::SetRangeSelectionState( bool bInRangeSelection )
{
	static CNotifyAnimationSetControlSelectionChangedScopeGuard sg( this );
	if ( bInRangeSelection )
	{
		sg.Start( NULL, SELECTION_SET );
	}
	else
	{
		sg.Finish();
	}
}

void CBaseAnimationSetControl::SelectAnimationSet( CDmeAnimationSet *pAnimSet, ESelectionMode selectionMode /*= SELECTION_ADD*/ )
{
	CNotifyAnimationSetControlSelectionChangedScopeGuard sg( this, pAnimSet, selectionMode );

	SelectControlGroup( pAnimSet->GetRootControlGroup(), selectionMode );
}

SelectionState_t CBaseAnimationSetControl::GetSelectionState( CDmeAnimationSet *pAnimSet )
{
	if ( !pAnimSet )
		return SEL_EMPTY;

	return GetSelectionState( pAnimSet->GetRootControlGroup() );
}

SelectionState_t CBaseAnimationSetControl::GetSelectionState( CDmeControlGroup *pControlGroup )
{
	if ( !pControlGroup )
		return SEL_EMPTY;

	SelectionState_t selection = SEL_EMPTY;

	const CDmaElementArray< CDmeControlGroup > &children = pControlGroup->Children();
	int nChildren = children.Count();
	for ( int i = 0; i < nChildren; ++i )
	{
		selection += GetSelectionState( children[ i ] );
		if ( selection == SEL_SOME )
			return SEL_SOME; // once we get to SEL_SOME, there we stay
	}

	const CDmaElementArray< CDmElement > &controls = pControlGroup->Controls();
	int nControls = controls.Count();
	for ( int i = 0; i < nControls; ++i )
	{
		selection += GetSelectionState( controls[ i ] );
		if ( selection == SEL_SOME )
			return SEL_SOME; // once we get to SEL_SOME, there we stay
	}

	return selection;
}

SelectionState_t CBaseAnimationSetControl::GetSelectionState( CDmElement *pControl, uint componentFlags /*= LOG_COMPONENTS_ALL*/ )
{
	Assert( pControl );
	if ( ( pControl == NULL ) || IsControlHidden( pControl ) )
		return SEL_EMPTY;

	uint nSelectionComponentFlags = GetSelectionComponentFlags( pControl );
	uint nCombinedComponentFlags = nSelectionComponentFlags & componentFlags;
	if ( nCombinedComponentFlags == 0 )
		return SEL_NONE;

	if ( nCombinedComponentFlags == componentFlags )
		return SEL_ALL;

	return SEL_SOME;
}


CDmElement *CBaseAnimationSetControl::GetMostRecentlySelectedControl( bool transformControlOnly )
{
	CDmElement *pMostRecentControl = NULL;

	if ( transformControlOnly )
	{
		// Search the selection history backwards for the last selected control that is a transform control.
		for ( int i = m_SelectionHistory.Tail(); i != m_SelectionHistory.InvalidIndex(); i = m_SelectionHistory.Previous( i ) )
		{
			CDmElement *pControl = m_SelectionHistory[ i ]->m_hControl;
			if ( pControl == NULL )
				continue;

			if ( pControl->IsA( CDmeTransformControl::GetStaticTypeSymbol() ) )
			{
				pMostRecentControl = pControl;
				break;
			}
		}
	}
	else
	{
		int i = m_SelectionHistory.Tail();
		if ( i == m_SelectionHistory.InvalidIndex() )
			return NULL;

		SelectionInfo_t *psi = m_SelectionHistory[ i ];
		pMostRecentControl = psi->m_hControl;
	}

	return pMostRecentControl;
}

int CBaseAnimationSetControl::GetSelectionComponentFlags( CDmElement *pControl ) const
{
	if ( pControl == NULL )
		return 0;

	for ( int i = m_SelectionHistory.Head(); i != m_SelectionHistory.InvalidIndex(); i = m_SelectionHistory.Next( i ) )
	{
		const SelectionInfo_t *psi = m_SelectionHistory[ i ];
		if ( psi->m_hControl.Get() == pControl )
			return psi->m_nComponentFlags;
	}
	return 0;
}

void SetPresetFromControl( CDmePreset *pPreset, CDmElement *pControl )
{
	if ( IsPositionControl( pControl ) )
	{
		// Blow away preset values for controls that contain the default values
		Vector vec = pControl->GetValue< Vector >( "valuePosition" );
		if ( vec == vec3_origin )
		{
			pPreset->RemoveControlValue( pControl->GetName() );
			return;
		}

		CDmeChannel *pPosChannel = pControl->GetValueElement< CDmeChannel >( "position" );
		if ( !pPosChannel )
			return;

		CDmElement *pControlValue = pPreset->FindOrAddControlValue( pControl->GetName() );

		CDmeTransform *position = CastElement< CDmeTransform >( pPosChannel->GetToElement() );
		if ( position )
		{
			pControlValue->SetValue< Vector >( "valuePosition", position->GetPosition() );
		}
	}
	else if ( IsOrientationControl( pControl ) )
	{
		// Blow away preset values for controls that contain the default values
		Quaternion quat = pControl->GetValue< Quaternion >( "valueOrientation" );
		if ( quat == quat_identity )
		{
			pPreset->RemoveControlValue( pControl->GetName() );
			return;
		}

		CDmeChannel *pRotChannel = pControl->GetValueElement< CDmeChannel >( "orientation" );

		if ( !pRotChannel )
			return;

		CDmElement *pControlValue = pPreset->FindOrAddControlValue( pControl->GetName() );

		CDmeTransform *orientation = CastElement< CDmeTransform >( pRotChannel->GetToElement() );
		if ( orientation )
		{
			pControlValue->SetValue< Quaternion >( "valueOrientation", orientation->GetOrientation() );
		}
	}
	else
	{
		float flDefaultValue = GetControlDefaultValue< float >( pControl );

		// Stamp the control value
		CDmElement *pControlValue = pPreset->FindOrAddControlValue( pControl->GetName() );
		if ( IsStereoControl( pControl ) )
		{
			float flLeftValue  = pControl->GetValue< float >( "leftValue" );
			float flRightValue = pControl->GetValue< float >( "rightValue" );
			if ( flLeftValue == flDefaultValue && flRightValue == flDefaultValue )
			{
				pPreset->RemoveControlValue( pControl->GetName() );
				return;
			}

			pControlValue->RemoveAttribute( "value" );
			pControlValue->SetValue< float >( "leftValue",  flLeftValue );
			pControlValue->SetValue< float >( "rightValue", flRightValue );
		}
		else
		{
			float flValue = pControl->GetValue< float >( "value" );
			if ( flValue == flDefaultValue )
			{
				pPreset->RemoveControlValue( pControl->GetName() );
				return;
			}

			pControlValue->SetValue< float >( "value", flValue );
			pControlValue->RemoveAttribute( "leftValue" );
			pControlValue->RemoveAttribute( "rightValue" );
		}
	}
}

//-----------------------------------------------------------------------------
// Reads the current animation set control values, creates presets
//-----------------------------------------------------------------------------
void CBaseAnimationSetControl::SetPresetFromControls( const char *pPresetGroupName, const char *pPresetName )
{
	if ( !m_hFilmClip.Get() )
		return;

	CUndoScopeGuard guard( 0, NOTIFY_SETDIRTYFLAG, "Set Preset" );

	for ( int i = m_SelectionHistory.Head(); i != m_SelectionHistory.InvalidIndex(); i = m_SelectionHistory.Next( i ) )
	{
		SelectionInfo_t *psi = m_SelectionHistory[ i ];
		CDmeAnimationSet *pAnimSet = psi->m_hAnimSet;
		CDmElement *pControl = psi->m_hControl;
		if ( !pControl || !pAnimSet )
			continue;

		CDmePresetGroup *pPresetGroup = pAnimSet->FindPresetGroup( pPresetGroupName );
		if ( !pPresetGroup )
			continue;

		CDmePreset *pPreset = pPresetGroup->FindPreset( pPresetName );
		if ( !pPreset )
			continue;

		SetPresetFromControl( pPreset, pControl );
	}
}

void CBaseAnimationSetControl::AddPreset( const char *pPresetGroupName, const char *pPresetName )
{
	if ( !pPresetName || !*pPresetName )
	{
		vgui::MessageBox *pError = new MessageBox( "Add Preset Error", "Can't add preset with an empty name\n", m_pEditor );
		pError->SetDeleteSelfOnClose( true );
		pError->DoModal();
		return;
	}

	CUndoScopeGuard guard( 0, NOTIFY_SETDIRTYFLAG, "Add Preset" );

	PresetInfo_t presetInfo( g_pDataModel->GetSymbol( pPresetGroupName ), g_pDataModel->GetSymbol( pPresetName ) );
	if ( m_CurrentPresetList.Find( presetInfo ) != m_CurrentPresetList.InvalidIndex() )
	{
		vgui::MessageBox *pError = new MessageBox( "Add Preset Error", "A preset with that name already exists!\n", m_pEditor );
		pError->SetDeleteSelfOnClose( true );
		pError->DoModal();
		return;
	}

	CDmePresetGroup *pPresetGroup = FindAnyPresetGroup( m_hFilmClip, pPresetGroupName );
	if ( pPresetGroup && pPresetGroup->m_bIsReadOnly )
	{
		vgui::MessageBox *pError = new MessageBox( "Add Preset Error", "Can't add preset to a read-only preset group!\n", m_pEditor );
		pError->SetDeleteSelfOnClose( true );
		pError->DoModal();
		return;
	}

	CAnimSetGroupAnimSetTraversal traversal( m_hFilmClip );
	while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
	{
		CDmePresetGroup *pPresetGroup = pAnimSet->FindOrAddPresetGroup( pPresetGroupName );
		pPresetGroup->FindOrAddPreset( pPresetName );
	}

	SetPresetFromControls( pPresetGroupName, pPresetName );
}

void CBaseAnimationSetControl::OnPresetFilterChanged( const char *pFilter )
{
	m_Filter = pFilter;
	PopulatePresetList( true );
}

void CBaseAnimationSetControl::PopulatePresetList( bool bChanged )
{
	CBaseAnimSetPresetFaderPanel *pPresetFaderPanel = m_pEditor->GetPresetFader();
	if ( !pPresetFaderPanel )
		return;

	if ( !m_hFilmClip )
	{
		m_CurrentPresetList.RemoveAll();
		pPresetFaderPanel->RebuildPresetSliders( m_CurrentPresetList );
		return;
	}

	CUtlVector< PresetInfo_t > presetInfo;
	CollectPresetInfo( m_hFilmClip, presetInfo, false, true, m_Filter );

	int nPresets = presetInfo.Count();
	bool bNeedRebuild = bChanged || ( nPresets != m_CurrentPresetList.Count() );
	if ( !bNeedRebuild )
	{
		for ( int i = 0; i < nPresets; ++i )
		{
			if ( m_CurrentPresetList[ i ] != presetInfo[ i ] )
			{
				bNeedRebuild = true;
				break;
			}
		}
	}

	if ( bNeedRebuild )
	{
		m_CurrentPresetList.Swap( presetInfo );
		pPresetFaderPanel->RebuildPresetSliders( m_CurrentPresetList );
	}
	else
	{
		pPresetFaderPanel->UpdateControlValues();
	}
}


AttributeValue_t GetAttributeValue( AttributeDict_t& values, CDmElement *pControl, bool bTransform )
{
	int idx = values.Find( pControl->GetHandle() );
	if ( idx != values.InvalidIndex() )
		return values[ idx ];

	AttributeValue_t value;
	if ( !bTransform )
	{
		float flDefaultValue = GetControlDefaultValue< float >( pControl );
		value.m_pValue[ ANIM_CONTROL_VALUE ]		= flDefaultValue;
		value.m_pValue[ ANIM_CONTROL_VALUE_LEFT ]	= flDefaultValue;
		value.m_pValue[ ANIM_CONTROL_VALUE_RIGHT ]	= flDefaultValue;
	}
	else
	{
		value.m_Vector     = GetControlDefaultValue< Vector >( pControl );
		value.m_Quaternion = GetControlDefaultValue< Quaternion >( pControl );
	}
	return value;
}


//-----------------------------------------------------------------------------
// Purpose: Determine if the specified control is hidden
//-----------------------------------------------------------------------------
bool CBaseAnimationSetControl::IsControlHidden( const CDmElement *pControl ) const
{
	if ( IsShowingHiddenControls() )
		return false;

	return CDmeControlDisplaySet::IsControlHidden( pControl );
}

void CBaseAnimationSetControl::UpdatePreviewSliderValues()
{
	CBaseAnimSetAttributeSliderPanel *pAttributeSlider = m_pEditor->GetAttributeSlider();
	if ( !pAttributeSlider )
		return;

	float flBalanceSliderValue = pAttributeSlider->GetBalanceSliderValue();

	CBaseAnimSetPresetFaderPanel *presets = m_pEditor->GetPresetFader();
	if ( !presets )
		return;

	FaderPreview_t fader;
	presets->GetPreviewFader( fader );

	bool nameChanged = fader.name && ( m_PreviousPresetSlider.IsEmpty() || Q_stricmp( m_PreviousPresetSlider.Get(), fader.name ) );
	bool beingDraggedChanged = fader.isbeingdragged != m_bPresetPreviouslyDragged;
	bool previewKeyChanged = fader.holdingPreviewKey != m_bPreviouslyHoldingPresetPreviewKey;
	bool bFaderChanged = nameChanged || beingDraggedChanged || previewKeyChanged;
	bool faderAmountChanged = fader.amount != m_flPreviousPresetAmount;

	// logic moved from CAnimSetAttributeSliderPanel for simplicity - another pass may remove a fair amount of it entirely
	bool previewKeyPressed = fader.holdingPreviewKey && previewKeyChanged;
	bool startedDrag = fader.isbeingdragged && beingDraggedChanged;
	bool newControl = nameChanged;
	m_bPresetSliderChanged = newControl || previewKeyPressed || startedDrag;

	m_PreviousPresetSlider = fader.name;
	m_flPreviousPresetAmount = fader.amount;
	m_bPresetPreviouslyDragged = fader.isbeingdragged;
	m_bPreviouslyHoldingPresetPreviewKey = fader.holdingPreviewKey;

	bool shiftDown = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );

	int c = pAttributeSlider->GetSliderCount();
	for ( int i = 0; i < c; ++i )
	{
		CAttributeSlider *slider = pAttributeSlider->GetSlider( i );
		if ( !slider->IsVisible() )
			continue;

		CDmElement *pControl = slider->GetControl();
		if ( !pControl )
			continue;

		bool bTransform = slider->IsTransform();

		if ( m_ActiveAttributeSlider.Get() == slider && !slider->IsDragging() && shiftDown )
		{
			// The preset stuff shouldn't be active when we're holding the preview key over the raw attribute sliders!!!
			Assert( !fader.isbeingdragged );

			AttributeValue_t dest;
			if ( !bTransform )
			{
				int x, y;
				input()->GetCursorPos( x, y );
				slider->ScreenToLocal( x, y );
				float flEstimatedValue = slider->EstimateValueAtPos( x, y );

				dest.m_pValue[ ANIM_CONTROL_VALUE ] = flEstimatedValue;
				dest.m_pValue[ ANIM_CONTROL_VALUE_LEFT ] = flEstimatedValue;
				dest.m_pValue[ ANIM_CONTROL_VALUE_RIGHT ] = flEstimatedValue;
			}
			else
			{
				slider->GetValue( ANIM_CONTROL_TXFORM_POSITION, dest.m_Vector );
				slider->GetValue( ANIM_CONTROL_TXFORM_ORIENTATION, dest.m_Quaternion );
			}

			// If we aren't over any of the preset sliders, then we need to be able to ramp down to the current value, too
			slider->SetPreview( dest, dest );
			continue;
		}

		if ( !fader.values )
			continue;

		bool simple = fader.isbeingdragged || !fader.holdingPreviewKey;
		if ( bFaderChanged || fader.isbeingdragged )
		{
			AttributeValue_t previewin = GetAttributeValue( *fader.values, pControl, bTransform );
			AttributeValue_t current = slider->GetValue();
			AttributeValue_t preview;
			BlendValues( bTransform, &preview, current, previewin, 1.0f, flBalanceSliderValue );

			// If being dragged, slam to current value right away
			if ( simple )
			{
				slider->SetPreview( preview, preview );
			}
			else
			{
				// Apply the left-right balance to the target
				AttributeValue_t dest;
				BlendValues( bTransform, &dest, current, preview, fader.amount );
				slider->SetPreview( dest, preview );
			}
		}

		if ( faderAmountChanged || fader.isbeingdragged || fader.holdingPreviewKey )
		{
			slider->UpdateFaderAmount( fader.amount );
		}
	}
}

void CBaseAnimationSetControl::UpdatePreviewSliderTimes()
{
	CBaseAnimSetAttributeSliderPanel *pAttributeSlider = m_pEditor->GetAttributeSlider();
	if ( !pAttributeSlider )
		return;

	bool ctrlDown = input()->IsKeyDown( KEY_LCONTROL ) || input()->IsKeyDown( KEY_RCONTROL );
	bool shiftDown = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );
	if ( ctrlDown )
	{
		int mx, my;
		input()->GetCursorPos( mx, my );
		bool bInside = pAttributeSlider->IsWithin( mx, my );
		if ( !bInside )
		{
			shiftDown = false;
			ctrlDown = false;
		}

		VPANEL topMost = input()->GetMouseOver();
		if ( topMost && !ipanel()->HasParent( topMost, pAttributeSlider->GetVPanel() ) )
		{
			shiftDown = false;
			ctrlDown = false;
		}
	}

	bool previewing = ( m_bPreviouslyHoldingPresetPreviewKey ) || ( m_ActiveAttributeSlider.Get() && shiftDown );
	bool changingvalues = ( m_bPresetPreviouslyDragged ) || ( m_ActiveAttributeSlider.Get() && m_ActiveAttributeSlider->IsDragging() );

	// If control is being pressed or this slider is the currently active dominant slider set
	// this slider to be the new dominant slider. This will cause the dominant slider to be 
	// selected when you press control but not to be lost if the control key is released.
	int newDominantSlider = -1;
	if ( m_ActiveAttributeSlider.Get() && m_ActiveAttributeSlider->IsDragging() )
	{
		if ( ctrlDown || ( m_nDominantSlider >= 0 && pAttributeSlider->GetSlider( m_nDominantSlider ) == m_ActiveAttributeSlider.Get() ) )
		{
			newDominantSlider = pAttributeSlider->FindSliderIndexForControl( m_ActiveAttributeSlider->GetControl() );
		}
	}

	// If the dominant slider has changed update starting values that are used to determine what
	// values the other sliders should fade from as the value of the dominant slider increases.
	if ( newDominantSlider != m_nDominantSlider )
	{
		UpdateDominantSliderStartValues( newDominantSlider < 0 );
		m_nDominantSlider = newDominantSlider;
	}

	CAttributeSlider *dragSlider = m_ActiveAttributeSlider && m_ActiveAttributeSlider->IsDragging() ? m_ActiveAttributeSlider.Get() : NULL;
	pAttributeSlider->UpdateControlSetMode( changingvalues, previewing, dragSlider );
}

CDmElement *CBaseAnimationSetControl::GetLogPreviewControl()
{
	return m_ActiveAttributeSlider.Get() ? m_ActiveAttributeSlider->GetControl() : NULL;
}

bool CBaseAnimationSetControl::IsPresetFaderBeingDragged() const
{
	return m_bPresetPreviouslyDragged;
}

float CBaseAnimationSetControl::GetDominantSliderStartValue( int nSliderIndex, AnimationControlType_t type )
{
	return m_DominantSliderStartValues[ nSliderIndex ].m_pValue[ type ];
}

//-----------------------------------------------------------------------------
// Purpose: Save the current values of the visible sliders to the dominant 
// slider start value or restore slider values to the value saved before if 
// the restoreSliderValues flag is true.
//-----------------------------------------------------------------------------
void CBaseAnimationSetControl::UpdateDominantSliderStartValues( bool restoreSliderValues )
{
	CBaseAnimSetAttributeSliderPanel *pAttributeSlider = m_pEditor->GetAttributeSlider();
	if ( !pAttributeSlider )
		return;

	int nSliders = pAttributeSlider->GetSliderCount();

	// If the start values have not been saved yet the array will need to be allocated.
	if ( m_DominantSliderStartValues.Count() != nSliders )
	{
		Assert( m_DominantSliderStartValues.Count() == 0 );
		m_DominantSliderStartValues.SetCount( nSliders );

		// Can't restore the values of the sliders to the 
		// start values if the start values have not been set.
		if ( restoreSliderValues )
		{
			Assert( restoreSliderValues == false );
			return;
		}
	}

	// Loop through all of the sliders and update the values of the visible sliders.
	for ( int i = 0; i < nSliders; ++i )
	{
		CAttributeSlider *pSlider = pAttributeSlider->GetSlider( i );
		if ( pSlider == NULL )
			continue;

		if ( !pSlider->IsVisible() )
			continue;

		if ( restoreSliderValues )
		{
			if ( pSlider->IsDragging() == false )
			{
				pSlider->SetValue( m_DominantSliderStartValues[ i ] );
			}
		}
		else
		{
			m_DominantSliderStartValues[ i ] = pSlider->GetValue();
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: Get the start and current values for the dominant slider based on
// the first active control.
//-----------------------------------------------------------------------------
void CBaseAnimationSetControl::GetDominantSliderValues( float &flDomStart, float &flDomValue )
{
	flDomStart = 0.0f;
	flDomValue = 0.0f;

	if ( m_nDominantSlider < 0 )
		return;

	CBaseAnimSetAttributeSliderPanel *pAttributeSlider = m_pEditor->GetAttributeSlider();
	if ( !pAttributeSlider )
		return;

	CAttributeSlider *pDominantSlider = pAttributeSlider->GetSlider( m_nDominantSlider );
	if ( pDominantSlider == NULL )
		return;

	if ( pDominantSlider->IsTransform() )
		return;

	AnimationControlType_t type = pDominantSlider->IsStereo() ? ANIM_CONTROL_VALUE_RIGHT : ANIM_CONTROL_VALUE;
	flDomStart = max( 0.0f, min( 1.0f, GetDominantSliderStartValue( m_nDominantSlider, type ) ) );
	flDomValue = max( 0.0f, min( 1.0f, pDominantSlider->GetValue( type ) ) );
}

void CBaseAnimationSetControl::ApplyPreset( float flScale, AttributeDict_t& values )
{
	CBaseAnimSetAttributeSliderPanel *pAttributeSlider = m_pEditor->GetAttributeSlider();
	if ( !pAttributeSlider )
		return;

	bool bChanged = false;
	int c = pAttributeSlider->GetSliderCount();
	for ( int i = 0; i < c; ++i )
	{
		CAttributeSlider *slider = pAttributeSlider->GetSlider( i );
		if ( !slider || !slider->IsVisible() )
			continue;

		bool bTransform = slider->IsTransform();

		AttributeValue_t current = slider->GetValue( );
		AttributeValue_t target = GetAttributeValue( values, slider->GetControl(), bTransform );

		// Apply the left-right balance to the target
		AttributeValue_t blend;
		BlendValues( bTransform, &blend, current, target, flScale, pAttributeSlider->GetBalanceSliderValue() );
		slider->SetValue( blend );
		bChanged = true;
	}

	if ( bChanged )
	{
		pAttributeSlider->UpdatePreview( "ApplyPreset\n" );
	}
}

template< class T >
void CBaseAnimationSetControl::ApplyTransformSliderValue( CAttributeSlider *pSlider, CDmElement *pControl, bool bUsePreviewValue, bool bForce, bool &valuesChanged, AnimationControlType_t type, const char *pChannelAttrName, const char *pValueAttrName )
{
	CDmAttribute *pAttr = pControl->GetAttribute( pValueAttrName, ( DmAttributeType_t )CDmAttributeInfo< T >::ATTRIBUTE_TYPE );
	Assert( pAttr );
	if ( !pAttr )
		return;

	CDmeChannel *pChannel = pControl->GetValueElement< CDmeChannel >( pChannelAttrName );
	Assert( pChannel );

	// Figure out what to do based on the channel's mode
	ChannelMode_t mode = pChannel ? pChannel->GetMode() : CM_PASS;
	bool bPushSlidersIntoScene = ( mode == CM_PASS || mode == CM_RECORD );
	bool bPullSlidersFromScene = ( mode == CM_PLAY );

	if ( bPullSlidersFromScene )
	{
		T value = pControl->GetValue< T >( pValueAttrName );
		pChannel->GetCurrentPlaybackValue< T >( value );
		pSlider->SetValue( type, value );
		pAttr->SetValue( value );
	}
	else if ( bPushSlidersIntoScene )
	{
		T value;
		if ( bUsePreviewValue )
		{
			pSlider->GetPreview( type, value );
		}
		else
		{
			pSlider->GetValue( type, value );
		}
		if ( pAttr->GetValue< T >() != value || bForce )
		{
			// The txform manipulator drives the UpdatePreview call, so don't do it twice unless
			//  we are just dialing in a preset (bForce == true)
			valuesChanged = bForce;

			pAttr->SetValue( value );
		}
	}
}

void CBaseAnimationSetControl::ApplySliderValueWithDominance( CAttributeSlider *pSlider, int si, float flDomStart, float flDomValue, CDmElement *pControl, bool bUsePreviewValue, bool bForce, bool &valuesChanged, AnimationControlType_t type, const char *pChannelAttrName, const char *pValueAttrName )
{
	CDmAttribute *pAttr = pControl->GetAttribute( pValueAttrName, AT_FLOAT );
	Assert( pAttr );
	if ( !pAttr )
		return;

	CDmeChannel *pChannel = pControl->GetValueElement< CDmeChannel >( pChannelAttrName );
	Assert( pChannel );

	// Figure out what to do based on the channel's mode
	ChannelMode_t mode = pChannel ? pChannel->GetMode() : CM_PASS;
	bool bPushSlidersIntoScene = ( mode == CM_PASS || mode == CM_RECORD );
	bool bPullSlidersFromScene = ( mode == CM_PLAY );

	if ( bPullSlidersFromScene )
	{
		// If it's actively being manipulated, the UI will be up to date
		if ( pSlider->IsDragging() )
			return;

		// Drive value setting based on the output data
		float flValue = GetControlDefaultValue< float >( pControl );
		if ( pChannel->GetCurrentPlaybackValue< float >( flValue ) )
		{
			pAttr->SetValue( flValue );
		}
		else
		{
			flValue = pAttr->GetValue< float >();
		}
		pSlider->SetValue( type, flValue );
	}
	else if ( bPushSlidersIntoScene )
	{
		float flValue = bUsePreviewValue ? pSlider->GetPreview( type ) : pSlider->GetValue( type );

		// If there is an active dominant slider then all other visible
		// sliders, should scale down based on the value of the dominant slider.
		if ( ( m_nDominantSlider >= 0 ) && pSlider->IsVisible() && !bUsePreviewValue )
		{
			if ( m_nDominantSlider != si )
			{
				float flSliderStart = GetDominantSliderStartValue( si, type );
				float flRange = 1.0f - flDomStart;
				float flScale = ( flRange > 0 ) ? ( max( 0.0f, flDomValue - flDomStart ) / flRange ) : 0.0f;
				float flTargetValue = GetControlDefaultValue< float >( pControl );
				flValue = flSliderStart * ( 1.0f - flScale ) + flTargetValue * flScale;
				pSlider->SetValue( type, flValue );
			}
		}

		if ( pAttr->GetValue< float >() != flValue || bForce )
		{
			valuesChanged = true;
			pAttr->SetValue( flValue );
		}
	}
}

bool CBaseAnimationSetControl::ApplySliderValues( bool bForce )
{
	CBaseAnimSetAttributeSliderPanel *pAttributeSlider = m_pEditor->GetAttributeSlider();
	if ( !pAttributeSlider )
		return false;

	if ( !bForce )
	{
		bForce = m_bPresetPreviouslyDragged;
	}

	CDisableUndoScopeGuard guard;

	float flDomStart = 0;
	float flDomValue = 0;
	GetDominantSliderValues( flDomStart, flDomValue );

	bool valuesChanged = false;

	int nSliders = pAttributeSlider->GetSliderCount();
	for ( int si = 0; si < nSliders; ++si )
	{
		CAttributeSlider *pSlider = pAttributeSlider->GetSlider( si );
		Assert( pSlider );
		if ( !pSlider || !pSlider->IsVisible() )
			continue;

		CDmElement *pControl = pSlider->GetControl();
		if ( !pControl )
			continue;

		bool shiftDown = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );
		bool bPreviewingAttributeSlider = m_ActiveAttributeSlider.Get() == pSlider && !pSlider->IsDragging() && shiftDown;
		bool bMouseOverPresetSlider = m_pEditor->GetPresetFader()->GetActivePresetSlider() ? true : false;
		bool bUsePreviewValue = m_bPreviouslyHoldingPresetPreviewKey || bPreviewingAttributeSlider || ( bForce && bMouseOverPresetSlider );

		if ( IsPositionControl( pControl ) )
		{
			ApplyTransformSliderValue< Vector >( pSlider, pControl, bUsePreviewValue, bForce, valuesChanged, ANIM_CONTROL_TXFORM_POSITION, "position", "valuePosition" );
		}
		else if ( IsOrientationControl( pControl ) )
		{
			ApplyTransformSliderValue< Quaternion >( pSlider, pControl, bUsePreviewValue, bForce, valuesChanged, ANIM_CONTROL_TXFORM_ORIENTATION, "orientation", "valueOrientation" );
		}
		else if ( IsStereoControl( pControl ) )
		{
			ApplySliderValueWithDominance( pSlider, si, flDomStart, flDomValue, pControl, bUsePreviewValue, bForce, valuesChanged, ANIM_CONTROL_VALUE_LEFT,  "leftvaluechannel",  "leftValue" );
			ApplySliderValueWithDominance( pSlider, si, flDomStart, flDomValue, pControl, bUsePreviewValue, bForce, valuesChanged, ANIM_CONTROL_VALUE_RIGHT, "rightvaluechannel", "rightValue" );
		}
		else
		{
			ApplySliderValueWithDominance( pSlider, si, flDomStart, flDomValue, pControl, bUsePreviewValue, bForce, valuesChanged, ANIM_CONTROL_VALUE, "channel", "value" );
		}
	}

	guard.Release();

	return valuesChanged;
}

void CBaseAnimationSetControl::SetActiveAttributeSlider( CAttributeSlider *pSlider )
{
	m_ActiveAttributeSlider = pSlider;
}
