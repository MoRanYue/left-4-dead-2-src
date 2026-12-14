//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
//	SHOW_DATACACHE.CPP
//
//	Show DataCache Display.
//=====================================================================================//
#include "vxconsole.h"

#define ID_SHOWDATACACHE_LISTVIEW 100

// column id
#define ID_SDC_NAME			0
#define ID_SDC_SECTION		1
#define ID_SDC_SIZE			2
#define ID_SDC_LOCKCOUNT	3
#define ID_SDC_LRUORDER		4
#define ID_SDC_CLIENTID		5
#define ID_SDC_ITEMDATA		6
#define ID_SDC_HANDLE		7

#define SHOW_BYTES			0
#define SHOW_KILOBYTES		1
#define SHOW_MEGABYTES		2

struct CacheEntry_t
{
	CacheEntry_t()
	{
		listIndex = 0;
		lruOrder = 0;
		lruOrderBuff[0] = '\0';
		size = 0;
		sizeBuff[0] = '\0';
		lockCount = 0;
		lockCountBuff[0] = '\0';
		clientId = 0;
		clientIdBuff[0] = '\0';
		itemData = 0;
		itemDataBuff[0] = '\0';
		handle = 0;
		handleBuff[0] = '\0';
	};

	int				listIndex;
	CUtlString		name;
	CUtlString		section;
	int				lruOrder;
	char			lruOrderBuff[16];
	int				size;
	char			sizeBuff[16];
	int				lockCount;
	char			lockCountBuff[16];
	unsigned int	clientId;
	char			clientIdBuff[16];
	unsigned int	itemData;
	char			itemDataBuff[16];
	unsigned int	handle;
	char			handleBuff[16];
};

struct label_t
{	
	const CHAR	*pName;
	int			width;
	int			subItemIndex;
	CHAR		nameBuff[32];
};

HWND			g_showDataCache_hWnd;
HWND			g_showDataCache_hWndListView;
RECT			g_showDataCache_windowRect;
int				g_showDataCache_sortColumn;
int				g_showDataCache_sortDescending;
int				g_showDataCache_showBytes;
CUtlVector< CacheEntry_t > g_showDataCache_Contents;

label_t g_showDataCache_Labels[] =
{
	{"Name",		300,	ID_SDC_NAME},
	{"Section",		100,	ID_SDC_SECTION},
	{"Size",		100,	ID_SDC_SIZE},
	{"Lock Count",	100,	ID_SDC_LOCKCOUNT},
	{"LRU Order",	100,	ID_SDC_LRUORDER},
	{"Client ID",	100,	ID_SDC_CLIENTID},
	{"Item Data",	100,	ID_SDC_ITEMDATA},
	{"Handle",		100,	ID_SDC_HANDLE},
};

//-----------------------------------------------------------------------------
//	ShowDataCache_FormatSize
// 
//-----------------------------------------------------------------------------
char *ShowDataCache_FormatSize( int size, char *pBuff, bool bUnits )
{
	switch ( g_showDataCache_showBytes )
	{
	case SHOW_BYTES:
		sprintf( pBuff, "%d", size );
		break;

	case SHOW_KILOBYTES:
		sprintf( pBuff, "%.2f", (float)size/1024.0f );
		if ( bUnits )
			strcat( pBuff, " K");
		break;

	case SHOW_MEGABYTES:
		sprintf( pBuff, "%.2f", (float)size/(1024.0f*1024.0f) );
		if ( bUnits )
			strcat( pBuff, " MB");
		break;
	}

	return pBuff;
}

//-----------------------------------------------------------------------------
//	ShowDataCache_SaveConfig
// 
//-----------------------------------------------------------------------------
void ShowDataCache_SaveConfig()
{
	char	buff[256];

	Sys_SetRegistryInteger( "showDataCacheSortColumn", g_showDataCache_sortColumn );
	Sys_SetRegistryInteger( "showDataCacheSortDescending", g_showDataCache_sortDescending );
	Sys_SetRegistryInteger( "showDataCacheShowBytes", g_showDataCache_showBytes );

	WINDOWPLACEMENT wp;
	memset( &wp, 0, sizeof( wp ) );
	wp.length = sizeof( WINDOWPLACEMENT );
	GetWindowPlacement( g_showDataCache_hWnd, &wp );
	g_showDataCache_windowRect = wp.rcNormalPosition;

	sprintf( buff, "%d %d %d %d", g_showDataCache_windowRect.left, g_showDataCache_windowRect.top, g_showDataCache_windowRect.right, g_showDataCache_windowRect.bottom );
	Sys_SetRegistryString( "showDataCacheWindowRect", buff );
}

