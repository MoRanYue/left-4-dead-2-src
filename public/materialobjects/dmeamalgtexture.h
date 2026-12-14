//====== Copyright © 1996-2005, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#ifndef DMEAMALGAMATEDTEXTURE_H
#define DMEAMALGAMATEDTEXTURE_H
#ifdef _WIN32
#pragma once
#endif
	
#include "materialobjects/amalgtexturevars.h"
#include "bitmap/float_bm.h"
#include "tier2/tier2.h"

#include "datamodel/dmelement.h"
#include "datamodel/dmehandle.h"
#include "datamodel/dmattributevar.h"

class CDmeSheetSequenceEntry;
class CDmeSheetSequenceFrame;
class CDmeSheetSequence;

// The dmetexture itself.
class CDmeAmalgamatedTexture : public CDmElement
{
	DEFINE_ELEMENT( CDmeAmalgamatedTexture, CDmElement );

public:

	// Called when attributes change
	virtual	void OnAttributeChanged( CDmAttribute *pAttribute ) {}
	virtual void OnAttributeArrayElementAdded( CDmAttribute *pAttribute, int nFirstElem, int nLastElem ) {}
	virtual void OnAttributeArrayElementRemoved( CDmAttribute *pAttribute, int nFirstElem, int nLastElem ) {}

	void Init( const char *pShtFileName = NULL );
	void WriteFile();

	void DetermineBestPacking();
	bool PackImages( bool bWriteTga, int nWidth );

	int GetWidth() { return m_nWidth; }

	void SetCurrentSequenceClamp( bool bState );
	void SetPackingMode( int mode );

	void CreateNewSequence( int mode = PCKM_FLAT );
	void SetSequenceType( int eMode );
	bool CurrentSequenceExists();

	void CreateFrame( CUtlVector<char *> &frameNames, float ftime = 1.0f );	
	void AddFrame( CDmeSheetSequenceEntry *newSequenceEntry, char *fnamebuf );

	int GetSequenceCount(){ return m_SequenceCount; }
private:

	CDmeSheetSequenceFrame *FindImage( const char *pFrameName );

	int GetPackingMode();	
	int GetSequenceType();
	
	void ValidateFramePacking( CDmeSheetSequenceFrame *pBitmap, char *fileName );
	
	bool PackImages_Flat( bool bWriteTga,  int nWidth );
	bool PackImages_Rgb_A( bool bWriteTga,  int nWidth );


	float UCoord( int u )
	{
		float uc = u + 0.5;
		return uc / (float) m_nWidth;
	}
	float VCoord( int v )
	{
		float vc = v + 0.5;
		return vc / (float) m_nHeight;
	}

	CDmaString m_fileName;

	CDmaElementArray< CDmeSheetSequenceFrame > m_ImageList;	
	CDmaVar< int > m_ePackingMode;
	CDmaElementArray< CDmeSheetSequence > m_Sequences;
	CDmeSheetSequence *m_pCurSequence;
	CDmaVar< int > m_nWidth;
	CDmaVar< int > m_nHeight;

	int m_SequenceCount;

};

#endif // DMEAMALGAMATEDTEXTURE_H