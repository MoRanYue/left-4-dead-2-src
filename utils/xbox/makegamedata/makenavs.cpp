//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: Conversion for Left4Dead NavMesh files.
//
//=====================================================================================//

#include "MakeGameData.h"

#define countof( x ) ( sizeof( x )/sizeof( ( x )[0] ) )

// INCLUDE: NAV.H
#define NAV_MAGIC_NUMBER	0xFEEDFACE

// INCLUDE: NAV.H
// enum NavDirType
#define NUM_DIRECTIONS 4	// N,E,S,W

// INCLUDE: NAV.H
// enum NavCornerType
#define NUM_CORNERS	4		// NW, NE, SE, SW

// INCLUDE: NAV_FILE.CPP => NavCurrentVersion

#define MIN_NAV_VERSION 11
#define MAX_NAV_VERSION 16

#define MIN_SUB_VERSION 10
#define MAX_SUB_VERSION 14

// INCLUDE: NAV_AREA.H
#define MAX_NAV_TEAMS 2

// INCLUDE: TerrorNav.H
// enum SpawnAttributeType
#define SPAWN_GENERATOR 0x00000008

// INCLUDE: NAV_LADDER.H
// enum LadderDirectionType
#define NUM_LADDER_DIRECTIONS 2	// UP,DOWN

//-----------------------------------------------------------------------------

#define COPY4( source,target ) \
	{ \
		unsigned b4 = source.GetUnsignedInt(); \
		target.PutUnsignedInt( b4 ); \
	}
#define COPY2( source,target ) \
	{ \
		unsigned short b2 = source.GetUnsignedShort(); \
		target.PutUnsignedShort( b2 ); \
	}
#define COPY1( source,target ) \
	{ \
		unsigned char b1 = source.GetUnsignedChar(); \
		target.PutUnsignedChar( b1 ); \
	}

bool ProcessDwords( CUtlBuffer& source, CUtlBuffer& target, unsigned count )
{
	if ( count == 0 )
	{
		return true;
	}
	unsigned list[64];
	Assert( count <= countof( list ) );
	source.Get( list,count*4 );
	if ( source.IsValid() )
	{
		for ( unsigned i=0; i<count; i++ )
		{
			target.PutUnsignedInt( list[i] );
		}
		return true;
	}
	return false;
}

//-----------------------------------------------------------------------------

bool ProcessBaseDirectory( CUtlBuffer& source, CUtlBuffer& target, int version )
{
	unsigned short count = source.GetUnsignedShort();
	target.PutUnsignedShort( count );

	char buffer[256];
	for ( int i=0; i<count; i++ )
	{
		unsigned short len = source.GetUnsignedShort();
		target.PutUnsignedShort( len );
		Assert( len < sizeof( buffer ) );
		source.Get( buffer,len );
		target.Put( buffer,len );
	}

	return source.IsValid();
}

bool ProcessPlaceDirectory( CUtlBuffer& source, CUtlBuffer& target, int version )
{
	ProcessBaseDirectory( source,target,version );

	if ( version > 11 )
	{
		// m_hasUnnamedAreas
		unsigned char flag = source.GetUnsignedChar();
		target.PutUnsignedChar( flag );
	}

	return source.IsValid();
}

//-----------------------------------------------------------------------------

bool ProcessLadders( CUtlBuffer& source, CUtlBuffer& target, unsigned version )
{
	Assert( version >= 6 );
	unsigned count = source.GetUnsignedInt();
	target.PutUnsignedInt( count );
	for ( unsigned i=0; i<count; i++ )
	{
		// unsigned id
		// float width
		// float top x,y,z
		// float bot x,y,z
		// float length
		// unsigned dir
		ProcessDwords( source,target,1+1+3+3+1+1 );

		Assert( version != 6 );
		//bool isDangling = source.GetBool();

		// unsigned topForward
		// unsigned topLeft
		// unsigned topRight
		// unsigned topBehind
		// unsigned bottomArea
		ProcessDwords( source,target,5 );
	}
	return source.IsValid();
}

bool ProcessCustomData( CUtlBuffer& source, CUtlBuffer& target, unsigned subVersion )
{
	if ( subVersion >= 7 )
	{
		// float range
		COPY4( source,target );
	}
	return source.IsValid();
}

