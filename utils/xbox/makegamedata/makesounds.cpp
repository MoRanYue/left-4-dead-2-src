//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: .360.WAV Creation
//
//=====================================================================================//

#include "MakeGameData.h"
#ifndef NO_X360_XDK
#include <XMAEncoder.h>
#endif
#include "datamap.h"
#include "sentence.h"
#include "tier2/riff.h"
#include "resample.h"
#include "xwvfile.h"
#include "libmad/mad.h"

// all files are built for streaming compliance
// allows for fastest runtime loading path
// actual streaming or static state is determined by engine
#define XBOX_DVD_SECTORSIZE			2048
#define XMA_BLOCK_SIZE				2048	// must be aligned to 1024
#define MAX_CHUNKS					256

// [0,100]
#define XMA_HIGH_QUALITY			90
#define XMA_DEFAULT_QUALITY			75
#define XMA_MEDIUM_QUALITY			50
#define XMA_LOW_QUALITY				25

typedef struct 
{
	unsigned int	id;
	int				size;
	byte			*pData;
} chunk_t;

chunk_t g_chunks[MAX_CHUNKS];
int		g_numChunks;

struct AudioConversion_t
{
	AudioConversion_t()
	{
		iXmaQuality = XMA_DEFAULT_QUALITY;
		bForceTo22K = false;
		bXmaSeekTable = false;
	}

	CUtlString	audioPath;
	int			iXmaQuality;
	bool		bForceTo22K;
	bool		bXmaSeekTable;
};

CUtlVector < AudioConversion_t > g_AudioRules;

extern IFileReadBinary *g_pSndIO;

//-----------------------------------------------------------------------------
// Purpose: Builds the dictionary of audio rules
//-----------------------------------------------------------------------------
void BuildAudioConversionRules( void )
{
	// add the default rule
	int iIndex = g_AudioRules.AddToTail();
	g_AudioRules[iIndex].audioPath = "";

	char szScriptPath[MAX_PATH];
	FindScriptFile( "scripts/audiorules_xbox.xsc", szScriptPath, sizeof( szScriptPath ), true );

	CUtlBuffer sourceBuf( 0, 0, CUtlBuffer::TEXT_BUFFER );
	if ( !g_pFullFileSystem->ReadFile( szScriptPath, NULL, sourceBuf ) )
	{
		Warning( "Missing audiorules script file '%s'\n", szScriptPath );
		return;
	}

	KeyValues *pKV = new KeyValues( "" );
	KeyValues::AutoDelete autodelete_key(pKV);
	if ( !pKV->LoadFromBuffer( "audiorules_xbox.xsc", sourceBuf ) )
	{
		Error( "Error! Couldn't parse config file '%s'!\n", szScriptPath ); 
		return;
	}

	for ( KeyValues *pSubKey = pKV->GetFirstSubKey(); pSubKey != NULL; pSubKey = pSubKey->GetNextKey() )
	{
		iIndex = g_AudioRules.AddToTail();

		char szCleanName[MAX_PATH];
		V_ComposeFileName( g_szModPath, pSubKey->GetName(), szCleanName, sizeof( szCleanName ) );
		V_FixSlashes( szCleanName );
		g_AudioRules[iIndex].audioPath = szCleanName;

		// descend each sub block
		for ( KeyValues *pKey = pSubKey->GetFirstSubKey(); pKey != NULL; pKey = pKey->GetNextKey() )
		{
			const char *pName = pKey->GetName();
			if ( !V_stricmp( pName, "XmaQuality" ) )
			{		
				g_AudioRules[iIndex].iXmaQuality = pKey->GetInt();
			}
			else if ( !V_stricmp( pName, "forceTo22K" )  )
			{
				g_AudioRules[iIndex].bForceTo22K = pKey->GetInt() != 0;
			}
			else if ( !V_stricmp( pName, "xmaSeekTable" )  )
			{
				g_AudioRules[iIndex].bXmaSeekTable = pKey->GetInt() != 0;
			}
			else
			{
				Error( "Unrecognized audio key '%s' in '%s'\n", pName, szScriptPath );
			}
		}
	}
}

AudioConversion_t *GetAudioConversion( const char *pSourceName )
{
	AudioConversion_t *pConversion = &g_AudioRules[0];
	for ( int i = 1; i < g_AudioRules.Count(); i++ )
	{
		if ( V_stristr( pSourceName, g_AudioRules[i].audioPath.String() ) )
		{
			// use matched conversion rules
			pConversion = &pConversion[i];
			break;
		}
	}

	return pConversion;
}

//-----------------------------------------------------------------------------
// Purpose: chunk printer
//-----------------------------------------------------------------------------
void PrintChunk( unsigned int chunkName, int size )
{
	char	c[4];

	for ( int i=0; i<4; i++ )
	{
		c[i] = ( chunkName >> i*8 ) & 0xFF;
		if ( !c[i] )
			c[i] = ' ';
	}

	Msg( "%c%c%c%c: %d bytes\n", c[0], c[1], c[2], c[3], size );
}

//-----------------------------------------------------------------------------
// Purpose: which chunks are supported, false to ignore
//-----------------------------------------------------------------------------
bool IsValidChunk( unsigned int chunkName )
{
	switch ( chunkName )
	{
		case WAVE_DATA:
		case WAVE_CUE:
		case WAVE_SAMPLER:
		case WAVE_VALVEDATA:
		case WAVE_FMT:
			return true;
	}

	return false;
}

