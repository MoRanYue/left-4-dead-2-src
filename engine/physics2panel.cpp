//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
//===========================================================================//

#include "client_pch.h"

#include <vgui_controls/frame.h>
#include <vgui/isystem.h>
#include <vgui/isurface.h>
#include <vgui_controls/buildgroup.h>
#include <vgui_controls/tooltip.h>
#include <vgui_controls/textimage.h>
#include <vgui_controls/checkbutton.h>
#include <vgui_controls/label.h>
#include <vgui_controls/propertysheet.h>
#include <vgui_controls/fileopendialog.h>
#include <vgui_controls/progressbar.h>
#include <vgui_controls/slider.h>
#include <vgui_controls/combobox.h>
#include <vgui_controls/controls.h>
#include <vgui_controls/textentry.h>
#include <vgui/iinput.h>
#include "engineperftools.h"
#include "vgui_baseui_interface.h"
#include "ivideomode.h"
#include "gl_cvars.h"

#include "utlsymbol.h"
#include "utldict.h"
#include "filesystem.h"
#include "filesystem_engine.h"
#include "icliententitylist.h"
#include "icliententity.h"
#include "modelinfo.h"
#include "physics2panel.h"
#include "vphysics2_interface.h"
#include "vphysics2_interface_flags.h"
#include "vphysics2_interface_data.h"
#include "ivideomode.h"

#include "tier2/renderutils.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;
using namespace Physics2;

ConVar g_cv_phys2ui_mouse_wheel_scale("phys2ui_mouse_wheel_scale", "10");

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
class CPhys2UIPanel : public vgui::Frame
{
	DECLARE_CLASS_SIMPLE( CPhys2UIPanel, vgui::Frame );

public:
	CPhys2UIPanel( vgui::Panel *parent );
	~CPhys2UIPanel();

	// Command issued
	virtual void	OnCommand(const char *command);

	virtual void	Activate();

	void			Init();
	void			Shutdown();

	virtual void	OnKeyCodeTyped(KeyCode code);

	virtual void	OnTick();

	virtual void    OnThink();
	virtual void    Paint();

	virtual void PerformLayout();

	virtual void ApplySchemeSettings(IScheme *pScheme)
	{
		BaseClass::ApplySchemeSettings(pScheme);
		//SetBgColor(pScheme->GetColor( "BgColor", Color( 255,255,255,16 ) )); 
		SetBgColor(Color(255,255,255,8));
		SetFgColor(Color(255,255,255,8));
	}


	virtual void OnMousePressed(MouseCode code);
	virtual void OnMouseDoublePressed(MouseCode code);
	virtual void OnMouseReleased(MouseCode code);
	virtual void OnMouseWheeled(int delta);
	virtual void OnMove();
	void DrawOverlays();

	//void OnMouseMoveInternal();
	void ProcessMouseMove();

protected:
	vgui::ComboBox *m_pPhys2Tool;
	vgui::CheckButton m_btnLeaveFixed;
	vgui::Button m_btnReleaseFixed;
	vgui::Label m_labelCurrentSelection;

	MESSAGE_FUNC_PARAMS( OnTextChanged, "TextChanged", data );

private:
	void	PopulateControls();
	void	OnPhys2ToolSelected();
	void ProcessMouseDown()	;
	void ProcessMouseUp(){}

	Vector MouseDirToWorldDir(int x, int y);

	Vector MouseDirToWorldDir()
	{
		int x,y;
		input()->GetCursorPosition( x, y );
		return MouseDirToWorldDir(x,y);
	}


private:
	IPhysics2World *m_world;
	int m_screenHeight, m_screenWidth;
	IPhysics2Actor *m_hitActor;
	Vector m_hitLever;
	Vector m_hitDelta;  // hit Delta is the hit point - origin
	float m_hitForward;
	int m_hitWasMotion;

	CUtlVector<IPhysics2Actor*>m_arrFixedActors;


	enum EventEnum
	{
		kEventNone,
		kEventMouseDown,
		kEventMouseUp
	};
	struct Event
	{
		EventEnum m_event;
		int m_x,m_y;
		void GetCursorPosition()
		{
			input()->GetCursorPosition( m_x , m_y );
		}
	};
	Event m_event;
};



