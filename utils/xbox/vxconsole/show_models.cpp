//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
//	SHOW_MODELS.CPP
//
//	Show Models Display.
//===========================================================================//
#include "vxconsole.h"

#define ID_SHOWMODELS_LISTVIEW 100

// column id
enum
{
	ID_SS_NAME,			
	ID_SS_SIZE,			
	ID_SS_VERTICES,		
	ID_SS_TRI_COUNT,		
	ID_SS_SIZE_LOD0,
	ID_SS_VERTICES_LOD0,
	ID_SS_TRI_COUNT_LOD0,	
	ID_SS_LODS,			
	ID_SS_MESHES,		
	ID_SS_PARTS,
	ID_SS_BONES,		
};

struct model_t
{
	int			listIndex;
	char		*pName;
	int			dataSize;
	int			dataSizeLod0;
	char		sizeBuff[16];
	char		sizeBuffLod0[16];
	int			numVertices;
	int			numVerticesLod0;
	char		vertBuff[16];
	char		vertBuffLod0[16];

	int			triCount;
	int			triCountLod0;
	char		triCountBuff[16];
	char		triCountBuffLod0[16];

	int			numLODs;
	char		lodBuff[16];
	int			numMeshes;
	char		meshBuff[16];

	int			numParts;
	char		partBuff[16];
	int			numBones;
	char		boneBuff[16];

	void UpdateText(int num, char* buff)
	{
		if (num >= 0)
			sprintf(buff,"%d",num);
		else
			strcpy(buff,"???");
	}

	LPSTR GetDispInfo(int subItem)
	{
		switch (subItem )
		{
			case ID_SS_NAME:			return pName;
			case ID_SS_SIZE:			return sizeBuff;
			case ID_SS_VERTICES:		return vertBuff;
			case ID_SS_TRI_COUNT:		return triCountBuff;
			case ID_SS_SIZE_LOD0:		return sizeBuffLod0;
			case ID_SS_VERTICES_LOD0:	return vertBuffLod0;
			case ID_SS_TRI_COUNT_LOD0:	return triCountBuffLod0;
			case ID_SS_LODS:			return lodBuff;
			case ID_SS_MESHES:			return meshBuff;
			case ID_SS_PARTS:			return partBuff;
			case ID_SS_BONES:			return boneBuff;
		}
		return NULL;
	}
};

struct label_t
{	
	const CHAR*			name;
	int					width;
	int					subItemIndex;
	CHAR				nameBuff[32];
};

HWND		g_showModels_hWnd;
HWND		g_showModels_hWndListView;
RECT		g_showModels_windowRect;
int			g_showModels_sortColumn;
int			g_showModels_sortDescending;
model_t		*g_showModels_pModels;
int			g_showModels_numModels;
int			g_showModels_currentFrame;

label_t g_showModels_Labels[] =
{
	{"Name",			300,	ID_SS_NAME},
	{"Size",			80,		ID_SS_SIZE},
	{"Vertices",		80,		ID_SS_VERTICES},
	{"Tri Count",		80,		ID_SS_TRI_COUNT},
	{"Size Lod0 ",		80,		ID_SS_SIZE_LOD0},
	{"Vertices Lod0",	80,		ID_SS_VERTICES_LOD0},
	{"Tri Count Lod0",	80,		ID_SS_TRI_COUNT_LOD0},
	{"LODs",			80,		ID_SS_LODS},
	{"Meshes",			80,		ID_SS_MESHES},
	{"BodyParts",		80,		ID_SS_PARTS},
	{"Bones",			80,		ID_SS_BONES},
};

//-----------------------------------------------------------------------------
//	ShowModels_SaveConfig
// 
//-----------------------------------------------------------------------------
void ShowModels_SaveConfig()
{
	char	buff[256];

	Sys_SetRegistryInteger( "showModelsSortColumn", g_showModels_sortColumn );
	Sys_SetRegistryInteger( "showModelsSortDescending", g_showModels_sortDescending );

	WINDOWPLACEMENT wp;
	memset( &wp, 0, sizeof( wp ) );
	wp.length = sizeof( WINDOWPLACEMENT );
	GetWindowPlacement( g_showModels_hWnd, &wp );
	g_showModels_windowRect = wp.rcNormalPosition;

	sprintf( buff, "%d %d %d %d", g_showModels_windowRect.left, g_showModels_windowRect.top, g_showModels_windowRect.right, g_showModels_windowRect.bottom );
	Sys_SetRegistryString( "showModelsWindowRect", buff );
}

