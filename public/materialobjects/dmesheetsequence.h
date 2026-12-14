//====== Copyright © 1996-2005, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#ifndef DMESHEETSEQUENCE_H
#define DMESHEETSEQUENCE_H
#ifdef _WIN32
#pragma once
#endif
	
#include "materialobjects/amalgtexturevars.h"
#include "bitmap/float_bm.h"
#include "datamodel/dmelement.h"
#include "datamodel/dmattributevar.h"


class CDmeSheetSequence;
class CDmeSheetSequenceFrame : public CDmElement
{
	DEFINE_ELEMENT( CDmeSheetSequenceFrame, CDmElement );

public:

	// Called when attributes change
	virtual	void OnAttributeChanged( CDmAttribute *pAttribute ) {}
	virtual void OnAttributeArrayElementAdded( CDmAttribute *pAttribute, int nFirstElem, int nLastElem ) {}
	virtual void OnAttributeArrayElementRemoved( CDmAttribute *pAttribute, int nFirstElem, int nLastElem ) {}

	CDmeSheetSequence *FindSequence( int index );

	FloatBitMap_t *m_pImage;

	// where it ended up packed
	CDmaVar< int > m_XCoord;
	CDmaVar< int > m_YCoord;	

	CDmaElementArray< CDmeSheetSequence > m_mapSequences;
};

class CDmeSheetSequenceEntry : public CDmElement
{
	DEFINE_ELEMENT( CDmeSheetSequenceEntry, CDmElement );

public:

	// Called when attributes change
	virtual	void OnAttributeChanged( CDmAttribute *pAttribute ) {}
	virtual void OnAttributeArrayElementAdded( CDmAttribute *pAttribute, int nFirstElem, int nLastElem ) {}
	virtual void OnAttributeArrayElementRemoved( CDmAttribute *pAttribute, int nFirstElem, int nLastElem ) {}

	CDmaElementArray< CDmeSheetSequenceFrame > m_pSeqFrame;
	CDmaVar< float > m_fDisplayTime;
};

class CDmeSheetSequence : public CDmElement
{
	DEFINE_ELEMENT( CDmeSheetSequence, CDmElement );

public:

	// Called when attributes change
	virtual	void OnAttributeChanged( CDmAttribute *pAttribute ) {}
	virtual void OnAttributeArrayElementAdded( CDmAttribute *pAttribute, int nFirstElem, int nLastElem ) {}
	virtual void OnAttributeArrayElementRemoved( CDmAttribute *pAttribute, int nFirstElem, int nLastElem ) {}

	CDmaVar< int > m_nSequenceNumber;	 
	CDmaVar< bool > m_Clamp; // as opposed to loop
	CDmaVar< int > m_eMode;
	CDmaElementArray< CDmeSheetSequenceEntry > m_Frames;


	// Removal of int part of mapping, loop to find the one with the id you want.
	CDmaVar< int > m_nKeyID;
};



#endif // DMESHEETSEQUENCE_H