//-----------------------------------------------------------------------------
// Purpose: align buffer
//-----------------------------------------------------------------------------
int AlignToBoundary( CUtlBuffer &buf, int alignment )
{
	int		curPosition;
	int		newPosition;
	byte	padByte = 0;

	buf.SeekPut( CUtlBuffer::SEEK_TAIL, 0 );
	curPosition = buf.TellPut();

	if ( alignment <= 1 )
		return curPosition;

	// advance to aligned position
	newPosition = AlignValue( curPosition, alignment );
	buf.EnsureCapacity( newPosition );

	// write empty
	for ( int i=0; i<newPosition-curPosition; i++ )
	{
		buf.Put( &padByte, 1 );
	}

	return newPosition;
}

//--------------------------------------------------------------------------------------
// SampleToXMABlockOffset
//
// Description: converts from a sample index to a block index + the number of samples
//              to offset from the beginning of the block.
//
// Parameters:
//      dwSampleIndex:      sample index to convert
//      pdwSeekTable:       pointer to the file's XMA2 seek table
//      nEntries:           number of DWORD entries in the seek table
//      out_pBlockIndex:    index of block where the desired sample lives
//      out_pOffset:        number of samples in the block before the desired sample
//--------------------------------------------------------------------------------------
bool SampleToXMABlockOffset( DWORD dwSampleIndex, const DWORD *pdwSeekTable, DWORD nEntries, DWORD *out_pBlockIndex, DWORD *out_pOffset )
{
    // Run through the seek table to find the block closest to the desired sample. 
    // Each seek table entry is the index (counting from the beginning of the file) 
    // of the first sample in the corresponding block, but there's no entry for the 
    // first block (since the index would always be zero).
    bool bFound = false;
    for ( DWORD i = 0; !bFound && i < nEntries; ++i )
    {
        if ( dwSampleIndex < BigLong( pdwSeekTable[i] ) )
        {
            *out_pBlockIndex = i;
            bFound = true;
        }
    }

    // Calculate the sample offset by figuring out what the sample index of the first sample
    // in the block is, then subtracting that from dwSampleIndex.
    if ( bFound )
    {
        DWORD dwStartOfBlock = (*out_pBlockIndex == 0) ? 0 : BigLong( pdwSeekTable[*out_pBlockIndex - 1] );
        *out_pOffset = dwSampleIndex - dwStartOfBlock;
    }

    return bFound;
}

//-----------------------------------------------------------------------------
// Compile and compress vdat
//-----------------------------------------------------------------------------
bool CompressVDAT( chunk_t *pChunk )
{
	CSentence	*pSentence;

	CUtlBuffer buf( 0, 0, CUtlBuffer::TEXT_BUFFER );

	buf.EnsureCapacity( pChunk->size );
	memcpy( buf.Base(), pChunk->pData, pChunk->size );
	buf.SeekPut( CUtlBuffer::SEEK_HEAD, pChunk->size );

	pSentence = new CSentence();

	// Make binary version of VDAT
	// Throws all phonemes into one word, discards sentence memory, etc.
	pSentence->InitFromDataChunk( buf.Base(), buf.TellPut() );
	pSentence->MakeRuntimeOnly();
	CUtlBuffer binaryBuffer( 0, 0, 0 );
	binaryBuffer.SetBigEndian( true );
	pSentence->CacheSaveToBuffer( binaryBuffer, CACHED_SENTENCE_VERSION_PACKED );
	delete pSentence;

	unsigned int compressedSize = 0;
	unsigned char *pCompressedOutput = LZMA_Compress( (unsigned char *)binaryBuffer.Base(), binaryBuffer.TellPut(), &compressedSize );
	if ( pCompressedOutput )
	{
		Msg( "CompressVDAT: Compressed %d to %d\n", binaryBuffer.TellPut(), compressedSize );

		free( pChunk->pData );
		pChunk->size = compressedSize;
		pChunk->pData = pCompressedOutput;
	}
	else
	{
		// save binary VDAT as-is
		free( pChunk->pData );
		pChunk->size = binaryBuffer.TellPut();
		pChunk->pData = (byte *)malloc( pChunk->size );
		memcpy( pChunk->pData, binaryBuffer.Base(), pChunk->size );
	}

	// success
	return true;
}

//-----------------------------------------------------------------------------
// Purpose: read chunks into provided array
//-----------------------------------------------------------------------------
bool ReadChunks( const char *pFileName, int &numChunks, chunk_t chunks[MAX_CHUNKS] )
{
	numChunks = 0;

	InFileRIFF riff( pFileName, *g_pSndIO );
	if ( riff.RIFFName() != RIFF_WAVE )
	{
		return false;
	}

	IterateRIFF walk( riff, riff.RIFFSize() );

	while ( walk.ChunkAvailable() )
	{
		chunks[numChunks].id = walk.ChunkName();
		chunks[numChunks].size = walk.ChunkSize();

		int size = chunks[numChunks].size;
		if ( walk.ChunkName() == WAVE_FMT && size < sizeof( WAVEFORMATEXTENSIBLE ) )
		{
			// format chunks are variable and cast to different structures
			// ensure the data footprint is at least the structure we want to manipulate
			size = sizeof( WAVEFORMATEXTENSIBLE );
		}

		chunks[numChunks].pData = (byte *)malloc( size );
		memset( chunks[numChunks].pData, 0, size );

		walk.ChunkRead( chunks[numChunks].pData );

		numChunks++;
		if ( numChunks >= MAX_CHUNKS )
			return false;

		walk.ChunkNext();
	}

	// success
	return true;
}

