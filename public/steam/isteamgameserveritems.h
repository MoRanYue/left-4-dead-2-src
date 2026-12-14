//====== Copyright © 1996-2008, Valve Corporation, All rights reserved. =======
//
// Purpose: interface for game servers to persisted items in steam
//
//=============================================================================

#ifndef ISTEAMGAMESERVERITEMS_H
#define ISTEAMGAMESERVERITEMS_H
#ifdef _WIN32
#pragma once
#endif

#include "isteamclient.h"
#include "isteamuseritems.h"

// Handle to an item generation request
typedef int32 HNewItemRequest;		

// Maximum string length in item create APIs
const int k_cchCreateItemLen	= 64;	

// Operators for BAddNewItemCriteria
enum EItemCriteriaOperator
{
	k_EOperator_String_EQ = 0,				// Field is string equal to value
	k_EOperator_Not = 1,					// Logical not
	k_EOperator_String_Not_EQ = 1,			// Field is not string equal to value
	k_EOperator_Float_EQ = 2,				// Field as a float is equal to value
	k_EOperator_Float_Not_EQ = 3,			// Field as a float is not equal to value
	k_EOperator_Float_LT = 4,				// Field as a float is less than value
	k_EOperator_Float_Not_LT = 5,			// Field as a float is not less than value
	k_EOperator_Float_LTE = 6,				// Field as a float is less than or equal value
	k_EOperator_Float_Not_LTE = 7,			// Field as a float is not less than or equal value
	k_EOperator_Float_GT = 8,				// Field as a float is greater than value
	k_EOperator_Float_Not_GT = 9,			// Field as a float is not greater than value
	k_EOperator_Float_GTE = 10,				// Field as a float is greater than or equal value
	k_EOperator_Float_Not_GTE = 11,			// Field as a float is not greater than or equal value
	k_EOperator_Subkey_Contains = 12,		// Field contains value as a subkey
	k_EOperator_Subkey_Not_Contains = 13,	// Field does not contain value as a subkey

	// Must be last
	k_EItemCriteriaOperator_Count = 14,
};


class ISteamGameServerItems
{
public:
	// Loads the items for the given player for the current game from steam and 
	// caches them locally. The result is returned in a GSItemCount_t callback.
	virtual SteamAPICall_t LoadItems( CSteamID ownerID ) = 0;

