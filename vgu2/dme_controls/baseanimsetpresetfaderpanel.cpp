//====== Copyright © 1996-2005, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================
#include "dme_controls/BaseAnimSetPresetFaderPanel.h"
#include "dme_controls/DmePresetGroupEditorPanel.h"
#include "vgui_controls/InputDialog.h"
#include "vgui_controls/Button.h"
#include "vgui_controls/ComboBox.h"
#include "vgui_controls/TextImage.h"
#include "vgui_controls/TextEntry.h"
#include "vgui_controls/MessageBox.h"
#include "vgui_controls/Menu.h"
#include "vgui_controls/PanelListPanel.h"
#include "movieobjects/dmeanimationset.h"
#include "tier1/KeyValues.h"
#include "dme_controls/dmecontrols_utils.h"
#include "vstdlib/random.h"
#include "vgui/IInput.h"
#include "vgui/ISurface.h"
#include "dme_controls/BaseAnimSetAttributeSliderPanel.h"
#include "dme_controls/BaseAnimationSetEditor.h"
#include "movieobjects/dmetransform.h"
#include "vstdlib/jobthread.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

float ifm_fader_timescale = 5.0f;

class CPresetSlider;


const int PRESET_SLIDER_INIT = 400;

//-----------------------------------------------------------------------------
// preset and preset group name collection utilities
//-----------------------------------------------------------------------------
CDmePresetGroup *FindAnyPresetGroup( CDmeFilmClip *pFilmClip, const char *pPresetGroupName )
{
	CAnimSetGroupAnimSetTraversal traversal( pFilmClip );
	while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
	{
		CDmePresetGroup *pPresetGroup = pAnimSet->FindPresetGroup( pPresetGroupName );
		if ( pPresetGroup )
			return pPresetGroup;
	}
	return NULL;
}

CDmePreset *FindAnyPreset( CDmeFilmClip *pFilmClip, const char *pPresetGroupName, const char *pPresetName )
{
	CAnimSetGroupAnimSetTraversal traversal( pFilmClip );
	while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
	{
		CDmePresetGroup *pPresetGroup = pAnimSet->FindPresetGroup( pPresetGroupName );
		if ( !pPresetGroup )
			continue;

		CDmePreset *pPreset = pPresetGroup->FindPreset( pPresetName );
		if ( pPreset )
			return pPreset;
	}
	return NULL;
}


//-----------------------------------------------------------------------------
// Purpose: Utility dialog, used to let user type in some text
//-----------------------------------------------------------------------------
class CAddPresetDialog : public vgui::BaseInputDialog
{
	DECLARE_CLASS_SIMPLE( CAddPresetDialog, vgui::BaseInputDialog );

public:
	CAddPresetDialog( vgui::Panel *parent );

	void DoModal( CDmeFilmClip *pFilmClip, KeyValues *pContextKeyValues = NULL );

protected:
	// command buttons
	virtual void OnCommand(const char *command);

private:
	vgui::TextEntry		*m_pInput;
	vgui::ComboBox		*m_pPresetGroup;
};


//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CAddPresetDialog::CAddPresetDialog( vgui::Panel *parent ) : BaseClass( parent, "Enter Preset Name" )
{
	m_pInput = new TextEntry( this, "PresetName" );
	m_pPresetGroup = new vgui::ComboBox( this, "PresetGroup", 8, true );
	SetDeleteSelfOnClose( false );

	LoadControlSettings( "resource/addpresetdialog.res" );
}


void CAddPresetDialog::DoModal( CDmeFilmClip *pFilmClip, KeyValues *pContextKeyValues )
{
	int nTextLength = m_pInput->GetTextLength() + 1;
	char* pCurrentGroupName = (char*)_alloca( nTextLength * sizeof(char) );
	m_pInput->GetText( pCurrentGroupName, nTextLength );

	m_pPresetGroup->DeleteAllItems();

	CUtlVector< PresetInfo_t > presetGroupInfo;
	CollectPresetGroupInfo( pFilmClip, presetGroupInfo, true );

	int nPresetGroups = presetGroupInfo.Count();
	for ( int i = 0; i < nPresetGroups; ++i )
	{
		const char *pPresetGroupName = g_pDataModel->GetString( presetGroupInfo[ i ].presetGroupSym );

		KeyValues *kv = new KeyValues( "entry" );
		kv->SetString( "presetGroupName", pPresetGroupName );

		int nItemID = m_pPresetGroup->AddItem( pPresetGroupName, kv );
		if ( pCurrentGroupName && !Q_stricmp( pPresetGroupName, pCurrentGroupName ) )
		{
			m_pPresetGroup->ActivateItem( nItemID );
		}
	}

	BaseClass::DoModal( pContextKeyValues );

	m_pInput->SetText( "" );
	m_pInput->RequestFocus();

	PlaceUnderCursor( );
}


//-----------------------------------------------------------------------------
// command handler
//-----------------------------------------------------------------------------
void CAddPresetDialog::OnCommand( const char *command )
{
	if ( !Q_stricmp( command, "OK" ) )
	{
		int nTextLength = m_pInput->GetTextLength() + 1;
		char* txt = (char*)_alloca( nTextLength * sizeof(char) );
		m_pInput->GetText( txt, nTextLength );

		nTextLength = m_pPresetGroup->GetTextLength() + 1;
		char* pPresetGroupName = (char*)_alloca( nTextLength * sizeof(char) );
		m_pPresetGroup->GetText( pPresetGroupName, nTextLength );

		KeyValues *kv = new KeyValues( "PresetNameSelected", "text", txt );
		kv->SetString( "presetGroupName", pPresetGroupName );

		if ( m_pContextKeyValues )
		{
			kv->AddSubKey( m_pContextKeyValues );
			m_pContextKeyValues = NULL;
		}
		PostActionSignal( kv );
		CloseModal();
		return;
	}

	if ( !Q_stricmp( command, "Cancel") )
	{
		CloseModal();
		return;
	}

	BaseClass::OnCommand( command );
}