//-----------------------------------------------------------------------------
//	ShowDataCache_LoadConfig	
// 
//-----------------------------------------------------------------------------
void ShowDataCache_LoadConfig()
{
	int		numArgs;
	char	buff[256];

	Sys_GetRegistryInteger( "showDataCacheSortColumn", ID_SDC_NAME, g_showDataCache_sortColumn );
	Sys_GetRegistryInteger( "showDataCacheSortDescending", false, g_showDataCache_sortDescending );
	Sys_GetRegistryInteger( "showDataCacheShowBytes", SHOW_KILOBYTES, g_showDataCache_showBytes );

	Sys_GetRegistryString( "showDataCacheWindowRect", buff, "", sizeof( buff ) );
	numArgs = sscanf( buff, "%d %d %d %d", &g_showDataCache_windowRect.left, &g_showDataCache_windowRect.top, &g_showDataCache_windowRect.right, &g_showDataCache_windowRect.bottom );
	if ( numArgs != 4 || g_showDataCache_windowRect.left < 0 || g_showDataCache_windowRect.top < 0 || g_showDataCache_windowRect.right < 0 || g_showDataCache_windowRect.bottom < 0 )
	{
		memset( &g_showDataCache_windowRect, 0, sizeof( g_showDataCache_windowRect ) );
	}
}

//-----------------------------------------------------------------------------
//	ShowDataCache_Clear
// 
//-----------------------------------------------------------------------------
void ShowDataCache_Clear()
{
	// delete all the list view entries
	if ( g_showDataCache_hWnd )
	{
		ListView_DeleteAllItems( g_showDataCache_hWndListView );
	}

	if ( !g_showDataCache_Contents.Count() )
	{
		return;
	}

	g_showDataCache_Contents.Purge();
}

//-----------------------------------------------------------------------------
//	ShowDataCache_Export
// 
//-----------------------------------------------------------------------------
void ShowDataCache_Export()
{
	OPENFILENAME		ofn;
	char				logFilename[MAX_PATH]; 
	int					retval;
	FILE*				fp;
	int					i;
	char				buff[64];

	memset( &ofn, 0, sizeof( ofn ) );
	ofn.lStructSize     = sizeof( ofn );
	ofn.hwndOwner       = g_showDataCache_hWnd;
	ofn.lpstrFile       = logFilename;
	ofn.lpstrFile[0]    = '\0';
	ofn.nMaxFile        = sizeof( logFilename );
	ofn.lpstrFilter     = "Excel CSV\0*.CSV\0All Files\0*.*\0";
	ofn.nFilterIndex    = 1;
	ofn.lpstrFileTitle  = NULL;
	ofn.nMaxFileTitle   = 0;
	ofn.lpstrInitialDir = g_localPath;
	ofn.Flags           = OFN_PATHMUSTEXIST;

	// display the Open dialog box. 
	retval = GetOpenFileName( &ofn ); 
	if ( !retval )
		return;

	Sys_AddExtension( ".csv", logFilename, sizeof( logFilename ) );

	fp = fopen( logFilename, "wt+" );
	if ( !fp )
		return;

	// labels
	fprintf( fp, "Name" );
	fprintf( fp, ",Section" );
	fprintf( fp, ",Size" );
	fprintf( fp, ",Lock Count" );
	fprintf( fp, ",LRU Order" );
	fprintf( fp, ",Client ID" );
	fprintf( fp, ",Item Data" );
	fprintf( fp, ",Handle" );
	fprintf( fp, "\n" );

	// dump to the log
	for ( i = 0; i < g_showDataCache_Contents.Count(); i++ )
	{
		fprintf( fp, "\"%s\"", g_showDataCache_Contents[i].name.String() );
		fprintf( fp, ",\"%s\"", g_showDataCache_Contents[i].section.String() );
		fprintf( fp, ",%s", ShowDataCache_FormatSize( g_showDataCache_Contents[i].size, buff, false ) );
		fprintf( fp, ",%d", g_showDataCache_Contents[i].lockCount );
		fprintf( fp, ",%d", g_showDataCache_Contents[i].lruOrder );
		fprintf( fp, ",0x%8.8x", g_showDataCache_Contents[i].clientId );
		fprintf( fp, ",0x%8.8x", g_showDataCache_Contents[i].itemData  );
		fprintf( fp, ",0x%8.8x", g_showDataCache_Contents[i].handle );
		fprintf( fp, "\n" );
	}

	fclose( fp );
}

