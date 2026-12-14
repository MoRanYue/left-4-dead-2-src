//===== Copyright © 1996-2007, Valve Corporation, All rights reserved. ======//
//
// $Header: $
// $NoKeywords: $
//
// SOA container
//===========================================================================//

#include "utlsoacontainer.h"
#include <stdio.h>
#include <stdarg.h>
#include <ctype.h>
#include <stdlib.h>
#include <limits.h>


// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static size_t s_DataTypeByteSize[]= {
	sizeof( float ),
	3 * sizeof( float ),
	sizeof( int ),
	sizeof( void * ),
};

static fltx4 s_ZeroFields[3];

void CSOAContainer::Purge( void )
{
	if ( m_pDataMemory )
		MemAlloc_FreeAligned( m_pDataMemory );
	Init();
}

CSOAContainer::~CSOAContainer( void )
{
	Purge();
}

size_t CSOAContainer::ElementSize( void ) const
{
	size_t nRet = 0;
	if ( m_nFieldPresentMask )
		for( int i = 0; i < MAX_SOA_FIELDS; i++ )
		{
			if ( m_nDataType[i] != ATTRDATATYPE_NONE )
				nRet += s_DataTypeByteSize[m_nDataType[i]];
		}
	return nRet;
}

CSOAContainer::CSOAContainer( int nCols, int nRows, ... )
{
	Init();
	va_list args;
	va_start( args, nRows );
	for(;;)
	{
		int nFieldNumber = va_arg( args, int );
		if ( nFieldNumber == -1 )
			break;
		EAttributeDataType nDataType = (EAttributeDataType)va_arg( args, int );
		SetAttributeType( nFieldNumber, nDataType );
	}
	AllocateData( nCols, nRows );
	
}

void CSOAContainer::AllocateData( int nNCols, int nNRows, int nSlices )
{
	m_nColumns = nNCols;
	m_nRows = nNRows;
	m_nSlices = nSlices;

	m_nPaddedColumns = ( 3 + nNCols ) & ~3;							// pad up for sse
	m_nNumQuadsPerRow = ( m_nPaddedColumns >> 2 );

	int nElementSize = ElementSize();

	if ( nElementSize )
	{
		m_pDataMemory = reinterpret_cast<uint8 *> (
			MemAlloc_AllocAligned( nElementSize * m_nPaddedColumns * m_nRows * nSlices, 16 ) );
	}
	// now, fill in strides and pointers
	uint8 *pBasePtr = m_pDataMemory;
	for( int i = 0; i < MAX_SOA_FIELDS; i++ )
	{
		if ( m_nFieldPresentMask & ( 1 << i ) )
		{
			m_pAttributePtrs[i] = pBasePtr;
			m_nStrideInBytes[i] = s_DataTypeByteSize[m_nDataType[i]];
			m_nRowStrideInBytes[i] = m_nPaddedColumns * m_nStrideInBytes[i];
			m_nSliceStrideInBytes[i] = m_nRowStrideInBytes[i] * m_nRows;
			pBasePtr += m_nRowStrideInBytes[i] * m_nRows * m_nSlices;
		}
		else
		{
			m_pAttributePtrs[i] = reinterpret_cast<uint8 *>( s_ZeroFields );
			m_nStrideInBytes[i] = 0;
			m_nRowStrideInBytes[i] = 0;
			m_nSliceStrideInBytes[i] = 0;
		}
	}
}

void CSOAContainer::CopyAttrFrom( CSOAContainer const &other, int nAttributeIdx )
{
	Assert( other.NumRows() == NumRows() );
	Assert( other.NumCols() == NumCols() );
	Assert( other.NumSlices() == NumSlices() );
	Assert( m_nDataType[nAttributeIdx] == other.m_nDataType[nAttributeIdx] );
	size_t nTotalAttrSize = m_nRowStrideInBytes[nAttributeIdx] * NumRows() * NumSlices();
	memcpy( m_pAttributePtrs[nAttributeIdx], other.m_pAttributePtrs[nAttributeIdx], nTotalAttrSize );
}


