//====== Copyright © 1996-2008, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#ifndef SFMRIGUTILS_H
#define SFMRIGUTILS_H
#ifdef _WIN32
#pragma once
#endif

#include "movieobjects/dmerigconstraintoperators.h"
#include "movieobjects/dmechannel.h"

class CDmeAnimationSet;
class CDmeFilmClip;
class CDmeClip;
class CDmeChannelsClip;
class CDmeRigHandle;
class CDmeRig;
class CDmeTransformControl;
class CSFMAnimSetScriptContext;
class CStudioHdr;


void SpewChannel( CDmeChannel *ch );
int FindBoneIndex( CStudioHdr const* pStudioHdr, const char* pName );


enum TransformSpace_t
{
	TS_WORLD_SPACE,
	TS_LOCAL_SPACE,
	TS_OBJECT_SPACE,
	TS_REFERENCE_SPACE,
};



class CSFMRigUtils
{
	enum TransformFlags_t
	{
		TFLAG_POSITION = 1,
		TFLAG_ORIENTATION = 2,
	};

public:

	// Create a rig handle with the specified name with the specified position and orientation
	static CDmeRigHandle *CreateRigHandle( const char *pchName, const Vector &position, const Quaternion &orientation, CDmeFilmClip *pShot );

	// Destroy the specified rig handle and remove it from the animation set.
	static void DestroyRigHandle( CDmeRigHandle *pRigHandle, CDmeFilmClip *pShot, CSFMAnimSetScriptContext *pAnimSetContext = NULL );

	// Create a constraint of the specified type
	static CDmeRigBaseConstraintOperator *CreateConstraint( const char *pchName, EConstraintType constraintType, bool preserveOffset, float weight, 
		const CUtlVector< CDmeDag* > &selection, CDmeFilmClip *pShot, CDmeAnimationSet* pAnimSet, CUtlVector< CDmeConstraintTarget* > *pTargetList = NULL );

	// Get the string name associated with the specified constraint type.
	static char const *ConstraintTypeName( EConstraintType eType );

	// Determine if the specified dag node has any constraints
	static bool DagHasConstraints( CDmeDag *pDag );

	// Generate logs of all dag nodes controlled by the rig and then destroy all elements of the rig.
	static void DetachRig( CDmeRig *pRig, CDmeFilmClip *pShot, CDmeClip *pMovie, DmeTime_t time );

	// Generate log samples for the specified dag node, if a parent is provided, generate the samples in the space of that parent, otherwise generate the samples in world space.
	static void GenerateLogSamples( CDmeDag* pDag, CDmeFilmClip *pShot, CDmeClip *pMovie, CDmeDag *pParent = NULL, const DmeLog_TimeSelection_t *pTimeSelection = NULL, bool bPosition = true, bool bOrientation = true );

	// Get the average position and orientation of the provided dag nodes in the specified space
	static void GetDagPositionOrienation( Vector &position, Quaternion &orienation, const CUtlVector< CDmeDag* > &dagList, TransformSpace_t space = TS_WORLD_SPACE, const CDmeDag *pReference = NULL );

	// Move the provided dag nodes in the specified space
	static void MoveDagNodes( const Vector &offset, const CUtlVector< CDmeDag* > &dagList, TransformSpace_t space = TS_WORLD_SPACE, bool relative = false, CDmeDag* pReference = NULL );
	
	// Rotate the provided dag nodes in the specified space
	static void RotateDagNodes( const Quaternion &rotation, const CUtlVector< CDmeDag* > &dagList, TransformSpace_t space = TS_WORLD_SPACE, bool relative = false, CDmeDag* pReference = NULL );

	// Rotate the provided dag nodes in the specified space
	static void TransformDagNodes( const Vector &offset, const Quaternion &rotation, const CUtlVector< CDmeDag* > &dagList, TransformSpace_t space, int transformFlags, bool relative, CDmeDag* pReference );

	// Set the current position and orientation as the defaults for the specified dag nodes.
	static void SetDagTransformDefaults( const CUtlVector< CDmeDag* > &dagList, bool bPosition, bool bOrientation );

	// Set the controls associated with the specified dag nodes to the reference pose position and orientation
	static void SetReferencePose( CDmeAnimationSet *pAnimationSet, const CUtlVector< CDmeDag* > &dagList );

	// Re-parent the specified dag node from its current parent to the specified dag node.
	static void ReParentDagNode( CDmeDag *pDagNode, CDmeDag *pNewParent, CDmeAnimationSet *pAnimationSet, bool bMaintainWorldPos, bool bUpdateLogs );

	// Find and operate all of the channels driving the specified dag nodes
	static void OperateDagChannels( const CUtlVector< CDmeDag* > &dagList, ChannelMode_t mode, const DmeLog_TimeSelection_t &timeSelection, CDmeClip *pMovie, CDmeFilmClip *pShot );

	// Find the position and orientation controls for the specified dag node
	static void GetTransformControls( CDmeTransformControl *&pPostionContol, CDmeTransformControl *&pOrientationControl, const CDmeDag *pDag );


private:

	// Find the position or orientation channel for the specified dag node
	static CDmeChannel *FindDagTransformChannel( CDmeDag *pDag, CDmeFilmClip *pShot, const char *pchAttributeName, CDmeChannelsClip **pChannelsClip );

	// Allocate an constraint of the specified type.
	static CDmeRigBaseConstraintOperator *InstanceConstraint( char const *pchName, EConstraintType eType, const DmFileId_t &fileId );

	// Find the constraint of the specified type controlling the specified dag node
	static CDmeRigBaseConstraintOperator *FindConstraintOnDag( CDmeDag* pDag, EConstraintType constraintType );

	// Generate a list of all of the world space transform of the specified dag node at each time in the provided list
	static void GenerateDagWorldTransformList( CDmeDag *pDag, CDmeFilmClip *pShot, CDmeClip *pMovie, const CUtlVector< DmeTime_t > &times, CUtlVector< matrix3x4_t > &transformList );

	// Create a list of all of the key times in the provided list of channels
	static void CompileKeyTimeList( const CUtlVector< CDmeOperator* > &channelList, CUtlVector< DmeTime_t > &times, const DmeLog_TimeSelection_t *pTimeSelection, CDmeFilmClip *pShot, CDmeClip *pMovie );

	// Get the local space default transform for the specified dag node
	static void GetDefaultTransform( CDmeDag *pDagNode, CDmeAnimationSet *pAnimationSet, matrix3x4_t &defaultTransform );

	// Get the world space default transform for the specified dag node
	static void GetDefaultAbsTransform( CDmeDag *pDagNode, CDmeAnimationSet *pAnimationSet, matrix3x4_t &absDefaultTransform );

	// Get all of the channels directly driving the specified dag nodes
	static void GetChannelsForDags( const CUtlVector< CDmeDag* > &dagList, CUtlVector< CDmeChannel* > &channelList );

	// Operate all of the provided channels.
	static void OperateChannels( const CUtlVector< CDmeChannel* > &channelList, const DmeLog_TimeSelection_t &timeSelection, CDmeClip *pMovie, CDmeFilmClip *pShot );

	// Operate all of the provided channels in the specified mode.
	static void RecordChannels( const CUtlVector< CDmeChannel* > &channelList, const DmeLog_TimeSelection_t &timeSelection, CDmeClip *pMovie, CDmeFilmClip *pShot );



};

#endif // SFMRIGUTILS_H