//-----------------------------------------------------------------------------
//	ShowDataCache_Summary
// 
//-----------------------------------------------------------------------------
void ShowDataCache_Summary()
{
	char	buff[2048];
	int		sectionTotals[32];
	int		sectionSizes[32];
	char	sectionNames[32][MAX_PATH];
	int		numSections = 0;
	int		sectionIndex = 0;

	// tally the totals by sections
	for ( int i = 0; i < g_showDataCache_Contents.Count(); i++ )
	{
		bool bFoundSection = false;
		for ( sectionIndex = 0; sectionIndex < numSections; sectionIndex++ )
		{
			if ( !V_stricmp( g_showDataCache_Contents[i].section, sectionNames[sectionIndex] ) )
			{
				bFoundSection = true;
				break;
			}
		}
		if ( !bFoundSection )
		{
			// add new section
			sectionIndex = numSections;
			numSections++;
			V_strncpy( sectionNames[sectionIndex], g_showDataCache_Contents[i].section, MAX_PATH );
			sectionTotals[sectionIndex] = 0;
			sectionSizes[sectionIndex] = 0;
		}
		sectionTotals[sectionIndex]++;
		sectionSizes[sectionIndex] += g_showDataCache_Contents[i].size;
	}

	int totals = 0;
	int sizes = 0;
	char *pBuff = buff;
	for ( int i = 0; i< numSections; i++ )
	{
		sprintf( pBuff, "%s:\t %d Resources, %.2f MB\n", sectionNames[i], sectionTotals[i], sectionSizes[i]/(1024.0f*1024.0f) );
		pBuff += strlen( pBuff );
		totals += sectionTotals[i];
		sizes += sectionSizes[i];
	}
	sprintf( pBuff, "\nTotal:\t\t %d Resources, %.2f MB\n", totals, sizes/(1024.0f*1024.0f) );

	MessageBox( g_showDataCache_hWnd, buff, "DataCache Summary", MB_OK|MB_APPLMODAL );
}

//-----------------------------------------------------------------------------
//	ShowDataCache_CompareFunc
// 
//-----------------------------------------------------------------------------
int CALLBACK ShowDataCache_CompareFunc( LPARAM lParam1, LPARAM lParam2, LPARAM lParamSort )
{
	CacheEntry_t	*pEntryA = (CacheEntry_t *)lParam1;
	CacheEntry_t	*pEntryB = (CacheEntry_t *)lParam2;

	int sort = 0;
	switch ( g_showDataCache_sortColumn )
	{
		case ID_SDC_NAME:
			sort = stricmp( pEntryA->name.String(), pEntryB->name.String() );
			break;

		case ID_SDC_SECTION:
			sort = stricmp( pEntryA->section.String(), pEntryB->section.String() );
			if ( !sort )
			{
				// secondary sort by name
				sort = stricmp( pEntryA->name.String(), pEntryB->name.String() );
			}
			break;

		case ID_SDC_SIZE:
			sort = pEntryA->size - pEntryB->size;
			if ( !sort )
			{
				// secondary sort by name
				sort = stricmp( pEntryA->name.String(), pEntryB->name.String() );
			}
			break;

		case ID_SDC_LOCKCOUNT:
			sort = pEntryA->lockCount - pEntryB->lockCount;
			if ( !sort )
			{
				// secondary sort by name
				sort = stricmp( pEntryA->name.String(), pEntryB->name.String() );
			}
			break;

		case ID_SDC_LRUORDER:
			sort = pEntryA->lruOrder - pEntryB->lruOrder;
			if ( !sort )
			{
				// secondary sort by name
				sort = stricmp( pEntryA->name.String(), pEntryB->name.String() );
			}
			break;

		case ID_SDC_CLIENTID:
			sort = pEntryA->clientId - pEntryB->clientId;
			break;

		case ID_SDC_ITEMDATA:
			sort = pEntryA->itemData - pEntryB->itemData;
			break;

		case ID_SDC_HANDLE:
			sort = pEntryA->handle - pEntryB->handle;
			break;
	}

	// flip the sort order
	if ( g_showDataCache_sortDescending )
	{
		sort *= -1;
	}

	return sort;
}