//-----------------------------------------------------------------------------
//
// CPresetSliderEdgeButton: The buttons that lie on either side of the PresetSlider
//
//-----------------------------------------------------------------------------
class CPresetSliderEdgeButton : public Button
{
	DECLARE_CLASS_SIMPLE( CPresetSliderEdgeButton, Button );
public:
	CPresetSliderEdgeButton( CPresetSlider *parent, const char *panelName, const char *text );

private:
	virtual void OnCursorMoved(int x, int y);
	virtual void OnMousePressed( vgui::MouseCode code );
	virtual void OnMouseReleased( vgui::MouseCode code );
	virtual void OnMouseDoublePressed( vgui::MouseCode code );

	CPresetSlider	*m_pSlider;
};


//-----------------------------------------------------------------------------
//
// CPresetSliderEdgeButton: The buttons that lie on either side of the PresetSlider
//
//-----------------------------------------------------------------------------
CPresetSliderEdgeButton::CPresetSliderEdgeButton( CPresetSlider *parent, const char *panelName, const char *text ) :
	BaseClass( (Panel *)parent, panelName, text ), m_pSlider( parent )
{
	SetPaintBorderEnabled( false );
}

void CPresetSliderEdgeButton::OnCursorMoved(int x, int y)
{
	LocalToScreen( x, y );
	m_pSlider->ScreenToLocal( x, y );
	m_pSlider->OnCursorMoved( x, y );
}

void CPresetSliderEdgeButton::OnMousePressed( vgui::MouseCode code )
{
	BaseClass::OnMousePressed( code );
	PostMessage( m_pSlider->GetVPanel(), new KeyValues( "MousePressed", "code", code ) );
	PostMessage( m_pSlider->GetVPanel(), new KeyValues( "MouseReleased", "code", code ), 0.001f );
}

void CPresetSliderEdgeButton::OnMouseReleased( vgui::MouseCode code )
{
	BaseClass::OnMouseReleased( code );
	PostMessage( m_pSlider->GetVPanel(), new KeyValues( "MouseReleased", "code", code ) );
}

void CPresetSliderEdgeButton::OnMouseDoublePressed( vgui::MouseCode code )
{
	BaseClass::OnMouseDoublePressed( code );
	PostMessage( m_pSlider->GetVPanel(), new KeyValues( "MouseDoublePressed", "code", code ) );
	PostMessage( m_pSlider->GetVPanel(), new KeyValues( "MouseReleased", "code", code ), 0.001f );
}


//-----------------------------------------------------------------------------
//
// CPresetSlider: The actual preset slider itself!
//
//-----------------------------------------------------------------------------


//-----------------------------------------------------------------------------
// Static members
//-----------------------------------------------------------------------------
bool CPresetSlider::s_bResetMousePosOnMouseUp = false;
int CPresetSlider::s_nMousePosX;
int CPresetSlider::s_nMousePosY;


//-----------------------------------------------------------------------------
// Constructor, destructor
//-----------------------------------------------------------------------------
CPresetSlider::CPresetSlider( Panel *parent, CBaseAnimSetPresetFaderPanel *pFaderPanel ) :
	BaseClass( (Panel *)parent, "preset" ), 
	m_pPresetFaderPanel( pFaderPanel ), 
	m_AttributeLookup( DefLessFunc( DmElementHandle_t ) ), 
	m_bIgnoreCursorMovedEvents( false ),
	m_hFilmClip(),
	m_presetGroupName( UTL_INVAL_SYMBOL ),
	m_presetName( UTL_INVAL_SYMBOL ),
	m_nProceduralType( PROCEDURAL_PRESET_NOT ),
	m_bReadOnly( false )
{
	SetRange( 0, 1000 );
	SetDragOnRepositionNob( true );
	SetPaintBackgroundEnabled( true );

	m_pName = new TextImage( "" );

	m_pEdgeButtons[ 0 ] = new CPresetSliderEdgeButton( this, "PresetSliderLeftEdge", "" );
	m_pEdgeButtons[ 1 ] = new CPresetSliderEdgeButton( this, "PresetSliderRightEdge", "" );

	m_ZeroColor = Color( 69, 69, 69, 255 );
	m_GradientColor = Color( 194, 120, 0, 255 );

	m_TextColor = Color( 200, 200, 200, 255 );
	m_TextColorFocus = Color( 208, 143, 40, 255 );
}

CPresetSlider::~CPresetSlider()
{
	delete m_pName;
}

void CPresetSlider::Init( CDmeFilmClip *pFilmClip, const char *pPresetGroupName, const char *pPresetName )
{
	m_nProceduralType = PROCEDURAL_PRESET_NOT;
	m_bReadOnly = false;

	m_hFilmClip = pFilmClip;
	m_presetGroupName = g_pDataModel->GetSymbol( pPresetGroupName );
	m_presetName      = g_pDataModel->GetSymbol( pPresetName );

	// HACK - we're assuming here that presets of a given name share their type and readonly values across all animationsets
	bool bFound = false;
	CAnimSetGroupAnimSetTraversal traversal( pFilmClip );
	while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
	{
		CDmePresetGroup *pPresetGroup = pAnimSet->FindPresetGroup( pPresetGroupName );
		if ( !pPresetGroup )
			continue;

		CDmePreset *pPreset = pPresetGroup->FindPreset( pPresetName );
		if ( !pPreset )
			continue;

		m_nProceduralType = pPreset->GetProceduralPresetType();
		m_bReadOnly       = pPreset->IsReadOnly();
		bFound = true;
		break;
	}
	Assert( bFound );

	SetName( pPresetName );
	m_pName->SetText( pPresetName );
	m_pName->ResizeImageToContent();

	SetBgColor( Color( 128, 128, 128, 128 ) );
}