bool ProcessCustomDataPreArea( CUtlBuffer& source, CUtlBuffer& target, unsigned version, unsigned subVersion )
{
	if ( subVersion >= 12 ) 
	{
		//default population
		char tempString[512];
		source.GetString( tempString,511 );
		target.PutString( tempString );
	}

	if ( subVersion >= 8 )
	{
		// fogPlaceDirectory
		ProcessBaseDirectory( source,target, version );
	}
	return source.IsValid();
}

bool ProcessNavArea( CUtlBuffer& source, CUtlBuffer& target, unsigned version, unsigned subVersion )
{
	unsigned id = source.GetUnsignedInt();
	target.PutUnsignedInt( id );

	if( version <= 8 )
	{
		unsigned char flags = source.GetUnsignedChar();
		target.PutUnsignedChar( flags );
	}
	else if( version < 13 )
	{
		unsigned short flags = source.GetUnsignedShort();
		target.PutUnsignedShort( flags );
	}
	else
	{
		int flags = source.GetInt();
		target.PutInt( flags );
	}

	// extent, neZ, swZ
	bool res = ProcessDwords( source,target,6+2 );
	Assert( res );

	// connections to adjacent areas
	for ( int i=0; i<NUM_DIRECTIONS; i++ )
	{
		unsigned count = source.GetUnsignedInt();
		target.PutUnsignedInt( count );
		res = ProcessDwords( source,target,count );
		Assert( res );
	}

	// load HidingSpot objects for this area
	unsigned char spotCount = source.GetUnsignedChar();
	target.PutUnsignedChar( spotCount );
	Assert( version != 1 );
	for ( unsigned i=0; i<spotCount; i++ )
	{
		// unsigned id
		// float pos x,y,z
		ProcessDwords( source,target,1+3 );
		// byte flags
		COPY1( source,target );
	}

	if ( version < 15 )
	{
		// load approach area info
		unsigned char approachCount = source.GetUnsignedChar();
		target.PutUnsignedChar( approachCount );
		for ( unsigned i=0; i<approachCount; i++ )
		{
			COPY4( source,target ); // hereId
			COPY4( source,target ); // prevId
			COPY1( source,target ); // prevHow
			COPY4( source,target ); // nextId
			COPY1( source,target ); // nextHow
		}
	}

	// load encounter paths for this area
	Assert( version >= 3 );
	unsigned int pathCount = source.GetUnsignedInt();
	target.PutUnsignedInt( pathCount );
	for ( unsigned i=0; i<pathCount; i++ )
	{
		// from.Id
		COPY4( source,target );
		// from.Dir
		COPY1( source,target );
		// to.Id
		COPY4( source,target );
		// to.Dir
		COPY1( source,target );

		// read list of spots along this path
		unsigned char spotCount = source.GetUnsignedChar();
		target.PutUnsignedChar( spotCount );
		if ( spotCount > 0 )
		{
			for ( unsigned z=0; z<spotCount; z++ )
			{
				// order.id
				COPY4( source,target );
				// order.t
				COPY1( source,target );
			}
		}
	}
	Assert( source.IsValid() );

	// load Place data
	Assert( version >= 5 );
	COPY2( source,target ); // entry

	// load ladder data
	Assert( version >= 7 );
	for ( int dir=0; dir<NUM_LADDER_DIRECTIONS; dir++ )
	{
		unsigned ladderCount = source.GetUnsignedInt();
		target.PutUnsignedInt( ladderCount );
		// connect.id
		ProcessDwords( source,target, ladderCount );
	}

	if ( version >= 8 )
	{
		// load earliest occupy times ( float )
		res = ProcessDwords( source,target,MAX_NAV_TEAMS );
		Assert( res );
	}

	if ( version >= 11 )
	{
		// load light intensity
		ProcessDwords( source,target,NUM_CORNERS );
	}

	return source.IsValid();
}