//-----------------------------------------------------------------------------
//	ShowDataCache_SortItems
// 
//-----------------------------------------------------------------------------
void ShowDataCache_SortItems()
{
	if ( !g_showDataCache_hWnd )
	{
		// only sort if window is visible
		return;
	}

	ListView_SortItems( g_showDataCache_hWndListView, ShowDataCache_CompareFunc, 0 );

	LVITEM lvitem;
	memset( &lvitem, 0, sizeof( lvitem ) );
	lvitem.mask = LVIF_PARAM;

	// get each item and reset its list index
	CacheEntry_t *pEntry;
	int itemCount = ListView_GetItemCount( g_showDataCache_hWndListView );
	for ( int i = 0; i < itemCount; i++ )
	{
		lvitem.iItem = i;
		ListView_GetItem( g_showDataCache_hWndListView, &lvitem );

		pEntry = (CacheEntry_t *)lvitem.lParam;
		pEntry->listIndex = i;
	}

	// update list view columns with sort key
	for ( int i = 0; i < ARRAYSIZE( g_showDataCache_Labels ); i++ )
	{
		char symbol;
		if ( i == g_showDataCache_sortColumn )
		{
			symbol = g_showDataCache_sortDescending ? '<' : '>';
		}
		else
		{
			symbol = ' ';
		}
		sprintf( g_showDataCache_Labels[i].nameBuff, "%s %c", g_showDataCache_Labels[i].pName, symbol );

		LVCOLUMN lvc; 
		memset( &lvc, 0, sizeof( lvc ) );
		lvc.mask = LVCF_TEXT; 
		lvc.pszText = ( LPSTR )g_showDataCache_Labels[i].nameBuff;

		ListView_SetColumn( g_showDataCache_hWndListView, i, &lvc );
	}
}

//-----------------------------------------------------------------------------
//	ShowDataCache_FormatItems
// 
//-----------------------------------------------------------------------------
void ShowDataCache_FormatItems()
{
	for ( int i = 0; i < g_showDataCache_Contents.Count(); i++ )
	{
		ShowDataCache_FormatSize( g_showDataCache_Contents[i].size, g_showDataCache_Contents[i].sizeBuff, true );
	}

	ShowDataCache_SortItems();
}

//-----------------------------------------------------------------------------
//	ShowDataCache_AddViewItem
// 
//-----------------------------------------------------------------------------
void ShowDataCache_AddViewItem( CacheEntry_t *pEntry )
{
	LVITEM	lvi;

	if ( !g_showDataCache_hWnd )
	{
		// only valid if log window is visible
		return;
	}

	// update the text callback buffers
	ShowDataCache_FormatSize( pEntry->size, pEntry->sizeBuff, true );
	sprintf( pEntry->lockCountBuff, "%d", pEntry->lockCount );
	if ( !pEntry->lockCount	)
	{
		sprintf( pEntry->lruOrderBuff, "%d", pEntry->lruOrder );
	}
	else
	{
		sprintf( pEntry->lruOrderBuff, "%s", "Locked" );
	}
	sprintf( pEntry->clientIdBuff, "0x%8.8x", pEntry->clientId );
	sprintf( pEntry->itemDataBuff, "0x%8.8x", pEntry->itemData );
	sprintf( pEntry->handleBuff, "0x%8.8x", pEntry->handle );

	int itemCount = ListView_GetItemCount( g_showDataCache_hWndListView );

	// setup and insert at end of list
	memset( &lvi, 0, sizeof( lvi ) );
	lvi.mask = LVIF_TEXT | LVIF_PARAM | LVIF_STATE; 
	lvi.iItem = itemCount;
	lvi.iSubItem = 0;
	lvi.state = 0; 
	lvi.stateMask = 0;
	lvi.pszText = LPSTR_TEXTCALLBACK;  
	lvi.lParam = ( LPARAM )pEntry;
								
	// insert and set the real index 
	pEntry->listIndex = ListView_InsertItem( g_showDataCache_hWndListView, &lvi );
}