	// Gets the number of items owned by the given player for the current game. 
	// The result is returned in a GSItemCount_t callback.
	virtual SteamAPICall_t GetItemCount( CSteamID ownerID ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose: Gets the details for an item. This function is meant to be used
	//			when you want to iterate through all items a given player owns for
	//			the current game.
	// Input:	ownerID -		The player who owns the item.
	//			iIndex -		Item index to get. It must be greater or equal to
	//				zero and less than the number of items owned, which is found in
	//				the return from LoadItems() and GetItemCount().
	//			pulItemID -		(out) Unique ID of the item.
	//			punItemDefIndex - (out) The item's index into the item definition
	//				file that describes the item's type.
	//			punItemLevel -	(out) The item's level.
	//			peQuality -		(out) The item's quality (rarity).
	//			punInventoryPos - (out) The item's game-managed inventory token.
	//			punQuantity - (out) Quantity value for the item, used for 
	//				stackable items like money and ammo.
	//			punAttributeCount - (out) The number of custom attributes the item
	//				has. Use GetItemAttribute() to get them.
	// Output:	True if iIndex was valid, false otherwise. The out parameters are
	//			set only if the function returns true.
	//-----------------------------------------------------------------------------
	virtual bool GetItemIterative( CSteamID ownerID, 
								   uint32 iIndex, 
								   uint64 *pulItemID, 
								   uint32 *punItemDefIndex, 
								   uint32 *punItemLevel, 
								   EItemQuality *peQuality,
								   uint32 *punInventoryPos, 
								   uint32 *punQuantity,
								   uint32 *punAttributeCount ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose: Gets the details for an item.
	// Input:	ulItemID -		Unique ID of the item to get details for.
	//			pOwernerID -	(out) The owner of the item.
	//			punItemDefIndex - (out) The item's index into the item definition
	//				file that describes the item's type.
	//			punItemLevel -	(out) The item's level.
	//			peQuality -		(out) The item's quality (rarity).
	//			punInventoryPos - (out) The item's game-managed inventory token.
	//			punQuantity - (out) Quantity value for the item, used for 
	//				stackable items like money and ammo.
	//			punAttributeCount - (out) The number of custom attributes the item
	//				has. Use GetItemAttribute() to get them.
	// Output:	True if the item was found, false otherwise. The out parameters
	//			are set only if the function returns true.
	//-----------------------------------------------------------------------------
	virtual bool GetItemByID( uint64 ulItemID, 
							  CSteamID *pOwnerID,
							  uint32 *punItemDefIndex, 
							  uint32 *punItemLevel, 
							  EItemQuality *peQuality,
							  uint32 *punInventoryPos, 
							  uint32 *punQuantity,
							  uint32 *punAttributeCount ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose: Gets a custom attribute for an item.
	// Input:	ulItemID -			Unique ID of the item to get an attribute for.
	//			unAttributeIndex -	Index of the attribute to get. It must be 
	//				greater or equal to zero and less than the number of custom
	//				attributes the item has, which can be found using either 
	//				GetItemIterative() or GetItemByID().
	//			punAttributeDefIndex -	(out) The attribute's index into the 
	//				attribute definition file that describes the attribute's type.
	//			pflAttributeValue -	(out) The value of the custom attribute.
	// Output:	True if the index was valid, false otherwise. The out parameters
	//			are set only if the function returns true.
	//-----------------------------------------------------------------------------
	virtual bool GetItemAttribute( uint64 ulItemID, uint32 unAttributeIndex, uint32 *punAttributeDefIndex, float *pflAttributeValue ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose:	Creates a request to generate a new item.
	// Input:	steamID -		The player to generate an item for. 
	//	NOTE: The steamID must be either the steam ID of a player playing on the
	//		server or the steamID of the game server itself. If a player's ID is
	//		used, then the item will be given directly to that player. If the
	//		game server's ID is used, then the item will be generated for the game
	//		server with a temporary ID. The item then can be transfered to a player
	//		who claims it in game with GrantItemToUser().
	// Returns:	A handle to the request.
	//-----------------------------------------------------------------------------
	virtual HNewItemRequest	CreateNewItemRequest( CSteamID steamID ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose:	Specifies the level the new item will be. The item generator will
	//	consider only items that can exist at the given level. If this is not 
	//	called, the item level will be determined by the definition of the chosen 
	//	item.
	// Input:	handle - A handle from a previous call to CreateNewItemRequest().
	//			unItemLevel - The level the item will be.
	// Returns:	False if there was an error, true otherwise.
	//-----------------------------------------------------------------------------
	virtual bool AddNewItemLevel( HNewItemRequest handle, uint32 unItemLevel ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose:	Specifies the quality (rarity) the new item will be. The item 
	//	generator will consider only items that can have that quality. If 
	//	k_EItemQuality_Any is used, the item generator will randomly pick a quality 
	//	and then find am item matching the chosen value. If this is not called, the 
	//	item quality will be determined by the definition of the chosen item.
	// Input:	handle - A handle from a previous call to CreateNewItemRequest().
	//			eQuality - The level the item will be.
	// Returns:	False if there was an error, true otherwise.
	//-----------------------------------------------------------------------------
	virtual bool AddNewItemQuality( HNewItemRequest handle, EItemQuality eQuality ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose:	Specifies the initial inventory token for the item.
	// Input:	handle - A handle from a previous call to CreateNewItemRequest().
	//			unInventoryPos - The item's initial inventory token.
	// Returns:	False if there was an error, true otherwise.
	//-----------------------------------------------------------------------------
	virtual bool SetNewItemInitialInventoryPos( HNewItemRequest handle, uint32 unInventoryPos ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose:	Specifies the initial quantity for the item.
	// Input:	handle - A handle from a previous call to CreateNewItemRequest().
	//			unQuantity - The item's initial quantity.
	// Returns:	False if there was an error, true otherwise.
	//-----------------------------------------------------------------------------
	virtual bool SetNewItemInitialQuantity( HNewItemRequest handle, uint32 unQuantity ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose:	Adds criteria to an item creation request that the randomly 
	//			generated item will match.
	// Input:	handle - A handle from a previous call to CreateNewItemRequest().
	//			pchField - The field of the item definition that will provide the 
	//				left-hand side for the operator.
	//			eOperator - The operator to apply to this check. Must be one of
	//				string or subkey operators from EItemCriteriaOperator.
	//			pchValue - The value for the right-hand side of the operator.
	//			bRequired - True if the system should reject item definitions not
	//				containing a field matching pchField. False if those definitions
	//				can be considered.
	// Returns:	True if the condition was added, false if there was an error.
	//-----------------------------------------------------------------------------
	virtual bool AddNewItemCriteria( HNewItemRequest handle, const char *pchField, EItemCriteriaOperator eOperator, const char *pchValue, bool bRequired ) = 0;

	// Overload for use with the Float operators of EItemCriteriaOperator.
	virtual bool AddNewItemCriteria( HNewItemRequest handle, const char *pchField, EItemCriteriaOperator eOperator, float flValue, bool bRequired ) = 0;

	// Sends the request to generate a new item. Expect the result in a GSNewItemRequestResponse_t callback.
	virtual SteamAPICall_t SendNewItemRequest( HNewItemRequest handle ) = 0;

	// Grants a temporary item generated for the game server to a player. If successful, the item
	// will be assigned a permanent ID and moved to the recipient's list.
	virtual SteamAPICall_t GrantItemToUser( uint64 ulItemID, CSteamID steamIDRecipient ) = 0;

	// Deletes a temporary item generated for the game server. This should be called when an item
	// cannot be claimed by players.
	virtual SteamAPICall_t DeleteTemporaryItem( uint64 ulItemID ) = 0;

	// Deletes all temporary items generated for the game server. This should be called when all items 
	// that have not been claimed cannot be claimed by players, like when the server switches levels.
	virtual SteamAPICall_t DeleteAllTemporaryItems( ) = 0;

	// Updates the quantity field for an item
	virtual SteamAPICall_t UpdateQuantity( uint64 ulItemID, uint32 unNewQuantity ) = 0;

	// Gets the data blob for the item
	virtual SteamAPICall_t GetItemBlob( uint64 ulItemID ) = 0;

	// Sets the data blob for the item
	virtual SteamAPICall_t SetItemBlob( uint64 ulItemID, const void *pubBlob, uint32 cubBlob ) = 0;
};


#define STEAMGAMESERVERITEMS_INTERFACE_VERSION "STEAMGAMESERVERITEMS_INTERFACE_VERSION004"

// callbacks

// Callback used for the result of LoadItems() and GetItemCount()
struct GSItemCount_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks };
	CSteamID m_OwnerID;					// User the request was for
	EItemRequestResult m_eResult;		// Result of the request
	uint32 m_unCount;					// If the request was successful, the number of 
										// items m_OwnerID owns for the current game 
};

// Callback used for the result of SendNewItemRequest()
struct GSNewItemRequestResponse_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 1 };
	CSteamID	m_SteamID;				// User the item request was for
	EItemRequestResult m_eResult;		// Result of the request
	uint64		m_ulItemID;				// ID of the new item, or INVALID_ITEM_ID
										// if the request failed
	HNewItemRequest m_hRequest;			// Handle used to send the request
};

// Received when a player has updated the inventory position for an item
struct GSItemInventoryPosUpdated_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 2 };
	CSteamID	m_SteamID;				// Owner of the updated item
	uint64		m_ulItemID;				// Unique ID of the updated item
};

// Received when a player has dropped (deleted) an item
struct GSItemDropped_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 3 };
	CSteamID	m_SteamID;				// Owner of the dropped item
	uint64		m_ulItemID;				// Unique ID of the dropped item
};

// Callback used for the result of GrantItemToUser()
struct GSGrantItemToUser_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 4 };
	EItemRequestResult m_eResult;		// Result of the request
	uint64		m_ulItemIDOld;			// Old ID of the granted item
	uint64		m_ulItemIDPermanent;	// New, permanent ID for the item
	CSteamID	m_SteamID;				// Player the item was granted to
};

