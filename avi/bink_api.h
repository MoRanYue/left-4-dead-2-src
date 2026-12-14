//========= Copyright (c) 2026, Left 4 Dead 2 source restoration ============//
//
// Purpose: Minimal Bink 1.x SDK declarations used by the self-built valve_avi.
//
// binkw32.dll (shipped with the retail game) is a standard Bink 1.9 runtime.
// Rad's bink.h is not part of the leaked tree, so only the prototypes we need
// are declared here; the import library build/thirdparty/binkw32.lib supplies
// the symbols. struct BINK is opaque: BinkCopyToBuffer only needs the pointer.
//
//=============================================================================//

#ifndef BINK_API_H
#define BINK_API_H

#if defined( _WIN32 )

// Surface flags for BinkCopyToBuffer
#define BINKSURFACE8PAL		1
#define BINKSURFACE24		2		// 24-bit BGR, 3 bytes per pixel
#define BINKSURFACE24R		3
#define BINKSURFACE32		4		// 32-bit BGRx
#define BINKSURFACE32R		5
#define BINKSURFACE32RGBA	6
#define BINKSURFACE565		7

// BinkOpen flags
#define BINK_OPEN_FAST		0x00000001
#define BINK_OPEN_STREAM	0x00000002

struct BINK;

typedef void * ( __stdcall *BINKSNDOPENPROC )( unsigned int param );

extern "C" {

BINK *__stdcall BinkOpen( const char *pFileName, unsigned int nFlags );
void __stdcall BinkClose( BINK *pBink );

int __stdcall BinkWait( BINK *pBink );
int __stdcall BinkDoFrame( BINK *pBink );
int __stdcall BinkNextFrame( BINK *pBink );
void __stdcall BinkGoto( BINK *pBink, unsigned int nFrame, int nFlags );

void __stdcall BinkCopyToBuffer( BINK *pBink, void *pDest, int nDestPitch,
                                 unsigned int nDestHeight, unsigned int nDestX,
                                 unsigned int nDestY, unsigned int nSurfaceFlags );

void __stdcall BinkSetSoundOnOff( BINK *pBink, int nOnOff );
void __stdcall BinkSetVolume( BINK *pBink, unsigned int nTrackId, int nVolume );
void __stdcall BinkSetWillLoop( BINK *pBink, int bLoop );

void *__stdcall BinkSetSoundSystem( BINKSNDOPENPROC pOpenProc, unsigned int nParam );
void *__stdcall BinkOpenDirectSound( unsigned int nDirectSound );
void *__stdcall BinkOpenMiles( unsigned int nMiles );
void *__stdcall BinkOpenWaveOut( unsigned int nUnused );

const char *__stdcall BinkGetError( void );

}

#endif // _WIN32

#endif // BINK_API_H