//-----------------------------------------------------------------------------
//	ShowDataCache_Refresh
// 
//-----------------------------------------------------------------------------
void ShowDataCache_Refresh()
{
	// send the command to application which replies with list data
	if ( g_connectedToApp )
	{
		ProcessCommand( "vx_datacache_list" );
	}
}

//-----------------------------------------------------------------------------
//	ShowDataCache_SizeWindow
// 
//-----------------------------------------------------------------------------
void ShowDataCache_SizeWindow( HWND hwnd, int cx, int cy )
{
    if ( cx == 0 || cy == 0 )
    {
        RECT rcClient;
        GetClientRect( hwnd, &rcClient );
        cx = rcClient.right;
        cy = rcClient.bottom;
    }

	// position the ListView
	SetWindowPos( g_showDataCache_hWndListView, NULL, 0, 0, cx, cy, SWP_NOZORDER );
}

//-----------------------------------------------------------------------------
//	ShowDataCache_WndProc
// 
//-----------------------------------------------------------------------------
LRESULT CALLBACK ShowDataCache_WndProc( HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam )
{
    WORD	wID = LOWORD( wParam );
	CacheEntry_t	*pEntry;

	switch ( message )
	{
		case WM_CREATE:
			return 0L;

		case WM_DESTROY:
			ShowDataCache_SaveConfig();
			g_showDataCache_hWnd = NULL;
			return 0L;
	
		case WM_INITMENU:
			CheckMenuItem( (HMENU)wParam, IDM_OPTIONS_BYTES, MF_BYCOMMAND | ( g_showDataCache_showBytes  == SHOW_BYTES ? MF_CHECKED : MF_UNCHECKED ) );
			CheckMenuItem( (HMENU)wParam, IDM_OPTIONS_KILOBYTES, MF_BYCOMMAND | ( g_showDataCache_showBytes  == SHOW_KILOBYTES ? MF_CHECKED : MF_UNCHECKED ) );
			CheckMenuItem( (HMENU)wParam, IDM_OPTIONS_MEGABYTES, MF_BYCOMMAND | ( g_showDataCache_showBytes  == SHOW_MEGABYTES ? MF_CHECKED : MF_UNCHECKED ) );
			return 0L;

		case WM_SIZE:
			ShowDataCache_SizeWindow( hwnd, LOWORD( lParam ), HIWORD( lParam ) );
			return 0L;

		case WM_NOTIFY:
			switch ( ( ( LPNMHDR )lParam )->code )
			{
				case LVN_COLUMNCLICK:
					NMLISTVIEW*	pnmlv;
					pnmlv = ( NMLISTVIEW* )lParam; 
					if ( g_showDataCache_sortColumn == pnmlv->iSubItem )
					{
						// user has clicked on same column - flip the sort
						g_showDataCache_sortDescending ^= 1;
					}
					else
					{
						// sort by new column
						g_showDataCache_sortColumn = pnmlv->iSubItem;
					}
					ShowDataCache_SortItems();
					return 0L;

				case LVN_GETDISPINFO:
					NMLVDISPINFO* plvdi;
					plvdi  = (NMLVDISPINFO *)lParam;
					pEntry = (CacheEntry_t *)plvdi->item.lParam;
					switch ( plvdi->item.iSubItem )
					{
						case ID_SDC_NAME:
							plvdi->item.pszText = (LPSTR)pEntry->name.String();
							return 0L;

						case ID_SDC_SECTION:
							plvdi->item.pszText = (LPSTR)pEntry->section.String();
							return 0L;
	  					
						case ID_SDC_SIZE:
							plvdi->item.pszText = pEntry->sizeBuff;
							return 0L;

						case ID_SDC_LOCKCOUNT:
							plvdi->item.pszText = pEntry->lockCountBuff;
							return 0L;

						case ID_SDC_LRUORDER:
							plvdi->item.pszText = pEntry->lruOrderBuff;
							return 0L;

						case ID_SDC_CLIENTID:
							plvdi->item.pszText = pEntry->clientIdBuff;
							return 0L;

						case ID_SDC_ITEMDATA:
							plvdi->item.pszText = pEntry->itemDataBuff;
							return 0L;

						case ID_SDC_HANDLE:
							plvdi->item.pszText = pEntry->handleBuff;
							return 0L;

						default:
							break;
					}
					break;
			}
			break;

        case WM_COMMAND:
            switch ( wID )
            {
				case IDM_OPTIONS_SUMMARY:
					ShowDataCache_Summary();
					return 0L;

				case IDM_OPTIONS_REFRESH:
					ShowDataCache_Refresh();
					return 0L;

				case IDM_OPTIONS_EXPORT:
					ShowDataCache_Export();
					return 0L;

				case IDM_OPTIONS_BYTES:
					g_showDataCache_showBytes = SHOW_BYTES;
					ShowDataCache_FormatItems();
					return 0L;

				case IDM_OPTIONS_KILOBYTES:
					g_showDataCache_showBytes = SHOW_KILOBYTES;
					ShowDataCache_FormatItems();
					return 0L;

				case IDM_OPTIONS_MEGABYTES:
					g_showDataCache_showBytes = SHOW_MEGABYTES;
					ShowDataCache_FormatItems();
					return 0L;
			}
			break;
	}	

	return ( DefWindowProc( hwnd, message, wParam, lParam ) );
}

