//====== Copyright © 1996-2005, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#ifndef DMEANIMATIONSET_H
#define DMEANIMATIONSET_H
#ifdef _WIN32
#pragma once
#endif

#include "datamodel/dmelement.h"
#include "datamodel/dmattribute.h"
#include "datamodel/dmattributevar.h"
#include "movieobjects/dmephonememapping.h"
#include "movieobjects/proceduralpresets.h"
#include "movieobjects/dmecontrolgroup.h"
#include "tier1/utldict.h"

class CDmeDag;
class CDmeFilmClip;
class CDmeTransform;
class CDmeControlDisplaySet;
class CDmeRig;

//-----------------------------------------------------------------------------
// A preset is a list of values to be applied to named controls in the animation set
//-----------------------------------------------------------------------------
class CDmePreset : public CDmElement
{
	DEFINE_ELEMENT( CDmePreset, CDmElement );

public:
	CDmaElementArray< CDmElement > &GetControlValues();	
	const CDmaElementArray< CDmElement > &GetControlValues() const;

	CDmElement *FindControlValue( const char *pControlName );
	CDmElement *FindOrAddControlValue( const char *pControlName );
	void RemoveControlValue( const char *pControlName );
	bool IsReadOnly();
	void CopyControlValuesFrom( CDmePreset *pSource );

	// See the enumeration above
	void SetProceduralPresetType( int nType );
	bool IsProcedural() const;
	int GetProceduralPresetType() const;

private:
	int FindControlValueIndex( const char *pControlName );

	CDmaElementArray< CDmElement > m_ControlValues;
	CDmaVar< int > m_nProceduralType;
};


class CDmeProceduralPresetSettings : public CDmElement
{
	DEFINE_ELEMENT( CDmeProceduralPresetSettings, CDmElement );
public:
	
	float	GetJitterScale( DmAttributeType_t attType ) const;
	float	GetSmoothScale( DmAttributeType_t attType ) const;
	float	GetSharpenScale( DmAttributeType_t attType ) const;
	float	GetSoftenScale( DmAttributeType_t attType ) const;

	CDmaVar< float > m_flJitterScale;
	CDmaVar< float > m_flSmoothScale;
	CDmaVar< float > m_flSharpenScale;
	CDmaVar< float > m_flSoftenScale;

	CDmaVar< float > m_flJitterScaleVector;
	CDmaVar< float > m_flSmoothScaleVector;
	CDmaVar< float > m_flSharpenScaleVector;
	CDmaVar< float > m_flSoftenScaleVector;

	CDmaVar< int > m_nJitterIterations;
	CDmaVar< int > m_nSmoothIterations;
	CDmaVar< int > m_nSharpenIterations;
	CDmaVar< int > m_nSoftenIterations;

	CDmaTime m_staggerInterval;
};


class CDmeAnimationSet;
class CDmeCombinationOperator;

//-----------------------------------------------------------------------------
// A preset group is a list of presets, with shared visibility + readonly settings
//-----------------------------------------------------------------------------
class CDmePresetGroup : public CDmElement
{
	DEFINE_ELEMENT( CDmePresetGroup, CDmElement );

public:
	CDmaElementArray< CDmePreset > &GetPresets();			// raw access to the array
	const CDmaElementArray< CDmePreset > &GetPresets() const;
	CDmePreset *FindPreset( const char *pPresetName );
	CDmePreset *FindOrAddPreset( const char *pPresetName, int nProceduralType = PROCEDURAL_PRESET_NOT );
	bool RemovePreset( CDmePreset *pPreset );
	bool RemovePreset( const char *pPresetName );
	void MovePresetInFrontOf( CDmePreset *pPreset, CDmePreset *pInFrontOf );

	CDmaVar< bool > m_bIsVisible;
	CDmaVar< bool > m_bIsReadOnly;

	// Exports this preset group to a faceposer .txt expression file
	bool ExportToTXT( const char *pFilename, CDmeAnimationSet *pAnimationSet = NULL, CDmeCombinationOperator *pComboOp = NULL ) const;

	// Exports this preset group to a faceposer .vfe expression file
	bool ExportToVFE( const char *pFilename, CDmeAnimationSet *pAnimationSet = NULL, CDmeCombinationOperator *pComboOp = NULL ) const;

private:
	int FindPresetIndex( CDmePreset *pPreset );
	int FindPresetIndex( const char *pPresetName );

	CDmaElementArray< CDmePreset > m_Presets; // "presets"
};