const char *CPresetSlider::GetPresetName()
{
	return g_pDataModel->GetString( m_presetName );
}

const char *CPresetSlider::GetPresetGroupName()
{
	return g_pDataModel->GetString( m_presetGroupName );
}

//-----------------------------------------------------------------------------
// Reads the sliders, sets control values into the attribute dictionary
//-----------------------------------------------------------------------------
void CPresetSlider::SetControlValues()
{
	m_AttributeLookup.RemoveAll();

	CAnimSetGroupAnimSetTraversal traversal( m_hFilmClip );
	while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
	{
		CDmePresetGroup *pPresetGroup = pAnimSet->FindPresetGroup( GetPresetGroupName() );
		if ( !pPresetGroup )
			continue;

		CDmePreset *pPreset = pPresetGroup->FindPreset( GetPresetName() );
		if ( !pPreset )
			continue;

		CDmrElementArray< CDmElement > values = pPreset->GetControlValues();

		int nControlValueCount = values.Count();
		m_AttributeLookup.EnsureCapacity( m_AttributeLookup.Count() + nControlValueCount );
		for ( int i = 0; i < nControlValueCount; ++i )
		{
			CDmElement *v = values[ i ];
			if ( !v )
				continue;

			CDmElement *pControl = pAnimSet->FindControl( v->GetName() );
			if ( !pControl )
				continue;

			DmElementHandle_t handle;
			handle = pControl->GetHandle();
			int idx = m_AttributeLookup.Find( handle );
			if ( idx == m_AttributeLookup.InvalidIndex() )
			{
				idx = m_AttributeLookup.Insert( handle );
			}
			AnimationControlAttributes_t &val = m_AttributeLookup[ idx ];

			// Zero everything out
			val.Clear();

			CDmAttribute *pValueAttribute = v->GetAttribute( "value" );
			if ( pValueAttribute )
			{
				val.m_pAttribute[ANIM_CONTROL_VALUE] = pValueAttribute;
				val.m_pValue[ANIM_CONTROL_VALUE] = pValueAttribute->GetValue< float >(); 
			}

			CDmAttribute *pLeftValueAttribute = v->GetAttribute( "leftValue" );
			if ( pLeftValueAttribute )
			{
				val.m_pAttribute[ANIM_CONTROL_VALUE_LEFT] = pLeftValueAttribute;
				val.m_pValue[ANIM_CONTROL_VALUE_LEFT] = pLeftValueAttribute->GetValue< float >();
			}

			if ( pLeftValueAttribute )
			{
				CDmAttribute *pRightValueAttribute = v->GetAttribute( "rightValue" );
				if ( pRightValueAttribute )
				{
					val.m_pAttribute[ANIM_CONTROL_VALUE_RIGHT] = pRightValueAttribute;
					val.m_pValue[ANIM_CONTROL_VALUE_RIGHT] = pRightValueAttribute->GetValue< float >();
				}
			}

			// If we have "leftValue", "rightValue", or "value", then we don't get "valuePosition" or "valueOrientation"
			if ( !pValueAttribute && !pLeftValueAttribute )
			{
				CDmAttribute *pPositionAttribute = v->GetAttribute( "valuePosition" );
				if ( pPositionAttribute )
				{
					val.m_pAttribute[ANIM_CONTROL_TXFORM_POSITION] = pPositionAttribute;
					val.m_Vector = pPositionAttribute->GetValue< Vector >();
				}

				// If we have position, we don't have quaternion
				if ( !pPositionAttribute )
				{
					CDmAttribute *pQuaternionAttribute =  v->GetAttribute( "valueOrientation" );
					if ( pQuaternionAttribute )
					{
						val.m_pAttribute[ANIM_CONTROL_TXFORM_ORIENTATION] = pQuaternionAttribute;
						val.m_Quaternion = pQuaternionAttribute->GetValue< Quaternion >();
					}
				}
			}
		}
	}
}


AttributeDict_t *CPresetSlider::GetAttributeDict()
{
	return &m_AttributeLookup;
}

void CPresetSlider::OnMousePressed(MouseCode code)
{
	m_bIgnoreCursorMovedEvents = false; // reset this just in case it was left on

	m_pPresetFaderPanel->SetActivePresetSlider( this );

	if ( code != MOUSE_LEFT )
		return;

	if ( _dragging )
	{
		OnMouseReleased( MOUSE_LEFT );
		return;
	}

	BaseClass::OnMousePressed( code );

	if ( !_dragging )
		return;

	SetCursor( dc_blank );
	int mx, my;
	input()->GetCursorPos( mx, my );
	int tx, ty, tw, th;
	GetTrackRect( tx, ty, tw, th );

	LocalToScreen( tx, ty );

	if ( mx < tx + tw )
	{
		if ( mx >= tx )
		{
			Assert( !s_bResetMousePosOnMouseUp );
			s_bResetMousePosOnMouseUp = true;
			s_nMousePosX = mx;
			s_nMousePosY = my;

			input()->SetCursorPos( tx, my );
		}
		SetPos( 0 );
	}
}

void CPresetSlider::OnMouseReleased(MouseCode code)
{
	m_bIgnoreCursorMovedEvents = false; // reset this just in case it was left on

	if ( code == MOUSE_RIGHT )
	{
		OnShowContextMenu();
		return;
	}

	if ( code != MOUSE_LEFT )
		return;

	float flLastValue = GetCurrent();
	bool bWasDragging = _dragging;
	BaseClass::OnMouseReleased( code );
	if ( bWasDragging )
	{
		m_pPresetFaderPanel->GetController()->ApplyPreset( flLastValue, m_AttributeLookup );
		SetCursor( dc_arrow );
	}

	if ( s_bResetMousePosOnMouseUp )
	{
		s_bResetMousePosOnMouseUp = false;
		input()->SetCursorPos( s_nMousePosX, s_nMousePosY );
	}
}