//-----------------------------------------------------------------------------
//	ShowDataCache_Init
// 
//-----------------------------------------------------------------------------
bool ShowDataCache_Init()
{
	// set up our window class
	WNDCLASS wndclass;

	memset( &wndclass, 0, sizeof( wndclass ) );
	wndclass.style = 0;
	wndclass.lpfnWndProc = ShowDataCache_WndProc;
	wndclass.cbClsExtra = 0;
	wndclass.cbWndExtra = 0;
	wndclass.hInstance = g_hInstance;
	wndclass.hIcon = g_hIcons[ICON_APPLICATION];
	wndclass.hCursor = LoadCursor( NULL, IDC_ARROW );
	wndclass.hbrBackground = g_hBackgroundBrush;
	wndclass.lpszMenuName = MAKEINTRESOURCE( MENU_SHOWDATACACHE );
	wndclass.lpszClassName = "SHOWDATACACHECLASS";
	if ( !RegisterClass( &wndclass ) )
		return false;

	ShowDataCache_LoadConfig();

	return true;
}

//-----------------------------------------------------------------------------
//	ShowDataCache_Open	
// 
//-----------------------------------------------------------------------------
void ShowDataCache_Open()
{
	HWND	hWnd;

	if ( g_showDataCache_hWnd )
	{
		// only one instance
		if ( IsIconic( g_showDataCache_hWnd ) )
		{
			ShowWindow( g_showDataCache_hWnd, SW_RESTORE );
		}
		SetForegroundWindow( g_showDataCache_hWnd );
		return;
	}

	hWnd = CreateWindowEx( 
				WS_EX_CLIENTEDGE,
				"SHOWDATACACHECLASS",
				"DataCache",
				WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_SIZEBOX|WS_MINIMIZEBOX|WS_MAXIMIZEBOX,
				0,
				0,
				700,
				400,
				g_hDlgMain,
				NULL,
				g_hInstance,
				NULL );
	g_showDataCache_hWnd = hWnd;

	RECT clientRect;
	GetClientRect( g_showDataCache_hWnd, &clientRect ); 
	hWnd = CreateWindow( 
				WC_LISTVIEW, 
				"", 
				WS_VISIBLE|WS_CHILD|LVS_REPORT|LVS_SHOWSELALWAYS|LVS_SINGLESEL, 
				0, 
				0, 
				clientRect.right-clientRect.left,
				clientRect.bottom-clientRect.top, 
				g_showDataCache_hWnd,
				( HMENU )ID_SHOWDATACACHE_LISTVIEW,
				g_hInstance,
				NULL ); 
	g_showDataCache_hWndListView = hWnd;

	// init list view columns
	for ( int i = 0; i < ARRAYSIZE( g_showDataCache_Labels ); i++ )
	{
		LVCOLUMN lvc; 
		memset( &lvc, 0, sizeof( lvc ) );

		lvc.mask = LVCF_FMT|LVCF_WIDTH|LVCF_TEXT|LVCF_SUBITEM; 
		lvc.iSubItem = 0;
		lvc.cx = g_showDataCache_Labels[i].width;
		lvc.fmt = LVCFMT_LEFT;
		lvc.pszText = ( LPSTR )g_showDataCache_Labels[i].pName;

		ListView_InsertColumn( g_showDataCache_hWndListView, i, &lvc );
	}

	ListView_SetBkColor( g_showDataCache_hWndListView, g_backgroundColor );
	ListView_SetTextBkColor( g_showDataCache_hWndListView, g_backgroundColor );
	ListView_SetTextColor( g_showDataCache_hWndListView, g_textColor );

	DWORD style = LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES|LVS_EX_HEADERDRAGDROP;
	ListView_SetExtendedListViewStyleEx( g_showDataCache_hWndListView, style, style );

	// populate list view
	for ( int i = 0; i < g_showDataCache_Contents.Count(); i++ )
	{
		ShowDataCache_AddViewItem( &g_showDataCache_Contents[i] );
	}
	ShowDataCache_SortItems();

	if ( g_showDataCache_windowRect.right && g_showDataCache_windowRect.bottom )
	{
		MoveWindow( g_showDataCache_hWnd, g_showDataCache_windowRect.left, g_showDataCache_windowRect.top, g_showDataCache_windowRect.right-g_showDataCache_windowRect.left, g_showDataCache_windowRect.bottom-g_showDataCache_windowRect.top, FALSE );
	}
	ShowWindow( g_showDataCache_hWnd, SHOW_OPENWINDOW );

	// get data from application
	ShowDataCache_Refresh();
}