//-----------------------------------------------------------------------------
//	ShowModels_LoadConfig	
// 
//-----------------------------------------------------------------------------
void ShowModels_LoadConfig()
{
	int		numArgs;
	char	buff[256];

	Sys_GetRegistryInteger( "showModelsSortColumn", ID_SS_NAME, g_showModels_sortColumn );
	Sys_GetRegistryInteger( "showModelsSortDescending", false, g_showModels_sortDescending );

	Sys_GetRegistryString( "showModelsWindowRect", buff, "", sizeof( buff ) );
	numArgs = sscanf( buff, "%d %d %d %d", &g_showModels_windowRect.left, &g_showModels_windowRect.top, &g_showModels_windowRect.right, &g_showModels_windowRect.bottom );
	if ( numArgs != 4 || g_showModels_windowRect.left < 0 || g_showModels_windowRect.top < 0 || g_showModels_windowRect.right < 0 || g_showModels_windowRect.bottom < 0 )
		memset( &g_showModels_windowRect, 0, sizeof( g_showModels_windowRect ) );
}

//-----------------------------------------------------------------------------
//	ShowModels_Clear
// 
//-----------------------------------------------------------------------------
void ShowModels_Clear()
{
	// delete all the list view entries
	if ( g_showModels_hWnd )
		ListView_DeleteAllItems( g_showModels_hWndListView );

	if ( !g_showModels_pModels )
		return;

	for ( int i=0; i<g_showModels_numModels; i++ )
	{
		free( g_showModels_pModels[i].pName );
	}

	g_showModels_pModels   = NULL;
	g_showModels_numModels = 0;
}

//-----------------------------------------------------------------------------
//	ShowModels_Export
// 
//-----------------------------------------------------------------------------
void ShowModels_Export()
{
	OPENFILENAME		ofn;
	char				logFilename[MAX_PATH]; 
	int					retval;
	FILE*				fp;
	int					i;
	int					count;

	memset( &ofn, 0, sizeof( ofn ) );
	ofn.lStructSize     = sizeof( ofn );
	ofn.hwndOwner       = g_showModels_hWnd;
	ofn.lpstrFile       = logFilename;
	ofn.lpstrFile[0]    = '\0';
	ofn.nMaxFile        = sizeof( logFilename );
	ofn.lpstrFilter     = "Excel CSV\0*.CSV\0All Files\0*.*\0";
	ofn.nFilterIndex    = 1;
	ofn.lpstrFileTitle  = NULL;
	ofn.nMaxFileTitle   = 0;
	ofn.lpstrInitialDir = "c:\\";
	ofn.Flags           = OFN_PATHMUSTEXIST;

	// display the Open dialog box. 
	retval = GetOpenFileName( &ofn ); 
	if ( !retval )
	{
		return;
	}

	Sys_AddExtension( ".csv", logFilename, sizeof( logFilename ) );

	fp = fopen( logFilename, "wt+" );
	if ( !fp )
	{
		return;
	}

	// labels
	count = sizeof( g_showModels_Labels )/sizeof( g_showModels_Labels[0] );
	for ( i=0; i<count; i++ )
	{
		fprintf( fp, "\"%s\"", g_showModels_Labels[i].name );
		if ( i != count-1 )
		{
			fprintf( fp, "," );
		}
	}
	fprintf( fp, "\n" );

	// dump to the log
	for ( i=0; i<g_showModels_numModels; i++ )
	{
		model_t* item = &g_showModels_pModels[i];
		fprintf( fp, "\"%s\"", item->pName );
		fprintf( fp, ",\"%s\"", item->sizeBuff );
		fprintf( fp, ",\"%s\"", item->vertBuff );
		fprintf( fp, ",\"%s\"", item->triCountBuff );
		fprintf( fp, ",\"%s\"", item->sizeBuffLod0 );
		fprintf( fp, ",\"%s\"", item->vertBuffLod0 );
		fprintf( fp, ",\"%s\"", item->triCountBuffLod0 );
		fprintf( fp, ",\"%s\"", item->lodBuff );
		fprintf( fp, ",\"%s\"", item->meshBuff );
		fprintf( fp, ",\"%s\"", item->partBuff );
		fprintf( fp, ",\"%s\"", item->boneBuff );
		fprintf( fp, "\n" );
	}

	fclose( fp );
}