//-----------------------------------------------------------------------------
// Purpose: Basic help dialog
//-----------------------------------------------------------------------------
CPhys2UIPanel::CPhys2UIPanel( vgui::Panel *parent ) : BaseClass( parent, "Phys2UIPanel"),
	m_hitActor(NULL),
	m_btnLeaveFixed(this, "LeaveFixed", "Leave Fixed"),
	m_btnReleaseFixed(this, "ReleaseFixed", "Release Fixed", this, "ReleaseFixed"),
	m_labelCurrentSelection(this, "CurSel", ""),
	m_arrFixedActors(32)
{
	SetTitle("Level Physics2 Tools", true);

	vgui::ivgui()->AddTickSignal( GetVPanel(), 0 );

	LoadControlSettings("Resource\\Phys2UIPanel.res");

	// Hidden by default
	SetVisible( false );

	SetSizeable( false );
	SetMoveable( false );

	int margin = 4;
	if(videomode->IsWindowedMode())
	{
		m_screenWidth = videomode->GetClientViewRect().width;
		m_screenHeight = videomode->GetClientViewRect().height; 
	}
	else
	{
		m_screenWidth = videomode->GetModeWidth();
		m_screenHeight = videomode->GetModeHeight();
	}
	int width = m_screenWidth - 2 * margin;
	int height = m_screenHeight - 2 * margin;

	SetBounds( margin, margin, width, height );

	m_world         = NULL;
	m_event.m_event = kEventNone;
	m_pPhys2Tool    = NULL;
	
	//m_pPhys2Tool = new ComboBox(this, "Phys2Tool", 10, false);

	m_btnLeaveFixed.AddActionSignalTarget(this);
}



void CPhys2UIPanel::PerformLayout()
{
	int line = 16;

	if(m_pPhys2Tool)
	{
		m_pPhys2Tool->SetPos(32,line);
		m_pPhys2Tool->SetSize(192,24);
		line += 24+4;
	}
	PopulateControls();

	m_btnLeaveFixed.SetPos(32,line);
	m_btnLeaveFixed.SetSize(128,16);
	m_btnReleaseFixed.SetPos(128+32, line);
	m_btnReleaseFixed.SetSize(128, 16);
	m_labelCurrentSelection.SetPos(320, line);
	m_labelCurrentSelection.SetSize(400, 16);

	line += 16+4;

	SetAlpha(8);
	SetBgColor(Color(255,255,255,8));
	SetFgColor(Color(255,255,255,8));
}

CPhys2UIPanel::~CPhys2UIPanel()
{
}


//-----------------------------------------------------------------------------
// Init, shutdown
//-----------------------------------------------------------------------------
void CPhys2UIPanel::Init()
{
	// Center the cursor on the panel
	int x, y, w, h;
	GetBounds( x, y, w, h );
	vgui::input()->SetCursorPos( x + w/2, y + h/2 );
	m_world = NULL;
	for(uint numWorlds = g_pPhysics2->NumWorlds(), nWorld = 0; nWorld < numWorlds ; ++nWorld)
	{
		IPhysics2World *pWorld = g_pPhysics2->GetWorld(nWorld);
		if(pWorld->GetCreateFlags() & PHYSICS2_CREATE_CLIENT_WORLD)
			m_world = pWorld;
	}
}

void CPhys2UIPanel::Shutdown()
{
}

void CPhys2UIPanel::PopulateControls()
{
	if(m_pPhys2Tool)
	{
		m_pPhys2Tool->DeleteAllItems();
		m_pPhys2Tool->AddItem( "Move part", NULL );
		m_pPhys2Tool->AddItem( "Point-constraint", NULL );
		m_pPhys2Tool->AddActionSignalTarget( this );
		m_pPhys2Tool->ActivateItem( 0 );
	}
}

//-----------------------------------------------------------------------------
// Don't allow this to be enabled without cheats turned on.
//-----------------------------------------------------------------------------
void CPhys2UIPanel::OnTick()
{
	// Go away if we were on and sv_cheats is now on.
 	if ( !CanCheat() )
	{
		Shutdown();
	}

	BaseClass::OnTick();
}


void CPhys2UIPanel::OnMousePressed(MouseCode code)
{
	BaseClass::OnMousePressed(code);
	m_event.m_event = kEventMouseDown;
	m_event.GetCursorPosition();
	ProcessMouseDown();
}

void CPhys2UIPanel::OnThink()
{
	BaseClass::OnThink();

	ProcessMouseMove();

}



void CPhys2UIPanel::Paint()
{
	BaseClass::Paint();
/*
	switch(m_event.m_event)
	{
	case kEventMouseDown:
		ProcessMouseDown();
		break;
	case kEventMouseUp:
		ProcessMouseUp();
		break;
	}
*/

	m_event.m_event = kEventNone;
}