void CSOAContainer::CopyAttrToAttr( int nSrcAttributeIndex, int nDestAttributeIndex)
{
	Assert( m_nDataType[nSrcAttributeIndex] == m_nDataType[nDestAttributeIndex] );
	size_t nTotalAttrSize = m_nRowStrideInBytes[nSrcAttributeIndex] * NumRows() * NumSlices();
	memcpy( m_pAttributePtrs[nDestAttributeIndex], m_pAttributePtrs[nSrcAttributeIndex], nTotalAttrSize );
}

void CSOAContainer::PackScalarAttributesToVectorAttribute( CSOAContainer *pInput,
														   int nVecAttributeOut,
														   int nScalarAttributeX,
														   int nScalarAttributeY,
														   int nScalarAttributeZ )
{
	AssertDataType( nVecAttributeOut, ATTRDATATYPE_4V );
	pInput->AssertDataType( nScalarAttributeX, ATTRDATATYPE_FLOAT );
	pInput->AssertDataType( nScalarAttributeY, ATTRDATATYPE_FLOAT );
	pInput->AssertDataType( nScalarAttributeZ, ATTRDATATYPE_FLOAT );

	FourVectors *pOut = RowPtr<FourVectors>( nVecAttributeOut, 0 );
	fltx4 *pInX = pInput->RowPtr<fltx4>( nScalarAttributeX, 0 );
	fltx4 *pInY = pInput->RowPtr<fltx4>( nScalarAttributeY, 0 );
	fltx4 *pInZ = pInput->RowPtr<fltx4>( nScalarAttributeZ, 0 );
	size_t nRowToRowStride = RowToRowStep( nVecAttributeOut ) / sizeof( FourVectors );
	size_t nRowToRowStrideX = pInput->RowToRowStep( nScalarAttributeX ) / sizeof( fltx4 );
	size_t nRowToRowStrideY = pInput->RowToRowStep( nScalarAttributeY ) / sizeof( fltx4 );
	size_t nRowToRowStrideZ = pInput->RowToRowStep( nScalarAttributeZ ) / sizeof( fltx4 );
	int nRowCtr = NumRows() * NumSlices();
	do
	{
		int nColCtr = NumQuadsPerRow();
		do
		{
			pOut->x = *( pInX++ );
			pOut->y = *( pInY++ );
			pOut->z = *( pInZ++ );
			pOut++;
		} while ( --nColCtr );
		pOut += nRowToRowStride;
		pInX += nRowToRowStrideX;
		pInY += nRowToRowStrideY;
		pInZ += nRowToRowStrideZ;
	} while ( --nRowCtr );
}



void CSOAContainer::MultiplyVectorAttribute( CSOAContainer *pInput, int nAttributeIn,
											 Vector const &vecScalar, 
											 int nAttributeOut )
{
	Assert( pInput->NumCols() == NumCols() );
	Assert( pInput->NumRows() == NumRows() );
	FourVectors v4Scale;
	v4Scale.DuplicateVector( vecScalar );
	pInput->AssertDataType( nAttributeIn, ATTRDATATYPE_4V );
	AssertDataType( nAttributeOut, ATTRDATATYPE_4V );
	size_t nRowToRowStride = pInput->RowToRowStep( nAttributeIn ) / sizeof( FourVectors );
	size_t nRowToRowStrideOut = RowToRowStep( nAttributeOut ) / sizeof( FourVectors );
	int nRowCtr = NumRows() * NumSlices();
	FourVectors const *pIn = pInput->RowPtr<FourVectors>( nAttributeIn, 0 );
	FourVectors *pOut = RowPtr<FourVectors>( nAttributeOut, 0 );
	do
	{
		int nColCtr = NumQuadsPerRow();
		do
		{
			FourVectors v4In = *( pIn++ );
			v4In *= v4Scale;
			*(pOut++) = v4In;
		} while ( --nColCtr );
		pOut += nRowToRowStrideOut;
		pIn += nRowToRowStride;
	} while ( --nRowCtr );
}