void CPresetSlider::OnCursorEntered()
{
	if ( _dragging )
		return;

	m_pPresetFaderPanel->SetActivePresetSlider( this );
}

void CPresetSlider::OnCursorExited()
{
	if ( _dragging )
		return;

	m_pPresetFaderPanel->SetActivePresetSlider( NULL );
}

void CPresetSlider::OnRename()
{
	if ( m_hInputDialog.Get() )
	{
		delete m_hInputDialog.Get();
	}

	m_hInputDialog = new InputDialog( this, "Rename Preset", "Name:", GetName() );
	if ( m_hInputDialog.Get() )
	{
		KeyValues *pContextKeyValues = new KeyValues( "RenamePreset" );
		m_hInputDialog->SetSmallCaption( true );
		m_hInputDialog->SetMultiline( false );
		m_hInputDialog->DoModal( pContextKeyValues );
	}
	else
	{
		Assert( 0 );
	}
}

void CPresetSlider::OnRenameCompleted( const char *pText, KeyValues *pContextKeyValues )
{
	if ( !pText || !*pText )
	{
		Warning( "Can't rename preset for %s to an empty name\n", GetName() );
		return;
	}

	// No change( case sensitive)
	if ( !Q_strcmp( GetName(), pText ) )
		return;

	CUndoScopeGuard guard( 0, NOTIFY_SETDIRTYFLAG, "Rename Preset" );

	SetName( pText );
	m_pName->SetText( pText );
	m_pName->ResizeImageToContent();

	m_presetName = g_pDataModel->GetSymbol( pText );

	CAnimSetGroupAnimSetTraversal traversal( m_hFilmClip );
	while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
	{
		CDmePresetGroup *pPresetGroup = pAnimSet->FindPresetGroup( GetPresetGroupName() );
		Assert( pPresetGroup );
		CDmePreset *pPreset = pPresetGroup->FindPreset( GetPresetName() );
		Assert( pPreset );

		pPreset->SetName( pText );
	}
}

void CPresetSlider::OnInputCompleted( KeyValues *pParams )
{
	const char *pText = pParams->GetString( "text", NULL );

	KeyValues *pContextKeyValues = pParams->FindKey( "RenamePreset" );
	if ( pContextKeyValues )
	{
		OnRenameCompleted( pText, pContextKeyValues );
		return;
	}

	Assert( 0 );
}

void CPresetSlider::OnDelete()
{
	if ( m_hConfirm.Get() )
		delete m_hConfirm.Get();

	char sz[ 256 ];
	Q_snprintf( sz, sizeof( sz ), "Delete '%s'?", GetName() );

	m_hConfirm = new MessageBox( "Delete Preset", sz, this );
	Assert( m_hConfirm.Get() );
	if ( m_hConfirm )
	{
		m_hConfirm->SetCancelButtonVisible( true );
		m_hConfirm->SetCancelButtonText( "#VGui_Cancel" );
		m_hConfirm->SetCommand( new KeyValues( "OnDeleteConfirmed" ) );
		m_hConfirm->AddActionSignalTarget( this );
		m_hConfirm->DoModal();
	}
}

void CPresetSlider::OnDeleteConfirmed()
{
	m_pPresetFaderPanel->OnDeletePreset( GetPresetName() );
}

void CPresetSlider::OnOverwrite()
{
	if ( m_hConfirm.Get() )
		delete m_hConfirm.Get();

	char sz[ 256 ];
	Q_snprintf( sz, sizeof( sz ), "Overwrite '%s'?", GetName() );

	m_hConfirm = new MessageBox( "Overwrite Preset", sz, this );
	Assert( m_hConfirm.Get() );
	if ( m_hConfirm )
	{
		m_hConfirm->ShowMessageBoxOverCursor( true );
		m_hConfirm->SetCancelButtonVisible( true );
		m_hConfirm->SetCancelButtonText( "#VGui_Cancel" );
		m_hConfirm->SetCommand( new KeyValues( "OnOverwriteConfirmed" ) );
		m_hConfirm->AddActionSignalTarget( this );
		m_hConfirm->DoModal();
	}
}

void CPresetSlider::OnOverwriteConfirmed()
{
	m_pPresetFaderPanel->OnOverwritePreset( GetPresetGroupName(), GetPresetName(), m_nProceduralType );
}

void CPresetSlider::OnShowContextMenu()
{
	if ( m_hContextMenu.Get() )
	{
		delete m_hContextMenu.Get();
		m_hContextMenu = NULL;
	}

	m_hContextMenu = new Menu( this, "ActionMenu" );

	bool bCanOverwrite = !m_bReadOnly || ( m_nProceduralType == PROCEDURAL_PRESET_REVEAL );
	if ( bCanOverwrite )
	{
		m_hContextMenu->AddMenuItem( "Overwrite", new KeyValues( "OnOverwrite" ), this );
		m_hContextMenu->AddSeparator();
	}
	if ( !m_bReadOnly )
	{
		m_hContextMenu->AddMenuItem( "Rename...", new KeyValues( "OnRename" ), this );
		if ( Q_stricmp( GetName(), "Default" ) )
		{
			m_hContextMenu->AddMenuItem( "Delete...", new KeyValues( "OnDelete" ), this );
		}

		m_hContextMenu->AddSeparator();
	}

	m_hContextMenu->AddMenuItem( "Add...", new KeyValues( "AddPreset" ), m_pPresetFaderPanel );
	m_hContextMenu->AddMenuItem( "Change Crossfade Speed...", new KeyValues( "SetPresetCrossfadeSpeed" ), m_pPresetFaderPanel );

	m_hContextMenu->AddSeparator();

	m_hContextMenu->AddMenuItem( "Manage...", new KeyValues( "ManagePresets" ), m_pPresetFaderPanel );

	Menu::PlaceContextMenu( this, m_hContextMenu.Get() );
}

