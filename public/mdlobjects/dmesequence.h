//====== Copyright © 1996-2004, Valve Corporation, All rights reserved. =====//
//
// Dme representation of QC: $sequence
//
//===========================================================================//

#ifndef DMESEQUENCE_H
#define DMESEQUENCE_H


#ifdef _WIN32
#pragma once
#endif


// Valve includes
#include "datamodel/dmattributevar.h"
#include "datamodel/dmelement.h"


//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------
class CDmeDag;
class CDmeAnimationList;
class CDmeIkRule;
class CDmeIkLock;
class CDmeAnimCmd;
class CDmeEvent;
class CDmeMotionControl;
class CDmeSequenceBase;


//-----------------------------------------------------------------------------
// Animation event
//-----------------------------------------------------------------------------
class CDmeAnimationEvent : public CDmElement
{
	DEFINE_ELEMENT( CDmeAnimationEvent, CDmElement );

public:
	// Name is the event name
	CDmaVar< int > m_nFrame;
	CDmaString m_sDataString;
};


//-----------------------------------------------------------------------------
//
// QC $sequence activity <name> <weight>
//
// .name = <name>
// .weight = <weight>
// .modifierList = $QC activityModifier
//-----------------------------------------------------------------------------
#ifdef SWIG
%ignore CDmeSequenceActivity::m_sModifierList;
#endif // #ifdef SWIG

class CDmeSequenceActivity : public CDmElement
{
	DEFINE_ELEMENT( CDmeSequenceActivity, CDmElement );

public:
	CDmaVar< int > m_nWeight;
	CDmaStringArray m_sModifierList;
};


//-----------------------------------------------------------------------------
// CDmeSequenceLayerBase
//-----------------------------------------------------------------------------
class CDmeSequenceLayerBase : public CDmElement
{
	DEFINE_ELEMENT( CDmeSequenceLayerBase, CDmElement );

public:
	CDmaElement< CDmeSequenceBase > m_eAnimation;

};


//-----------------------------------------------------------------------------
// CDmeSequenceAddLayer
//-----------------------------------------------------------------------------
class CDmeSequenceAddLayer : public CDmeSequenceLayerBase
{
	DEFINE_ELEMENT( CDmeSequenceAddLayer, CDmeSequenceLayerBase );

public:
};


//-----------------------------------------------------------------------------
// CDmeSequenceBlendLayer
//-----------------------------------------------------------------------------
class CDmeSequenceBlendLayer : public CDmeSequenceLayerBase
{
	DEFINE_ELEMENT( CDmeSequenceBlendLayer, CDmeSequenceLayerBase );

public:
	CDmaVar< float > m_flStartFrame;
	CDmaVar< float > m_flPeakFrame;
	CDmaVar< float > m_flTailFrame;
	CDmaVar< float > m_flEndFrame;
	CDmaVar< bool > m_bSpline;
	CDmaVar< bool > m_bCrossfade;
	CDmaVar< bool > m_bNoBlend;
	CDmaVar< bool > m_bLocal;
	CDmaString m_sPoseParameterName;
};


//-----------------------------------------------------------------------------
// QC seq blend/calcblend base class
//-----------------------------------------------------------------------------
class CDmeSequenceBlendBase : public CDmElement
{
	DEFINE_ELEMENT( CDmeSequenceBlendBase, CDmElement );

public:
	CDmaVar< CUtlString > m_sPoseParameterName;

};


//-----------------------------------------------------------------------------
// QC seq blend
//-----------------------------------------------------------------------------
class CDmeSequenceBlend : public CDmeSequenceBlendBase
{
	DEFINE_ELEMENT( CDmeSequenceBlend, CDmeSequenceBlendBase );

public:
	CDmaVar< float > m_flParamStart;
	CDmaVar< float > m_flParamEnd;
};


//-----------------------------------------------------------------------------
// QC seq calcblend
//-----------------------------------------------------------------------------
class CDmeSequenceCalcBlend : public CDmeSequenceBlendBase
{
	DEFINE_ELEMENT( CDmeSequenceCalcBlend, CDmeSequenceBlendBase );

public:
	CDmaVar< CUtlString > m_sAttachmentName;
	CDmaElement< CDmeMotionControl > m_eMotionControl;	
};


