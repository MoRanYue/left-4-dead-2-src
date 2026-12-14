//====== Copyright © 1996-2008, Valve Corporation, All rights reserved. =======
//
// Purpose: interface to user persisted items in steam
//
//=============================================================================

#ifndef ISTEAMUSERITEMS_H
#define ISTEAMUSERITEMS_H
#ifdef _WIN32
#pragma once
#endif

#include "isteamclient.h"

const uint64 INVALID_ITEM_ID	= (uint64)-1;

const int32	 k_nItemQuality_Any = -1;

// Persistent item quality (rarity)
enum EItemQuality
{
	// If k_EItemQuality_Any is used in an item request a random quality will be chosen
	k_EItemQuality_Invalid		= -2,
	k_EItemQuality_Any			= -1,		
	k_EItemQuality_Normal		= 0,	
	k_EItemQuality_Common		= 1,	
	k_EItemQuality_Rare			= 2,	
	k_EItemQuality_Unique		= 3,	

	k_EItemQuality_Count		= 4,
};

// Result codes for item server APIs
enum EItemRequestResult
{
	k_EItemRequestResultOK = 0,				// Request succeeded
	k_EItemRequestResultDenied = 1,			// Request denied
	k_EItemRequestResultServerError = 2,	// Request failed due to a temporary server error
	k_EItemRequestResultTimeout = 3,		// Request timed out
	k_EItemRequestResultInvalid = 4,		// Request was corrupt
	k_EItemRequestResultNoMatch = 5,		// No item definition matched the request
	k_EItemRequestResultUnknownError = 6,	// Request failed with an unknown error
	k_EItemRequestResultNotLoggedOn = 7,	// Client not logged on to steam
};


class ISteamUserItems
{
public:
	// Loads the items for the current player and game from steam and caches them
	// locally. The result is returned in a UserItemCount_t callback.
	virtual SteamAPICall_t LoadItems( ) = 0;

	// Gets the number of items owned by the current player for the current game. 
	// The result is returned in a UserItemCount_t callback.
	virtual SteamAPICall_t GetItemCount( ) = 0;


	//-----------------------------------------------------------------------------
	// Purpose: Gets the details for an item. This function is meant to be used
	//			when you want to iterate through all items for the current player
	//			owns for the current game.
	// Input:	iIndex -		Item index to get. It must be greater or equal to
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
	virtual bool GetItemIterative( uint32 iIndex, 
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

	// Updates the game-managed inventory token for an item. The inventory
	// token is an integer meant to represent the inventory position of an
	// item. The game is free to decide what the values of this field mean.
	virtual SteamAPICall_t UpdateInventoryPos( uint64 ulItemID, uint32 unNewInventoryPos ) = 0;

	// Drops (deletes) the specified item. The current user must own the item.
	virtual SteamAPICall_t DropItem( uint64 ulItemID ) = 0;

	// Gets the data blob for the item
	virtual SteamAPICall_t GetItemBlob( uint64 ulItemID ) = 0;

	// Sets the data blob for the item
	virtual SteamAPICall_t SetItemBlob( uint64 ulItemID, const void *pubBlob, uint32 cubBlob ) = 0;

};


#define STEAMUSERITEMS_INTERFACE_VERSION "STEAMUSERITEMS_INTERFACE_VERSION003"

// callbacks

// Callback used for the result of LoadItems() and GetItemCount()
struct UserItemCount_t
{
	enum { k_iCallback = k_iSteamUserItemsCallbacks };
	CGameID m_gameID;				// ID of the current game
	EItemRequestResult m_eResult;	// Result of the request
	uint32 m_unCount;				// If the request was successful, the number of 
									// items the current player owns for the current game 
};

// Callback used for the result of UpdateInventoryPos()
struct UpdateInventoryPosResponse_t
{
	enum { k_iCallback = k_iSteamUserItemsCallbacks + 1 };
	uint64 m_ulItemID;				// Unique ID of the item updated
	EItemRequestResult m_eResult;	// Result of the request
};

// Callback used for the result of DropItem()
struct DropItemResponse_t
{
	enum { k_iCallback = k_iSteamUserItemsCallbacks + 2 };
	uint64 m_ulItemID;				// Unique ID of the item dropped
	EItemRequestResult m_eResult;	// Result of the request
};

// Callback used when an item has been granted to the current player
struct ItemGranted_t
{
	enum { k_iCallback = k_iSteamUserItemsCallbacks + 3 };
	uint64 m_ulItemID;				// Unique ID of the new item the player now owns
	CGameID m_gameID;				// ID of the current game
};

// Callback used for the result of GetItemBlob()
struct GetItemBlobResponse_t
{
	enum { k_iCallback = k_iSteamUserItemsCallbacks + 4 };
	uint64 m_ulItemID;
	EItemRequestResult m_eResult;
	uint8  m_pubBlob[1024];
	int32  m_cubBlob;
};

// Callback used for the result of SetItemBlob()
struct SetItemBlobResponse_t
{
	enum { k_iCallback = k_iSteamUserItemsCallbacks + 5 };
	uint64 m_ulItemID;
	EItemRequestResult m_eResult;
};

// Received when a player has updated the inventory position for an item
struct ItemQuantityUpdated_t
{
	enum { k_iCallback = k_iSteamUserItemsCallbacks + 6 };
	uint64		m_ulItemID;				// Unique ID of the updated item
};

// This callback is sent when steam has refreshed the loaded items.
// When this callback is received the game should get all the items
// again to make sure that everything is in sync.
struct ItemsRefreshed_t
{
	enum { k_iCallback = k_iSteamUserItemsCallbacks + 7 };
};


#endif // ISTEAMUSER_H