void CPresetSlider::UpdateTickPos( int x, int y )
{
	if ( m_bIgnoreCursorMovedEvents )
		return;

	int tx, ty, tw, th;
	GetTrackRect( tx, ty, tw, th );

	float previewValue = 0.0f;
	if ( x > tx )
	{
		if ( x >= ( tx + tw ) || tw <= 0 )
		{
			previewValue = 1.0f;
		}
		else
		{
			previewValue = (float)( x - tx ) / (float)tw;
		}
	}

	SetPos( previewValue );
}

void CPresetSlider::OnCursorMoved(int x, int y)
{
	UpdateTickPos( x, y );
}

bool CPresetSlider::IsDragging()
{
	return _dragging;
}

void CPresetSlider::IgnoreCursorMovedEvents( bool bIgnore )
{
	m_bIgnoreCursorMovedEvents = bIgnore;
}

void CPresetSlider::Deactivate()
{
	if ( m_pPresetFaderPanel->GetActivePresetSlider() == this )
	{
		m_pPresetFaderPanel->SetActivePresetSlider( NULL );
	}
}

float CPresetSlider::GetCurrent()
{
	return GetValue() * 0.001f;
}

void CPresetSlider::SetPos( float frac )
{
	SetValue( (int)( frac * 1000.0f + 0.5f ), false );
}

void CPresetSlider::ApplySchemeSettings( IScheme *scheme )
{
	BaseClass::ApplySchemeSettings( scheme );

	m_pName->SetFont( scheme->GetFont( "DefaultBold" ) );
	m_pName->SetColor( m_TextColor );
	m_pName->ResizeImageToContent();

	SetFgColor( Color( 194, 120, 0, 255 ) );
	SetThumbWidth( 3 );

	Color fullColor1( Color( 118, 71, 41, 255 ) );
	Color fullColor2( Color( 194, 120, 0, 255 ) );
	m_pEdgeButtons[ 0 ]->SetDefaultColor( m_ZeroColor, m_ZeroColor );
	m_pEdgeButtons[ 1 ]->SetDefaultColor( fullColor1, fullColor1 );
	m_pEdgeButtons[ 0 ]->SetDepressedColor( m_ZeroColor, m_ZeroColor );
	m_pEdgeButtons[ 1 ]->SetDepressedColor( fullColor2, fullColor2 );
	m_pEdgeButtons[ 0 ]->SetArmedColor( m_ZeroColor, m_ZeroColor );
	m_pEdgeButtons[ 1 ]->SetArmedColor( fullColor1, fullColor1 );
	m_pEdgeButtons[ 0 ]->SetButtonActivationType( Button::ACTIVATE_ONPRESSED );
	m_pEdgeButtons[ 1 ]->SetButtonActivationType( Button::ACTIVATE_ONPRESSED );
}

void CPresetSlider::PerformLayout()
{
	BaseClass::PerformLayout();

	int w, h;
	GetSize( w, h );

	int btnSize = 9;
	m_pEdgeButtons[ 0 ]->SetBounds( 3, ( h - btnSize ) / 2, btnSize, btnSize );
	m_pEdgeButtons[ 1 ]->SetBounds( w - 12, ( h - btnSize ) / 2, btnSize, btnSize );
}

void CPresetSlider::GetTrackRect( int &x, int &y, int &w, int &h )
{
	GetSize( w, h );
	x = 15;
	y = 2;
	w -= 30;
	h -= 4;
}


void CPresetSlider::SetGradientColor( const Color& clr )
{
	m_GradientColor = clr;
}

void CPresetSlider::Paint()
{
	if ( m_pPresetFaderPanel->GetActivePresetSlider() != this )
		return;

	bool bIsShiftKeyDown = vgui::input()->IsKeyDown( KEY_LSHIFT ) || vgui::input()->IsKeyDown( KEY_RSHIFT );
	if ( !IsDragging() && !bIsShiftKeyDown )
		return;

	int mx, my;
	input()->GetCursorPos( mx, my );
	ScreenToLocal( mx, my );
	UpdateTickPos( mx, my );

	// horizontal nob
	int x, y;
	int wide,tall;
	GetTrackRect( x, y, wide, tall );

	Color col = GetFgColor();
	surface()->DrawSetColor( col );
	surface()->DrawFilledRect( _nobPos[0], 1, _nobPos[1], GetTall() - 1 );
 	surface()->DrawSetColor( m_ZeroColor );
 	surface()->DrawFilledRect( _nobPos[0] - 1, y + 1,  _nobPos[0], y + tall - 1 );
}

void CPresetSlider::PaintBackground()
{
	int w, h;
	GetSize( w, h );

	bool hasFocus = m_pPresetFaderPanel->GetActivePresetSlider() == this;
	bool bIsShiftKeyDown = vgui::input()->IsKeyDown( KEY_LSHIFT ) || vgui::input()->IsKeyDown( KEY_RSHIFT );
	bool bIsAltKeyDown = vgui::input()->IsKeyDown( KEY_LALT ) || vgui::input()->IsKeyDown( KEY_RALT );
	if ( hasFocus && ( IsDragging() || bIsShiftKeyDown ) )
	{   
		int tx, ty, tw, th;
		GetTrackRect( tx, ty, tw, th );

		surface()->DrawSetColor( Color( 0, 0, 0,  255 ) );
		surface()->DrawOutlinedRect( tx, ty, tx + tw, ty + th );
		surface()->DrawSetColor( m_GradientColor );

		++tx;
		++ty;
		tw -= 2;
		th -= 2;

		// Gradient fill rectangle
		int fillw = (int)( (float)tw * GetCurrent() + 0.5f );

		int minAlpha = 15;
		float alphaTarget = 255.0f;

		int curAlpha = MAX( GetCurrent() * alphaTarget, minAlpha );
		 
		if ( _dragging )
		{
			surface()->DrawFilledRectFade( tx, ty, tx + fillw, ty + th, minAlpha, curAlpha, true );
			surface()->DrawSetColor( m_ZeroColor );
			surface()->DrawFilledRect( tx + fillw + 1, ty, tx + tw, ty + th );
		}
		else
		{												
			surface()->DrawSetColor( bIsAltKeyDown ? m_GradientColor : m_ZeroColor );
			surface()->DrawFilledRect( tx, ty, tx + tw, ty + th );
		}
	}

	int cw, ch;
	m_pName->SetColor( hasFocus ? m_TextColorFocus : m_TextColor );
	m_pName->GetContentSize( cw, ch );
	m_pName->SetPos( ( w - cw ) * 0.5f, ( h - ch ) * 0.5f );
	m_pName->Paint();
}

