//========= Copyright © 1996-2009, Valve Corporation, All rights reserved. ============//
//
// Purpose: Rebuilds _master.cache audio cache files based on changes to .wavs
//=====================================================================================//
#include "MakeGameData.h"
#include "UtlCachedFileData.h"
#include "tier1/fmtstr.h"
#include "tier2/riff.h"
#include "sentence.h"
#include "language.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define AUDIOSOURCE_CACHE_ROOTDIR	"maps/soundcache"
#define SOUND_DIRECTORY_LENGTH			6		// i.e., Q_strlen( "sound/" )
#define MASTER_CACHE_NAME				"_master"
#define AUDIOSOURCE_CACHE_VERSION	 3

static double g_flFileIOTime = 0.0f;

//-----------------------------------------------------------------------------
// Purpose: Implements Audio IO on the engine's COMMON filesystem
//-----------------------------------------------------------------------------
class MakeSoundCache_ReadBinary : public IFileReadBinary
{
public:
	int open( const char *pFileName );
	int read( void *pOutput, int size, int file );
	void seek( int file, int pos );
	unsigned int tell( int file );
	unsigned int size( int file );
	void close( int file );
};


// prepend sound/ to the filename -- all sounds are loaded from the sound/ directory
int MakeSoundCache_ReadBinary::open( const char *pFileName )
{
	FileHandle_t hFile;
	double flStart = Plat_FloatTime();
	hFile = g_pFullFileSystem->Open( pFileName, "rb", "GAME" );
	g_flFileIOTime += Plat_FloatTime() - flStart;
	return (int)hFile;
}

int MakeSoundCache_ReadBinary::read( void *pOutput, int size, int file )
{
	if ( !file )
		return 0;
	double flStart = Plat_FloatTime();
	int iret = g_pFullFileSystem->Read( pOutput, size, (FileHandle_t)file );
	g_flFileIOTime += Plat_FloatTime() - flStart;
	return iret;
}

void MakeSoundCache_ReadBinary::seek( int file, int pos )
{
	if ( !file )
		return;

	double flStart = Plat_FloatTime();
	g_pFullFileSystem->Seek( (FileHandle_t)file, pos, FILESYSTEM_SEEK_HEAD );
	g_flFileIOTime += Plat_FloatTime() - flStart;
}

unsigned int MakeSoundCache_ReadBinary::tell( int file )
{
	if ( !file )
		return 0;

	double flStart = Plat_FloatTime();
	unsigned int iret = g_pFullFileSystem->Tell( (FileHandle_t)file );
	g_flFileIOTime += Plat_FloatTime() - flStart;
	return iret;
}

unsigned int MakeSoundCache_ReadBinary::size( int file )
{
	if (!file)
		return 0;

	double flStart = Plat_FloatTime();
	unsigned int iret = g_pFullFileSystem->Size( (FileHandle_t)file );
	g_flFileIOTime += Plat_FloatTime() - flStart;
	return iret;
}

void MakeSoundCache_ReadBinary::close( int file )
{
	if (!file)
		return;

	double flStart = Plat_FloatTime();
	g_pFullFileSystem->Close( (FileHandle_t)file );
	g_flFileIOTime += Plat_FloatTime() - flStart;
}

static MakeSoundCache_ReadBinary s_MakeSoundCache_ReadBinary;
static IFileReadBinary *g_pMakeSoundCache_ReadBinary = &s_MakeSoundCache_ReadBinary;

enum
{
	AUDIO_SOURCE_UNK = 0,
	AUDIO_SOURCE_WAV,
	AUDIO_SOURCE_MP3,
	AUDIO_SOURCE_VOICE,

	AUDIO_SOURCE_MAXTYPE,
};

class CSentence;
class CSfxTable;
class CAudioSourceCachedInfo : public IBaseCacheInfo
{
public:
	CAudioSourceCachedInfo();

	virtual ~CAudioSourceCachedInfo();

	CAudioSourceCachedInfo& operator =( const CAudioSourceCachedInfo& src );

	void	Clear();
	void	RemoveData();

	virtual void Save( CUtlBuffer& buf );
	virtual void Restore( CUtlBuffer& buf );
	virtual void Rebuild( char const *filename );

	void	SetType( int type )
	{
		info.m_Type = type;
	}

	void	SetBits( int bits )
	{
		info.m_bits = bits;
	}

	void	SetChannels( int channels )
	{
		info.m_channels = channels;
	}

	void	SetSampleSize( int size )
	{
		info.m_sampleSize = size;
	}

	void	SetFormat( int format )
	{
		info.m_format = format;
	}

	void	SetSampleRate( int rate )
	{
		info.m_rate = rate;
	}

	void	SetCachedDataSize( int size )
	{
		m_usCachedDataSize = (unsigned short)size;
	}

	void	SetCachedData( const byte *data )
	{
		m_pCachedData = ( byte * )data;
		flags.m_bCachedData = ( data != NULL ) ? true : false;
	}

	void	SetHeaderSize( int size )
	{
		m_usHeaderSize = (unsigned short)size;
	}

	void	SetHeaderData( const byte *data )
	{
		m_pHeader = ( byte * )data;
		flags.m_bHeader = ( data != NULL ) ? true : false;
	}

	void	SetLoopStart( int start )
	{
		m_loopStart = start;
	}

	void	SetSampleCount( int count )
	{
		m_sampleCount = count;
	}
	
	void	SetDataStart( int start )
	{
		m_dataStart = start;
	}
	void	SetDataSize( int size )
	{
		m_dataSize = size;
	}