//-----------------------------------------------------------------------------
//	ShowModels_Summary
// 
//-----------------------------------------------------------------------------
void ShowModels_Summary()
{
	char	buff[1024];

	int totalStatic = 0;
	int totalStaticLod0 = 0;
	for ( int i=0; i<g_showModels_numModels; i++ )
	{
		totalStatic += g_showModels_pModels[i].dataSize;
		totalStaticLod0 += g_showModels_pModels[i].dataSizeLod0;
	}

	sprintf( 
		buff, 
		"Entries:\t\t\t%d\n"
		"Static Memory:\t\t%.2f MB\n"
		" LOD 0 Memory:\t\t%.2f MB\n",
		g_showModels_numModels, 
		( float )totalStatic/( 1024.0F*1024.0F ),
		( float )totalStaticLod0/( 1024.0F*1024.0F ));

	MessageBox( g_showModels_hWnd, buff, "Model Summary", MB_OK|MB_APPLMODAL );
}

//-----------------------------------------------------------------------------
//	ShowModels_CompareFunc
// 
//-----------------------------------------------------------------------------
int CALLBACK ShowModels_CompareFunc( LPARAM lParam1, LPARAM lParam2, LPARAM lParamSort )
{
	model_t*	pItemA = ( model_t* )lParam1;
	model_t*	pItemB = ( model_t* )lParam2;

	int sort = 0;
	switch ( g_showModels_sortColumn )
	{
		case ID_SS_NAME:
			sort = stricmp( pItemA->pName, pItemB->pName );
			break;

		case ID_SS_SIZE:
			sort = pItemA->dataSize - pItemB->dataSize;
			break;

		case ID_SS_VERTICES:
			sort = pItemA->numVertices - pItemB->numVertices;
			break;

		case ID_SS_TRI_COUNT:
			sort = pItemA->triCount - pItemB->triCount;
			break;

		case ID_SS_SIZE_LOD0:
			sort = pItemA->dataSizeLod0 - pItemB->dataSizeLod0;
			break;

		case ID_SS_VERTICES_LOD0:
			sort = pItemA->numVerticesLod0 - pItemB->numVerticesLod0;
			break;

		case ID_SS_TRI_COUNT_LOD0:
			sort = pItemA->triCountLod0- pItemB->triCountLod0;
			break;

		case ID_SS_LODS:
			sort = pItemA->numLODs - pItemB->numLODs;
			break;

		case ID_SS_MESHES:
			sort = pItemA->numMeshes - pItemB->numMeshes;
			break;

		case ID_SS_PARTS:
			sort = pItemA->numParts - pItemB->numParts;
			break;

		case ID_SS_BONES:
			sort = pItemA->numBones - pItemB->numBones;
			break;
	}

	// flip the sort order
	if ( g_showModels_sortDescending )
		sort *= -1;

	return ( sort );
}

//-----------------------------------------------------------------------------
//	ShowModels_SortItems
// 
//-----------------------------------------------------------------------------
void ShowModels_SortItems()
{
	LVITEM		lvitem;
	model_t		*pModel;
	int			i;

	if ( !g_showModels_hWnd )
	{
		// only sort if window is visible
		return;
	}

	ListView_SortItems( g_showModels_hWndListView, ShowModels_CompareFunc, 0 );

	memset( &lvitem, 0, sizeof( lvitem ) );
	lvitem.mask = LVIF_PARAM;

	// get each item and reset its list index
	int itemCount = ListView_GetItemCount( g_showModels_hWndListView );
	for ( i=0; i<itemCount; i++ )
	{
		lvitem.iItem = i;
		ListView_GetItem( g_showModels_hWndListView, &lvitem );

		pModel = ( model_t* )lvitem.lParam;
		pModel->listIndex = i;
	}

	// update list view columns with sort key
	for ( i=0; i<sizeof( g_showModels_Labels )/sizeof( g_showModels_Labels[0] ); i++ )
	{
		char		symbol;
		LVCOLUMN	lvc; 

		if ( i == g_showModels_sortColumn )
			symbol = g_showModels_sortDescending ? '<' : '>';
		else
			symbol = ' ';
		sprintf( g_showModels_Labels[i].nameBuff, "%s %c", g_showModels_Labels[i].name, symbol );

		memset( &lvc, 0, sizeof( lvc ) );
		lvc.mask    = LVCF_TEXT; 
		lvc.pszText = ( LPSTR )g_showModels_Labels[i].nameBuff;

		ListView_SetColumn( g_showModels_hWndListView, i, &lvc );
	}
}