//-----------------------------------------------------------------------------
// Manipulate in/out curve types
//-----------------------------------------------------------------------------
void CPresetSlider::OnCurve1()
{
	m_pPresetFaderPanel->DispatchCurve( 1 );
}

void CPresetSlider::OnCurve2()
{
	m_pPresetFaderPanel->DispatchCurve( 2 );
}

void CPresetSlider::OnCurve3()
{
	m_pPresetFaderPanel->DispatchCurve( 3 );
}

void CPresetSlider::OnCurve4()
{
	m_pPresetFaderPanel->DispatchCurve( 4 );
}

//-----------------------------------------------------------------------------
// Slider list panel
//-----------------------------------------------------------------------------
class CSliderListPanel : public PanelListPanel
{
	DECLARE_CLASS_SIMPLE( CSliderListPanel, vgui::PanelListPanel );

public:
	CSliderListPanel( CBaseAnimSetPresetFaderPanel *parent, vgui::Panel *pParent, const char *panelName );

	virtual void OnMouseReleased( vgui::MouseCode code );
	virtual void OnMousePressed( vgui::MouseCode code );

private:
	MESSAGE_FUNC( OnShowContextMenu, "OnShowContextMenu" );
	vgui::DHANDLE< vgui::Menu >	m_hContextMenu;
	CBaseAnimSetPresetFaderPanel *m_pPresetFaderPanel;
};


//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CSliderListPanel::CSliderListPanel( CBaseAnimSetPresetFaderPanel *pFader, vgui::Panel *pParent, const char *panelName ) :
	BaseClass( pParent, panelName )
{
	m_pPresetFaderPanel = pFader;
}


//-----------------------------------------------------------------------------
// Context menu!
//-----------------------------------------------------------------------------
void CSliderListPanel::OnMousePressed( MouseCode code )
{
	if ( code == MOUSE_RIGHT )
		return;

	BaseClass::OnMousePressed( code );
}

void CSliderListPanel::OnMouseReleased( MouseCode code )
{
	if ( code == MOUSE_RIGHT )
	{
		OnShowContextMenu();
		return;
	}

	BaseClass::OnMouseReleased( code );
}


//-----------------------------------------------------------------------------
// Shows the slider context menu
//-----------------------------------------------------------------------------
void CSliderListPanel::OnShowContextMenu()
{
	if ( m_hContextMenu.Get() )
	{
		delete m_hContextMenu.Get();
		m_hContextMenu = NULL;
	}

	m_hContextMenu = new Menu( this, "ActionMenu" );

	m_hContextMenu->AddMenuItem( "Add...", new KeyValues( "AddPreset" ), m_pPresetFaderPanel );
	m_hContextMenu->AddMenuItem( "Change Crossfade Speed...", new KeyValues( "SetPresetCrossfadeSpeed" ), m_pPresetFaderPanel );

	m_hContextMenu->AddSeparator();

	m_hContextMenu->AddMenuItem( "Manage...", new KeyValues( "ManagePresets" ), m_pPresetFaderPanel );

	Menu::PlaceContextMenu( this, m_hContextMenu.Get() );
}

//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CBaseAnimSetPresetFaderPanel::CBaseAnimSetPresetFaderPanel( vgui::Panel *parent, const char *className, CBaseAnimationSetEditor *editor ) :
	BaseClass( parent, className ),
	m_pSliders( NULL ),
	m_pWorkspace( NULL )
{
	m_hEditor = editor; // TODO - can this be removed?
	m_pController = editor->GetController();

	m_pWorkspace = new EditablePanel( this, "PresetWorkspace" );
	m_pWorkspace->SetPaintBackgroundEnabled( false );
	m_pWorkspace->SetPaintEnabled( false );
	m_pWorkspace->SetPaintBorderEnabled( false );

	m_pSliders = new CSliderListPanel( this, m_pWorkspace, "PresetSliders" );
	m_pSliders->SetFirstColumnWidth( 0 );
	m_pSliders->SetAutoResize
		( 
		Panel::PIN_TOPLEFT, 
		Panel::AUTORESIZE_DOWNANDRIGHT,
		0, 24,
		0, 0
		);
	m_pSliders->SetPos( 0, 24 );
	m_pSliders->SetVerticalBufferPixels( 0 );

	m_pFilter = new TextEntry( m_pWorkspace, "PresetFilter" );
	m_pFilter->AddActionSignalTarget( this );
	m_pFilter->SetAutoResize
		( 
		Panel::PIN_TOPLEFT, 
		Panel::AUTORESIZE_RIGHT,
		2, 2,
		2, 22
		);
	m_pFilter->SetPos( 0, 0 );

	m_pWorkspace->SetAutoResize
		( 
		Panel::PIN_TOPLEFT, 
		Panel::AUTORESIZE_DOWNANDRIGHT,
		0, 0,
		0, 0
		);

	// Prepopulate it with a few
	for ( int i = 0; i < PRESET_SLIDER_INIT; ++i )
	{
		CPresetSlider *pSlider = new CPresetSlider( m_pSliders, this );
		m_pSliders->AddItem( NULL, pSlider );
	}
}


