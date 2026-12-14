//====== Copyright © 1996-2005, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#ifndef BASEANIMSETPRESETFADERPANEL_H
#define BASEANIMSETPRESETFADERPANEL_H
#ifdef _WIN32
#pragma once
#endif

#include "dme_controls/animsetattributevalue.h"
#include "dme_controls/dmecontrols_utils.h"
#include "datamodel/dmehandle.h"
#include "movieobjects/proceduralpresets.h"
#include "vgui_controls/editablepanel.h"
#include "vgui_controls/slider.h"

	
//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------
class CBaseAnimationSetControl;
class CPresetSlider;
class CBaseAnimationSetEditor;
class CSliderListPanel;
class CAddPresetDialog;
class CDmePreset;
class CDmePresetGroup;
class CDmePresetGroupEditorFrame;

namespace vgui
{
	class InputDialog;
}

struct FaderPreview_t
{
	FaderPreview_t() :
		name( 0 ),
		amount( 0 ),
		isbeingdragged( false ),
		holdingPreviewKey( false ),
		values( 0 )
	{
	}
	const char		*name;
	float			amount;
	bool			isbeingdragged;
	bool			holdingPreviewKey;
	AttributeDict_t *values;
	int				nProceduralType;
};

CDmePresetGroup *FindAnyPresetGroup( CDmeFilmClip *pFilmClip, const char *pPresetGroupName );
CDmePreset      *FindAnyPreset     ( CDmeFilmClip *pFilmClip, const char *pPresetGroupName, const char *pPresetName );


//-----------------------------------------------------------------------------
// Base class for the preset fader panel
//-----------------------------------------------------------------------------
class CBaseAnimSetPresetFaderPanel : public vgui::EditablePanel
{
	DECLARE_CLASS_SIMPLE( CBaseAnimSetPresetFaderPanel, vgui::EditablePanel );
public:
	CBaseAnimSetPresetFaderPanel( vgui::Panel *parent, const char *className, CBaseAnimationSetEditor *editor );

	void	GetPreviewFader( FaderPreview_t& fader );

	void	UpdateControlValues( bool bVisibleOnly = true );

	CBaseAnimationSetControl *GetController() { return m_pController; }

	virtual void	OnOverwritePreset( const char *pPresetGroupName, const char *pPresetName, int nProceduralPresetType = PROCEDURAL_PRESET_NOT );
	void	OnDeletePreset( const char *pPresetName );

	virtual void ApplySchemeSettings( vgui::IScheme *scheme );

	virtual void ProceduralPreset_UpdateCrossfade( const char *pPresetGroupName, const char *pPresetName, int nPresetType );

	virtual void DispatchCurve( int nCurveType );

	CPresetSlider *FindPresetSlider( const char *pName );

	void SetActivePresetSlider( CPresetSlider *pSlider );
	CPresetSlider *GetActivePresetSlider();

protected:
	MESSAGE_FUNC( OnTextChanged, "TextChanged" );
	MESSAGE_FUNC( OnAddPreset, "AddPreset" );
	MESSAGE_FUNC_PARAMS( OnAddNewPreset, "AddNewPreset", params );
	MESSAGE_FUNC( OnPresetsChanged, "PresetsChanged" );
	MESSAGE_FUNC( OnSetCrossfadeSpeed, "SetPresetCrossfadeSpeed" );
	MESSAGE_FUNC( OnManagePresets, "ManagePresets" );
	MESSAGE_FUNC_PARAMS( OnInputCompleted, "InputCompleted", params );
	MESSAGE_FUNC_PARAMS( OnPresetNameSelected, "PresetNameSelected", params );

protected:
	void OnAddCompleted( const char *pText, KeyValues *pContextKeyValues );
	void UpdateOrCreatePresetSlider( int nSlot, const char *pPresetGroupName, const char *pPresetName );
	void RebuildPresetSliders( const CUtlVector< PresetInfo_t > &presetInfo );

	CBaseAnimationSetControl				*m_pController;
	vgui::DHANDLE< CBaseAnimationSetEditor > m_hEditor;
	vgui::EditablePanel						*m_pWorkspace;
	vgui::TextEntry							*m_pFilter;
	CSliderListPanel						*m_pSliders;
	vgui::DHANDLE< vgui::InputDialog >		m_hInputDialog;
	vgui::DHANDLE< CAddPresetDialog >		m_hAddPresetDialog;
	vgui::DHANDLE< CDmePresetGroupEditorFrame > m_hPresetEditor;