//-----------------------------------------------------------------------------
// Purpose: promote pcm 8 bit to 16 bit pcm
//-----------------------------------------------------------------------------
void ConvertPCMDataChunk8To16( chunk_t *pFormatChunk, chunk_t *pDataChunk )
{
	WAVEFORMATEX *pFormat = (WAVEFORMATEX*)pFormatChunk->pData;

	int sampleSize = ( pFormat->nChannels * pFormat->wBitsPerSample ) >> 3;
	int sampleCount = pDataChunk->size / sampleSize;
	int outputSize = sizeof( short ) * ( sampleCount * pFormat->nChannels );
	short *pOut = (short *)malloc( outputSize );

	// in-place convert data from 8-bits to 16-bits
	Convert8To16( pDataChunk->pData, pOut, sampleCount, pFormat->nChannels );

	free( pDataChunk->pData );
	pDataChunk->pData = (byte *)pOut;
	pDataChunk->size = outputSize;

	pFormat->wFormatTag = WAVE_FORMAT_PCM;
	pFormat->nBlockAlign = 2 * pFormat->nChannels;
	pFormat->wBitsPerSample = 16;
	pFormat->nAvgBytesPerSec = 2 * pFormat->nSamplesPerSec * pFormat->nChannels;
}

//-----------------------------------------------------------------------------
// Purpose: convert adpcm to 16 bit pcm
//-----------------------------------------------------------------------------
void ConvertADPCMDataChunkTo16( chunk_t *pFormatChunk, chunk_t *pDataChunk )
{
	WAVEFORMATEX *pFormat = (WAVEFORMATEX*)pFormatChunk->pData;

	int sampleCount = ADPCMSampleCount( (byte *)pFormat, pDataChunk->pData, pDataChunk->size );
	int outputSize = sizeof( short ) * sampleCount * pFormat->nChannels;
	short *pOut = (short *)malloc( outputSize );

	// convert to PCM 16bit format
	DecompressADPCMSamples( (byte*)pFormat, (byte*)pDataChunk->pData, pDataChunk->size, pOut );

	free( pDataChunk->pData );
	pDataChunk->pData = (byte *)pOut;
	pDataChunk->size = outputSize;

	pFormat->wFormatTag = WAVE_FORMAT_PCM;
	pFormat->nBlockAlign = 2 * pFormat->nChannels;
	pFormat->wBitsPerSample = 16;
	pFormat->nAvgBytesPerSec = 2 * pFormat->nSamplesPerSec * pFormat->nChannels;

	pFormatChunk->size = 16;
}

//-----------------------------------------------------------------------------
// Purpose: Decimate to 22K
//-----------------------------------------------------------------------------
void ConvertPCMDataChunk16To22K( chunk_t *pFormatChunk, chunk_t *pDataChunk )
{
	WAVEFORMATEX *pFormat = (WAVEFORMATEX*)pFormatChunk->pData;

	if ( pFormat->nSamplesPerSec != 44100 || pFormat->wBitsPerSample != 16 || pFormat->wFormatTag != WAVE_FORMAT_PCM )
	{
		// not in expected format
		return;
	}

	int sampleSize = ( pFormat->nChannels * pFormat->wBitsPerSample ) >> 3;
	int sampleCount = pDataChunk->size / sampleSize;
	short *pOut = (short *)malloc( sizeof( short ) * ( sampleCount * pFormat->nChannels ) );

	DecimateSampleRateBy2_16( (short *)pDataChunk->pData, pOut, sampleCount, pFormat->nChannels );

	free( pDataChunk->pData );
	pDataChunk->pData = (byte *)pOut;
	pDataChunk->size = sizeof( short ) * ( sampleCount/2 * pFormat->nChannels );

	pFormat->nSamplesPerSec = 22050;
	pFormat->nBlockAlign = 2 * pFormat->nChannels;
	pFormat->nAvgBytesPerSec = 2 * pFormat->nSamplesPerSec * pFormat->nChannels;
}

//-----------------------------------------------------------------------------
// Purpose: determine loop start
//-----------------------------------------------------------------------------
int FindLoopStart( int samplerChunk, int cueChunk )
{
	int loopStartFromCue = -1;
	int loopStartFromSampler = -1;

	if ( cueChunk != -1 )
	{
		struct cuechunk_t
		{
			unsigned int dwName; 
			unsigned int dwPosition;
			unsigned int fccChunk;
			unsigned int dwChunkStart;
			unsigned int dwBlockStart; 
			unsigned int dwSampleOffset;
		};
		struct cueRIFF_t
		{
			int			cueCount;
			cuechunk_t	cues[1];
		};

		cueRIFF_t *pCue = (cueRIFF_t *)g_chunks[cueChunk].pData;
		if ( pCue->cueCount > 0 )
		{
			loopStartFromCue = pCue->cues[0].dwSampleOffset;
		}
	}
	
	if ( samplerChunk != -1 )
	{
		struct SampleLoop
		{
			unsigned int	dwIdentifier;
			unsigned int	dwType;
			unsigned int	dwStart;
			unsigned int	dwEnd;
			unsigned int	dwFraction;
			unsigned int	dwPlayCount;
		};

		struct samplerchunk_t
		{
			unsigned int		dwManufacturer;
			unsigned int		dwProduct;
			unsigned int		dwSamplePeriod;
			unsigned int		dwMIDIUnityNote;
			unsigned int		dwMIDIPitchFraction;
			unsigned int		dwSMPTEFormat;
			unsigned int		dwSMPTEOffset;
			unsigned int		cSampleLoops;
			unsigned int		cbSamplerData;
			struct SampleLoop	Loops[1];
		};

		// assume that the loop end is the sample end
		// assume that only the first loop is relevant
		samplerchunk_t *pSampler = (samplerchunk_t *)g_chunks[samplerChunk].pData;
		if ( pSampler->cSampleLoops > 0 )
		{
			// only support normal forward loops
			if ( pSampler->Loops[0].dwType == 0 )
			{
				loopStartFromSampler = pSampler->Loops[0].dwStart;
			}
		}
	}

	return ( max( loopStartFromCue, loopStartFromSampler ) );
}