//-----------------------------------------------------------------------------
// Purpose: refreshes dialog on text changing
//-----------------------------------------------------------------------------
void CBaseAnimSetPresetFaderPanel::OnTextChanged( )
{
	int nLength = m_pFilter->GetTextLength() + 1;
	char *pFilterText = ( char* )stackalloc( nLength );
	m_pFilter->GetText( pFilterText, nLength );
	m_pController->OnPresetFilterChanged( pFilterText );
}


//-----------------------------------------------------------------------------
// Called from the input dialogs used by this class
//-----------------------------------------------------------------------------
void CBaseAnimSetPresetFaderPanel::OnInputCompleted( KeyValues *pParams )
{
	const char *pText = pParams->GetString( "text", NULL );
	KeyValues *pContextKeyValues = pParams->FindKey( "CrossfadeSpeed" );
	if ( pContextKeyValues )
	{
		float f = Q_atof( pText );
		if ( f > 0.0f )
		{
			ifm_fader_timescale = f;
		}
		else
		{
			Warning( "Crossfade [%f] invalid, must be a postive number\n", f );
		}
		return;
	}

	Assert( 0 );
}


//-----------------------------------------------------------------------------
// Called from the add preset name dialogs used by this class
//-----------------------------------------------------------------------------
void CBaseAnimSetPresetFaderPanel::OnPresetNameSelected( KeyValues *pParams )
{
	const char *pPresetName = pParams->GetString( "text", NULL );
	const char *pPresetGroupName = pParams->GetString( "presetGroupName" );

	m_pController->AddPreset( pPresetGroupName, pPresetName );
	m_pController->PopulatePresetList( false );
}


//-----------------------------------------------------------------------------
// The 'set crossfade speed' context menu option
//-----------------------------------------------------------------------------
void CBaseAnimSetPresetFaderPanel::OnSetCrossfadeSpeed()
{
	if ( m_hInputDialog.Get() )
	{
		delete m_hInputDialog.Get();
	}

	char sz[32 ];
	Q_snprintf( sz, sizeof( sz ), "%f", ifm_fader_timescale );
	m_hInputDialog = new InputDialog( this, "Crossfade Speed", "Fader Crossfade Rate:", sz );
	if ( m_hInputDialog.Get() )
	{
		KeyValues *pContextKeyValues = new KeyValues( "CrossfadeSpeed" );
		m_hInputDialog->SetSmallCaption( true );
		m_hInputDialog->SetMultiline( false );
		m_hInputDialog->DoModal( pContextKeyValues );
	}
}


//-----------------------------------------------------------------------------
// The 'add preset' context menu option
//-----------------------------------------------------------------------------
void CBaseAnimSetPresetFaderPanel::OnAddPreset()
{
	if ( !m_pController->GetAnimationSetClip() )
		return;

	if ( !m_hAddPresetDialog.Get() )
	{
		m_hAddPresetDialog = new CAddPresetDialog( this );
		m_hAddPresetDialog->AddActionSignalTarget( this );
	}

	m_hAddPresetDialog->DoModal( m_pController->GetAnimationSetClip(), NULL );
}


//-----------------------------------------------------------------------------
// Called by the preset group editor panel when it changes presets
//-----------------------------------------------------------------------------
void CBaseAnimSetPresetFaderPanel::OnPresetsChanged()
{
	m_pController->PopulatePresetList( false );
}


//-----------------------------------------------------------------------------
// Brings up the preset manager
//-----------------------------------------------------------------------------
void CBaseAnimSetPresetFaderPanel::OnManagePresets()
{
	if ( !m_hPresetEditor.Get() )
	{
		m_hPresetEditor = new CDmePresetGroupEditorFrame( this, "Manage Presets" );
		m_hPresetEditor->AddActionSignalTarget( this );
		m_hPresetEditor->SetVisible( false );
		m_hPresetEditor->SetDeleteSelfOnClose( false );
		m_hPresetEditor->MoveToCenterOfScreen();
	}

	m_hPresetEditor->SetAnimationSetClip( m_pController->GetAnimationSetClip() );
	m_hPresetEditor->DoModal();
}

void CBaseAnimSetPresetFaderPanel::ApplySchemeSettings( IScheme *scheme )
{
	BaseClass::ApplySchemeSettings( scheme );
	m_pSliders->SetBgColor( Color( 42, 42, 42, 255 ) );
}

void CBaseAnimSetPresetFaderPanel::GetPreviewFader( FaderPreview_t& fader )
{
	Q_memset( &fader, 0, sizeof( fader ) );

	fader.isbeingdragged = false;
	fader.holdingPreviewKey = false;

	CPresetSlider *slider = GetActivePresetSlider();
	if ( !slider )
		return;

	fader.isbeingdragged = slider->IsDragging();

	fader.holdingPreviewKey = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );
	int mx, my;
	input()->GetCursorPos( mx, my );
	if ( !IsWithin( mx, my ) )
	{
		fader.holdingPreviewKey = false;
	}

	// Deal with procedural presets here
	if ( fader.holdingPreviewKey || fader.isbeingdragged )
	{
		int nProceduralType = slider->GetProceduralPresetType();
		if ( nProceduralType == PROCEDURAL_PRESET_IN_CROSSFADE ||
			 nProceduralType == PROCEDURAL_PRESET_OUT_CROSSFADE ||
			 nProceduralType == PROCEDURAL_PRESET_HEAD_CROSSFADE )
		{
			ProceduralPreset_UpdateCrossfade( slider->GetPresetGroupName(), slider->GetPresetName(), nProceduralType );
		}
	}

	fader.name	 = slider->GetName();
	fader.amount = slider->GetCurrent();
	fader.values = slider->GetAttributeDict();
	fader.nProceduralType = slider->GetProceduralPresetType();
}