//-----------------------------------------------------------------------------
// The main controlbox for controlling animation for a single model
//-----------------------------------------------------------------------------
class CDmeAnimationSet : public CDmElement
{
	DEFINE_ELEMENT( CDmeAnimationSet, CDmElement );

public:
	virtual void OnAttributeArrayElementAdded  ( CDmAttribute *pAttribute, int nFirstElem, int nLastElem );
	virtual void OnAttributeArrayElementRemoved( CDmAttribute *pAttribute, int nFirstElem, int nLastElem );

	CDmaElementArray< CDmElement > &GetControls();				// raw access to the array
	CDmaElementArray< CDmePresetGroup > &GetPresetGroups();		// raw access to the array
	CDmaElementArray< CDmePhonemeMapping > &GetPhonemeMap();	// raw access to the array
	CDmaElementArray< CDmeOperator > &GetOperators();			// raw access to the array

	const CDmaElementArray< CDmeControlDisplaySet > &GetDisplaySets() const;

	// Find the control display set with the specified name within the animation set.
	CDmeControlDisplaySet *FindControlDisplaySet( const char *pchName ) const;

	// Create a control display set with the specified name or return the existing one with the same name.
	CDmeControlDisplaySet *CreateControlDisplaySet( const char *pchName );

	// Remove and destroy the specified control display set.
	void DestroyControlDisplaySet( CDmeControlDisplaySet *pControlGroup );

	void RestoreDefaultPhonemeMap();
	CDmePhonemeMapping *FindMapping( const char *pRawPhoneme );

	// Control methods
	void		AddControl( CDmElement *pControl );
	void		RemoveControl( CDmElement *pControl );
	CDmElement *FindControl( const char *pControlName ) const;
	CDmElement *FindOrAddControl( const char *pControlName, bool transformControl );

	// Methods pertaining to preset groups
	CDmePresetGroup *FindPresetGroup( const char *pGroupName );
	CDmePresetGroup *FindOrAddPresetGroup( const char *pGroupName );
	bool RemovePresetGroup( CDmePresetGroup *pPresetGroup );
	bool RemovePresetGroup( const char *pGroupName );
	void MovePresetGroupInFrontOf( CDmePresetGroup *pPresetGroup, CDmePresetGroup *pInFrontOf );

	CDmePreset *FindOrAddPreset( const char *pGroupName, const char *pPresetName, int nProceduralType = PROCEDURAL_PRESET_NOT );
	bool RemovePreset( CDmePreset *pPreset );
	bool RemovePreset( const char *pPresetName );


	// Get the root selection group
	CDmeControlGroup *GetRootControlGroup();

	// Find the control group with the specified name.
	CDmeControlGroup *FindControlGroup( const char *pControlGroupName ) const;

	// Find the control group with the specified name or add it if does not exist
	CDmeControlGroup *FindOrAddControlGroup( CDmeControlGroup *pParentGroup, const char *pControlGroupName );
	
	// Get a linear list of all of the control selection groups in the animation set
	void BuildFlattenedGroupList( CUtlVector< CDmeControlGroup * >& list );

	// Find the control with the specified name, remove it from the group it belongs to and destroy it
	void RemoveControlFromGroups( char const *pchControlName, bool removeEmpty = false );
	
	// Find the control group associated with the specified dag node
	CDmeControlGroup *FindControlGroupForDag( const CDmeDag *pDag );

	// Find the dag node associated with the specified selection control group
	CDmeDag *FindDagByControlGroup( CDmeControlGroup *pGroup ) const;

	virtual void OnElementUnserialized();

	void CollectDagNodes( CUtlVector< CDmeDag* > &dagNodeList ) const;
	void CollectOperators( CUtlVector< DmElementHandle_t > &operators );
	void AddOperator( CDmeOperator *pOperator );
	void RemoveOperator( CDmeOperator *pOperator );

	void EnsureProceduralPresets();
	void UpdateTransformDefaults() const;

private:
	int FindPresetGroupIndex( CDmePresetGroup *pGroup );
	int FindPresetGroupIndex( const char *pGroupName );

	CDmaElementArray< CDmElement >			m_Controls;				// "controls"
	CDmaElementArray< CDmePresetGroup >		m_PresetGroups;			// "presetGroups"
	CDmaElementArray< CDmePhonemeMapping >	m_PhonemeMap;			// "phonememap"
	CDmaElementArray< CDmeOperator >		m_Operators;			// "operators"	
	CDmaElement< CDmeControlGroup >			m_RootControlGroup;		// "rootControlGroup"
	CDmaElementArray< CDmeControlDisplaySet >	m_DisplaySets;		// "displaySets"