// Callback used for the result of DeleteTemporaryItem()
struct GSDeleteTemporaryItem_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 5 };
	EItemRequestResult m_eResult;		// Result of the request
	uint64		m_ulItemID;				// ID of the deleted item
};

// Callback used for the result of DeleteAllTemporaryItems()
struct GSDeleteAllTemporaryItems_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 6 };
	EItemRequestResult m_eResult;		// Result of the request
};

// Callback used when the game server gets an item from some other source than the
// game server
struct GSItemAdded_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 7 };
	CSteamID m_SteamID;				// SteamID of the player who received the item
	uint64 m_ulItemID;				// Unique ID of the new item the player now owns
};

// Callback used for the result of GetItemBlob()
struct GSGetItemBlobResponse_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 8 };
	uint64 m_ulItemID;
	EItemRequestResult m_eResult;
	uint8  m_pubBlob[1024];
	int32  m_cubBlob;
};

// Callback used for the result of SetItemBlob()
struct GSSetItemBlobResponse_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 9 };
	uint64 m_ulItemID;
	EItemRequestResult m_eResult;
};

// Callback used for the result of UpdateQuantity()
struct GSUpdateQuantity_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 10 };
	uint64 m_ulItemID;
	EItemRequestResult m_eResult;
};

// This callback is sent when steam has refreshed the loaded items.
// When this callback is received the game should get all the items
// again to make sure that everything is in sync.
struct GSItemsRefreshed_t
{
	enum { k_iCallback = k_iSteamGameServerItemsCallbacks + 11 };
};


#endif // ISTEAMGAMESERVERITEMS_H