static void Parallel_UpdateControlValues( CPresetSlider *&slider )
{
	slider->SetControlValues();
}

static ConVar ifm_threaded_updatecontrolvalues( "ifm_threaded_updatecontrolvalues", "1", 0 );

void CBaseAnimSetPresetFaderPanel::UpdateControlValues( bool bVisibleOnly /*=true*/ )
{
	CUtlVector< CPresetSlider * > workItems;
	workItems.EnsureCapacity( m_pSliders->GetItemCount() );
	for ( int i = m_pSliders->FirstItem(); i != m_pSliders->InvalidItemID(); i = m_pSliders->NextItem(i) )
	{
		CPresetSlider *pSlider = static_cast< CPresetSlider * >( m_pSliders->GetItemPanel( i ) );
		if ( !pSlider )
			continue;

		if ( bVisibleOnly && !pSlider->IsVisible() )
			continue;

		workItems.AddToTail( pSlider );
	}

	if ( ifm_threaded_updatecontrolvalues.GetBool() )
	{
		ParallelProcess( "Update control values", workItems.Base(), workItems.Count(), Parallel_UpdateControlValues );
	}
	else
	{
		FOR_EACH_VEC( workItems, i )
		{
			workItems[ i ]->SetControlValues();
		}
	}
}

CPresetSlider *CBaseAnimSetPresetFaderPanel::FindPresetSlider( const char *pName )
{
	for ( int itemID = m_pSliders->FirstItem(); itemID != m_pSliders->InvalidItemID(); itemID = m_pSliders->NextItem( itemID ) )
	{
		CPresetSlider *pSlider = static_cast< CPresetSlider * >( m_pSliders->GetItemPanel( itemID ) );
		if ( !pSlider )
			continue;

		if ( !V_strcmp( pSlider->GetName(), pName ) )
			return pSlider;
	}

	return NULL;
}

void CBaseAnimSetPresetFaderPanel::SetActivePresetSlider( CPresetSlider *pSlider )
{
	m_hActivePresetSlider = pSlider;
}

CPresetSlider *CBaseAnimSetPresetFaderPanel::GetActivePresetSlider()
{
	return m_hActivePresetSlider;
}


void CBaseAnimSetPresetFaderPanel::UpdateOrCreatePresetSlider( int nSlot, const char *pPresetGroupName, const char *pPresetName )
{
	if ( !pPresetName )
		return;

	CPresetSlider *pSlider = NULL;
	if ( nSlot >= m_pSliders->GetItemCount() )
	{
		pSlider = new CPresetSlider( m_pSliders, this );
		m_pSliders->AddItem( NULL, pSlider );
	}
	else
	{
		pSlider = assert_cast< CPresetSlider * >( m_pSliders->GetItemPanel( m_pSliders->GetItemIDFromRow( nSlot ) ) );
	}

	if ( pSlider )
	{
		pSlider->Init( m_pController->GetAnimationSetClip(), pPresetGroupName, pPresetName );
		pSlider->SetPos( 0 );
		pSlider->SetSize( 100, 20 );
		pSlider->SetGradientColor( Color( 194, 120, 0, 255 ) );
		m_pSliders->SetItemVisible( m_pSliders->GetItemIDFromRow( nSlot ), true );
	}
}

void CBaseAnimSetPresetFaderPanel::RebuildPresetSliders( const CUtlVector< PresetInfo_t > &presetInfo )
{
	m_pSliders->HideAllItems();

	int nPresets = presetInfo.Count();
	for ( int i = 0; i < nPresets; ++i )
	{
		const PresetInfo_t &info = presetInfo[ i ];
		const char *pPresetGroupName = g_pDataModel->GetString( info.presetGroupSym );
		const char *pPresetName      = g_pDataModel->GetString( info.presetSym );

		UpdateOrCreatePresetSlider( i, pPresetGroupName, pPresetName );

	}

	UpdateControlValues( false );
}

void CBaseAnimSetPresetFaderPanel::OnAddNewPreset( KeyValues *pKeyValues )
{
	const char *pPresetGroupName = pKeyValues->GetString( "presetGroupName" );
	const char *pPresetName = pKeyValues->GetString( "presetName" );

	CUndoScopeGuard guard( 0, NOTIFY_SETDIRTYFLAG, "Overwrite Preset" );
	m_pController->SetPresetFromControls( pPresetGroupName, pPresetName );
	guard.Release();

	m_pController->PopulatePresetList( false );
}

void CBaseAnimSetPresetFaderPanel::OnOverwritePreset( const char *pPresetGroupName, const char *pPresetName, int nProceduralPresetType /*= PROCEDURAL_PRESET_NOT*/ )
{
	m_pController->SetPresetFromControls( pPresetGroupName, pPresetName );
	UpdateControlValues( true );
}

void CBaseAnimSetPresetFaderPanel::OnDeletePreset( const char *pPresetName )
{
	CUndoScopeGuard guard( 0, NOTIFY_SETDIRTYFLAG, "Delete Preset" );
	{
		CAnimSetGroupAnimSetTraversal traversal( m_pController->GetAnimationSetClip() );
		while ( CDmeAnimationSet *pAnimSet = traversal.Next() )
		{
			// Delete it from various things
			pAnimSet->RemovePreset( pPresetName );
		}
	}

	m_pController->PopulatePresetList( false );
}

void CBaseAnimSetPresetFaderPanel::ProceduralPreset_UpdateCrossfade( const char *pPresetGroupName, const char *pPresetName, int nPresetType )
{
	// Handled by derived class in SFM
}

void CBaseAnimSetPresetFaderPanel::DispatchCurve( int nCurveType )
{
	// Nothing, must be handled by SFM
}
