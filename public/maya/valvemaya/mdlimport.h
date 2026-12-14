//======= Copyright © 1996-2008, Valve Corporation, All rights reserved. ======
//
// Purpose: MDL Import class for Maya
//
//=============================================================================

#ifndef MDLIMPORT_H
#define MDLIMPORT_H


// Maya includes
#include <maya/mmatrix.h>
#include <maya/mobjectarray.h>
#include <maya/mselectionlist.h>


// Valve includes
#include "datacache/imdlcache.h"
#include "valvemaya/undo.h"


namespace ValveMaya
{

//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
class CMDLImport
{
public:
	CMDLImport();

	CMDLImport( ValveMaya::CUndo &undo );

	MStatus DoIt( const char *pFilename, MSelectionList &createdNodes );

	MStatus DoIt( const char *pFilename );

	bool m_bOptMeshOnly : 1;		// Only import meshes
	bool m_bOptSingleMesh : 1;		// Merge all meshes in a MDL into a single Maya mesh
	bool m_bOptVstInfo : 1;			// Group everything under a vstInfo node
	bool m_bOptImportSkeleton : 1;	// Import the skeleton
	bool m_bOptImportMesh : 1;		// Import the mesh
	bool m_bOptEngineSpace : 1;		// Import data in engine space
	bool m_bOptNormals : 1;			// Set normals on mesh
	bool m_bOptEdgeHardness : 1;	// Set edge hard/softness data
	int m_nOptLod;					// Import the specified LOD only, -2 means root LOD, -1 means all LODs, otherwise the LOD that matches, or all if no match
	int m_nOptSkin;					// Import the specified Skin only, -1 means all skins, otherwise the skin that matches or all if no match
	MStringArray m_optRemovePrefix;	// A list of prefixes to remove on import

protected:
	void Init();

	static MDLHandle_t GetMDLHandle( const char *pFilename );

	MObject CreateVstInfo( const char *pModelName, MSelectionList &createdNodes );

	static MStatus AddDagMObject( const MObject &dagObj, MSelectionList &createdNodes );

	void ImportBones( MDLHandle_t mdlHandle, const MObject &parentObj, MObjectArray &mayaBones, MSelectionList &createdNodes );

	static MStatus ApplyCompDefaultShader( MObject &geoObj, ValveMaya::CUndo &undo );

	static MObject FindOrCreateFileObj( ValveMaya::CUndo &undo, const MString &materialPath, MSelectionList &createdNodes );

	MStatus AssignShadingGroup(
		ValveMaya::CUndo &undo,
		const MDagPath &meshDagPath,
		MIntArray &faceList,
		const MStringArray &materialPaths,
		MSelectionList &createdList ) const;

	void ImportMeshes( MDLHandle_t mdlHandle, MObject parentObj, MSelectionList &createdNodes );

	bool CalcOrientationMat( studiohdr_t* pHdr, MMatrix &m ) const;

	void EngineToMaya( studiohdr_t *pHdr, MVectorArray &normalArray ) const;

	void EngineToMaya( studiohdr_t *pHdr, MFloatPointArray &vertexArray ) const;

	MString GetBoneName( MString boneName ) const;

	ValveMaya::CUndo &m_undo;
	ValveMaya::CUndo m_tmpUndo;
};

}
#endif // MDLIMPORT_H