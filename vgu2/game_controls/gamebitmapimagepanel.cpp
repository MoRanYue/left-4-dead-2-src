//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#include <game_controls/GameBitmapImagePanel.h>
#include <vgui/ISurface.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;


// DMX serializer fields.
BEGIN_VGUI_UNPACK( CGameBitmapImagePanel )
DMXELEMENT_UNPACK_FIELD_UTLSTRING( "texture", "", m_sTexture )
END_VGUI_UNPACK( CGameBitmapImagePanel )


DECLARE_BUILD_FACTORY( CGameBitmapImagePanel );

//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CGameBitmapImagePanel::CGameBitmapImagePanel( Panel *parent, char const *panelName, 
	char const *filename /*= NULL*/ ) : Panel( parent, panelName )
{
	m_sTexture = "";
	m_bUploaded = false;
	m_nTextureId = -1;

	SetBounds( 0, 0, 100, 100 );

	if ( filename && filename[ 0 ] )
	{
		m_sTexture = filename;
	}
}


//-----------------------------------------------------------------------------
// Paint the control using the texture
//-----------------------------------------------------------------------------
void CGameBitmapImagePanel::PaintBackground()
{
	if ( !m_sTexture.Get() )
		return;

	if ( !m_bUploaded )
		ForceUpload();

	int w, h;
	GetSize( w, h );
	surface()->DrawSetColor( Color( 255, 255, 255, 255 ) );
	surface()->DrawSetTexture( m_nTextureId );
	surface()->DrawTexturedRect( 0, 0, w, h );
}


//-----------------------------------------------------------------------------
// Set the texture to use.
//-----------------------------------------------------------------------------
void CGameBitmapImagePanel::SetTexture( char const *filename )
{
	if ( filename && filename[ 0 ] )
	{
		m_sTexture = filename;
	}

	if ( m_bUploaded )
	{
		ForceReload();
	}
	else
	{
		ForceUpload();
	}
}

//-----------------------------------------------------------------------------
// Force texture to upload to video card
//-----------------------------------------------------------------------------
void CGameBitmapImagePanel::ForceUpload()
{
	if ( !m_sTexture.Get() )
		return;

	m_bUploaded = true;

	m_nTextureId = surface()->CreateNewTextureID();
	surface()->DrawSetTextureFile( m_nTextureId, m_sTexture.Get(), false, true);
}

//-----------------------------------------------------------------------------
// Force texture to re-upload to video card
//-----------------------------------------------------------------------------
void CGameBitmapImagePanel::ForceReload( void )
{
	if ( !m_bUploaded )
		return;

	// Force texture to re-upload to video card
	surface()->DrawSetTextureFile( m_nTextureId, m_sTexture.Get(), false, true);
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CGameBitmapImagePanel::OnUnserialized( CDmxElement *pElement )
{
	SetTexture( m_sTexture.Get() );
}