//-----------------------------------------------------------------------------
// rc_DataCacheList
//
// Sent from application with data cache list
//-----------------------------------------------------------------------------
int rc_DataCacheList( char *pCommand )
{
	char*			cmdToken;
	int				numEntries;
	int				cacheList;
	int				retAddr;
	int				retVal;
	int				errCode = -1;
	CUtlVector< xrDataCacheItem_t > localList;

	// remove old entries
	ShowDataCache_Clear();

	// get number of entries
	cmdToken = GetToken( &pCommand );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &numEntries );

	// get list
	cmdToken = GetToken( &pCommand );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &cacheList );

	// get retAddr
	cmdToken = GetToken( &pCommand );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &retAddr );

	g_showDataCache_Contents.SetCount( numEntries );

	// get the caller's list
	localList.SetCount( numEntries );
	DmGetMemory( ( void *)cacheList, numEntries*sizeof( xrDataCacheItem_t ), localList.Base(), NULL );

	// build out the resident list
	int lruOrder = 1;
	for ( int i = 0; i < numEntries; i++ )
	{
		g_showDataCache_Contents[i].name = localList[i].nameString;
		g_showDataCache_Contents[i].section = localList[i].sectionString;
		g_showDataCache_Contents[i].size = BigDWord( localList[i].size );
		g_showDataCache_Contents[i].lockCount = BigDWord( localList[i].lockCount );
		g_showDataCache_Contents[i].itemData = BigDWord( localList[i].itemData );
		g_showDataCache_Contents[i].clientId = BigDWord( localList[i].clientId );
		g_showDataCache_Contents[i].handle = BigDWord( localList[i].handle );

		if ( !g_showDataCache_Contents[i].lockCount )
		{
			g_showDataCache_Contents[i].lruOrder = lruOrder++;
		}
		else
		{
			// locked items have no lru semantic
			g_showDataCache_Contents[i].lruOrder = 0;
		}

		// add to list view
		ShowDataCache_AddViewItem( &g_showDataCache_Contents[i] );
	}

	// return the result
	retVal = numEntries;
	int xboxRetVal = BigDWord( retVal );
	DmSetMemory( ( void* )retAddr, sizeof( int ), &xboxRetVal, NULL );

	DebugCommand( "0x%8.8x = DataCacheList( 0x%8.8x, 0x%8.8x )\n", retVal, numEntries, cacheList );

	// update
	ShowDataCache_SortItems();

	// success
	errCode = 0;

cleanUp:	
	return errCode;
}
