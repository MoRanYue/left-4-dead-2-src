//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#ifndef MAPOBB_H
#define MAPOBB_H
#pragma once


#include "MapHelper.h"


class CHelperInfo;
class CRender2D;
class CRender3D;


#define MAX_KEYNAME_SIZE	32


class CMapOBB : public CMapHelper
{
	public:

		DECLARE_MAPCLASS(CMapOBB,CMapHelper)

		//
		// Factory for building from a list of string parameters.
		//
		static CMapClass *Create(CHelperInfo *pInfo, CMapEntity *pParent);

		//
		// Construction/destruction:
		//
		CMapOBB(void);
		CMapOBB(const char *pMinsKeyName, const char *pMaxsKeyName);
		~CMapOBB(void);

		virtual void CalcBounds(BOOL bFullUpdate = FALSE);

		virtual CMapClass *Copy(bool bUpdateDependencies);
		virtual CMapClass *CopyFrom(CMapClass *pFrom, bool bUpdateDependencies);

		virtual void Render2D(CRender2D *pRender);
		virtual void Render3D(CRender3D *pRender);

		int SerializeRMF(std::fstream &File, BOOL bRMF);
		int SerializeMAP(std::fstream &File, BOOL bRMF);

		bool IsVisualElement(void) { return false; }
		
		const char* GetDescription() { return("OBB helper"); }

		virtual void OnParentKeyChanged( const char* key, const char* value );

	protected:

		//void UpdateBox(const Vector &vecMins, const Vector &vecMaxs);

		char	m_MinsKeyName[MAX_KEYNAME_SIZE];
		char	m_MaxsKeyName[MAX_KEYNAME_SIZE];

		Vector m_vMins;
		Vector m_vMaxs;
		QAngle m_angOrientation;
};


#endif // MAPOBB_H
