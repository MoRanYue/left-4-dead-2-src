//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#ifndef TYPEDLOG_H
#define TYPEDLOG_H

#ifdef _WIN32
#pragma once
#endif


#include "tier1/utlvector.h"
#include "tier1/timeutils.h"

class CDmxElement; 
class CDmxAttribute;

template< class T >
class CTypedLog
{
public:
	//CTypedLog();
	//~CTypedLog();

	bool Unserialize( CDmxElement *pElement );
	void GetValue( DmeTime_t time, T *pOutValue );

	bool IsEmpty()
	{
		return ( m_values.Count() == 0 );
	}

private:
	bool UnSerializeValues( CDmxAttribute *pLogValues, CDmxAttribute *pLogTimes );
	int GetValueForTime( DmeTime_t time );

	CUtlVector< T > m_values;
	CUtlVector< DmeTime_t > m_times;
	float m_fAnimationRateMultiplier;
	bool m_bLoop;
};










#endif // COLORLOG_H