bool ProcessAreas( CUtlBuffer& source, CUtlBuffer& target, unsigned version, unsigned subVersion )
{
	ProcessCustomDataPreArea( source,target,version,subVersion );

	// number of areas
	unsigned count = source.GetUnsignedInt();
	target.PutUnsignedInt( count );

	for ( unsigned i=0; i<count; i++ )
	{
		bool ok = ProcessNavArea( source,target,version,subVersion );
		if ( !ok )
		{
			return false;
		}

		// TerrorNavArea
		Assert( subVersion > 9 );

		unsigned spawnAttribs = source.GetUnsignedInt();
		target.PutUnsignedInt( spawnAttribs );

		// unsigned navAttribs
		if( subVersion < 13 )
		{
			COPY4( source,target );
		}

		// unsigned short fogEntry
		COPY2( source,target )

		if ( spawnAttribs & SPAWN_GENERATOR )
		{
			// obsolete int,int,float,float,int
			ProcessDwords( source,target,5 );
		}

		// read visible area set
		unsigned visibleCount = source.GetUnsignedInt();
		target.PutUnsignedInt( visibleCount );
		for ( unsigned i=0; i<visibleCount; i++ )
		{
			// id
			COPY4( source,target );
			// attributes
			COPY1( source,target );
		}

		if ( subVersion >= 11 )
		{
			// unsigned inheritVisibilityFrom.id
			COPY4( source,target );
		}
	}

	return source.IsValid();
}

//-----------------------------------------------------------------------------
// Purpose: read source, do work, and write to target
//-----------------------------------------------------------------------------
bool CreateTargetFile_NAV( const char *pSourceName, const char *pTargetName, bool bWriteToZip )
{
	CUtlBuffer sourceBuffer;
	if ( !ReadFileToBuffer( pSourceName, sourceBuffer, false, false ) )	// MDC: defaults went away in merge from staging->main
	{
		return false;
	}

	// PC is Little Endian
	// 360 is Big Endian
	// ASSUME: MakeGameData only runs on PC ( ie. no Mac support )

	unsigned magic = sourceBuffer.GetUnsignedInt();
	if ( magic != NAV_MAGIC_NUMBER )
	{
		Warning( "ERROR: Invalid Nav-file signature.\n--> %s\n", pSourceName );
		return false;
	}

	unsigned version = sourceBuffer.GetUnsignedInt();
	if ( version < MIN_NAV_VERSION || version > MAX_NAV_VERSION )
	{
		Warning( "ERROR: Nav-file has unsupported version. ( %d )\n--> %s\n", version, pSourceName );
		return false;
	}

	// SubVersion exists in Version >= 10
	Assert( version >= 10 );

	unsigned subVersion = sourceBuffer.GetUnsignedInt();
	if ( subVersion < MIN_SUB_VERSION || subVersion > MAX_SUB_VERSION )
	{
		Warning( "ERROR: Nav-file unexpected sub-Version. ( %d.%d )\n--> %s\n", version, subVersion, pSourceName );
		return false;
	}

	// Header
	CUtlBuffer targetBuffer;
	targetBuffer.SetBigEndian( true );
	targetBuffer.PutUnsignedInt( magic );
	targetBuffer.PutUnsignedInt( version );
	targetBuffer.PutUnsignedInt( subVersion );

	// BSP info
	unsigned bspSize = sourceBuffer.GetUnsignedInt();
	targetBuffer.PutUnsignedInt( bspSize );

	if ( version > 13 )
	{
		// Analyzed state
		targetBuffer.PutUnsignedChar( sourceBuffer.GetUnsignedChar() );
	}

	if ( ProcessPlaceDirectory( sourceBuffer,targetBuffer,version ) == false )
	{
		return false;
	}

	if ( ProcessAreas( sourceBuffer, targetBuffer, version, subVersion ) == false )
	{
		return false;
	}

	if ( ProcessLadders( sourceBuffer, targetBuffer, version ) == false )
	{
		return false;
	}

	// derived class mesh info
	if ( ProcessCustomData( sourceBuffer, targetBuffer, subVersion ) == false )
	{
		return false;
	}

	targetBuffer.SeekGet( CUtlBuffer::SEEK_HEAD, 0 );
	CUtlBuffer compressedBuffer;
	if ( CompressCallback( targetBuffer, compressedBuffer ) )
	{
		// serizlize the compressed version
		WriteBufferToFile( pTargetName, compressedBuffer, bWriteToZip, g_WriteModeForConversions );
	}
	else
	{
		WriteBufferToFile( pTargetName, targetBuffer, bWriteToZip, g_WriteModeForConversions );
	}

	return true;
}