	vgui::DHANDLE< CPresetSlider >			m_hActivePresetSlider;
	
	friend CBaseAnimationSetControl;
	friend CPresetSlider;
};


//-----------------------------------------------------------------------------
//
// CPresetSlider: The actual preset slider itself!
//
//-----------------------------------------------------------------------------
class CPresetSlider : public vgui::Slider
{
	DECLARE_CLASS_SIMPLE( CPresetSlider, vgui::Slider );

public:

	friend class CPresetSliderEdgeButton;

	CPresetSlider( vgui::Panel *parent, CBaseAnimSetPresetFaderPanel *pFaderPanel );
	~CPresetSlider();

	void		Init( CDmeFilmClip *pFilmClip, const char *pPresetGroupName, const char *pPresetName );

	void		SetControlValues( );

	void		SetGradientColor( const Color& clr );

	float		GetCurrent();
	void		SetPos( float frac );

	AttributeDict_t *GetAttributeDict();

	bool			IsDragging();

	void			IgnoreCursorMovedEvents( bool bIgnore );
	void			Deactivate();

	const char *GetPresetName();
	const char *GetPresetGroupName();
	int GetProceduralPresetType() { return m_nProceduralType; }

protected:

	virtual void Paint();
	virtual void PaintBackground();
	virtual void ApplySchemeSettings( vgui::IScheme *scheme );
	virtual void GetTrackRect( int &x, int &y, int &w, int &h );
	virtual void PerformLayout();
	virtual void OnMousePressed(vgui::MouseCode code);
	virtual void OnMouseReleased(vgui::MouseCode code);
	virtual void OnCursorMoved( int x, int y );
 	virtual void OnCursorEntered();
 	virtual void OnCursorExited();

	MESSAGE_FUNC( OnShowContextMenu, "OnShowContextMenu" );
	MESSAGE_FUNC( OnRename, "OnRename" );
	MESSAGE_FUNC( OnDelete, "OnDelete" );

	MESSAGE_FUNC( OnOverwrite, "OnOverwrite" );

	MESSAGE_FUNC_PARAMS( OnInputCompleted, "InputCompleted", params );

	MESSAGE_FUNC( OnDeleteConfirmed, "OnDeleteConfirmed" );
	MESSAGE_FUNC( OnOverwriteConfirmed, "OnOverwriteConfirmed" );

protected:

	KEYBINDING_FUNC( ts_curve_1,		KEY_1, 0,								OnCurve1,			"#ts_curve1_help", 0 );
	KEYBINDING_FUNC( ts_curve_2,		KEY_2, 0,								OnCurve2,			"#ts_curve2_help", 0 );
	KEYBINDING_FUNC( ts_curve_3,		KEY_3, 0,								OnCurve3,			"#ts_curve3_help", 0 );
	KEYBINDING_FUNC( ts_curve_4,		KEY_4, 0,								OnCurve4,			"#ts_curve4_help", 0 );

private:
	void OnRenameCompleted( const char *pText, KeyValues *pContextKeyValues );

	void UpdateTickPos( int x, int y );

	CBaseAnimSetPresetFaderPanel	*m_pPresetFaderPanel;

	Color			m_GradientColor;
	Color			m_ZeroColor;
	Color			m_TextColor;
	Color			m_TextColorFocus;
	vgui::TextImage	*m_pName;
	float			m_flCurrent;

	CPresetSliderEdgeButton			*m_pEdgeButtons[ 2 ];

	vgui::DHANDLE< vgui::Menu >	m_hContextMenu;
	vgui::DHANDLE< vgui::InputDialog >	m_hInputDialog;

	AttributeDict_t		m_AttributeLookup;

	vgui::DHANDLE< vgui::MessageBox >			m_hConfirm;

	CDmeHandle< CDmeFilmClip >	m_hFilmClip;

	UtlSymId_t	m_presetGroupName;
	UtlSymId_t	m_presetName;
	int			m_nProceduralType;
	bool		m_bReadOnly;

	bool		m_bIgnoreCursorMovedEvents;

	static bool s_bResetMousePosOnMouseUp;
	static int s_nMousePosX;
	static int s_nMousePosY;
};

#endif // BASEANIMSETPRESETFADERPANEL_H