void CSOAContainer::RandomizeAttribute( int nAttr, float flMin, float flMax ) const
{
	AssertDataType( nAttr, ATTRDATATYPE_FLOAT );
	fltx4 *pOut = RowPtr<fltx4>( nAttr, 0 );
	size_t nRowToRowStride = RowToRowStep( nAttr ) / sizeof( fltx4 );
	int nContext = GetSIMDRandContext();
	int nRowCtr = NumRows() * NumSlices();
	fltx4 fl4Min = ReplicateX4( flMin );
	fltx4 fl4Domain = ReplicateX4( flMin - flMin );
	do
	{
		int nColCtr = NumQuadsPerRow();
		do
		{
			*(pOut++) = AddSIMD( fl4Min, MulSIMD( fl4Domain, RandSIMD( nContext ) ) );
		} while ( --nColCtr );
		pOut += nRowToRowStride;
	} while ( --nRowCtr );
	ReleaseSIMDRandContext( nContext );

}


void CSOAContainer::FillAttrWithInterpolatedValues( int nAttr, float flValue00, float flValue10, float flValue01, float flValue11 ) const
{
	float ooWidth = 1.0 / ( NumCols() - 1 );
	float ooHeight = 1.0 / ( NumRows() - 1 );
	float flYDelta0 = ooHeight * ( flValue01 - flValue00 );
	float flYDelta1 = ooHeight * ( flValue11 - flValue10 );
	int nRowCtr = NumRows();
	fltx4 *pOut = RowPtr<fltx4>( nAttr, 0 );
	size_t nRowToRowStride = RowToRowStep( nAttr ) / sizeof( fltx4 );
	do
	{
		float flXDelta = ooWidth * ( flValue10 - flValue00 );
		fltx4 fl4Value;
		SubFloat( fl4Value, 0 ) = flValue00;
		SubFloat( fl4Value, 1 ) = flValue00 + flXDelta;
		SubFloat( fl4Value, 2 ) = flValue00 + flXDelta + flXDelta;
		SubFloat( fl4Value, 3 ) = flValue00 + flXDelta + flXDelta + flXDelta;
		fltx4 fl4XDelta = ReplicateX4( flXDelta * 4.0 );
		int nColCtr = NumQuadsPerRow();
		do
		{
			*( pOut++ ) = fl4Value;
			fl4Value = AddSIMD( fl4Value, fl4XDelta );
		} while( --nColCtr );
		pOut += nRowToRowStride;
		flValue00 += flYDelta0;
		flValue10 += flYDelta1;
	} while ( --nRowCtr );

}

void CSOAContainer::FillAttrWithInterpolatedValues( int nAttr, Vector vecValue00, Vector vecValue10, Vector const &vecValue01, Vector const &vecValue11 ) const
{
	float ooWidth = 1.0 / ( NumCols() - 1 );
	float ooHeight = 1.0 / ( NumRows() - 1 );
	Vector vecYDelta0 = ooHeight * ( vecValue01 - vecValue00 );
	Vector vecYDelta1 = ooHeight * ( vecValue11 - vecValue10 );
	int nRowCtr = NumRows();
	FourVectors *pOut = RowPtr<FourVectors>( nAttr, 0 );
	size_t nRowToRowStride = RowToRowStep( nAttr ) / sizeof( FourVectors );
	do
	{
		Vector vecXDelta = ooWidth * ( vecValue10 - vecValue00 );
		FourVectors v4Value;
		v4Value.LoadAndSwizzle( vecValue00, vecValue00 + vecXDelta, 
								vecValue00 + vecXDelta + vecXDelta, vecValue00 + vecXDelta + vecXDelta + vecXDelta );
		FourVectors v4XDelta;
		v4XDelta.DuplicateVector( vecXDelta * 4.0 );
		int nColCtr = NumQuadsPerRow();
		do
		{
			*( pOut++ ) = v4Value;
			v4Value += v4XDelta;
		} while( --nColCtr );
		pOut += nRowToRowStride;
		vecValue00 += vecYDelta0;
		vecValue10 += vecYDelta1;
	} while ( --nRowCtr );
	
}

void CSOAContainer::FillAttr( int nAttr, Vector const &vecValue )
{
	FourVectors v4Fill;
	v4Fill.DuplicateVector( vecValue );
	AssertDataType( nAttr, ATTRDATATYPE_4V );
	FourVectors *pOut = RowPtr<FourVectors>( nAttr, 0 );
	size_t nRowToRowStride = RowToRowStep( nAttr ) / sizeof( FourVectors );
	int nRowCtr = NumRows() * NumSlices();
	do
	{
		int nColCtr = NumQuadsPerRow();
		do
		{
			*(pOut++) = v4Fill;
		} while ( --nColCtr );
		pOut += nRowToRowStride;
	} while ( --nRowCtr );
}

