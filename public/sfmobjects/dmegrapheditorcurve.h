//====== Copyright © 1996-2009, Valve Corporation, All rights reserved. =======
//
// Declaration of CDmeGraphEditorState, a data model element which stores 
// the active state data for the graph editor. 
//
//=============================================================================

#ifndef DMEGRAPHEDITORCURVE_H
#define DMEGRAPHEDITORCURVE_H
#ifdef _WIN32
#pragma once
#endif

#include "movieobjects/dmechannel.h"
#include "datamodel/dmelement.h"

enum SelectionMode_t
{
	SELECT_SET,
	SELECT_ADD,
	SELECT_REMOVE,
	SELECT_TOGGLE,
};	

enum TangentOperation_t
{
	TANGENTS_FLAT,			// Tangents are modified so the value of the end points are equal to the key value
	TANGENTS_LINEAR,		// Tangents are modified so the endpoints are on the line between the key values
	TANGENTS_SPLINE,		// Tangents are modified so the that they are parallel to the line from the proceeding key to the next key
	TANGENTS_UNIFIED,		// Tangents are modified so both sides of the tangent lie on the same line
	TANGENTS_ISOMETRIC,		// Tangents are modified so both sides of the tangent are of equal length
};

class CDmeGraphEditorCurve;

//-----------------------------------------------------------------------------
// The CDmeCurveKey class represents a single key on a curve an hold 
// information about the position of the key and its tangents. The tangent
// values are stored as delta so they do not have to be updated when the value
// of the key changes.
//-----------------------------------------------------------------------------
class CDmeCurveKey : public CDmElement
{
	DEFINE_ELEMENT( CDmeCurveKey, CDmElement );

	enum KeyDirtyFlags_t
	{
		KEY_CLEAN		= 0,
		KEY_IN_DIRTY	= 1,
		KEY_OUT_DIRTY	= 2
	};

public:

	// Initialize the key with the specified time and value
	void Initialize( DmeTime_t time, float flValue, int nComponent );

	// Get a pointer to the curve to which the key belongs
	CDmeGraphEditorCurve *GetCurve() const;
	
	// Return the sort value for the two keys based on their times
	static int SortFunc( CDmeCurveKey * const *pKeyA, CDmeCurveKey * const *pKeyB );

	// Clear the selection state of the key and its tangents
	void ClearSelection();

	// Set the key tangents to be flat
	void SetTangentsFlat( const CDmeCurveKey *pPrevKey, const CDmeCurveKey *pNextKey, bool bRespectSelection );

	// Set the key tangents to be linear 
	void SetTangentsLinear( const CDmeCurveKey *pPrevKey, const CDmeCurveKey *pNextKey, bool bRespectSelection );

	// Set the key tangents using a spline method
	void SetTangentsSpline( const CDmeCurveKey *pPrevKey, const CDmeCurveKey *pNextKey, bool bRespectSelection );

	// Make both of the tangents of the key lie one the same line
	void SetTangentsUnified( bool bRespectSelection, float flUnitsPerSecond );

	// Make both of the tangents of the key be the same length
	void SetTangentsIsometric( bool bRespectSelection, float flUnitsPerSecond );


	void				SetSelected( bool bSelect )		{ m_Selected = bSelect;			}
	void				SetInSelected( bool bSelect )	{ m_InSelected = bSelect;		}
	void				SetOutSelected( bool bSelect )	{ m_OutSelected	= bSelect;		}
	void				SetKeyClean()					{ m_KeyDirtyFlags = KEY_CLEAN; 	}
	void				SetKeyInClean()					{ m_KeyDirtyFlags &= ~KEY_IN_DIRTY; }
	void				SetKeyOutClean()				{ m_KeyDirtyFlags &= ~KEY_OUT_DIRTY;}
	void				SetKeyInDirty()					{ m_KeyDirtyFlags |= KEY_IN_DIRTY;	}
	void				SetKeyOutDirty()				{ m_KeyDirtyFlags |= KEY_OUT_DIRTY;	}