//-----------------------------------------------------------------------------
//	ShowModels_AddViewItem
// 
//-----------------------------------------------------------------------------
void ShowModels_AddViewItem( model_t* item )
{
	LVITEM	lvi;

	if ( !g_showModels_hWnd )
	{
		// only valid if log window is visible
		return;
	}

	// update the text callback buffers

	item->UpdateText(item->dataSize, item->sizeBuff);
	item->UpdateText(item->numVertices, item->vertBuff);
	item->UpdateText(item->triCount, item->triCountBuff);
	item->UpdateText(item->dataSizeLod0, item->sizeBuffLod0);
	item->UpdateText(item->numVerticesLod0, item->vertBuffLod0);
	item->UpdateText(item->triCountLod0, item->triCountBuffLod0);
	item->UpdateText(item->numLODs, item->lodBuff);
	item->UpdateText(item->numMeshes, item->meshBuff);
	item->UpdateText(item->numParts, item->partBuff);
	item->UpdateText(item->numBones, item->boneBuff);

	int itemCount = ListView_GetItemCount( g_showModels_hWndListView );

	// setup and insert at end of list
	memset( &lvi, 0, sizeof( lvi ) );
	lvi.mask      = LVIF_TEXT | LVIF_PARAM | LVIF_STATE; 
	lvi.iItem     = itemCount;
	lvi.iSubItem  = 0;
	lvi.state     = 0; 
	lvi.stateMask = 0;
	lvi.pszText   = LPSTR_TEXTCALLBACK;  
	lvi.lParam    = ( LPARAM )item;
								
	// insert and set the real index 
	item->listIndex = ListView_InsertItem( g_showModels_hWndListView, &lvi );
}

//-----------------------------------------------------------------------------
//	ShowModels_Refresh
// 
//-----------------------------------------------------------------------------
void ShowModels_Refresh()
{
	// send the command to application which replies with list data
	if ( g_connectedToApp )
	{
		ProcessCommand( "vx_model_list" );
	}
}

//-----------------------------------------------------------------------------
//	ShowModels_SizeWindow
// 
//-----------------------------------------------------------------------------
void ShowModels_SizeWindow( HWND hwnd, int cx, int cy )
{
    if ( cx==0 || cy==0 )
    {
        RECT rcClient;
        GetClientRect( hwnd, &rcClient );
        cx = rcClient.right;
        cy = rcClient.bottom;
    }

	// position the ListView
	SetWindowPos( g_showModels_hWndListView, NULL, 0, 0, cx, cy, SWP_NOZORDER );
}