//-----------------------------------------------------------------------------
// Purpose: returns chunk, -1 if not found
//-----------------------------------------------------------------------------
int FindChunk( unsigned int id )
{
	int i;
	for ( i=0; i<g_numChunks; i++ )
	{
		if ( g_chunks[i].id == id )
		{
			return i;
		}
	}

	// not found
	return - 1;
}

void ResetChunks()
{
	g_numChunks = 0;
}

void PurgeChunks()
{
	// release data
	for ( int i = 0; i < g_numChunks; i++ )
	{
		free( g_chunks[i].pData );
	}

	g_numChunks = 0;
}

bool EncodeAsXMA( const char *pDebugName, CUtlBuffer &targetBuff, int quality, bool bXmaSeekTable )
{
#ifdef NO_X360_XDK
	return false;
#else
	int formatChunk = FindChunk( WAVE_FMT );
	int dataChunk = FindChunk( WAVE_DATA );
	if ( formatChunk == -1 || dataChunk == -1 )
	{
		// huh? these should have been pre-validated
		return false;
	}

	int vdatSize = 0;
	int vdatChunk = FindChunk( WAVE_VALVEDATA );
	if ( vdatChunk != -1 )
	{
		vdatSize = g_chunks[vdatChunk].size;
	}

	int loopStart = FindLoopStart( FindChunk( WAVE_SAMPLER ), FindChunk( WAVE_CUE ) );

	// format structure must be expected 16 bit PCM, otherwise encoder crashes
	WAVEFORMATEX *pFormat = (WAVEFORMATEX *)g_chunks[formatChunk].pData;
	pFormat->nAvgBytesPerSec = pFormat->nSamplesPerSec * pFormat->nChannels * 2;
	pFormat->nBlockAlign = 2 * pFormat->nChannels;
	pFormat->cbSize = 0;

	XMAENCODERSTREAM inputStream = { 0 };

	WAVEFORMATEXTENSIBLE wfx;
	Assert( g_chunks[formatChunk].size <= sizeof( WAVEFORMATEXTENSIBLE ) );
	memcpy( &wfx, g_chunks[formatChunk].pData, g_chunks[formatChunk].size );
	if ( g_chunks[formatChunk].size < sizeof( WAVEFORMATEXTENSIBLE ) )
	{
		memset( (unsigned char*)&wfx + g_chunks[formatChunk].size, 0, sizeof( WAVEFORMATEXTENSIBLE ) - g_chunks[formatChunk].size );
	}

	memcpy( &inputStream.Format, &wfx, sizeof( WAVEFORMATEX ) );
	inputStream.pBuffer = g_chunks[dataChunk].pData;
	inputStream.BufferSize = g_chunks[dataChunk].size;
	if ( loopStart != -1 )
	{
		// can only support a single loop point until end of file
		inputStream.LoopStart = loopStart;
		inputStream.LoopLength = inputStream.BufferSize / ( pFormat->nChannels * sizeof( short ) ) - loopStart;
	}

	void *pXMAData = NULL;
	DWORD XMADataSize = 0;
	XMA2WAVEFORMATEX *pXMA2Format = NULL;
	DWORD XMA2FormatSize = 0;
	DWORD *pXMASeekTable = NULL;
	DWORD XMASeekTableSize = 0;
	HRESULT hr = S_OK;

	DWORD xmaFlags = XMAENCODER_NOFILTER;
	if ( loopStart != -1 )
	{
		xmaFlags |= XMAENCODER_LOOP;
	}

	int numAttempts = 1;
	while ( numAttempts < 10 )
	{
		hr = XAudio2XMAEncoder( 1, &inputStream, quality, xmaFlags, XMA_BLOCK_SIZE/1024, &pXMAData, &XMADataSize, &pXMA2Format, &XMA2FormatSize, &pXMASeekTable, &XMASeekTableSize );
		if ( !FAILED( hr ) )
			break;

		if ( quality == 100 )
		{
			// no reason to retry, will be same results
			break;
		}

		// make small jumps in quality
		quality += 5;
		if ( quality > 100 )
			quality = 100;
		Warning( "XMA Encoding Error on '%s', Attempting increasing quality to %d\n", pDebugName, quality );

		// retry
		numAttempts++;

		pXMAData = NULL;
		XMADataSize = 0;
		pXMA2Format = NULL;
		XMA2FormatSize = 0;
		pXMASeekTable = NULL;
		XMASeekTableSize = 0;
	}

	if ( FAILED( hr ) )
	{
		// unrecoverable
		return false;
	}
	else if ( numAttempts > 1 )
	{
		Warning( "XMA Encoding Success on '%s' at quality %d\n", pDebugName, quality );
	}
	else
	{
		Msg( "XMA Encoding Success on '%s' at quality %d\n", pDebugName, quality );
	}

	DWORD loopBlock = 0;
	DWORD numLeadingSamples = 0;
	DWORD numTrailingSamples = 0;

	if ( loopStart != -1 )
	{
		// calculate start block/offset
		DWORD loopBlockStartIndex = 0;
		DWORD loopBlockStartOffset = 0;

		if ( !SampleToXMABlockOffset( pXMA2Format->LoopBegin, pXMASeekTable, XMASeekTableSize/sizeof( DWORD ), &loopBlockStartIndex, &loopBlockStartOffset ) )
		{
			// could not determine loop point, out of range of encoded samples
			Warning( "XMA Loop Encoding Error on '%s', loop %d\n", pDebugName, loopStart );
			return false;
		}

		loopBlock = loopBlockStartIndex;
		numLeadingSamples = loopBlockStartOffset;

		DWORD LoopEnd = pXMA2Format->LoopBegin + pXMA2Format->LoopLength;

		if ( LoopEnd < pXMA2Format->SamplesEncoded )
		{
			// calculate end block/offset
			DWORD loopBlockEndIndex = 0;
			DWORD loopBlockEndOffset = 0;

			if ( !SampleToXMABlockOffset( LoopEnd, pXMASeekTable, XMASeekTableSize/sizeof( DWORD ), &loopBlockEndIndex, &loopBlockEndOffset ) )
			{
				// could not determine loop point, out of range of encoded samples
				Warning( "XMA Loop Encoding Error on '%s', loop %d\n", pDebugName, loopStart );
				return false;
			}

			if ( loopBlockEndIndex != pXMA2Format->BlockCount - 1 )
			{
				// end block MUST be last block
				Warning( "XMA Loop Encoding Error on '%s', block end is %d/%d\n", pDebugName, loopBlockEndOffset, pXMA2Format->BlockCount );
				return false;
			}

			numTrailingSamples = pXMA2Format->SamplesEncoded - LoopEnd;
		}

		// check for proper encoding range
		if ( loopBlock > 32767 )
		{
			Warning( "XMA Loop Encoding Error on '%s', loop block exceeds 16 bits %d\n", pDebugName, loopBlock );
			return false;
		}
		if ( numLeadingSamples > 32767 )
		{
			Warning( "XMA Loop Encoding Error on '%s', leading samples exceeds 16 bits %d\n", pDebugName, numLeadingSamples );
			return false;
		}
		if ( numTrailingSamples > 32767 )
		{
			Warning( "XMA Loop Encoding Error on '%s', trailing samples exceeds 16 bits %d\n", pDebugName, numTrailingSamples );
			return false;
		}
	}

	xwvHeader_t header;
	memset( &header, 0, sizeof( xwvHeader_t ) );

	// save the optional seek table
	// the seek table size is expected to be derived by this calculation
	int seekTableSize = ( XMADataSize / XMA_BYTES_PER_PACKET ) * sizeof( int );
	if ( seekTableSize != XMASeekTableSize )
	{
		Warning( "XMA Error: Unexpected seek table calculation in '%s'!\n", pDebugName );
		return false;
	}

	if ( loopStart != -1 )
	{
		if ( vdatSize )
		{
			Warning( "XMA Warning: Unexpected loop in vo data '%s'!\n", pDebugName );
		}

		// do not write the seek table for looping sounds
		seekTableSize = 0;
	}

	if ( !bXmaSeekTable )
	{
		// do not write the seek table
		seekTableSize = 0;
	}

	header.id = BigLong( XWV_ID );
	header.version = BigLong( XWV_VERSION );
	header.headerSize = BigLong( sizeof( xwvHeader_t ) );
	header.staticDataSize = BigLong( seekTableSize + vdatSize );
	header.dataOffset = BigLong( AlignValue( sizeof( xwvHeader_t) + seekTableSize + vdatSize, XBOX_DVD_SECTORSIZE ) );
	header.dataSize = BigLong( XMADataSize );

	// track the XMA number of samples that will get decoded
	// which is NOT the same as what the source actually encoded
	header.numDecodedSamples = BigLong( pXMA2Format->SamplesEncoded );

	if ( loopStart != -1 )
	{
		// the loop start is in source space (now meaningless), need the loop in XMA decoding sample space
		header.loopStart = BigLong( pXMA2Format->LoopBegin );
	}
	else
	{
		header.loopStart = BigLong( -1 );
	}
	header.loopBlock = BigShort( (unsigned short)loopBlock );
	header.numLeadingSamples = BigShort( (unsigned short)numLeadingSamples );
	header.numTrailingSamples = BigShort( (unsigned short)numTrailingSamples );

	header.vdatSize = BigShort( (short)vdatSize );
	header.format = XWV_FORMAT_XMA;
	header.bitsPerSample = 16;
	header.SetSampleRate( pFormat->nSamplesPerSec );
	header.SetChannels( pFormat->nChannels );
	header.quality = quality;
	header.bHasSeekTable = ( seekTableSize != 0 );

	// output header
	targetBuff.Put( &header, sizeof( xwvHeader_t ) );

	// output optional seek table
	if ( seekTableSize )
	{
		// seek table is already in big-endian format
		targetBuff.Put(	pXMASeekTable, seekTableSize );
	}

	// output vdat
	if ( vdatSize )
	{
		targetBuff.Put( g_chunks[vdatChunk].pData, g_chunks[vdatChunk].size );
	}

	AlignToBoundary( targetBuff, XBOX_DVD_SECTORSIZE );

	// write data
	targetBuff.Put( pXMAData, XMADataSize );

	// pad to EOF
	AlignToBoundary( targetBuff, XBOX_DVD_SECTORSIZE );

	free( pXMAData );
	free( pXMA2Format );
	free( pXMASeekTable );

	// xma encoder leaves its temporary files, we'll delete
	DeleteTemporaryFiles( "LoopStrm*" );
	DeleteTemporaryFiles( "EncStrm*" );

	return true;
#endif
}