	void	SetSentence( CSentence *sentence )
	{
		m_pSentence = sentence;
		flags.m_bSentence = ( sentence != NULL ) ? true : false;
	}

private:

	union
	{
		unsigned int infolong;
		struct
		{
			unsigned int				m_Type : 2;  // 0 1 2 or 3
			unsigned int				m_bits : 5;  // 0 to 31
			unsigned int				m_channels : 2; // 1 or 2
			unsigned int				m_sampleSize : 3; // 1 2 or 4
			unsigned int				m_format : 2; // 1 == PCM, 2 == ADPCM
			unsigned int				m_rate : 17; // 0 to 64 K
		} info;
	};

	union
	{
		byte	flagsbyte;
		struct
		{
			bool			m_bSentence : 1;
			bool			m_bCachedData : 1;
			bool			m_bHeader : 1;
		} flags;
	};

	int				m_loopStart;
	int				m_sampleCount;
	int				m_dataStart;	// offset of wave data chunk
	int				m_dataSize;		// size of wave data chunk

	unsigned short	m_usCachedDataSize;
	unsigned short	m_usHeaderSize;

	CSentence		*m_pSentence;
	byte			*m_pCachedData;
	byte			*m_pHeader;
};

class CAudioSourceMP3
{
public:

	CAudioSourceMP3( char const *filename );
	virtual ~CAudioSourceMP3();

	void				GetCacheData( CAudioSourceCachedInfo *info );

protected:
	bool						GetStartupData();

	CUtlString		m_filename;
	int				m_sampleRate;
	int				m_dataSize;
	int				m_dataStart;
};


CAudioSourceMP3::CAudioSourceMP3( char const *filename )
{
	m_filename = filename;
	m_sampleRate = 44100;
	m_dataStart = 0;

	int file = g_pMakeSoundCache_ReadBinary->open( filename );
	if ( file != -1 )
	{
		m_dataSize = g_pMakeSoundCache_ReadBinary->size( file );
		g_pMakeSoundCache_ReadBinary->close( file );
	}
	else
	{
		m_dataSize = 0;
	}
}

CAudioSourceMP3::~CAudioSourceMP3()
{
}

void CAudioSourceMP3::GetCacheData( CAudioSourceCachedInfo *info )
{
	info->SetSampleRate( m_sampleRate );
	info->SetDataStart( m_dataStart );
	// Data size gets computed in GetStartupData!!!
	info->SetDataSize( m_dataSize );
}

class CAudioSourceWave
{
public:
	CAudioSourceWave( char const *filename );
	~CAudioSourceWave( void );

	bool					GetStartupData();

	virtual void			GetCacheData( CAudioSourceCachedInfo *info );

	void					Setup( const char *pFormat, int formatSize, IterateRIFF &walk );

	void					ParseChunk( IterateRIFF &walk, int chunkName );
	void					ParseSentence( IterateRIFF &walk );
	void					ParseDataChunk( IterateRIFF &walk );

	virtual char const		*GetFileName( char *pOutBuffer, size_t bufLen );

protected:
	void					ParseCueChunk( IterateRIFF &walk );
	void					ParseSamplerChunk( IterateRIFF &walk );

	void					Init( const char *pHeaderBuffer, int headerSize );

	int				m_bits;
	int				m_rate;
	int				m_channels;
	int				m_format;
	int				m_sampleSize;
	int				m_loopStart;
	int				m_sampleCount;			// can be "samples" or "bytes", depends on format

	CUtlString		m_filename;
	CSentence		*m_pTempSentence;

	int				m_dataStart;			// offset of sample data
	int				m_dataSize;				// size of sample data

	char			*m_pHeader;
	int				m_nHeaderSize;

	int				m_nCachedDataSize;

private:
	CAudioSourceWave( const CAudioSourceWave & ); // not implemented, not allowed
};

//-----------------------------------------------------------------------------
// Purpose: Init to empty wave
//-----------------------------------------------------------------------------
CAudioSourceWave::CAudioSourceWave( char const *filename )
{
	m_filename = filename;
	m_format = 0;
	m_pHeader = NULL;
	m_nHeaderSize = 0;

	// no looping
	m_loopStart = -1;

	m_sampleSize = 1;
	m_sampleCount = 0;
	m_bits = 0;
	m_channels = 0;
	m_dataStart = 0;
	m_dataSize = 0;
	m_rate = 0;

	m_pTempSentence = NULL;
	m_nCachedDataSize = 0;
}

CAudioSourceWave::~CAudioSourceWave( void )
{
	// for non-standard waves, we store a copy of the header in RAM
	delete[] m_pHeader;
	delete m_pTempSentence;
}