	// Tangent manipulation
	void				SetInTime( DmeTime_t dt )		{ m_InTime = dt;				}
	void				SetInDelta( float flDelta )		{ m_InDelta = flDelta;			}
	void				SetOutTime( DmeTime_t dt )		{ m_OutTime = dt;				}
	void				SetOutDelta( float flDelta )	{ m_OutDelta = flDelta;			}

	// Accessors
	bool				IsSelected() const				{ return m_Selected;			}
	bool				InTangentSelected() const		{ return m_InSelected;			}
	bool				OutTangentSelected() const		{ return m_OutSelected;			}
	int					GetComponent() const			{ return m_Component;			}
	DmeTime_t			GetTime() const					{ return m_Time;				}
	float				GetValue() const				{ return m_Value;				}
	DmeTime_t			GetInTime() const				{ return m_InTime;				}
	float				GetInDelta() const				{ return m_InDelta;				}
	DmeTime_t			GetOutTime() const				{ return m_OutTime;				}
	float				GetOutDelta() const				{ return m_OutDelta;			}

	bool				IsInTangentValid() const		{ return ( m_InTime  != DMETIME_ZERO );				}
	bool				IsOutTangentValid() const		{ return ( m_OutTime != DMETIME_ZERO );				}
	bool				IsKeyDirty() const				{ return ( m_KeyDirtyFlags != KEY_CLEAN );			}
	bool				IsKeyInDirty() const			{ return ( m_KeyDirtyFlags & KEY_IN_DIRTY ) != 0;	}
	bool				IsKeyOutDirty() const			{ return ( m_KeyDirtyFlags & KEY_OUT_DIRTY ) != 0;	}

private:

	friend class CDmeGraphEditorCurve;	// GraphEditorCurve is a friend so that it may manipulate the key values

	// Key time and value manipulation, these functions are private as they are intended to be used 
	// only by the CDmeGraphEditorCurve to which the key belongs. This is because the curve needs 
	// to know when these values change, in particular the keys are stored ordered by time in the 
	// curve, so the change of key time may require re-ordering of the key list in the curve.
	void SetTime( DmeTime_t time )						{ m_Time = time;	}
	void SetValue( float value )						{ m_Value = value;	}

	// Save all of the current values of the key internally.
	void StoreCurrentValues();

	// Mark the previous values as being invalid
	void ClearPreviousValues()			{ m_bOldValuesValid = false; }

	// The old values are copied from the current values of the key by calling StoreCurrentValues(). These
	// are temporary values that are used to determine the delta values of operations. The following functions 
	// return the old values if they have been stored or the current values if the old values have not been stored.
	DmeTime_t GetPreviousTime()			{ return m_bOldValuesValid ? m_OldTime : m_Time; }
	float GetPreviousValue()			{ return m_bOldValuesValid ? m_OldValue : m_Value; }
	DmeTime_t GetPreviousInTime()		{ return m_bOldValuesValid ? m_OldInTime : m_InTime; }
	float GetPreviousInDelta()			{ return m_bOldValuesValid ? m_OldInDelta : m_InDelta; }
	DmeTime_t GetPreviousOutTime()		{ return m_bOldValuesValid ? m_OldOutTime : m_OutTime; }
	float GetPreviousOutDelta()			{ return m_bOldValuesValid ? m_OldOutDelta : m_OutDelta; }


	// Multi-selected tangent state, these will return true if the specified tangent is selected or just the key is selected
	bool InMultiSelected() const	{ return m_InSelected || ( m_Selected && !m_OutSelected ); }
	bool OutMultiSelected() const	{ return m_OutSelected || ( m_Selected && !m_InSelected ); }
	