void CSOAContainer::MulAttr( CSOAContainer const &src, int nSrcAttr, int nDestAttr )
{
	AssertDataType( nDestAttr, ATTRDATATYPE_4V );
	src.AssertDataType( nSrcAttr, ATTRDATATYPE_4V );
	FourVectors *pOut = RowPtr<FourVectors>( nDestAttr, 0 );
	FourVectors *pIn = src.RowPtr<FourVectors>( nSrcAttr, 0 );
	size_t nSrcRowToRowStride = src.RowToRowStep( nSrcAttr ) / sizeof( FourVectors );
	size_t nRowToRowStride = RowToRowStep( nDestAttr ) / sizeof( FourVectors );
	int nRowCtr = NumRows() * NumSlices();
	do
	{
		int nColCtr = NumQuadsPerRow();
		do
		{
			FourVectors rslt = *( pIn++ );
			rslt *= *pOut;
			*(pOut++) = rslt;
		} while ( --nColCtr );
		pOut += nRowToRowStride;
		pIn += nSrcRowToRowStride;
	} while ( --nRowCtr );
}

enum EResampleHorzMode {
	HMODE_DOWNSAMPLE_4X,
	HMODE_DOWNSAMPLE_2X,
	HMODE_DOWNSAMPLE_1X,
};


template<EResampleHorzMode M, class T> void ResampleAttributeInternal( CSOAContainer &src, CSOAContainer &dst, int nAttr )
{
	// we'll just point sample in rows + slices. Within a row, we need do do simd expand/no-expand
	for( int s = 0; s < dst.NumSlices(); s++ )
	{
		int srcs = RemapVal( s, 0, dst.NumSlices() - 1, 0, src.NumSlices() - 1 );
		for( int r = 0; r < dst.NumRows(); r++ )
		{
			int srcr = RemapVal( r, 0, dst.NumRows() - 1, 0, src.NumRows() - 1 );
			T *pSrc = src.RowPtr<T>( nAttr, srcr, srcs );
			T *pDest = dst.RowPtr<T>( nAttr, r, s );
			int n = dst.NumQuadsPerRow();
			if ( M == HMODE_DOWNSAMPLE_4X )
			{
				do
				{
					*( pDest++ ) = Compress4SIMD( pSrc[0], pSrc[1], pSrc[2], pSrc[3] );
					pSrc += 4;
				} while( --n );
			}
			if ( M == HMODE_DOWNSAMPLE_2X )
			{
				do
				{
					*( pDest++ ) = CompressSIMD( pSrc[0], pSrc[1] );
					pSrc += 2;
				} while( --n );
			}
			if ( M == HMODE_DOWNSAMPLE_1X )
			{
				memcpy( pDest, pSrc, n * sizeof( T ) );
			}
		}
	}
}

template<class T> void ResampleAttributeInternalDType( CSOAContainer &src, CSOAContainer &dst, int nAttr )
{
	int nSrcW = src.NumCols();
	int nDstW = dst.NumCols();
	if ( nSrcW == nDstW )
	{
		ResampleAttributeInternal<HMODE_DOWNSAMPLE_1X, T>( src, dst, nAttr );
	}
	else
	{
		if ( nSrcW == ( nDstW << 2 ) )
		{
			ResampleAttributeInternal<HMODE_DOWNSAMPLE_4X, T>( src, dst, nAttr );
		}
		else
		{
			if ( nSrcW == ( nDstW << 1 ) )
			{
				ResampleAttributeInternal<HMODE_DOWNSAMPLE_2X, T>( src, dst, nAttr );
			}
		}
	}
}

void CSOAContainer::ResampleAttribute( CSOAContainer &src, int nAttr )
{
	if ( m_nDataType[nAttr] == ATTRDATATYPE_FLOAT )
	{
		ResampleAttributeInternalDType<fltx4>( src, *this, nAttr );
	}
	else
	{
		if ( m_nDataType[nAttr] == ATTRDATATYPE_4V )
		{
			ResampleAttributeInternalDType<FourVectors>( src, *this, nAttr );
		}
	}

}