void CAudioSourceWave::GetCacheData( CAudioSourceCachedInfo *info )
{
	GetStartupData();

	info->SetBits( m_bits );
	info->SetChannels( m_channels );
	info->SetSampleSize( m_sampleSize );
	info->SetFormat( m_format );
	info->SetDataStart( m_dataStart );	// offset of wave data chunk
	info->SetDataSize( m_dataSize );		// size of wave data chunk
	info->SetSampleRate( m_rate );
	info->SetLoopStart( m_loopStart );
	info->SetSampleCount( m_sampleCount );

	if ( m_pTempSentence )
	{
		CSentence *scopy = new CSentence;
		*scopy = *m_pTempSentence;
		info->SetSentence( scopy );

		// Wipe it down to basically nothing
		delete m_pTempSentence;
		m_pTempSentence = NULL;
	}

	if ( m_pHeader && m_nHeaderSize > 0 )
	{
		byte *data = new byte[ m_nHeaderSize ];
		Q_memcpy( data, m_pHeader, m_nHeaderSize );
		info->SetHeaderSize( m_nHeaderSize );
		info->SetHeaderData( data );
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
// Output : char const
//-----------------------------------------------------------------------------
char const *CAudioSourceWave::GetFileName( char *pOutBuf, size_t bufLen )
{
	Q_strncpy( pOutBuf, m_filename.String(), bufLen );
	return pOutBuf;
}

//-----------------------------------------------------------------------------
// Purpose: Init the wave data.
// Input  : *pHeaderBuffer - the RIFF fmt chunk
//			headerSize - size of that chunk
//-----------------------------------------------------------------------------
void CAudioSourceWave::Init( const char *pHeaderBuffer, int headerSize )
{
	const WAVEFORMATEX *pHeader = (const WAVEFORMATEX *)pHeaderBuffer;

	// copy the relevant header data
	m_format = LittleWord( pHeader->wFormatTag );
	m_bits = LittleWord( pHeader->wBitsPerSample );
	m_rate = LittleDWord( pHeader->nSamplesPerSec );
	m_channels = LittleWord( pHeader->nChannels );
	m_sampleSize = (m_bits * m_channels)/8;

	// this can never be zero -- other functions divide by this. 
	// this should never happen, but avoid crashing
	if ( m_sampleSize <= 0 )
	{
		m_sampleSize = 1;
	}

	if ( m_format == WAVE_FORMAT_ADPCM )
	{
		// For non-standard waves (like ADPCM) store the header, it has the decoding coefficients
		m_pHeader = new char[headerSize];
		memcpy( m_pHeader, pHeader, headerSize );
		m_nHeaderSize = headerSize;

		// treat ADPCM sources as a file of bytes.  They are decoded by the mixer
		m_sampleSize = 1;
	}
}

//-----------------------------------------------------------------------------
// Purpose: reads the actual sample data and parses it
// Input  : &walk - RIFF file
//-----------------------------------------------------------------------------
void CAudioSourceWave::ParseDataChunk( IterateRIFF &walk )
{	
	m_dataStart = walk.ChunkFilePosition() + 8;
	m_dataSize  = walk.ChunkSize();

	if ( m_format == WAVE_FORMAT_PCM )
	{
		// number of samples loaded
		m_sampleCount = m_dataSize / m_sampleSize;
	}
	else if ( m_format == WAVE_FORMAT_ADPCM )
	{
		// The ADPCM mixers treat the wave source as a flat file of bytes.
		// Since each "sample" is a byte (this is a flat file), the number of samples is the file size
		m_sampleCount = m_dataSize;
		m_sampleSize = 1;

		// file says 4, output is 16
		m_bits = 16;
	}
}

//-----------------------------------------------------------------------------
// Purpose: Parse base chunks
// Input  : &walk - riff file to parse
//		  : chunkName - name of the chunk to parse
//-----------------------------------------------------------------------------
// UNDONE: Move parsing loop here and drop each chunk into a virtual function
//			instead of this being virtual.
void CAudioSourceWave::ParseChunk( IterateRIFF &walk, int chunkName )
{
	switch( chunkName )
	{
	case WAVE_CUE:
		ParseCueChunk( walk );
		break;
	case WAVE_SAMPLER:
		ParseSamplerChunk( walk );
		break;
	case WAVE_VALVEDATA:
		ParseSentence( walk );
		break;
		// this is the audio data
	case WAVE_DATA:
		ParseDataChunk( walk );
		break;
	default:
		// unknown and don't care
		break;
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : &walk - 
//-----------------------------------------------------------------------------
void CAudioSourceWave::ParseSentence( IterateRIFF &walk )
{
	CUtlBuffer buf( 0, 0, CUtlBuffer::TEXT_BUFFER );

	buf.EnsureCapacity( walk.ChunkSize() );
	walk.ChunkRead( buf.Base() );
	buf.SeekPut( CUtlBuffer::SEEK_HEAD, walk.ChunkSize() );

	m_pTempSentence = new CSentence();
	Assert( m_pTempSentence );

	m_pTempSentence->InitFromDataChunk( buf.Base(), buf.TellPut() );

	// Throws all phonemes into one word, discards sentence memory, etc.
	m_pTempSentence->MakeRuntimeOnly();
}

//-----------------------------------------------------------------------------
// Purpose: Bastardized construction routine.  This is just to avoid complex
//			constructor functions so code can be shared more easily by sub-classes
// Input  : *pFormatBuffer - RIFF header
//			formatSize - header size
//			&walk - RIFF file
//-----------------------------------------------------------------------------
void CAudioSourceWave::Setup( const char *pFormatBuffer, int formatSize, IterateRIFF &walk )
{
	Init( pFormatBuffer, formatSize );

	while ( walk.ChunkAvailable() )
	{
		ParseChunk( walk, walk.ChunkName() );
		walk.ChunkNext();
	}
}

bool CAudioSourceWave::GetStartupData()
{
	char formatBuffer[1024];
	char nameBuf[MAX_PATH];
	const char *pName = GetFileName(nameBuf, sizeof(nameBuf));
	InFileRIFF riff( pName, *g_pMakeSoundCache_ReadBinary );

	if ( riff.RIFFName() != RIFF_WAVE )
	{
		return false;
	}

	// set up the iterator for the whole file (root RIFF is a chunk)
	IterateRIFF walk( riff, riff.RIFFSize() );

	int format = 0;
	int formatSize = 0;

	// This chunk must be first as it contains the wave's format
	// break out when we've parsed it
	while ( walk.ChunkAvailable() && format == 0 )
	{
		switch( walk.ChunkName() )
		{
		case WAVE_FMT:
			{
				if ( walk.ChunkSize() <= sizeof( formatBuffer ) )
				{
					walk.ChunkRead( formatBuffer );
					formatSize = walk.ChunkSize();
					format = ((WAVEFORMATEX *)formatBuffer)->wFormatTag;
					if( ((WAVEFORMATEX *)formatBuffer)->wBitsPerSample > 16)
					{
						Warning("Unsupported %d-bit wave file %s\n", (int)((WAVEFORMATEX *)formatBuffer)->wBitsPerSample, pName);
					}
				}
			}
			break;
		default:
			{
			}
			break;
		}
		walk.ChunkNext();
	}

	// Not really a WAVE file or no format chunk, bail
	if ( !format )
	{
		return false;
	}

	Setup( formatBuffer, formatSize, walk );

	if ( !m_dataStart || !m_dataSize )
	{
		// failed during setup
		return false;
	}

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: parses loop information from a cue chunk
// Input  : &walk - RIFF iterator
// Output : int loop start position
//-----------------------------------------------------------------------------
void CAudioSourceWave::ParseCueChunk( IterateRIFF &walk )
{
	// Cue chunk as specified by RIFF format
	// see $/research/jay/sound/riffnew.htm
	struct 
	{
		unsigned int dwName; 
		unsigned int dwPosition;
		unsigned int fccChunk;
		unsigned int dwChunkStart;
		unsigned int dwBlockStart; 
		unsigned int dwSampleOffset;
	} cue_chunk;

	int cueCount;

	// assume that the cue chunk stored in the wave is the start of the loop
	// assume only one cue chunk, UNDONE: Test this assumption here?
	cueCount = walk.ChunkReadInt();
	if ( cueCount > 0 )
	{
		walk.ChunkReadPartial( &cue_chunk, sizeof(cue_chunk) );
		m_loopStart = LittleLong( cue_chunk.dwSampleOffset );
	}
}

//-----------------------------------------------------------------------------
// Purpose: parses loop information from a 'smpl' chunk
// Input  : &walk - RIFF iterator
// Output : int loop start position
//-----------------------------------------------------------------------------
void CAudioSourceWave::ParseSamplerChunk( IterateRIFF &walk )
{
	// Sampler chunk for MIDI instruments
	// Parse loop info from this chunk too
	struct SampleLoop
	{
		unsigned int	dwIdentifier;
		unsigned int	dwType;
		unsigned int	dwStart;
		unsigned int	dwEnd;
		unsigned int	dwFraction;
		unsigned int	dwPlayCount;
	};

	struct 
	{
		unsigned int	dwManufacturer;
		unsigned int	dwProduct;
		unsigned int	dwSamplePeriod;
		unsigned int	dwMIDIUnityNote;
		unsigned int	dwMIDIPitchFraction;
		unsigned int	dwSMPTEFormat;
		unsigned int	dwSMPTEOffset;
		unsigned int	cSampleLoops;
		unsigned int	cbSamplerData;
		struct SampleLoop Loops[1];
	} samplerChunk;

	// assume that the loop end is the sample end
	// assume that only the first loop is relevant

	walk.ChunkReadPartial( &samplerChunk, sizeof(samplerChunk) );
	if ( LittleLong( samplerChunk.cSampleLoops ) > 0 )
	{
		// only support normal forward loops
		if ( LittleLong( samplerChunk.Loops[0].dwType ) == 0 )
		{
			m_loopStart = LittleLong( samplerChunk.Loops[0].dwStart );
		}
#ifdef _DEBUG
		else
		{
			char nameBuf[MAX_PATH];
			Msg("Unknown sampler chunk type %d on %s\n", LittleLong( samplerChunk.Loops[0].dwType ), GetFileName(nameBuf,sizeof(nameBuf)) );
		}
#endif
	}
	// else discard - this is some other non-loop sampler data we don't support
}

CAudioSourceCachedInfo::CAudioSourceCachedInfo() :
	infolong( 0 ),
	flagsbyte( 0 ),
	m_dataStart( 0 ),
	m_dataSize( 0 ),
	m_loopStart( 0 ),
	m_sampleCount( 0 ),
	m_usCachedDataSize( 0 ),
	m_pCachedData( 0 ),
	m_usHeaderSize( 0 ),
	m_pHeader( 0 ),
	m_pSentence( 0 )
{
}

CAudioSourceCachedInfo& CAudioSourceCachedInfo::operator =( const CAudioSourceCachedInfo& src )
{
	if ( this == &src )
		return *this;

	infolong = src.infolong;
	flagsbyte = src.flagsbyte;
	SetDataStart( src.m_dataStart );
	SetDataSize( src.m_dataSize );
	SetLoopStart( src.m_loopStart );
	SetSampleCount( src.m_sampleCount );

	CSentence *scopy = NULL;
	if ( src.m_pSentence )
	{
		scopy = new CSentence();
		*scopy = *src.m_pSentence;
	}
	SetSentence( scopy );

	m_usCachedDataSize = 0;

	m_usHeaderSize = 0;

	byte *data = NULL;

	if ( src.m_pHeader && src.m_usHeaderSize > 0 )
	{
		SetHeaderSize( src.m_usHeaderSize );
		data = new byte[ src.m_usHeaderSize ];
		Assert( data );
		Q_memcpy( data, src.m_pHeader, src.m_usHeaderSize );
	}

	SetHeaderData( data );

	return *this;
}

CAudioSourceCachedInfo::~CAudioSourceCachedInfo()
{
	Clear();
}

void CAudioSourceCachedInfo::Clear()
{
	infolong = 0;
	flagsbyte = 0;
	m_dataStart = 0;
	m_dataSize = 0;
	m_loopStart = 0;
	m_sampleCount = 0;

	delete m_pSentence;
	m_pSentence = NULL;

	delete[] m_pCachedData;
	m_pCachedData = NULL;
	m_usCachedDataSize = 0;

	delete[] m_pHeader;
	m_pHeader = NULL;
	m_usHeaderSize = 0;
}

static bool g_bSoundRebuilt = false;
void CAudioSourceCachedInfo::Rebuild( char const *filename )
{
	g_bSoundRebuilt = true;

	// Wipe any old data
	Clear();

	// Look it up from work list results
	// Get extension
	char const *ext = Q_GetFileExtension( filename );
	if ( !Q_stricmp( ext, "wav" ) )
	{
		SetType( AUDIO_SOURCE_WAV );
		CAudioSourceWave wave( filename );
		wave.GetCacheData( this );
	}
	else if ( !Q_stricmp( ext, "mp3" ) )
	{
		SetType( AUDIO_SOURCE_MP3 );
		CAudioSourceMP3 mp3( filename );
		mp3.GetCacheData( this );
	}
	else
	{
		Error( "Unexpected extension %s\n", ext );
	}
}

void CAudioSourceCachedInfo::Save( CUtlBuffer& buf )
{
	buf.PutInt( infolong );
	buf.PutChar( flagsbyte );
	buf.PutInt( m_dataStart );
	buf.PutInt( m_dataSize );
	buf.PutInt( m_loopStart );
	buf.PutInt( m_sampleCount );

	if ( flags.m_bSentence )
	{
		m_pSentence->CacheSaveToBuffer( buf, CACHED_SENTENCE_VERSION );
	}

	Assert( m_usCachedDataSize < 65535 );

	if ( flags.m_bCachedData && m_pCachedData )
	{
		buf.PutInt( m_usCachedDataSize );
		buf.Put( m_pCachedData, m_usCachedDataSize );
	}

	Assert( m_usHeaderSize <= 32767 );

	if ( flags.m_bHeader )
	{
		buf.PutShort( m_usHeaderSize );
		buf.Put( m_pHeader, m_usHeaderSize );
	}
}

void CAudioSourceCachedInfo::Restore( CUtlBuffer& buf )
{
	// Wipe any old data!!!
	Clear();

	infolong		= buf.GetInt();
	flagsbyte		= buf.GetChar();
	m_dataStart		= buf.GetInt();
	m_dataSize		= buf.GetInt();
	m_loopStart		= buf.GetInt();
	m_sampleCount	= buf.GetInt();
	if ( flags.m_bSentence )
	{
		m_pSentence = new CSentence();
		Assert( m_pSentence );
		m_pSentence->CacheRestoreFromBuffer( buf );
	}

	if ( flags.m_bCachedData )
	{
		m_usCachedDataSize = buf.GetInt();
		Assert( m_usCachedDataSize > 0 && m_usCachedDataSize < 65535 );
		if ( m_usCachedDataSize > 0 )
		{
			byte *data = new byte[ m_usCachedDataSize ];
			buf.Get( data, m_usCachedDataSize );
			SetCachedData( data );
		}
	}

	if ( flags.m_bHeader )
	{
		m_usHeaderSize = buf.GetShort();
		Assert( m_usHeaderSize > 0 && m_usHeaderSize <= 32767 );
		if ( m_usHeaderSize > 0 )
		{
			byte *data = new byte[ m_usHeaderSize ];
			buf.Get( data, m_usHeaderSize );
			SetHeaderData( data );
		}
	}
}

class CMasterCacheBuilder
{
public:
	typedef CUtlCachedFileData< CAudioSourceCachedInfo > CacheType_t;

	CMasterCacheBuilder()
	{
		m_pMasterSoundCache = NULL;
		m_pBuildingCache = NULL;
		m_nServerCount = -1;
	}

	bool Init( char const *pModPath, char const *pLanguageSuffix, bool bQuiet );
	void Shutdown();

	bool BuildMasterPrecachedSoundsCache();
	bool UpdateMasterPrecachedSoundsCache();
private:

	void Spew( char const *pFmt, ... )
	{
		if ( m_bQuiet )
			return;
		char string[ 2048 ];
		va_list argptr;
		va_start( argptr, pFmt );
		Q_vsnprintf( string, sizeof( string ), pFmt, argptr );
		va_end( argptr );

		Msg( "%s", string );
	}

	// Purpose: 
	CacheType_t *LookUpCacheEntry( const char *fn, int audiosourcetype, bool soundisprecached, CSfxTable *sfx );

	struct AudioSourceUsage_t
	{
		AudioSourceUsage_t() :
		handle( 0 ),
		count( 0u )
		{
		}
		FileNameHandle_t	handle;
		unsigned int		count;
	};

	static bool AudioSourceUsageLessFunc( const AudioSourceUsage_t& lhs, const AudioSourceUsage_t& rhs )
	{
		return lhs.handle < rhs.handle;
	}

	CacheType_t *AllocAudioCache( char const *cachename, bool bNeverCheckDisk );
	bool LoadMasterCache( char const *pchLanguage, bool bAllowEmpty );

	// Dictionary key is fullpath!!!
	struct CacheBuild_t
	{
		FileNameHandle_t		m_RelativePath;
		CAudioSourceCachedInfo	m_Info;
	};
	  
	typedef CUtlDict< CacheBuild_t, int > CacheBuildDict_t;

	void RecursiveBuildSoundList( CacheBuildDict_t& other, const char *pCurrentLanguage, const char *pCurrentDir, const char *pPathID );
	CacheType_t *BuildCacheFromList( char const *cachename, CacheBuildDict_t& list, bool fulldata, bool showprogress = false, float flProgressStart = 0.0f, float flProgressEnd = 1.0f );
	bool IsValidCache( char const *cachename );
	void RemoveCache( char const *cachename );

	enum
	{
		MAX_LIST_SIZE = 1024
	};

	bool					m_bQuiet;
	CUtlString				m_szModPath;
	CUtlString				m_szMasterCache;
	CUtlString				m_szCurrentLanguage;

	typedef enum
	{
		CACHE_MASTER,
		CACHE_BUILDING
	} SoundCacheType_t;

	void					SetCachePointer( SoundCacheType_t ptrType, CacheType_t *ptr );

	// All sounds (no startup data) referenced anywhere in game
	CacheType_t				*m_pMasterSoundCache;
	CacheType_t				*m_pBuildingCache;

	int						m_nServerCount;
};

static CMasterCacheBuilder	g_ASCache;

bool CMasterCacheBuilder::LoadMasterCache( char const *pchLanguage, bool bAllowEmpty )
{
	m_szMasterCache = CFmtStr( "%s/_master%s.cache", AUDIOSOURCE_CACHE_ROOTDIR, pchLanguage );

	Spew( "Trying cache :  '%s'\n", m_szMasterCache.String() );

	CacheType_t *cache = AllocAudioCache( m_szMasterCache.String(), true );

	Assert( cache );
	if ( !cache->Init() || 
		( !bAllowEmpty && cache->Count() == 0 ) )
	{
		Spew( "Failed to init '%s'\n", m_szMasterCache.String() );
		m_szMasterCache = "";
		delete cache;
		return false;
	}
	else
	{
		SetCachePointer( CACHE_MASTER, cache );
	}

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CMasterCacheBuilder::Init( char const *pModPath, char const *pLanguageSuffix, bool bQuiet )
{
	m_szModPath = pModPath;
	m_bQuiet = bQuiet;

	Spew( "CMasterCacheBuilder: Init\n" );

	m_szCurrentLanguage = "";
	if ( pLanguageSuffix && *pLanguageSuffix && Q_stricmp( pLanguageSuffix, "english" ) )
	{
	   	ELanguage eAudioLanguage = PchLanguageToELanguage( pLanguageSuffix );
		if ( eAudioLanguage != k_Lang_None && 
			 eAudioLanguage != k_Lang_English )
		{
			m_szCurrentLanguage = CFmtStr( "_%s", pLanguageSuffix );

			// Append appropriate search path
			//
			// Get App's Audio Language
			// 
			// We need to read the GameInfo.txt file to get the app being run. Then we need to look in the registry for the audio language for this game.
			// If the games language is non-English then we add a search path entry for this language that looks like this "game\<GAME>_<AUDIOLANG>\sound"
			KeyValues *modinfo = new KeyValues("ModInfo");
			if ( modinfo->LoadFromFile( g_pFullFileSystem, "gameinfo.txt" ) )
			{
				char baseDir[ MAX_PATH ] = { 0 };
				Q_strncpy( baseDir, m_szModPath, sizeof( baseDir ) ); // c:\main\game\ep2
				Q_StripLastDir( baseDir, sizeof( baseDir ) );   // c:\main\game
				Q_StripLastDir( baseDir, sizeof( baseDir ) );   // c:\main
				Q_StripTrailingSlash( baseDir );

				// Now add all of the foreign language paths to the top of the searchpaths list for 
				KeyValues *pSearchPaths = modinfo->FindKey( "FileSystem" )->FindKey( "SearchPaths" );
				CUtlVector<CUtlString> vSearchPaths;
				for ( KeyValues *pCur=pSearchPaths->GetFirstValue(); pCur; pCur=pCur->GetNextValue() )
				{
					const char *pPathID = pCur->GetName();
					const char *pLocation = pCur->GetString();

					if ( V_stricmp( pPathID, "game" ) == 0 && (NULL == V_strstr( pLocation, "|gameinfo_path|" ) ) )
					{
						CUtlString szFullSearchPath;
						szFullSearchPath = CFmtStr( "%s%clocalization%c%s_%s%c", baseDir, CORRECT_PATH_SEPARATOR, CORRECT_PATH_SEPARATOR, pLocation, GetLanguageShortName( eAudioLanguage ), CORRECT_PATH_SEPARATOR );
						vSearchPaths.AddToHead( szFullSearchPath );
					}
				}

				// Add each of the search paths in the same order that they occur in GameInfo text. We need to reverse the list because the AddSearchPath can only add singly to the head or tail of the list
				for ( int i = 0; i < vSearchPaths.Count(); i++ )
				{
					const CUtlString &path = vSearchPaths[i];
					g_pFullFileSystem->AddSearchPath( path.String(), "GAME", PATH_ADD_TO_HEAD );
				}
				g_pFullFileSystem->PrintSearchPaths();
			}
			modinfo->deleteThis();
		}
	}

	Spew( "Audio Caches using '%s' as suffix\n", m_szCurrentLanguage );

	g_pFullFileSystem->CreateDirHierarchy( AUDIOSOURCE_CACHE_ROOTDIR, "MOD" );

	SetCachePointer( CACHE_MASTER, NULL );
	
	return true;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CMasterCacheBuilder::Shutdown()
{
	Spew( "CMasterCacheBuilder: Shutdown\n" );

	if ( m_pMasterSoundCache )
	{
		m_pMasterSoundCache->Shutdown();
		delete m_pMasterSoundCache;
	}

	SetCachePointer( CACHE_MASTER, NULL );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *cachename - 
// Output : CacheType_t
//-----------------------------------------------------------------------------
CMasterCacheBuilder::CacheType_t *CMasterCacheBuilder::AllocAudioCache( char const *cachename, bool bNeverCheckDisk )
{
	CacheType_t *cache = new CacheType_t( cachename, AUDIOSOURCE_CACHE_VERSION, NULL, UTL_CACHED_FILE_USE_FILESIZE, bNeverCheckDisk );
	return cache;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CMasterCacheBuilder::CacheType_t *CMasterCacheBuilder::LookUpCacheEntry( const char *fn, int audiosourcetype, bool soundisprecached, CSfxTable *sfx )
{
	CacheType_t *pCache = NULL;

	// If building a cache, just shortcut thourgh to target cache
	if ( m_pBuildingCache )
	{
		pCache = m_pBuildingCache;
	}
	else 
	{
		// Grab from the full master list
		pCache = m_pMasterSoundCache;
	}

	return pCache;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *cachename - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CMasterCacheBuilder::IsValidCache( char const *cachename )
{
	CacheType_t *cache = AllocAudioCache( cachename, true );

	// This will delete any outdated .cache files
	bool valid = cache->IsUpToDate();

	delete cache;

	return valid;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *cachename - 
//-----------------------------------------------------------------------------
void CMasterCacheBuilder::RemoveCache( char const *cachename )
{
	if ( g_pFullFileSystem->FileExists( cachename, "MOD" ) )
	{
		if ( !g_pFullFileSystem->IsFileWritable( cachename, "MOD" ) )
		{
			g_pFullFileSystem->SetFileWritable( cachename, true, "MOD" );
		}
		g_pFullFileSystem->RemoveFile( cachename, "MOD" );
	}
}

void CMasterCacheBuilder::SetCachePointer( SoundCacheType_t ptrType, CacheType_t *ptr )
{
	bool dirty = false;

	switch ( ptrType )
	{
	default:
		Error( "SetCachePointer with bogus type %i\n", (int)ptrType );
		break;
	case CACHE_MASTER:
		if ( m_pMasterSoundCache != ptr )
		{
			dirty = true;
			m_pMasterSoundCache = ptr;
		}
		break;
	case CACHE_BUILDING:
		if ( m_pBuildingCache != ptr )
		{
			dirty = true;
			m_pBuildingCache = ptr;
		}
		break;
	}

	if ( dirty )
	{
		// CAudioSourceCachedInfoHandle_t::InvalidateCache();
	}
}

bool CMasterCacheBuilder::UpdateMasterPrecachedSoundsCache()
{
	char fn[ 512 ];
	Q_snprintf( fn, sizeof( fn ), "%s/%s%s.cache", AUDIOSOURCE_CACHE_ROOTDIR, MASTER_CACHE_NAME, m_szCurrentLanguage );

	Spew( "Updating '%s'\n", fn );

	CacheType_t *newCache = AllocAudioCache( fn, false );
	Assert( newCache );
	if ( newCache->Init() )
	{
		SetCachePointer( CACHE_MASTER, newCache );
	}

	Assert( m_pMasterSoundCache );
	if ( !m_pMasterSoundCache )
		return true;

	float flStart = Plat_FloatTime();

	Spew( "Updating sound cache [%d entries]\n", m_pMasterSoundCache->Count() );

	CacheBuildDict_t soundsOnDisk;
	// Build recursive list of all wav files for all languages
	RecursiveBuildSoundList( soundsOnDisk, m_szCurrentLanguage, "sound", "GAME" );

	Spew( "Found %d sound files on disk\n", soundsOnDisk.Count() );

	char soundname[ 512 ];

	m_pMasterSoundCache->SetNeverCheckDisk( false );
	m_pMasterSoundCache->ForceRecheckDiskInfo();

	int nUpdated = 0;

	for ( int i = soundsOnDisk.First(); 
		i != soundsOnDisk.InvalidIndex(); 
		i = soundsOnDisk.Next( i ) )
	{
		FileNameHandle_t& handle = soundsOnDisk[ i ].m_RelativePath;
		soundname[ 0 ] = 0;
		g_pFullFileSystem->String( handle, soundname, sizeof( soundname ) );

		g_bSoundRebuilt = false;

		// Touch the cache
		CAudioSourceCachedInfo *info = m_pMasterSoundCache->Get( soundname );
		soundsOnDisk[ i ].m_Info = *info;

		if ( g_bSoundRebuilt )
		{
			++nUpdated;
			Spew( " updated '%s'\n", (char *)&soundname[ SOUND_DIRECTORY_LENGTH ] );
		}
	}

	m_pMasterSoundCache->SetNeverCheckDisk( true );

	// Persist data to HD if dirty
	m_pMasterSoundCache->Save();

	float flEnd = Plat_FloatTime();

	Spew( "Updated %i out of %i cached files [%.3f msec]\n", nUpdated, soundsOnDisk.Count(), 1000.0f * ( flEnd - flStart ) );

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : showprogress - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CMasterCacheBuilder::BuildMasterPrecachedSoundsCache()
{
	char fn[ 512 ];
	Q_snprintf( fn, sizeof( fn ), "%s/%s%s.cache", AUDIOSOURCE_CACHE_ROOTDIR, MASTER_CACHE_NAME, m_szCurrentLanguage );

	Spew( "Rebuilding '%s'\n", fn );

	// Blow away the cache if rebuilding, which will force a full cache build
	RemoveCache( fn );

	CacheType_t *pOtherNoData = NULL;
	CacheBuildDict_t other;

	// Build recursive list of all wav files for all languages
	RecursiveBuildSoundList( other, m_szCurrentLanguage, "sound", "GAME" );

	Spew( "Found %d sounds in tree\n", other.Count() );

	pOtherNoData = BuildCacheFromList( fn, other, false, true, 0.0f, 1.0f );
	if ( pOtherNoData )
	{
		if ( m_pMasterSoundCache )
		{
			// Don't shutdown/save, since we have a new one already
			delete m_pMasterSoundCache;
		}

		// Take over ptr
		SetCachePointer( CACHE_MASTER, pOtherNoData );
	}

	return true;
}

//-----------------------------------------------------------------------------
void CMasterCacheBuilder::RecursiveBuildSoundList( CacheBuildDict_t& root, const char *pLanguage, const char *pCurrentDir, const char *pathID )
{
	FileFindHandle_t fh;
	FileNameHandle_t handle;

	char path[ 512 ];
	Q_snprintf( path, sizeof( path ), "%s/*.*", pCurrentDir );

	Q_FixSlashes( path );

	char const *fn = g_pFullFileSystem->FindFirstEx( path, pathID, &fh );
	if ( fn )
	{
		do
		{
			if ( *fn != '.' )
			{
				if ( g_pFullFileSystem->FindIsDirectory( fh ) )
				{
					char nextdir[ 512 ];
					Q_snprintf( nextdir, sizeof( nextdir ), "%s/%s", pCurrentDir, fn );

					RecursiveBuildSoundList( root, pLanguage, nextdir, pathID );
				}
				else
				{
					char ext[ 10 ];
					Q_ExtractFileExtension( fn, ext, sizeof( ext ) );

					if ( ( !Q_stricmp( ext, "wav" ) || !Q_stricmp( ext, "mp3" ) ) && !Q_stristr( fn, ".360." ) )
					{
						char relative[ 512 ];
						Q_snprintf( relative, sizeof( relative ), "%s/%s", pCurrentDir, fn );

						Q_FixSlashes( relative );
						handle = g_pFullFileSystem->FindOrAddFileName( relative );
						CacheBuild_t build;
						build.m_RelativePath = handle;
						char fullpath[ MAX_PATH ];
						g_pFullFileSystem->RelativePathToFullPath( relative, pathID, fullpath, sizeof( fullpath ) );
						root.Insert( fullpath, build );
					}
				}
			}

			fn = g_pFullFileSystem->FindNext( fh );

		} while ( fn );

		g_pFullFileSystem->FindClose( fh );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *cachename - 
//			FileNameHandle_t - 
//			soundlist - 
//			fulldata - 
//			showprogress - 
// Output : CMasterCacheBuilder::CacheType_t
//-----------------------------------------------------------------------------
CMasterCacheBuilder::CacheType_t *CMasterCacheBuilder::BuildCacheFromList( char const *cachename, CacheBuildDict_t& soundlist, bool fulldata, bool showprogress /*= false*/, float flProgressStart /*= 0.0f*/, float flProgressEnd /*= 1.0f*/ )
{
	float flStart = Plat_FloatTime();

	CacheType_t *newCache = NULL;

	newCache = AllocAudioCache( cachename, false );
	Assert( newCache );
	if ( newCache->Init() )
	{
		SetCachePointer( CACHE_BUILDING, newCache );

		int visited = 0;

		g_flFileIOTime = 0.0;
		for ( int i = soundlist.First(); i != soundlist.InvalidIndex(); i = soundlist.Next( i ) )
		{
			CacheBuild_t &entry = soundlist[ i ];

			char soundname[ MAX_PATH ] = { 0 };
			g_pFullFileSystem->String( entry.m_RelativePath, soundname, sizeof( soundname ) );
			CAudioSourceCachedInfo *info = newCache->Get( soundname );
			if ( info )
			{
				entry.m_Info = *info;
			}

			++visited;

			if ( !( visited % 100 ) )
			{
				Spew( "  progress %i/%i (%i %%)\n",
					visited, soundlist.Count(), (int)( 100.0f * ( float) visited / (float) soundlist.Count() ) );
			}

			if ( showprogress )
			{
				float frac = ( float )( visited - 1 )/( float )soundlist.Count();

				frac = flProgressStart + frac * ( flProgressEnd - flProgressStart );

				char base[ 256 ];
				Q_FileBase( soundname, base, sizeof( base ) );
				Q_strlower( base );
				// g_pSoundServices->CacheBuildingUpdateProgress( frac, base );
			}

			//Msg( "%s\n", soundlist.GetElementName( i ) );
		}

		Spew( "Touched %i cached files\n", soundlist.Count() );

		SetCachePointer( CACHE_BUILDING, NULL );

		// Persist data to HD if dirty
		newCache->Save();
	}
	else
	{
		delete newCache;
		newCache = NULL;
	}

	float flEnd = Plat_FloatTime();
	Spew( "Elapsed time:  %.2f seconds [file io %.2f seconds]\n",
		flEnd - flStart, g_flFileIOTime );

	return newCache;
}

bool CreateAudioCacheFile( char const *pchModPath, bool bQuiet )
{
	char const *language = CommandLine()->ParmValue( "-language", "" );

	g_ASCache.Init( pchModPath, language, bQuiet );
	g_ASCache.BuildMasterPrecachedSoundsCache();
	g_ASCache.Shutdown();
	return true;
}

bool UpdateAudioCacheFile( char const *pchModPath, bool bQuiet )
{
	char const *language = CommandLine()->ParmValue( "-language", "" );

	g_ASCache.Init( pchModPath, language, bQuiet );
	g_ASCache.UpdateMasterPrecachedSoundsCache();
	g_ASCache.Shutdown();
	return true;
}