	int						m_Component;		// Index of the component of the curve the key is associated with
	int						m_KeyDirtyFlags;	// Flags indicating if the key has been changed and on which side
	CDmaVar< bool >			m_Selected;			// "selected" : flag indicating if the key is currently selected 
	CDmaVar< bool >			m_InSelected;		// "inSelected" : flag indicating if the in tangent of the key is selected
	CDmaVar< bool >			m_OutSelected;		// "outSelected" : flag indicating if the out tangent of the key is selected
	CDmaVar< DmeTime_t >	m_Time;				// "time" : The time the key is located at		
	CDmaVar< float >		m_Value;			// "value" : The value of the curve at the point of the key
	CDmaVar< DmeTime_t >	m_InTime;			// "inTime" : The time length of the left tangent of the key
	CDmaVar< float >		m_InDelta;			// "inDelta" : The delta value of the left tangent of the key
	CDmaVar< DmeTime_t >	m_OutTime;			// "outTime" : The time length of the right tangent of the key
	CDmaVar< float >		m_OutDelta;			// "outDelta" : The delta value of the right tangent of the key

	bool					m_bOldValuesValid;	// Flag indicating if the set of old values have been stored and are valid
	DmeTime_t				m_OldTime;			// Previous time of the key
	float					m_OldValue;			// Previous value of the key 
	DmeTime_t				m_OldInTime;		// Previous time length of the in tangent
	float					m_OldInDelta;		// Previous delta value of the in tangent
	DmeTime_t				m_OldOutTime;		// Previous time length of the out tangent
	float					m_OldOutDelta;		// Previous delta value of the out tangent



};


//-----------------------------------------------------------------------------
// The CDmeEditCurve represents a channel which is being displayed for editing
// int the graph editor.
//-----------------------------------------------------------------------------
class CDmeGraphEditorCurve : public CDmElement
{
	DEFINE_ELEMENT( CDmeGraphEditorCurve, CDmElement );

	static const int MAX_COMPONENTS = LOG_MAX_COMPONENTS;

	struct SamplePoint_t
	{
		DmeTime_t	time;
		float		value;
	};

public:

	// Set the channel and components assigned to the curve and initialize the curve data.
	void Initialize( CDmeChannel *pChannel, DmeFramerate_t framerate );

	// Make sure all results of curve editing are applied to the log
	void Finalize();

	// Compute the tangents of the specified key
	void ComputeTangentsForKey( CDmeCurveKey *pKey ) const;

	// Set the tangents for the key to be the specified type
	void SetKeyTangents( CDmeCurveKey *pKey, TangentOperation_t tangentType, bool bRespectSelection, float flUnitsPerSecond ) const;

	// Add keys to the curve at the specified time for the specified components
	void AddKeysAtTime( DmeTime_t time, int nComponentFlags, bool bComputeTangents );

	// Remove all of keys at the specified time 
	bool RemoveKeysAtTime( DmeTime_t time );

	// Add a key to the curve at the specified time on the specified component
	void AddKeyAtTime( DmeTime_t time, int nComponent );

	// Set the value of the key at the specified time or create a new key at the time with the specified value
	CDmeCurveKey *SetKeyAtTime( DmeTime_t time, int nComponent, float flValue );

	// Set the position value of the key at the specified time or create a new key at the time with the specified value
	void SetKeyAtTime( DmeTime_t time, int nComponentFlags, const Vector &position );

	// Set the position value of the key at the specified time or create a new key at the time with the specified value
	void SetKeyAtTime( DmeTime_t time, int nComponentFlags, const Quaternion &orientation );

	// Set the position value of the key at the specified time or create a new key at the time with the specified value
	void SetKeyAtTime( DmeTime_t time, int nComponentFlags, const CDmAttribute *pAttr );

	// Remove a key from the specified component of the curve at the specified time
	bool RemoveKeyAtTime( DmeTime_t time, int nComponent );

	// Find the keys within the specified time range
	void FindKeysInTimeRange( CUtlVector< CDmeCurveKey * > &keyList, DmeTime_t startTime, DmeTime_t endTime, int nComponent );

