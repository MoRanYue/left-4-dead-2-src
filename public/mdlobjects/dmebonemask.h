//====== Copyright © 1996-2008, Valve Corporation, All rights reserved. =====//
//
// A list of DmeBoneWeight elements, replacing QC's $WeightList
//
//===========================================================================//


#ifndef DMEBONEMASK_H
#define DMEBONEMASK_H


#ifdef _WIN32
#pragma once
#endif


#include "datamodel/dmattributevar.h"
#include "mdlobjects/dmemdllist.h"


//-----------------------------------------------------------------------------
// Forward Declarations
//-----------------------------------------------------------------------------
class CDmeBoneWeight;


//-----------------------------------------------------------------------------
// A class representing a list of bone weights
//-----------------------------------------------------------------------------
class CDmeBoneMask : public CDmeMdlList
{
	DEFINE_ELEMENT( CDmeBoneMask, CDmeMdlList );

public:
	virtual CDmAttribute *GetListAttr() { return m_BoneWeights.GetAttribute(); }

	CDmaElementArray< CDmeBoneWeight > m_BoneWeights;

};


#endif // DMEBONEMASK_H