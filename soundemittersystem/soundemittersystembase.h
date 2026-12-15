//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
// $NoKeywords: $
//===========================================================================//

#ifndef SOUNDEMITTERSYSTEMBASE_H
#define SOUNDEMITTERSYSTEMBASE_H
#ifdef _WIN32
#pragma once
#endif

#include "soundemittersystem/isoundemittersystembase.h"
#include "tier1/utldict.h"
#include "soundflags.h"
#include "interval.h"
#include "tier1/utlsortvector.h"
#include "tier1/mempool.h"
#include "tier2/tier2.h"

soundlevel_t TextToSoundLevel( const char *key );

// sizeof(CSoundEntry) with 32-bit UtlSymId_t (CSoundEntryName/CUtlSymbol grew 2 -> 4 bytes).
// Was 38 with the legacy 16-bit symbol ids. Kept in sync with the runtime check in soundemittersystembase.cpp.
#define SIZEOF_CSOUNDENTRY 40
#define MAX_MEASURED_SOUNDENTRIES 6124

extern CFixedBudgetMemoryPool<SIZEOF_CSOUNDENTRY, MAX_MEASURED_SOUNDENTRIES> g_SoundEntryPool;

class CSoundEntryName : private CUtlSymbol
{
public:
	// constructor, destructor
	CSoundEntryName() : CUtlSymbol(UTL_INVAL_SYMBOL) {}
	CSoundEntryName( UtlSymId_t id ) : CUtlSymbol(id) {}
	CSoundEntryName( CSoundEntryName const& sym ) : CUtlSymbol(sym.m_Id) {}

	void SetSymbol( const CUtlSymbol &src ) { m_Id = (UtlSymId_t)src; }
	const CUtlSymbol &GetSymbol() const { return *this; }

	// operator=
	CSoundEntryName& operator=( CSoundEntryName const& src ) { m_Id = src.m_Id; return *this; }

	// operator==
	bool operator==( CSoundEntryName const& src ) const { return m_Id == src.m_Id; }
	bool operator==( UtlSymId_t id ) const { return m_Id == id; }

	// Is valid?
	bool IsValid() const { return m_Id != UTL_INVAL_SYMBOL; }

	// Gets at the symbol
	operator UtlSymId_t const() const { return m_Id; }
};


struct CSoundEntry
{
	CSoundEntryName				m_Name;
	CSoundParametersInternal	m_SoundParams;
	uint16						m_nScriptFileIndex;
	bool						m_bRemoved : 1;
	bool						m_bIsOverride : 1;

	BIND_TO_FIXED_BUDGET_POOL( g_SoundEntryPool );

	bool						IsOverride() const
	{
		return m_bIsOverride;
	}
	class CSoundEntryLess
	{
	public:
		bool Less( CSoundEntry * const & lhs, CSoundEntry *const & rhs, void *pCtx )
		{
			return ( static_cast<UtlSymId_t>(lhs->m_Name) < static_cast<UtlSymId_t>(rhs->m_Name) );
		}
	};
};

//-----------------------------------------------------------------------------
// Purpose: Base class for sound emitter system handling (can be used by tools)
//-----------------------------------------------------------------------------
class CSoundEmitterSystemBase : public CTier2AppSystem< ISoundEmitterSystemBase >
{
	typedef CTier2AppSystem< ISoundEmitterSystemBase > BaseClass;

public:
	CSoundEmitterSystemBase();
	virtual ~CSoundEmitterSystemBase() { }

	// Methods of IAppSystem
	virtual bool Connect( CreateInterfaceFn factory );
	virtual void Disconnect();
	virtual void *QueryInterface( const char *pInterfaceName );

public:

	virtual bool ModInit();
	virtual void ModShutdown();

	virtual int	GetSoundIndex( const char *pName ) const;
	virtual bool IsValidIndex( int index );
	virtual int GetSoundCount( void );

	virtual const char *GetSoundName( int index );
	virtual bool GetParametersForSound( const char *soundname, CSoundParameters& params, gender_t gender, bool isbeingemitted = false );
	virtual const char *GetWaveName( CUtlSymbol& sym );

	virtual CUtlSymbol AddWaveName( const char *name );

	virtual soundlevel_t LookupSoundLevel( const char *soundname );
	virtual const char *GetWavFileForSound( const char *soundname, char const *actormodel );
	virtual const char *GetWavFileForSound( const char *soundname, gender_t gender );