	// Offset the specified keys by the specified about of time
	void OffsetKeyTimes( const CUtlVector< CDmeCurveKey * > &keyList, DmeTime_t timeDelta );
	
	// Move the specified key by the specified amount
	void MoveKeys( const CUtlVector< CDmeCurveKey * > &moveKeyList, DmeTime_t timeDelta, float flValueDelta, 
				   const DmeClipStack_t &localTimeClipStack, DmeFramerate_t framerate, float flValueScale, 
				   DmeTime_t timeScale, DmeTime_t cursorTime, bool bFrameSnap, bool bUnifiedTangents );

	// Scale the specified keys about the specified 
	void ScaleKeys( const CUtlVector< CDmeCurveKey * > &keyList, float flTimeScaleFactor, float flValueScaleFactor,
					DmeTime_t originTime, float flOriginValue, const DmeClipStack_t &localTimeClipStack, DmeFramerate_t framerate );

	// Delete the specified keys from the curve
	void DeleteKeys( const CUtlVector< CDmeCurveKey * > &keyList );

	// Build the keys from the log bookmarks
	void BuildKeysFromLog();

	// Update the edit layer for changes to the specified keys
	void UpdateEditLayer( DmeFramerate_t framerate, bool bEditLayerUndoable, bool bOffsetMode );

	// Flatten the layers of the edit log, overwriting the base log layer with the active edit layer
	void FlattenEditLog();

	// Get the range of values within the specified time range
	bool GetValueRangeForTime( DmeTime_t minTime, DmeTime_t maxTime, float &minValue, float &maxValue ) const;

	// Get the shot relative time of the specified key
	DmeTime_t GetKeyShotTime( int nKeyIndex, int nComponent ) const;

	// Get the shot relative time of the specified key
	DmeTime_t GetKeyShotTime( CDmeCurveKey *pKey ) const;

	// Get the shot relative time of the key and its tangents
	void GetKeyShotTimes( CDmeCurveKey *pKey, DmeTime_t &keyTime, DmeTime_t &inTime, DmeTime_t &outTime ) const;
	
	// Find the neighboring keys of the specified key
	int FindKeyNeighbors( const CDmeCurveKey *pKey, CDmeCurveKey *&pPreviousKey, CDmeCurveKey *&pNextKey ) const;

	// Build the clip stack for channel used by the the curve
	bool BuildClipStack( DmeClipStack_t *pClipStack, CDmeClip *pRoot, CDmeClip *pShot ) const;

	// Get the channels clip to which the channel of the curve belongs
	CDmeChannelsClip *GetChannelsClip() const;

	// Mark all components as not being visible
	void ClearComponents();
	
	// Add the specified components to the current set of components
	void UpdateComponents( unsigned int nComponents );

	// Get the flag specifying which components of the log are to be displayed.
	unsigned int GetComponentFlags() const;

	// Get the number of components in the curve
	int GetNumComponents() const;

	// Determine if the component specified by index is visible
	bool IsComponentVisible( int nComponentIndex ) const;

	// Get the value of the specified component of the edit log at the specified time
	float GetEditValue( DmeTime_t time, int nComponentIndex ) const;

	// Return true if the specified channel is the one in use by the curve
	bool IsCurveUsingChannel( const CDmeChannel *pChannel ) { return m_Channel == pChannel; }

	// Accessors
	CDmeChannel			*GetChannel() const							{ return m_Channel;								}
	const CDmeLog		*GetEditLog() const							{ return m_EditLog;								}
	const CDmeCurveKey	*GetKey( int nIndex, int nComponent ) const	{ return m_KeyList[ nComponent ][ nIndex ];		}
	CDmeCurveKey		*GetKey( int nIndex, int nComponent )		{ return m_KeyList[ nComponent ][ nIndex ];		}
	int					GetNumKeys( int nComponent ) const			{ return m_KeyList[ nComponent ].Count();		}
	bool				IsVisibleX() const							{ return GetValue< bool >( "xVisible", false );	}
	bool				IsVisibleY() const							{ return GetValue< bool >( "yVisible", false );	}
	bool				IsVisibleZ() const							{ return GetValue< bool >( "zVisible", false );	}

		
private:


	// Find the key on the specified component at the specified time
	int FindKeyAtLocalTime( DmeTime_t localTime, int nComponent ) const;

	// Find the index of the specified key
	int FindKeyIndex( const CDmeCurveKey *pKey ) const;

	// Create a key at the specified time, with the specified value.
	CDmeCurveKey *CreateKey( DmeTime_t time, float flValue, int nComponent, bool bRecomputeNeighbors );

	// Remove the specified key from the curve
	void RemoveKey( int nKeyIndex, int nComponent );

	// Compute the tangents for the curve segment between the two keys
	void ComputeKeyTangentsForSegment( CDmeCurveKey *pStartKey, CDmeCurveKey *pEndKey ) const;

	// Update the key list so that all keys are valid and in order
	void FixupKeyList( const CUtlVector< CDmeCurveKey * > &editKeyList );

	// Update the base log from the edit log. 
	void UpdateBaseLog( bool bUseEditLayer );

	// Update the edit layer for changes to the specified keys
	template < typename T >
	void UpdateEditLayer( CDmeTypedLog< T > *pEditLog, DmeFramerate_t framerate, bool bEditLayerUndoable, bool bOffsetMode );

	// Generate samples for the curve between two keys and write them into the edit layer
	template < typename T >
	void GenerateCurveSamples( const CDmeCurveKey *pKeyA, const CDmeCurveKey *pKeyB, CUtlVector< DmeTime_t > &sampleTimes, CUtlVector< T > &sampleValues, int nComponent, const CDmeTypedLogLayer< T > *pBaseLayer, int &nLayerKeyIndex, DmeFramerate_t sampleRate ) const;

	// Generate sample values for the specified component using the provided sample points
	template < typename T >
	void GenerateSampleValues( const CUtlVector< Vector2D > &points, const CUtlVector< DmeTime_t > &pointTimes, CUtlVector< DmeTime_t > &sampleTimes, CUtlVector< T > &sampleValues, int nComponent, const CDmeTypedLogLayer< T > *pBaseLayer, int &nLayerKeyIndex, DmeFramerate_t sampleRate ) const;

	// Get the range of values within the specified time range for the specified log 
	template < typename T >
	bool GetValueRangeForTime( CDmeTypedLog< T > *pEditLog, DmeTime_t minTime, DmeTime_t maxTime, float &minValue, float &maxValue ) const;

	// Update the log bookmarks to match the keys 
	void UpdateLogBookmarks() const;

	// Initialize the edit log.
	void InitializeEditLog( DmeFramerate_t framerate );

private:

	CDmaElement< CDmeChannel >			m_Channel;	// "channel" : The channel associated with the curve	
	CDmaElement< CDmeLog >				m_EditLog;	// "editLog" : Log that will be used for editing, for quaternions this is the log of Euler angles. 
	CDmaElementArray< CDmeCurveKey >	m_KeyList[ MAX_COMPONENTS ]; // "keyList" : List of keys on the curve

	CDmeLogLayer						*m_pEditLayer;
};

// Quaternion <==> Euler conversion utilities.
void QuaternionToEuler( const Quaternion &q, Vector &rotation, Vector &absRotation );
void EulerToQuaternion( const Vector &euler, Quaternion &quat );
bool ConvertLogEulerToQuaternion( const CDmeVector3LogLayer *pEulerLayer, CDmeQuaternionLogLayer *pQuatLayer );
bool ConvertLogQuaterionToEuler( const CDmeQuaternionLogLayer *pQuatLayer, CDmeVector3LogLayer *pEulerLayer, DmeFramerate_t sampleRate );



#endif // DMEGRAPHEDITORCURVE_H
