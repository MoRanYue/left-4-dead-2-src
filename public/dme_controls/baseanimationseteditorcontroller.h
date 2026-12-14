//====== Copyright © 1996-2005, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#ifndef BASEANIMATIONSETEDITORCONTROLLER_H
#define BASEANIMATIONSETEDITORCONTROLLER_H
#ifdef _WIN32
#pragma once
#endif

#include "datamodel/dmehandle.h"
#include "dme_controls/animsetattributevalue.h"
#include "dme_controls/dmecontrols_utils.h"
#include "dme_controls/recordingstate.h"
#include "tier1/utlvector.h"


//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------
struct SelectionInfo_t;
class CDmeAnimationSet;
class CDmeAnimationList;
class CDmeChannelsClip;
class CDmeChannel;
class CBaseAnimationSetEditor;
class CAttributeSlider;
class CNotifyAnimationSetControlSelectionChangedScopeGuard;
struct AttributeValue_t;


enum ESelectionMode
{
	SELECTION_SET,
	SELECTION_ADD,
	SELECTION_REMOVE,
	SELECTION_TOGGLE,
};	

// NOTE - these values were chosen specifically to allow bitwise or (|) to combine selection states together properly
enum SelectionState_t
{
	SEL_EMPTY = 0,
	SEL_NONE = 1,
	SEL_ALL = 2,
	SEL_SOME = 3,
};
inline SelectionState_t operator+( SelectionState_t a, SelectionState_t b )
{
	return SelectionState_t( int( a ) | int( b ) );
}
inline SelectionState_t operator+=( SelectionState_t &a, SelectionState_t b )
{
	return a = a + b;
}


class IReferenceFrameChangedListener
{
public:
	// NULL, NULL means "clear"
	virtual void OnReferenceFrameChanged( CDmeDag *pReferenceFrame ) = 0;
};

class IAnimationSetControlSelectionChangedListener
{
public:
	// pSelection can be a control, control group, or animationset
	// selectionMode determines if the control is added or removed from the current selection
	virtual void OnControlSelectionChanged( CDmElement *pSelection, ESelectionMode selectionMode ) = 0;
	virtual void ExpandTreeToControl( CDmElement *pSelection ) {}
};

struct SelectionInfo_t
{
	DECLARE_FIXEDSIZE_ALLOCATOR( SelectionInfo_t );

public:
	SelectionInfo_t() : m_nComponentFlags( 0 ) {}
	SelectionInfo_t( CDmeAnimationSet *pAnimSet, CDmElement *pControl, int nComponentFlags = 0 )
		: m_hAnimSet( pAnimSet ), m_hControl( pControl ), m_nComponentFlags( nComponentFlags )
	{
	}

	CDmeHandle< CDmeAnimationSet >	m_hAnimSet;
	CDmeHandle< CDmElement       >	m_hControl;
	unsigned int					m_nComponentFlags;
};



template < class T >
void RebuildControlList( CUtlVector< T* > &controlList, CDmeFilmClip *pFilmClip )
{
	int nControls = controlList.Count();
	for ( int i = 0; i < nControls; ++i )
	{
		delete controlList[ i ];
	}

	controlList.RemoveAll();

	CAnimSetGroupAnimSetTraversal traversal( pFilmClip );
	while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
	{
		CDmaElementArray< CDmElement > &controls = pAnimSet->GetControls();
		int nControls = controls.Count();
		for ( int i = 0; i < nControls; ++i )
		{
			CDmElement *pControl = controls[ i ];
			if ( !pControl )
				continue;

			controlList.AddToTail( new T( pAnimSet, pControl, 0 ) );
		}
	}
}

template < class T >
T *FindSelectionInfoForControl( CUtlVector< T* > &controlList, CDmElement *pControl )
{
	if ( !pControl )
		return NULL;

	int nControls = controlList.Count();
	for ( int i = 0; i < nControls; ++i )
	{
		T *pT = controlList[ i ];
		if ( pT->m_hControl.Get() == pControl )
			return pT;
	}

	return NULL;
}