//-----------------------------------------------------------------------------
// CDmeSequenceBase - Base Class For CDmeSequence & CDmeMultiSequence
//-----------------------------------------------------------------------------
class CDmeSequenceBase : public CDmElement
{
	DEFINE_ELEMENT( CDmeSequenceBase, CDmElement );

public:
	CDmaElement< CDmeSequenceActivity > m_eActivity;	// QC activity
	CDmaVar< bool > m_bHidden;							// QC hidden
	CDmaVar< bool > m_bDelta;							// QC delta
	CDmaVar< bool > m_bWorldSpace;						// QC worldspace
	CDmaVar< bool > m_bPreDelta;						// QC predelta
	CDmaVar< bool > m_bAutoPlay;						// QC autoplay
	CDmaVar< bool > m_bRealtime;						// QC realtime
	CDmaVar< float > m_flFadeIn;						// QC fadein
	CDmaVar< float > m_flFadeOut;						// QC fadeout
	CDmaVar< CUtlString > m_sEntryNode;					// QC node, transition, rtransition
	CDmaVar< CUtlString > m_sExitNode;					// QC node, transition, rtransition
	CDmaVar< bool > m_bReverseNodeTransition;			// QC rtransition

	CDmaVar< bool > m_bSnap;							// QC snap - Both Sequence & Animation
	CDmaVar< bool > m_bPost;							// QC post - Both Sequence & Animation
	CDmaVar< bool > m_bLoop;							// QC loop - Both Sequence & Animation

	CDmaElementArray< CDmeIkLock > m_eIkLockList;
	CDmaElementArray< CDmeAnimationEvent > m_eAnimationEventList;
	CDmaElementArray< CDmeSequenceLayerBase > m_eLayerList;
};


//-----------------------------------------------------------------------------
// Animation data
//
// QC $sequence
//
//-----------------------------------------------------------------------------
class CDmeSequence : public CDmeSequenceBase
{
	DEFINE_ELEMENT( CDmeSequence, CDmeSequenceBase );

public:
	CDmaElement< CDmeDag > m_eSkeleton;
	CDmaElement< CDmeAnimationList > m_eAnimationList;		// QC animation file

	CDmaVar< float > m_flFPS;								// QC fps
	CDmaVar< Vector > m_vOrigin;							// QC origin
	CDmaVar< float > m_flScale;								// QC scale
	CDmaVar< int > m_nStartLoop;							// QC startloop
	CDmaVar< bool > m_bForceLoop;							// QC !( noforceloop )
	CDmaVar< bool > m_bAutoIk;								// QC autoik / noautoik
	CDmaVar< float > m_flMotionRollback;					// QC motionrollback
	CDmaVar< bool > m_bAnimBlocks;							// QC !( noanimblock )
	CDmaVar< bool > m_bAnimBlockStall;						// QC !( noanimblockstalls )
	CDmaElement< CDmeMotionControl > m_eMotionControl;		// QC STUDIO_X, etc...

	CDmaElementArray< CDmeAnimCmd > m_eAnimationCommandList;
	CDmaElementArray< CDmeIkRule > m_eIkRuleList;
};


//-----------------------------------------------------------------------------
// Animation data
//
// QC $sequence
//
//-----------------------------------------------------------------------------
class CDmeMultiSequence : public CDmeSequenceBase
{
	DEFINE_ELEMENT( CDmeMultiSequence, CDmeSequenceBase );

public:

	CDmaVar< int > m_nBlendWidth;							// QC blendwidth
	CDmaElement< CDmeSequence > m_eBlendRef;				// QC blendref
	CDmaElement< CDmeSequence > m_eBlendComp;				// QC blendcomp
	CDmaElement< CDmeSequence > m_eBlendCenter;				// QC blendcenter
	CDmaElementArray< CDmeSequence > m_eSequenceList;
	CDmaElementArray< CDmeSequenceBlendBase > m_eBlendList;
};


#endif // DMESEQUENCE_H