//-----------------------------------------------------------------------------
//	ShowModels_WndProc
// 
//-----------------------------------------------------------------------------
LRESULT CALLBACK ShowModels_WndProc( HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam )
{
    WORD		wID = LOWORD( wParam );
	model_t*	pModel;

	switch ( message )
	{
		case WM_CREATE:
			return 0L;

		case WM_DESTROY:
			ShowModels_SaveConfig();
			g_showModels_hWnd = NULL;
			return 0L;
	
		case WM_INITMENU:
			return 0L;

		case WM_SIZE:
			ShowModels_SizeWindow( hwnd, LOWORD( lParam ), HIWORD( lParam ) );
			return 0L;

		case WM_NOTIFY:
			switch ( ( ( LPNMHDR )lParam )->code )
			{
				case LVN_COLUMNCLICK:
					NMLISTVIEW*	pnmlv;
					pnmlv = ( NMLISTVIEW* )lParam; 
					if ( g_showModels_sortColumn == pnmlv->iSubItem )
					{
						// user has clicked on same column - flip the sort
						g_showModels_sortDescending ^= 1;
					}
					else
					{
						// sort by new column
						g_showModels_sortColumn = pnmlv->iSubItem;
					}
					ShowModels_SortItems();
					return 0L;

				case LVN_GETDISPINFO:
					NMLVDISPINFO* plvdi;
					plvdi    = ( NMLVDISPINFO* )lParam;
					pModel = ( model_t* )plvdi->item.lParam;
					plvdi->item.pszText = pModel->GetDispInfo( plvdi->item.iSubItem );
					break;
			}
			break;

        case WM_COMMAND:
            switch ( wID )
            {
				case IDM_OPTIONS_SUMMARY:
					ShowModels_Summary();
					return 0L;

				case IDM_OPTIONS_REFRESH:
					ShowModels_Refresh();
					return 0L;

				case IDM_OPTIONS_EXPORT:
					ShowModels_Export();
					return 0L;
			}
			break;
	}	

	return ( DefWindowProc( hwnd, message, wParam, lParam ) );
}

//-----------------------------------------------------------------------------
//	ShowModels_Init
// 
//-----------------------------------------------------------------------------
bool ShowModels_Init()
{
	// set up our window class
	WNDCLASS wndclass;

	memset( &wndclass, 0, sizeof( wndclass ) );
	wndclass.style         = 0;
	wndclass.lpfnWndProc   = ShowModels_WndProc;
	wndclass.cbClsExtra    = 0;
	wndclass.cbWndExtra    = 0;
	wndclass.hInstance     = g_hInstance;
	wndclass.hIcon         = g_hIcons[ICON_APPLICATION];
	wndclass.hCursor       = LoadCursor( NULL, IDC_ARROW );
	wndclass.hbrBackground = g_hBackgroundBrush;
	wndclass.lpszMenuName  = MAKEINTRESOURCE( MENU_SHOWMODELS );
	wndclass.lpszClassName = "showModelsCLASS";
	if ( !RegisterClass( &wndclass ) )
		return false;

	ShowModels_LoadConfig();

	return true;
}

//-----------------------------------------------------------------------------
//	ShowModels_Open	
// 
//-----------------------------------------------------------------------------
void ShowModels_Open()
{
	RECT			clientRect;
	HWND			hWnd;
	int				i;

	if ( g_showModels_hWnd )
	{
		// only one instance
		if ( IsIconic( g_showModels_hWnd ) )
			ShowWindow( g_showModels_hWnd, SW_RESTORE );
		SetForegroundWindow( g_showModels_hWnd );
		return;
	}

	hWnd = CreateWindowEx( 
				WS_EX_CLIENTEDGE,
				"showModelsCLASS",
				"Models",
				WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_SIZEBOX|WS_MINIMIZEBOX|WS_MAXIMIZEBOX,
				0,
				0,
				700,
				400,
				g_hDlgMain,
				NULL,
				g_hInstance,
				NULL );
	g_showModels_hWnd = hWnd;

	GetClientRect( g_showModels_hWnd, &clientRect ); 
	hWnd = CreateWindow( 
				WC_LISTVIEW, 
				"", 
				WS_VISIBLE|WS_CHILD|LVS_REPORT|LVS_SHOWSELALWAYS|LVS_SINGLESEL, 
				0, 
				0, 
				clientRect.right-clientRect.left,
				clientRect.bottom-clientRect.top, 
				g_showModels_hWnd,
				( HMENU )ID_SHOWMODELS_LISTVIEW,
				g_hInstance,
				NULL ); 
	g_showModels_hWndListView = hWnd;

	// init list view columns
	for ( i=0; i<sizeof( g_showModels_Labels )/sizeof( g_showModels_Labels[0] ); i++ )
	{
		LVCOLUMN lvc; 
		memset( &lvc, 0, sizeof( lvc ) );

		lvc.mask     = LVCF_FMT|LVCF_WIDTH|LVCF_TEXT|LVCF_SUBITEM; 
		lvc.iSubItem = 0;
		lvc.cx       = g_showModels_Labels[i].width;
		lvc.fmt      = LVCFMT_LEFT;
		lvc.pszText  = ( LPSTR )g_showModels_Labels[i].name;

		ListView_InsertColumn( g_showModels_hWndListView, i, &lvc );
	}

	ListView_SetBkColor( g_showModels_hWndListView, g_backgroundColor );
	ListView_SetTextBkColor( g_showModels_hWndListView, g_backgroundColor );
	ListView_SetTextColor( g_showModels_hWndListView, g_textColor );

	DWORD style = LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES|LVS_EX_HEADERDRAGDROP;
	ListView_SetExtendedListViewStyleEx( g_showModels_hWndListView, style, style );

	// populate list view
	for ( i=0; i<g_showModels_numModels; i++ )
		ShowModels_AddViewItem( &g_showModels_pModels[i] );
	ShowModels_SortItems();

	if ( g_showModels_windowRect.right && g_showModels_windowRect.bottom )
		MoveWindow( g_showModels_hWnd, g_showModels_windowRect.left, g_showModels_windowRect.top, g_showModels_windowRect.right-g_showModels_windowRect.left, g_showModels_windowRect.bottom-g_showModels_windowRect.top, FALSE );
	ShowWindow( g_showModels_hWnd, SHOW_OPENWINDOW );

	// get data from application
	ShowModels_Refresh();
}