template < class T >
void RemoveNullControls( CUtlVector< T* > &controlList )
{
	int nControls = controlList.Count();
	for ( int i = nControls-1; i >= 0; --i )
	{
		if ( controlList[ i ]->m_hControl )
			continue; // TODO - are there other conditions that could cause a control to exist, but not want to be part of the full list?

		delete controlList[ i ];
		controlList.Remove( i );
	}
}

template < class T >
void AddMissingControls( CUtlVector< T* > &controlList, CDmeFilmClip *pFilmClip )
{
	CAnimSetGroupAnimSetTraversal traversal( pFilmClip );
	while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
	{
		CDmaElementArray< CDmElement > &controls = pAnimSet->GetControls();
		int nControls = controls.Count();
		for ( int i = 0; i < nControls; ++i )
		{
			CDmElement *pControl = controls[ i ];
			if ( !pControl )
				continue;

			if ( FindSelectionInfoForControl( controlList, pControl ) )
				continue;

			controlList.AddToTail( new T( pAnimSet, pControl, 0 ) );
		}
	}
}




//-----------------------------------------------------------------------------
// Base class for the panel for editing animation sets
//-----------------------------------------------------------------------------
class CBaseAnimationSetControl
{
public:
	CBaseAnimationSetControl();
	~CBaseAnimationSetControl();

	void SetAnimationSetEditorPanel( CBaseAnimationSetEditor *pEditor ) { m_pEditor = pEditor; }

	virtual void						ChangeAnimationSetClip( CDmeFilmClip *pFilmClip );
	virtual void						OnControlsAddedOrRemoved();

	virtual RecordingState_t			GetRecordingState() const { return AS_PREVIEW; }
	CDmeFilmClip						*GetAnimationSetClip();

	virtual void						OnCurvesChanged() {}
	virtual void						OnSliderRangeRemapped() {}

	void AddReferenceFrameChangedListener   ( IReferenceFrameChangedListener *listener );
	void RemoveReferenceFrameChangedListener( IReferenceFrameChangedListener *listener );

	void AddControlSelectionChangedListener   ( IAnimationSetControlSelectionChangedListener *listener );
	void RemoveControlSelectionChangedListener( IAnimationSetControlSelectionChangedListener *listener );

	void ClearSelection();
	SelectionState_t GetSelectionState( CDmeAnimationSet *pAnimSet );
	SelectionState_t GetSelectionState( CDmeControlGroup *pControlGroup );
	SelectionState_t GetSelectionState( CDmElement *pControl, uint componentFlags = LOG_COMPONENTS_ALL );
	void SetRangeSelectionState( bool bInRangeSelection );
	void SelectAnimationSet( CDmeAnimationSet *pAnimSet, ESelectionMode selectionMode = SELECTION_ADD );
	void SelectControlGroup( CDmeControlGroup *pControlGroup, ESelectionMode selectionMode = SELECTION_ADD );
	bool SelectControl( CDmElement *pControl, ESelectionMode selectionMode = SELECTION_ADD, uint componentFlags = LOG_COMPONENTS_ALL, bool bExpandTree = false );
	CDmElement *GetMostRecentlySelectedControl( bool transformControlOnly );

	bool IsControlSelected( CDmElement *pControl ) const;
	int GetSelectionComponentFlags( CDmElement *pControl ) const;

	virtual void ProceduralPreset_UpdateCrossfade( const char *pPresetGroupName, const char *pPresetName, int nPresetType ) {}

	void SetReferenceFrameTransform( CDmeDag *pReferenceFrame );
	CDmeDag *GetReferenceFrameTransform();

	void SetPresetFromControls( const char *pPresetGroupName, const char *pPresetName );
	void AddPreset( const char *pPresetGroupName, const char *pPresetName );

	void PopulatePresetList( bool bChanged );

	void OnPresetFilterChanged( const char *pFilter );

	void UpdatePreviewSliderValues();
	void UpdatePreviewSliderTimes();
	CDmElement *GetLogPreviewControl();
	bool IsPresetFaderBeingDragged() const;
	void UpdateDominantSliderStartValues( bool restoreSliderValues );
	void GetDominantSliderValues( float &flDomStart, float &flDomValue );
	void ApplyPreset( float flScale, AttributeDict_t& values );