	virtual int		CheckForMissingWavFiles( bool verbose );
	virtual const char *GetSourceFileForSound( int index ) const;
	// Iteration methods
	virtual int		First() const;
	virtual int		Next( int i ) const;
	virtual int		InvalidIndex() const;

	virtual CSoundParametersInternal *InternalGetParametersForSound( int index );


	// The host application is responsible for dealing with dirty sound scripts, etc.
	virtual bool		AddSound( const char *soundname, const char *scriptfile, const CSoundParametersInternal& params );
	virtual void		RemoveSound( const char *soundname );

	virtual void		MoveSound( const char *soundname, const char *newscript );

	virtual void		RenameSound( const char *soundname, const char *newname );
	virtual void		UpdateSoundParameters( const char *soundname, const CSoundParametersInternal& params );

	virtual int			GetNumSoundScripts() const;
	virtual char const	*GetSoundScriptName( int index ) const;
	virtual bool		IsSoundScriptDirty( int index ) const;
	virtual int			FindSoundScript( const char *name ) const;

	virtual void		SaveChangesToSoundScript( int scriptindex );

	virtual void		ExpandSoundNameMacros( CSoundParametersInternal& params, char const *wavename );
	virtual gender_t	GetActorGender( char const *actormodel );
	virtual void		GenderExpandString( char const *actormodel, char const *in, char *out, int maxlen );
	virtual void		GenderExpandString( gender_t gender, char const *in, char *out, int maxlen );
	virtual bool		IsUsingGenderToken( char const *soundname );
	virtual unsigned int GetManifestFileTimeChecksum();

	virtual bool			GetParametersForSoundEx( const char *soundname, HSOUNDSCRIPTHANDLE& handle, CSoundParameters& params, gender_t gender, bool isbeingemitted = false );
	virtual soundlevel_t	LookupSoundLevelByHandle( char const *soundname, HSOUNDSCRIPTHANDLE& handle );
	virtual char const		*GetSoundNameForHash( unsigned int hash ); // Returns NULL if hash not found!!!
	virtual unsigned int	HashSoundName( char const *pchSndName );
	virtual bool			IsValidHash( unsigned int hash );

	// Called from both client and server (single player) or just one (server only in dedicated server and client only if connected to a remote server)
	// Called by LevelInitPreEntity to override sound scripts for the mod with level specific overrides based on custom mapnames, etc.
	virtual void			AddSoundOverrides( char const *scriptfile );

	// Called by either client or server in LevelShutdown to clear out custom overrides
	virtual void			ClearSoundOverrides();

	virtual void			DescribeSound( char const *soundname );
	virtual void			Flush();

private:

	void AddSoundsFromFile( const char *filename, bool bPreload, bool bIsOverride = false );

	bool		InitSoundInternalParameters( const char *soundname, KeyValues *kv, CSoundParametersInternal& params );

	void LoadGlobalActors();

	float	TranslateAttenuation( const char *key );
	soundlevel_t	TranslateSoundLevel( const char *key );
	int TranslateChannel( const char *name );

	int		FindBestSoundForGender( SoundFile *pSoundnames, int c, gender_t gender );
	void	EnsureAvailableSlotsForGender( SoundFile *pSoundnames, int c, gender_t gender );
	void	AddSoundName( CSoundParametersInternal& params, char const *wavename, gender_t gender );

	void	AddHash( char const *pchSoundName, int nIndex );
	void	RemoveHash( char const *pchSoundName );

	CUtlDict< gender_t, uint8 >					m_ActorGenders;
	CUtlSortVector< CSoundEntry *, CSoundEntry::CSoundEntryLess >				m_Sounds;

    CUtlVector< CSoundEntry * >			m_SavedOverrides; 
	CUtlVector< FileNameHandle_t >				m_OverrideFiles;

	struct CSoundScriptFile
	{
		FileNameHandle_t hFilename;
		bool		dirty;
	};

	CUtlVector< CSoundScriptFile >	m_SoundKeyValues;
	int					m_nInitCount;
	unsigned int		m_uManifestPlusScriptChecksum;

	CUtlSymbolTable		m_Waves;
	CUtlSymbolTableMT	m_SoundNames;

	// This is a reverse mapping from crc of the soundname to the sound entry
	CUtlMap< unsigned int, CSoundEntry* >	m_HashToSoundEntry;
};

#endif // SOUNDEMITTERSYSTEMBASE_H