Vector CPhys2UIPanel::MouseDirToWorldDir(int x, int y)
{
	float fovY = g_EngineRenderer->GetFovY();
	//float fovX = (fovY * m_screenWidth) / m_screenHeight;
	float /*xFactor = tan( fovX * 0.5f * M_PI / 180.0f ), */yFactor = tan( fovY * 0.5f * M_PI / 180.0f );
	float xFactor = (yFactor * m_screenWidth) / m_screenHeight;

	Vector forward = CurrentViewForward(), right = CurrentViewRight(), up = CurrentViewUp();
	float xCoord = xFactor * (2*x/float(m_screenWidth)-1) , yCoord = yFactor * (1.0f - 2*y/float(m_screenHeight));
	Vector dir = forward + right * xCoord + up * yCoord;
	return dir;
}

void CPhys2UIPanel::ProcessMouseDown()
{
	extern bool g_bCanAccessCurrentView;
	if(!m_world)
		return;
	Vector origin = CurrentViewOrigin();
	Physics2Raycast1_t raycast;
	raycast.m_origin = origin;
	raycast.m_target = origin + MouseDirToWorldDir(m_event.m_x,m_event.m_y) * 1000;
	
	m_world->Raycast(&raycast);
	if(raycast.m_hitActor)
	{
		m_hitWasMotion = raycast.m_hitActor->GetMotionType();
		if(m_hitWasMotion == PHYSICS2_MOTION_TYPE_DYNAMIC) // can we move it?
		{
			m_hitActor = raycast.m_hitActor;
			Vector hitOrigin = raycast.m_hitActor->GetPosition();
			m_hitLever = raycast.m_hitPoint - hitOrigin;
			m_hitDelta = raycast.m_hitPoint - origin;
			m_hitForward = DotProduct(m_hitDelta,CurrentViewForward());
			m_hitActor->SetMotionType(PHYSICS2_MOTION_TYPE_KEYFRAMED);
			m_hitActor->SetVelocity(Vector(0,0,0));
			m_hitActor->SetAngularVelocity(Vector(0,0,0));
		}
		else
		{
			m_hitActor = NULL;
		}
	}

	CurrentViewForward();
	CurrentViewRight();
	CurrentViewUp();
}


void CPhys2UIPanel::ProcessMouseMove()
{
	if(m_hitActor)
	{
		Vector dir = MouseDirToWorldDir();

		Vector pointHang = CurrentViewOrigin() + m_hitForward * dir;
		m_hitActor->SetPosition(pointHang - m_hitLever);
		m_labelCurrentSelection.SetText(m_hitActor->GetDebugName());
	}
	else
	{
		Vector origin = CurrentViewOrigin();
		Physics2Raycast1_t raycast;
		raycast.m_origin = origin;
		raycast.m_target = origin + MouseDirToWorldDir() * 1000;

		m_world->Raycast(&raycast);
		if(raycast.m_hitActor)
		{
			char szDebugText[256];
			sprintf(szDebugText, "%s @%p", raycast.m_hitActor->GetDebugName(), raycast.m_hitActor);
			m_labelCurrentSelection.SetText(szDebugText);
		}
		else
			m_labelCurrentSelection.SetText("<no collision>");
	}
}


void CPhys2UIPanel::OnMouseDoublePressed(MouseCode code)
{
	BaseClass::OnMouseDoublePressed(code);
}

void CPhys2UIPanel::OnMouseReleased(MouseCode code)
{
	BaseClass::OnMouseReleased(code);
	if(m_hitActor)
	{
		m_hitActor->SetAngularVelocity(Vector(0,0,0));
		m_hitActor->SetVelocity(Vector(0,0,0));
		if(m_btnLeaveFixed.IsSelected() && m_hitWasMotion == PHYSICS2_MOTION_TYPE_DYNAMIC)
		{
			m_hitActor->SetMotionType(PHYSICS2_MOTION_TYPE_FIXED);
			m_arrFixedActors.AddToTail(m_hitActor);
		}
		else
			m_hitActor->SetMotionType(m_hitWasMotion);
	}
	m_hitActor = NULL;
}


void CPhys2UIPanel::OnMouseWheeled(int delta)
{
	BaseClass::OnMouseWheeled(delta);
	m_hitForward += float(delta) * g_cv_phys2ui_mouse_wheel_scale.GetFloat();
	ProcessMouseMove();
}

void CPhys2UIPanel::OnMove()
{
	BaseClass::OnMove();
}