	bool ApplySliderValues( bool force );

	void SetActiveAttributeSlider( CAttributeSlider *pSlider );
	CAttributeSlider *GetActiveAttributeSlider() { return m_ActiveAttributeSlider; }

	// HACK - these should be removed after creating the CAnimationSetControl,
	// and CAnimSetAttributeSliderPanel::ApplySliderValues is moved to there
	float GetPreviousPresetAmount() const { return m_flPreviousPresetAmount; }
	bool WasPreviouslyHoldingPresetPreviewKey() const { return m_bPreviouslyHoldingPresetPreviewKey; }
	bool HasPresetSliderChanged() const { return m_bPresetSliderChanged; }
	float GetDominantSliderStartValue( int nSliderIndex, AnimationControlType_t type );
	int GetDominantSliderIndex() const { return m_nDominantSlider; }

	// Determine if the specified control is hidden
	bool IsControlHidden( const CDmElement *pControl ) const;

	// Return the state indicating if hidden controls are being displayed
	bool IsShowingHiddenControls() const { return m_bShowHiddenControls; }

	// Set the state indicating if hidden controls are to be displayed
	void SetShowHiddenControls( bool showHidden ) { m_bShowHiddenControls = showHidden; }


protected:

	// from CBaseAnimSetControlGroupPanel:

	void FireReferenceFrameChangedListeners( CDmeDag *pReferenceFrame );
	virtual void FireControlSelectionChangedListeners( CDmElement *pSelection, ESelectionMode selectionMode );

	template< class T >
	void ApplyTransformSliderValue( CAttributeSlider *pSlider, CDmElement *pControl, bool bUsePreviewValue, bool bForce, bool &valuesChanged, AnimationControlType_t type, const char *pChannelAttrName, const char *pValueAttrName );
	void ApplySliderValueWithDominance( CAttributeSlider *pSlider, int si, float flDomStart, float flDomValue, CDmElement *pControl, bool bUsePreviewValue, bool bForce, bool &valuesChanged, AnimationControlType_t type, const char *pChannelAttrName, const char *pValueAttrName );

	virtual SelectionInfo_t *FindSelectionInfoForControl( CDmElement *pControl ) = 0;

protected:
	// from CBaseAnimationSetEditor:
	CDmeHandle< CDmeFilmClip >			m_hFilmClip;
	CBaseAnimationSetEditor				*m_pEditor;

	// from CBaseAnimSetControlGroupPanel:
	CUtlLinkedList< SelectionInfo_t* >	m_SelectionHistory;
	CDmeHandle< CDmeDag >				m_hReferenceFrameTransform;
	CUtlVector< IReferenceFrameChangedListener * > m_ReferenceFrameChangedListeners;
	CUtlVector< IAnimationSetControlSelectionChangedListener * > m_ControlSelectionChangedListeners;

	// from CBaseAnimSetAttributeSliderPanel:
	CUtlString							m_PreviousPresetSlider;
	float								m_flPreviousPresetAmount;
	bool								m_bPresetPreviouslyDragged : 1;
	bool								m_bPreviouslyHoldingPresetPreviewKey : 1;
	bool								m_bPresetSliderChanged : 1;
	vgui::DHANDLE< CAttributeSlider >	m_ActiveAttributeSlider;
	CUtlVector< AttributeValue_t >		m_DominantSliderStartValues; // Values of all sliders at start of drag of dominant slider
	int									m_nDominantSlider;

	// CBaseAnimSetPresetFaderPanel:
	CUtlVector< PresetInfo_t >			m_CurrentPresetList;
	CUtlString							m_Filter;

	// Flag indicating if hidden controls are to be displayed
	bool								m_bShowHiddenControls;


	friend CBaseAnimationSetEditor;
	friend CNotifyAnimationSetControlSelectionChangedScopeGuard;
};

#endif // BASEANIMATIONSETEDITORCONTROLLER_H
