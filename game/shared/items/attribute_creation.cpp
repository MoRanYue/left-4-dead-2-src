//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "attribute_base.h"
#include "attribute_manager.h"
#include "utldict.h"
#include "filesystem.h"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"


char *szEntityQualityStrings[AE_MAX_TYPES] =
{
	"Normal",
	"Magical",
	"Rare",
	"Unique",
};

entityquality_t GetEntityQualityFromString( const char *sQuality )
{
	for ( int i = 0; i < AE_MAX_TYPES; i++ )
	{
		if ( !Q_strnicmp( sQuality, szEntityQualityStrings[i], 16 ) )
			return (entityquality_t)i;
	}

	return AE_NORMAL;
}

// Global unique attribute instance. The next attribute
// spawned will use this attribute instance.
int		g_iNextAttributeInstance;

//==================================================================================
// ATTRIBUTE SYSTEM
//==================================================================================
CAttributeSystem g_AttributeSystem;

//-----------------------------------------------------------------------------
// Constructor, destructor
//-----------------------------------------------------------------------------
CAttributeSystem::CAttributeSystem( void )
{
	m_bAttributeDataLoaded = false;
	m_pKVAttributeData = NULL;
}

//-----------------------------------------------------------------------------
// Inherited from IAutoServerSystem
//-----------------------------------------------------------------------------
void CAttributeSystem::LevelInitPreEntity( void )
{
	g_iNextAttributeInstance = 1;
	ParseAttributeDataFile();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CAttributeSystem::LevelShutdownPostEntity( void )
{
	if ( m_pKVAttributeData )
	{
		m_pKVAttributeData->deleteThis();
		m_pKVAttributeData = NULL;
	}

	m_Attributes.Purge();
	m_bAttributeDataLoaded = false;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CAttributeSystem::Shutdown( void )
{
}

//-----------------------------------------------------------------------------
// Clear out the stats + their history
//-----------------------------------------------------------------------------
void CAttributeSystem::ParseAttributeDataFile( void )
{
	if ( m_bAttributeDataLoaded )
		return;

	m_pKVAttributeData = new KeyValues( "AttributeDatafile" );
	if ( !m_pKVAttributeData->LoadFromFile( filesystem, "scripts/items/attributes.txt" ) )
	{
		Warning("No scripts/items/attributes.txt file found. Unable to create attributes.\n");
		m_pKVAttributeData->deleteThis();
		return;
	}

	m_bAttributeDataLoaded = true;

	CUniformRandomStream randomStream;
	randomStream.SetSeed( gpGlobals->curtime );

	// Now parse all the attributes
	KeyValues *pKVAttribute = m_pKVAttributeData->GetFirstSubKey();
	while ( pKVAttribute )
	{
		// Get the attribute class
		const char *pszAttributeClass = pKVAttribute->GetString( "attribute_class", NULL );
		if ( pszAttributeClass )
		{
			// Create the attribute
			CAttributeBase *pAttribute = CreateAttributeByName( pszAttributeClass );
			if ( pAttribute )
			{
				// Tell the attribute to parse it's data
				pAttribute->ParseFromKeyValues( pKVAttribute );
				pAttribute->PostParse( &randomStream );

				// Create a new chunk section and add it to our list
				int index = m_Attributes.AddToTail();
				m_Attributes[index].pAttribute = pAttribute;
				m_Attributes[index].pKVAttribute = pKVAttribute;
				m_Attributes[index].iIndex = index;
			}
			else
			{
				Warning("Attribute \"%s\" has an invalid attribute_class: \"%s\"\n", pKVAttribute->GetName(), pszAttributeClass );
			}
		}
		else
		{
			Warning("Attribute \"%s\" has no specified 'attribute_class'\n", pKVAttribute->GetName() );
		}

		pKVAttribute = pKVAttribute->GetNextKey();
	}
}	





//==================================================================================
// ATTRIBUTE FACTORY
//==================================================================================
//-----------------------------------------------------------------------------
// Purpose: Creates an attribute by string name
//-----------------------------------------------------------------------------
CAttributeBase *CreateAttributeByName( const char *className )
{
	CAttributeBase *pAttribute = AttributeFactoryDictionary()->Create( className );
	Assert( pAttribute );
	return pAttribute;
}

//-----------------------------------------------------------------------------
// Attribute creation factory
//-----------------------------------------------------------------------------
class CAttributeFactoryDictionary : public IAttributeFactoryDictionary
{
public:
	CAttributeFactoryDictionary();

	virtual void InstallFactory( IAttributeFactory *pFactory, const char *pClassName );
	virtual CAttributeBase *Create( const char *pClassName );

private:
	IAttributeFactory *FindFactory( const char *pClassName );

	CUtlDict< IAttributeFactory *, unsigned short > m_Factories;
};


//-----------------------------------------------------------------------------
// Singleton accessor
//-----------------------------------------------------------------------------
IAttributeFactoryDictionary *AttributeFactoryDictionary()
{
	static CAttributeFactoryDictionary s_AttributeFactory;
	return &s_AttributeFactory;
}


//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CAttributeFactoryDictionary::CAttributeFactoryDictionary() : m_Factories( true, 0, 128 )
{
}


//-----------------------------------------------------------------------------
// Finds a new factory
//-----------------------------------------------------------------------------
IAttributeFactory *CAttributeFactoryDictionary::FindFactory( const char *pClassName )
{
	unsigned short nIndex = m_Factories.Find( pClassName );
	if ( nIndex == m_Factories.InvalidIndex() )
		return NULL;
	return m_Factories[nIndex];
}


//-----------------------------------------------------------------------------
// Install a new factory
//-----------------------------------------------------------------------------
void CAttributeFactoryDictionary::InstallFactory( IAttributeFactory *pFactory, const char *pClassName )
{
	Assert( FindFactory( pClassName ) == NULL );
	m_Factories.Insert( pClassName, pFactory );
}


//-----------------------------------------------------------------------------
// Instantiate something using a factory
//-----------------------------------------------------------------------------
CAttributeBase *CAttributeFactoryDictionary::Create( const char *pClassName )
{
	IAttributeFactory *pFactory = FindFactory( pClassName );
	if ( !pFactory )
	{
		Warning("Attempted to create unknown attribute type %s!\n", pClassName );
		return NULL;
	}

	return pFactory->Create( pClassName );
}


BEGIN_NETWORK_TABLE_NOBASE( randomattributecriteria_t, DT_randomattributecriteria_t )
#ifndef CLIENT_DLL
	SendPropInt( SENDINFO( iRandomSeed ) ),
	SendPropInt( SENDINFO( entityType ), 4, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( iAttributeLevel ), 12, SPROP_UNSIGNED ),
#else
	RecvPropInt( RECVINFO( iRandomSeed ) ),
	RecvPropInt( RECVINFO( entityType ) ),
	RecvPropInt( RECVINFO( iAttributeLevel ) ),
#endif
END_NETWORK_TABLE()



//==================================================================================================================
// RANDOM ATTRIBUTE GENERATION
//===================================================================================================================
//-----------------------------------------------------------------------------
// Purpose: Get a random attribute matching the specified criteria
//-----------------------------------------------------------------------------
CAttributeBase *CAttributeSystem::GenerateRandomAttribute( randomattributecriteria_t *pCriteria, KeyValues *pKVAttribData )
{
	if ( !m_bAttributeDataLoaded || !m_Attributes.Count() || !pKVAttribData )
		return NULL;

	// Go through our list of attributes and create a new list of 
	// attributes that pass the specified criteria
	CUtlVector<attributesystemlist_t*>	pValidAttributes;
	int iNumAttributes = m_Attributes.Count();
	for ( int i = 0; i < iNumAttributes; i++ )
	{
		if ( m_Attributes[i].pAttribute->PassesCriteria( pCriteria, pKVAttribData->FindKey( "allowed_attributes" ) ) )
		{
			// Make sure we don't already have one of the same class
			if ( !pCriteria->pManager->GetAttributeByClass( m_Attributes[i].pAttribute->GetClassname() ) )
			{
				pValidAttributes.AddToTail( &m_Attributes[i] );
			}
		}
	}

	// No valid attributes?
	int iValidAttributes = pValidAttributes.Count();
	if ( !iValidAttributes )
		return NULL;

	// Now randomly select one
	int iChosenAttribute = pCriteria->pManager->m_RandomStream.RandomInt( 0, (iValidAttributes-1) );
	KeyValues *pKVChosenAttribute = pValidAttributes[iChosenAttribute]->pKVAttribute;

	return GenerateAttribute( pCriteria, pValidAttributes[iChosenAttribute]->iIndex, pKVChosenAttribute );
}

//-----------------------------------------------------------------------------
// Purpose: Generate an attribute from a block of keyvalues
//-----------------------------------------------------------------------------
CAttributeBase *CAttributeSystem::GenerateAttribute( randomattributecriteria_t *pCriteria, int iAttributeInstance, KeyValues *pKV )
{
	if ( !m_bAttributeDataLoaded || !m_Attributes.Count() )
		return NULL;

	// Create a new instance of the chosen attribute
	const char *pszAttributeClass = pKV->GetString( "attribute_class", NULL );
	CAttributeBase *pAttribute = CreateAttributeByName( pszAttributeClass );
	if ( pAttribute )
	{
		// Set it's attribute index
		pAttribute->SetAttribIndex( iAttributeInstance );

		// Tell the attribute to parse it's data
		pAttribute->ParseFromKeyValues( pKV );
		pAttribute->PostParse( &pCriteria->pManager->m_RandomStream );

		// Set it's instance index
		pAttribute->SetInstance( g_iNextAttributeInstance );
		g_iNextAttributeInstance++;
	}

	return pAttribute;
}