void CPhys2UIPanel::DrawOverlays()
{
	if(m_hitActor)
	{
		Physics2::Bbox_t bbox;
		m_hitActor->GetLocalBbox(bbox);
		Vector position = m_hitActor->GetPosition(); 
		QuaternionAligned rotation = m_hitActor->GetOrientation();
		QAngle angles;
		QuaternionAngles(rotation, angles);
		RenderWireframeBox( position, angles, ToVector(bbox.mins), ToVector(bbox.maxs), Color(255,255,255,255), true );
		RenderWireframeBox( position, angles, ToVector(bbox.mins), ToVector(bbox.maxs), Color(255,255,255,128), false);

	}
	for(int i = 0; i < m_arrFixedActors.Count(); ++i)
	{
		Physics2::Bbox_t bbox;
		IPhysics2Actor *actor = m_arrFixedActors[i];
		actor->GetLocalBbox(bbox);
		Vector position = actor->GetPosition(); 
		QuaternionAligned rotation = actor->GetOrientation();
		QAngle angles;
		QuaternionAngles(rotation, angles);
		RenderWireframeBox( position, angles, ToVector(bbox.mins), ToVector(bbox.maxs), Color(255,255,128,255), true );
		RenderWireframeBox( position, angles, ToVector(bbox.mins), ToVector(bbox.maxs), Color(255,255,128,128), false);
	}
}


//-----------------------------------------------------------------------------
// A new performance tool was selected 
//-----------------------------------------------------------------------------
void CPhys2UIPanel::OnTextChanged( KeyValues *data )
{
	Panel *pPanel = reinterpret_cast<vgui::Panel *>( data->GetPtr("panel") );
	vgui::ComboBox *pBox = dynamic_cast<vgui::ComboBox *>( pPanel );

	if( pBox == m_pPhys2Tool ) // don't change the text in the config setting combo
	{
		OnPhys2ToolSelected();
	}
}

void CPhys2UIPanel::OnPhys2ToolSelected()
{
	//int tool = m_pPhys2Tool->GetActiveItem();
}


//-----------------------------------------------------------------------------
// Purpose: Shows the panel
//-----------------------------------------------------------------------------
void CPhys2UIPanel::Activate()
{
	if ( !CanCheat() )
		return;

	Init();
	BaseClass::Activate();
}

void CPhys2UIPanel::OnCommand( char const *command )
{
	if ( !Q_strcasecmp( command, "submit" ) )
	{
//		OnSubmit();
	}
	else if ( !Q_strcasecmp( command, "cancel" ) )
	{
//		Close();
	}
	else
	if(!stricmp(command, "ReleaseFixed"))
	{
		for(int i = 0;i < m_arrFixedActors.Count(); ++i)
			m_arrFixedActors[i]->SetMotionType(PHYSICS2_MOTION_TYPE_DYNAMIC);
		m_arrFixedActors.Purge();
	}
	else
	{
		BaseClass::OnCommand( command );
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPhys2UIPanel::OnKeyCodeTyped(KeyCode code)
{
	switch( code )
	{
	case KEY_ESCAPE:
		Close();
		break;

	default:
		BaseClass::OnKeyCodeTyped( code );
		break;
	}
}


//-----------------------------------------------------------------------------
// Main interface to the performance tools 
//-----------------------------------------------------------------------------
static CPhys2UIPanel *g_pPhys2UI = NULL;


CEnginePhysics2Tools g_EnginePhysics2Tools;

void CEnginePhysics2Tools::Init( void )
{
}

void CEnginePhysics2Tools::Shutdown( void )
{
	if ( g_pPhys2UI )
	{
		g_pPhys2UI->Shutdown();
	}
}


extern void (*g_fnDrawPhysics2PanelOverlays)();
void DrawPhysics2PanelOverlays()
{
	if(g_pPhys2UI )
		g_pPhys2UI->DrawOverlays();
}


void CEnginePhysics2Tools::InstallPhysics2ToolsUI( vgui::Panel *parent )
{
	if ( g_pPhys2UI )
		return;

	g_pPhys2UI = new CPhys2UIPanel( parent );
	Assert( g_pPhys2UI );
	g_fnDrawPhysics2PanelOverlays = DrawPhysics2PanelOverlays;
}

bool CEnginePhysics2Tools::ShouldPause() const
{
	return false;
}

static void ShowHidePhys2UI()
{
	if ( !g_pPhys2UI )
		return;

	bool wasVisible = g_pPhys2UI->IsVisible();

	if ( wasVisible )
	{
		// hide
		g_pPhys2UI->Close();
	}
	else
	{
		g_pPhys2UI->Activate();
	}
}



static ConCommand perfui( "phys2ui", ShowHidePhys2UI, "Show/hide the phys2 UI.", FCVAR_CHEAT );