bool EncodeAsPCM( const char *pTargetName, CUtlBuffer &targetBuff )
{
	int formatChunk = FindChunk( WAVE_FMT );
	int dataChunk = FindChunk( WAVE_DATA );
	if ( formatChunk == -1 || dataChunk == -1 )
	{
		// huh? these should have been pre-validated
		return false;
	}

	WAVEFORMATEX *pFormat = (WAVEFORMATEX *)g_chunks[formatChunk].pData;
	if ( pFormat->wBitsPerSample != 16 )
	{
		// huh? the input is expeted to be 16 bit PCM
		return false;
	}

	int vdatSize = 0;
	int vdatChunk = FindChunk( WAVE_VALVEDATA );
	if ( vdatChunk != -1 )
	{
		vdatSize = g_chunks[vdatChunk].size;
	}

	chunk_t *pDataChunk = &g_chunks[dataChunk];

	xwvHeader_t header;
	memset( &header, 0, sizeof( xwvHeader_t ) );

	int sampleSize = pFormat->nChannels * sizeof( short );
	int sampleCount = pDataChunk->size / sampleSize;

	header.id = BigLong( XWV_ID );
	header.version = BigLong( XWV_VERSION );
	header.headerSize = BigLong( sizeof( xwvHeader_t ) );
	header.staticDataSize = BigLong( vdatSize );
	header.dataOffset = BigLong( AlignValue( sizeof( xwvHeader_t) + vdatSize, XBOX_DVD_SECTORSIZE ) );
	header.dataSize = BigLong( pDataChunk->size );
	header.numDecodedSamples = BigLong( sampleCount );
	header.loopStart = BigLong( -1 );
	header.loopBlock = 0;
	header.numLeadingSamples = 0;
	header.numTrailingSamples = 0;
	header.vdatSize = BigShort( (short)vdatSize );
	header.format = XWV_FORMAT_PCM;
	header.bitsPerSample = 16;
	header.SetSampleRate( pFormat->nSamplesPerSec );
	header.SetChannels( pFormat->nChannels );
	header.quality = 100;

	// output header
	targetBuff.Put( &header, sizeof( xwvHeader_t ) );

	// output vdat
	if ( vdatSize )
	{
		targetBuff.Put( g_chunks[vdatChunk].pData, g_chunks[vdatChunk].size );
	}

	AlignToBoundary( targetBuff, XBOX_DVD_SECTORSIZE );

	for ( int i = 0; i < sampleCount * pFormat->nChannels; i++ )
	{
		((short *)pDataChunk->pData)[i] = BigShort( ((short *)pDataChunk->pData)[i] );
	}

	// write data
	targetBuff.Put( pDataChunk->pData, pDataChunk->size );

	// pad to EOF
	AlignToBoundary( targetBuff, XBOX_DVD_SECTORSIZE );

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: read source, do work, and write to target
//-----------------------------------------------------------------------------
bool CreateTargetFile_WAV( const char *pSourceName, const char *pTargetName, bool bWriteToZip )
{
	// resolve relative source to absolute path
	char fullSourcePath[MAX_PATH];
	if ( _fullpath( fullSourcePath, pSourceName, sizeof( fullSourcePath ) ) )
	{
		pSourceName = fullSourcePath;
	}

	// conversion rules are based on matching subdir
	AudioConversion_t *pConversion = GetAudioConversion( pSourceName );

	ResetChunks();
	if ( !ReadChunks( pSourceName, g_numChunks, g_chunks ) )
	{
		Warning( "No RIFF Chunks on '%s'\n", pSourceName );
		return false;
	}

	int formatChunk = FindChunk( WAVE_FMT );
	if ( formatChunk == -1 )
	{
		Warning( "RIFF Format Chunk not found on '%s'\n", pSourceName );
		return false;
	}

	int dataChunk = FindChunk( WAVE_DATA );
	if ( dataChunk == -1 )
	{
		Warning( "RIFF Data Chunk not found on '%s'\n", pSourceName );
		return false;
	}

	bool bForceTo22K = pConversion->bForceTo22K;
	int quality = pConversion->iXmaQuality;
	bool bXmaSeekTable = pConversion->bXmaSeekTable;

	// cannot trust the localization depots to have matched their sources
	// cannot allow 44K at all
	if ( IsLocalizedPath( pSourceName ) )
	{
		bForceTo22K = true;
	}

	// can override default settings
	quality = CommandLine()->ParmValue( "-xmaquality", quality );
	if ( quality < 0 )
		quality = 0;
	else if ( quality > 100 )
		quality = 100;

	int vdatSize = 0;
	int vdatChunk = FindChunk( WAVE_VALVEDATA );
	if ( vdatChunk != -1 )
	{
		// compile to optimal block
		if ( !CompressVDAT( &g_chunks[vdatChunk] ) )
		{
			Warning( "Compress VDAT Error on '%s'\n", pSourceName );
			return false;
		}
		vdatSize = g_chunks[vdatChunk].size;
	}

	// for safety (not trusting their decoding) and simplicity convert all data to 16 bit PCM before encoding
	WAVEFORMATEX *pFormat = (WAVEFORMATEX *)g_chunks[formatChunk].pData;
	if ( ( pFormat->wFormatTag == WAVE_FORMAT_PCM ) )
	{
		if ( pFormat->wBitsPerSample == 8 )
		{
			ConvertPCMDataChunk8To16( &g_chunks[formatChunk], &g_chunks[dataChunk] );
		}
	}
	else if ( pFormat->wFormatTag == WAVE_FORMAT_ADPCM )
	{
		ConvertADPCMDataChunkTo16( &g_chunks[formatChunk], &g_chunks[dataChunk] );
	}
	else
	{
		Warning( "Unknown RIFF Format on '%s'\n", pSourceName );
		return false;
	}

	// optionally decimate to 22K
	if ( pFormat->nSamplesPerSec == 44100 && bForceTo22K )
	{
		Msg( "Converting to 22K '%s'\n", pSourceName );
		ConvertPCMDataChunk16To22K( &g_chunks[formatChunk], &g_chunks[dataChunk] );
	}

	CUtlBuffer targetBuff;
	bool bSuccess;

	bSuccess = EncodeAsXMA( pSourceName, targetBuff, quality, bXmaSeekTable );
	if ( bSuccess )
	{
		WriteBufferToFile( pTargetName, targetBuff, bWriteToZip, g_WriteModeForConversions );
	}

	PurgeChunks();

	return bSuccess;
}

struct mad_buffer
{
	mad_buffer()
	{
		pData = 0;
		nLength = 0;
		nSampleRate = 0;
		nChannels = 0;
	}
	
	// input MP3 data
	unsigned char	*pData;
	unsigned int	nLength;

	// output 16 bit signed PCM data
	CUtlBuffer		pcmBuffer;
	
	int				nSampleRate;
	int				nChannels;	
};

enum mad_flow MAD_InputCallback( void *pData, struct mad_stream *pStream )
{
	mad_buffer *pMadBuffer = (mad_buffer *)pData;

	if ( !pMadBuffer->nLength )
	{
		return MAD_FLOW_STOP;
	}

	mad_stream_buffer( pStream, pMadBuffer->pData, pMadBuffer->nLength );

	pMadBuffer->nLength = 0;

	return MAD_FLOW_CONTINUE;
}

//-----------------------------------------------------------------------------
// The following utility routine performs simple rounding, clipping, and
// scaling of MAD's high-resolution samples down to 16 bits. It does not
// perform any dithering or noise shaping, which would be recommended to
// obtain any exceptional audio quality. It is therefore not recommended to
// use this routine if high-quality output is desired.
//-----------------------------------------------------------------------------
inline signed int MAD_Scale( mad_fixed_t sample )
{
	/* round */
	sample += (1L << (MAD_F_FRACBITS - 16));

	/* clip */
	if (sample >= MAD_F_ONE)
		sample = MAD_F_ONE - 1;
	else if (sample < -MAD_F_ONE)
		sample = -MAD_F_ONE;

	/* quantize */
	return sample >> (MAD_F_FRACBITS + 1 - 16);
}

enum mad_flow MAD_OutputCallback( void *pData, struct mad_header const *pHeader, struct mad_pcm *pPCM )
{
	unsigned int nChannels;
	unsigned int nSamples;
	mad_fixed_t const *left_ch, *right_ch;

	mad_buffer *pBuffer = (mad_buffer *)pData;

	if ( !pBuffer->nSampleRate )
	{
		pBuffer->nSampleRate = pPCM->samplerate;
		pBuffer->nChannels = pPCM->channels;
	}

	nChannels = pPCM->channels;
	nSamples = pPCM->length;
	left_ch = pPCM->samples[0];
	right_ch = pPCM->samples[1];

	// ensure output has room
	int bytesNeeded = nSamples * nChannels * sizeof( short );
	if ( pBuffer->pcmBuffer.TellPut() + bytesNeeded > pBuffer->pcmBuffer.Size() )
	{
		bytesNeeded += pBuffer->pcmBuffer.Size();
		bytesNeeded = AlignValue( bytesNeeded, 32*1024 );
		pBuffer->pcmBuffer.EnsureCapacity( bytesNeeded );
	}

	while ( nSamples-- ) 
	{
		signed int sample;

		// output sample(s) in 16-bit signed little-endian PCM
		sample = MAD_Scale( *left_ch++ );
		pBuffer->pcmBuffer.PutShort( sample );

		if ( nChannels == 2 ) 
		{
			sample = MAD_Scale( *right_ch++ );
			pBuffer->pcmBuffer.PutShort( sample );
		}
	}

	return MAD_FLOW_CONTINUE;
}

//-----------------------------------------------------------------------------
// This is the error callback function. It is called whenever a decoding
// error occurs. The error is indicated by stream->error; the list of
// possible MAD_ERROR_* errors can be found in the mad.h (or stream.h)
// header file.
//-----------------------------------------------------------------------------
enum mad_flow MAD_ErrorCallback( void *pData, struct mad_stream *pStream, struct mad_frame *pFrame )
{
	mad_buffer *pBuffer = (mad_buffer *)pData;

	if ( pStream->error == MAD_ERROR_LOSTSYNC && pStream->this_frame - pBuffer->pData == 0 )
	{
		// ignore lost sync at initial stream start
		return MAD_FLOW_CONTINUE;
	}

	Warning( "MAD decoding error 0x%04x (%s) at byte offset %u\n",
		pStream->error, 
		mad_stream_errorstr( pStream ),
		pStream->this_frame - pBuffer->pData );

	return MAD_FLOW_BREAK;
}

//-----------------------------------------------------------------------------
// Convert MP3's into .360.wav
//-----------------------------------------------------------------------------
bool CreateTargetFile_MP3( const char *pSourceName, const char *pTargetName, bool bWriteToZip )
{
	// prefer the .wav version (assumed to be the HQ source) over the .mp3 version
	char wavFilename[MAX_PATH];
	V_StripExtension( pSourceName, wavFilename, sizeof( wavFilename ) ); 
	V_SetExtension( wavFilename, ".wav", sizeof( wavFilename ) );
	if ( DoesFileExist( wavFilename ) )
	{
		if ( CreateTargetFile_WAV( wavFilename, pTargetName, bWriteToZip ) )
		{
			return true;
		}
	}

	// .wav version not found, use the .mp3 version
	CUtlBuffer	sourceBuffer;
	if ( !ReadFileToBuffer( pSourceName, sourceBuffer ) )
	{
		return false;
	}

	mad_buffer madBuffer;
	madBuffer.pData = (unsigned char *)sourceBuffer.Base();
	madBuffer.nLength = sourceBuffer.TellPut();

	// the output buffer has to be larger than the mp3 input
	int bytesNeeded = AlignValue( 4 * madBuffer.nLength, 32*1024 );
	madBuffer.pcmBuffer.EnsureCapacity( bytesNeeded );

	struct mad_decoder madDecoder;
	mad_decoder_init( &madDecoder, &madBuffer, MAD_InputCallback, 0, 0, MAD_OutputCallback, MAD_ErrorCallback, 0 );

	// This is the function to perform all the decoding.
	// It instantiates a decoder object and configures it with the input,
	// output, and error callback functions above. A single call to
	// mad_decoder_run() continues until a callback function returns
	// MAD_FLOW_STOP (to stop decoding) or MAD_FLOW_BREAK (to stop decoding and
	// signal an error).
	int decodeResult = mad_decoder_run( &madDecoder, MAD_DECODER_MODE_SYNC );
	mad_decoder_finish( &madDecoder );
	if ( decodeResult != 0 )
	{
		return false;
	}
	
	// spoof a 16 bit PCM wav file	
	WAVEFORMATEX waveFormat;
	memset( &waveFormat, 0, sizeof( WAVEFORMATEX ) );
	waveFormat.cbSize = 0;
	waveFormat.nChannels = madBuffer.nChannels;
	waveFormat.nSamplesPerSec = madBuffer.nSampleRate;
	waveFormat.wFormatTag = WAVE_FORMAT_PCM;
	waveFormat.nBlockAlign = 2 * waveFormat.nChannels;
	waveFormat.wBitsPerSample = 16;
	waveFormat.nAvgBytesPerSec = 2 * waveFormat.nSamplesPerSec * waveFormat.nChannels;

	ResetChunks();
	g_chunks[0].id = WAVE_FMT;
	g_chunks[0].pData = (byte *)&waveFormat;
	g_chunks[0].size = sizeof( WAVEFORMATEX );
	g_chunks[1].id = WAVE_DATA;
	g_chunks[1].pData = (byte *)madBuffer.pcmBuffer.Base();
	g_chunks[1].size = madBuffer.pcmBuffer.TellPut();
	g_numChunks = 2;

	// resolve relative source to absolute path
	char fullSourcePath[MAX_PATH];
	if ( _fullpath( fullSourcePath, pSourceName, sizeof( fullSourcePath ) ) )
	{
		pSourceName = fullSourcePath;
	}

	// conversion rules are based on matching subdir
	AudioConversion_t *pConversion = GetAudioConversion( pSourceName );

	CUtlBuffer targetBuffer;
	bool bSuccess = EncodeAsXMA( pSourceName, targetBuffer, pConversion->iXmaQuality, pConversion->bXmaSeekTable );
	if ( bSuccess )
	{
		WriteBufferToFile( pTargetName, targetBuffer, bWriteToZip, g_WriteModeForConversions );
	}

	return bSuccess;
}

//-----------------------------------------------------------------------------
// Get the preload data for a wav file
//-----------------------------------------------------------------------------
bool GetPreloadData_WAV( const char *pFilename, CUtlBuffer &fileBufferIn, CUtlBuffer &preloadBufferOut )
{
	xwvHeader_t *pHeader = ( xwvHeader_t * )fileBufferIn.Base();
	if ( pHeader->id != ( unsigned int )BigLong( XWV_ID ) ||
		pHeader->version != ( unsigned int )BigLong( XWV_VERSION ) ||
		pHeader->headerSize != BigLong( sizeof( xwvHeader_t ) ) )
	{
		// bad version
		Warning( "Can't preload: '%s', has bad version\n", pFilename );
		return false;
	}

	// ensure caller's buffer is clean
	// caller determines preload size, via TellMaxPut()
	preloadBufferOut.Purge();
	unsigned int preloadSize = BigLong( pHeader->headerSize ) + BigLong( pHeader->staticDataSize );
	preloadBufferOut.Put( fileBufferIn.Base(), preloadSize );

	return true;
}