//-----------------------------------------------------------------------------
// rc_ModelList
//
// Sent from application with model list
//-----------------------------------------------------------------------------
int rc_ModelList( char* commandPtr )
{
	char*			cmdToken;
	int				numItems;
	int				itemList;
	int				retAddr;
	int				retVal;
	int				errCode = -1;
	xrModel_t*		pLocalList;
	char			*pStr;

	// remove old entries
	ShowModels_Clear();

	// get number of models
	cmdToken = GetToken( &commandPtr );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &numItems );

	// get model list
	cmdToken = GetToken( &commandPtr );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &itemList );

	// get retAddr
	cmdToken = GetToken( &commandPtr );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &retAddr );

	pLocalList = new xrModel_t[numItems];
	memset( pLocalList, 0, numItems*sizeof( xrModel_t ) );

	g_showModels_numModels = numItems;
	g_showModels_pModels   = new model_t[numItems];
	memset( g_showModels_pModels, 0, numItems*sizeof( model_t ) );

	// get the caller's command list 
	DmGetMemory( ( void* )itemList, numItems*sizeof( xrModel_t ), pLocalList, NULL );

	// build out the resident list
	for ( int i=0; i<numItems; i++ )
	{
		xrModel_t* src = &pLocalList[i];
		model_t* dst = &g_showModels_pModels[i];

		// strip the prefix
		pStr = src->nameString;
		while ( *pStr )
		{
			if ( __iscsym( *pStr ) )
			{
				// first non-preifx character
				break;
			}
			pStr++;
		}
		dst->pName = strdup( pStr );

		dst->dataSize   = BigDWord( src->dataSize );
		dst->numVertices = BigDWord( src->numVertices );
		dst->triCount = BigDWord( src->triCount );
		dst->dataSizeLod0   = BigDWord( src->dataSizeLod0 );
		dst->numVerticesLod0 = BigDWord( src->numVerticesLod0 );
		dst->triCountLod0 = BigDWord( src->triCountLod0 );

		dst->numBones = BigDWord(src->numBones);
		dst->numParts = BigDWord(src->numParts);
		dst->numLODs = BigDWord(src->numLODs);
		dst->numMeshes = BigDWord(src->numMeshes);

		// add to list view
		ShowModels_AddViewItem( dst );
	}

	// return the result
	retVal = numItems;
	int xboxRetVal = BigDWord( retVal );
	DmSetMemory( ( void* )retAddr, sizeof( int ), &xboxRetVal, NULL );

	DebugCommand( "0x%8.8x = ModelList( 0x%8.8x, 0x%8.8x )\n", retVal, numItems, itemList );

	delete [] pLocalList;

	// update
	ShowModels_SortItems();

	// success
	errCode = 0;

cleanUp:	
	return ( errCode );
}
