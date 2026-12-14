//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#include "stdafx.h"
#include "Box3D.h"
#include "fgdlib/HelperInfo.h"
#include "MapOBB.h"
#include "MapEntity.h"
#include "Options.h"
#include "Render2D.h"
#include "Render3D.h"

// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>


IMPLEMENT_MAPCLASS(CMapOBB)


//-----------------------------------------------------------------------------
// Purpose: Factory function. Used for creating a CMapOBB from a set
//			of string parameters from the FGD file.
// Input  : *pInfo - Pointer to helper info class which gives us information
//				about how to create the class.
// Output : Returns a pointer to the class, NULL if an error occurs.
//-----------------------------------------------------------------------------
CMapClass *CMapOBB::Create(CHelperInfo *pHelperInfo, CMapEntity *pParent)
{
	if (stricmp(pHelperInfo->GetName(), "obb") == 0)
	{
		const char *pMinsKeyName, *pMaxsKeyName;

		if (((pMinsKeyName = pHelperInfo->GetParameter(0)) != NULL) &&
			((pMaxsKeyName = pHelperInfo->GetParameter(1)) != NULL))
		{
			CMapOBB *pBox = new CMapOBB(pMinsKeyName, pMaxsKeyName);
			return pBox;
		}
	}
	return NULL;
}


// note: This should only happen immediately preceding a CopyFrom() call
CMapOBB::CMapOBB()
{
	m_vMins.Init();
	m_vMaxs.Init();
	m_angOrientation.Init();
	m_MinsKeyName[0] = 0;
	m_MaxsKeyName[0] = 0;
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pMinsKeyName - 
//			*pMaxsKeyName - 
//-----------------------------------------------------------------------------
CMapOBB::CMapOBB(const char *pMinsKeyName, const char *pMaxsKeyName)
{
	m_angOrientation.Init();

	strncpy(m_MinsKeyName, pMinsKeyName, sizeof(m_MinsKeyName)-1);
	strncpy(m_MaxsKeyName, pMaxsKeyName, sizeof(m_MaxsKeyName)-1);

	m_MinsKeyName[sizeof(m_MinsKeyName)-1] = 0;
	m_MaxsKeyName[sizeof(m_MaxsKeyName)-1] = 0;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CMapOBB::~CMapOBB(void)
{
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : bFullUpdate - 
//-----------------------------------------------------------------------------
void CMapOBB::CalcBounds(BOOL bFullUpdate)
{
	Vector AbsMins = m_Origin + m_vMins;
	Vector AbsMaxs = m_Origin + m_vMaxs;

	m_Render2DBox.ResetBounds();
	m_Render2DBox.UpdateBounds(AbsMins, AbsMaxs);

	m_CullBox = m_Render2DBox;
	m_BoundingBox = m_Render2DBox;
}


//-----------------------------------------------------------------------------
// Purpose: 
// Output : CMapClass
//-----------------------------------------------------------------------------
CMapClass *CMapOBB::Copy(bool bUpdateDependencies)
{
	CMapOBB *pCopy = new CMapOBB;

	if (pCopy != NULL)
	{
		pCopy->CopyFrom(this, bUpdateDependencies);
	}

	return(pCopy);
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : pObject - 
// Output : CMapClass
//-----------------------------------------------------------------------------
CMapClass *CMapOBB::CopyFrom(CMapClass *pObject, bool bUpdateDependencies)
{
	Assert(pObject->IsMapClass(MAPCLASS_TYPE(CMapOBB)));
	CMapOBB *pFrom = (CMapOBB *)pObject;

	CMapClass::CopyFrom(pObject, bUpdateDependencies);

	strncpy(m_MinsKeyName, pFrom->m_MinsKeyName, sizeof(m_MinsKeyName)-1);
	strncpy(m_MaxsKeyName, pFrom->m_MaxsKeyName, sizeof(m_MaxsKeyName)-1);
	m_MinsKeyName[sizeof(pFrom->m_MinsKeyName)-1] = 0;
	m_MaxsKeyName[sizeof(pFrom->m_MaxsKeyName)-1] = 0;

	m_vMins = pFrom->m_vMins;
	m_vMaxs = pFrom->m_vMaxs;

	return(this);
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : pRender - 
//-----------------------------------------------------------------------------
void CMapOBB::Render2D(CRender2D *pRender)
{
	Vector vecMins, vecMaxs;
	GetRender2DBox(vecMins, vecMaxs);

 	if (!IsSelected())
	{
 	    pRender->SetDrawColor( r, g, b);
		pRender->SetHandleColor( r, g, b);
	}
	else
	{
	    pRender->SetDrawColor( GetRValue(Options.colors.clrSelection), GetGValue(Options.colors.clrSelection), GetBValue(Options.colors.clrSelection) );
		pRender->SetHandleColor( GetRValue(Options.colors.clrSelection), GetGValue(Options.colors.clrSelection), GetBValue(Options.colors.clrSelection) );
	}

	// Draw the bounding box.
	pRender->DrawBox( vecMins, vecMaxs );

	//
	// Draw center handle.
	//

	if ( pRender->IsActiveView() )
	{
		Vector2D pt, pt2;
		pRender->TransformPoint(pt, vecMins);
		pRender->TransformPoint(pt2, vecMaxs);

		int sizex = abs(pt.x - pt2.x)+1;
		int sizey = abs(pt.y - pt2.y)+1;
		
		// dont draw handle if object is too small
		if ( sizex > 6 && sizey > 6 )
		{
			pRender->SetHandleStyle( HANDLE_RADIUS, CRender::HANDLE_CROSS );
			pRender->DrawHandle( (vecMins+vecMaxs)/2 );
		}
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : pRender - 
//-----------------------------------------------------------------------------
void CMapOBB::Render3D(CRender3D *pRender)
{
	if (GetSelectionState() != SELECT_NONE)
	{
		matrix3x4_t xform;
		AngleMatrix( m_angOrientation, m_Origin, xform );
		pRender->RenderWireframeOBB( m_vMins, m_vMaxs, 255, 255, 0, xform );
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : File - 
//			bRMF - 
// Output : int
//-----------------------------------------------------------------------------
int CMapOBB::SerializeRMF(std::fstream &File, BOOL bRMF)
{
	return(0);
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : File - 
//			bRMF - 
// Output : int
//-----------------------------------------------------------------------------
int CMapOBB::SerializeMAP(std::fstream &File, BOOL bRMF)
{
	return(0);
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : key - 
//			value - 
//-----------------------------------------------------------------------------
void CMapOBB::OnParentKeyChanged( const char* key, const char* value )
{
	if (stricmp(key, m_MinsKeyName) == 0)
	{
		sscanf(value, "%f %f %f", &m_vMins[0], &m_vMins[1], &m_vMins[2]);
	}
	else if (stricmp(key, m_MaxsKeyName) == 0)
	{
		sscanf(value, "%f %f %f", &m_vMaxs[0], &m_vMaxs[1], &m_vMaxs[2]);
	}
	else if ( V_stricmp( key, "angles" ) == 0 )
	{
		sscanf(value, "%f %f %f", &m_angOrientation[0], &m_angOrientation[1], &m_angOrientation[2]);
	}

	PostUpdate(Notify_Changed);
}