	// Helper for searching for controls by name
	CUtlDict< DmElementHandle_t, int >		m_ControlNameMap;

	friend class CModelPresetGroupManager;
};

CDmeAnimationSet *FindAnimationSetForDag( CDmeDag *pDagNode );


//-----------------------------------------------------------------------------
// Utility class to migrate from traversing all animationsets within an animationsetgroup to a filmclip
//-----------------------------------------------------------------------------
class CAnimSetGroupAnimSetTraversal
{
public:
	CAnimSetGroupAnimSetTraversal( CDmeFilmClip *pFilmClip ) : m_pFilmClip( pFilmClip ), m_nIndex( 0 ) {}
	void Reset( CDmeFilmClip *pFilmClip ) { m_pFilmClip = pFilmClip; m_nIndex = 0; }

	bool IsValid();
	CDmeAnimationSet *Next();

private:
	CDmeFilmClip *m_pFilmClip;
	int m_nIndex;
};


//-----------------------------------------------------------------------------
// Utility class for finding the dependencies of a control with in the 
// animation set.
//-----------------------------------------------------------------------------
class CAnimSetControlDependencyMap
{
	public:

		// Add the controls of the specified animation set to the dependency map
		void AddAnimationSet( const CDmeAnimationSet* pAnimSet );

		// Get the list of controls which the specified control is dependent on.
		const CUtlVector< const CDmElement * > *GetControlDepndencies( const CDmElement *pControl ) const;


	private:


		struct DependencyList_t
		{
			const CDmElement				*m_pElement;
			CUtlVector< const CDmElement * > m_Dependencies;
		};

		DependencyList_t *FindDependencyList( const CDmElement* pElement );

		CUtlVector< DependencyList_t >					m_DependencyData;

};

#define MULTI_CONTROL_FORMAT_STRING "multi_%s"

typedef int ControlIndex_t;
ControlIndex_t FindComboOpControlIndexForAnimSetControl( CDmeCombinationOperator *pComboOp, const char *pControlName, bool *pIsMulti = NULL );


inline bool IsMonoControl( const CDmElement *pControl )
{
//	static UtlSymId_t sym = g_pDataModel->GetSymbol( "value" );
	return pControl->HasAttribute( "value" );
}

inline bool IsStereoControl( const CDmElement *pControl )
{
//	static UtlSymId_t sym = g_pDataModel->GetSymbol( "rightValue" );
	return pControl->HasAttribute( "rightValue" );
}

inline bool IsPositionControl( const CDmElement *pControl )
{
//	static UtlSymId_t sym = g_pDataModel->GetSymbol( "valuePosition" );
	return pControl->HasAttribute( "valuePosition" );
}

inline bool IsOrientationControl( const CDmElement *pControl )
{
//	static UtlSymId_t sym = g_pDataModel->GetSymbol( "valueOrientation" );
	return pControl->HasAttribute( "valueOrientation" );
}

inline bool IsTransformControl( const CDmElement *pControl )
{
	return IsPositionControl( pControl ) || IsOrientationControl( pControl );
}

template < class T > const T &GetControlDefaultValue( const CDmElement *pControl )
{
	if ( pControl )
	{
		if ( pControl->HasAttribute( "defaultValue", CDmAttributeInfo< T >::AttributeType() ) )
		{
			return pControl->GetValue< T >( "defaultValue" );
		}
	}

	static T value;
	CDmAttributeInfo< T >::SetDefaultValue( value );
	return value;
}


//-----------------------------------------------------------------------------
// Utility methods to convert between L/R and V/B
//-----------------------------------------------------------------------------
inline void ValueBalanceToLeftRight( float *pLeft, float *pRight, float flValue, float flBalance, float flDefaultValue )
{
	*pLeft  = ( flBalance <= 0.5f ) ? flValue : ( ( 1.0f - flBalance ) / 0.5f ) * ( flValue - flDefaultValue ) + flDefaultValue;
	*pRight = ( flBalance >= 0.5f ) ? flValue : (          flBalance   / 0.5f ) * ( flValue - flDefaultValue ) + flDefaultValue;
}


//-----------------------------------------------------------------------------
// A cache of preset groups to be associated with specific models
//-----------------------------------------------------------------------------
abstract_class IModelPresetGroupManager
{
public:
	virtual void AssociatePresetsWithFile( DmFileId_t fileId ) = 0;
	virtual void ApplyModelPresets( const char *pModelName, CDmeAnimationSet *pAnimationSet ) = 0;
};


extern IModelPresetGroupManager *g_pModelPresetGroupMgr;


#endif // DMEANIMATIONSET_H
