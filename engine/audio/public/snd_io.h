//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#ifndef SND_IO_H
#define SND_IO_H
#pragma once

class IFileReadBinary;

extern IFileReadBinary *g_pSndIO;
extern const char *g_pSndIOPathPrefix;

// On PC, audio comes from its own set of paths
#ifdef _X360
#define AUDIO_PATHID "GAME"
#else
#define AUDIO_PATHID "AUDIO"
#endif


#endif // SND_IO_H
