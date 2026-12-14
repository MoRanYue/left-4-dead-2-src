//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
//	SHOW_VPROFNODES.CPP
//
//	Show VProf Nodes Display.
//=====================================================================================//
#include "vxconsole.h"

#define ID_SHOWVPROFNODES_LISTVIEW 100

// column id
#define ID_SVPN_NAME			0
#define ID_SVPN_BUDGETGROUP		1
#define ID_SVPN_CALLS			2
#define ID_SVPN_INCLUSIVETIME	3
#define ID_SVPN_EXCLUSIVETIME	4

struct VProfNode_t
{
	VProfNode_t()
	{
		listIndex = 0;
	};

	int				listIndex;
	CUtlString		name;
	CUtlString		budgetGroupName;
	unsigned int	budgetGroupColor;
	unsigned int	totalCalls;
	char			totalCallsBuff[16];
	double			inclusiveTime;
	char			inclusiveTimeBuff[16];
	double			exclusiveTime;
	char			exclusiveTimeBuff[16];
};

struct label_t
{	
	const CHAR		*pName;
	int				width;
	int				subItemIndex;
	CHAR			nameBuff[32];
};

HWND		g_showVProfNodes_hWnd;
HWND		g_showVProfNodes_hWndListView;
RECT		g_showVProfNodes_windowRect;
int			g_showVProfNodes_sortColumn;
int			g_showVProfNodes_sortDescending;
CUtlVector< VProfNode_t > g_showVProfNodes_Contents;
const char	*g_pixTraceDlg_selectedNodeName;
char		g_pixTraceDlg_captureFilename[MAX_PATH];
BOOL		g_pixTraceDlg_launchPix;
BOOL		g_pixTraceDlg_launchPixOneShot;

label_t g_showVProfNodes_Labels[] =
{
	{"Name",			300,	ID_SVPN_NAME},
	{"Budget Group",	200,	ID_SVPN_BUDGETGROUP},
	{"Calls",			100,	ID_SVPN_CALLS},
	{"Inclusive Time",	100,	ID_SVPN_INCLUSIVETIME},
	{"Exclusive Time",	100,	ID_SVPN_EXCLUSIVETIME},
};

//-----------------------------------------------------------------------------
//	PixTraceDlg_LoadConfig	
// 
//-----------------------------------------------------------------------------
void PixTraceDlg_LoadConfig()
{
	char szFilename[MAX_PATH];
	V_ComposeFileName( g_localPath, "capture.pix2", szFilename, sizeof( szFilename ) );

	Sys_GetRegistryString( "pixTraceCaptureFilename", g_pixTraceDlg_captureFilename, szFilename, sizeof( g_pixTraceDlg_captureFilename ) );
	Sys_GetRegistryInteger( "pixTraceLaunchPix", true, g_pixTraceDlg_launchPix );
}

//-----------------------------------------------------------------------------
//	PixTraceDlg_SaveConfig	
// 
//-----------------------------------------------------------------------------
void PixTraceDlg_SaveConfig()
{
	Sys_SetRegistryString( "pixTraceCaptureFilename", g_pixTraceDlg_captureFilename );
	Sys_SetRegistryInteger( "pixTraceLaunchPix", g_pixTraceDlg_launchPix );
}

//-----------------------------------------------------------------------------
//	PixTraceDlg_Setup
//
//-----------------------------------------------------------------------------
void PixTraceDlg_Setup( HWND hWnd )
{
	SetDlgItemText( hWnd, IDC_PIXTRACE_NODENAME, g_pixTraceDlg_selectedNodeName ); 
	SetDlgItemText( hWnd, IDC_PIXTRACE_CAPTUREFILENAME, g_pixTraceDlg_captureFilename ); 
	CheckDlgButton( hWnd, IDC_PIXTRACE_LAUNCHPIX, g_pixTraceDlg_launchPix ? BST_CHECKED : BST_UNCHECKED );
}

//-----------------------------------------------------------------------------
//	PixTraceDlg_GetChanges
//
//-----------------------------------------------------------------------------
bool PixTraceDlg_GetChanges( HWND hWnd )
{
	GetDlgItemText( hWnd, IDC_PIXTRACE_CAPTUREFILENAME, g_pixTraceDlg_captureFilename, sizeof( g_pixTraceDlg_captureFilename ) );
	g_pixTraceDlg_launchPix = IsDlgButtonChecked( hWnd, IDC_PIXTRACE_LAUNCHPIX );

	return true;
}

//-----------------------------------------------------------------------------
//	PixTraceDlg_BrowseCaptureFilename
//
//-----------------------------------------------------------------------------
void PixTraceDlg_BrowseCaptureFilename( HWND hWnd )
{
	OPENFILENAME		ofn;
	char				szFilename[MAX_PATH]; 
	char				szInitialDir[MAX_PATH];
	int					retval;

	GetDlgItemText( hWnd, IDC_PIXTRACE_CAPTUREFILENAME, szInitialDir, sizeof( szInitialDir ) );
	V_StripFilename( szInitialDir );

	memset( &ofn, 0, sizeof( ofn ) );
	ofn.lStructSize     = sizeof( ofn );
	ofn.hwndOwner       = hWnd;
	ofn.lpstrFile       = szFilename;
	ofn.lpstrFile[0]    = '\0';
	ofn.nMaxFile        = sizeof( szFilename );
	ofn.lpstrFilter     = "PIX Files\0*.pix2\0All Files\0*.*\0";
	ofn.nFilterIndex    = 1;
	ofn.lpstrFileTitle  = NULL;
	ofn.nMaxFileTitle   = 0;
	ofn.lpstrInitialDir = szInitialDir;
	ofn.Flags           = OFN_PATHMUSTEXIST;

	retval = GetSaveFileName( &ofn ); 
	if ( !retval )
	{
		return;
	}

	// ensure .pix2 extension, game code auto appends it
	// show user correct state
	char szFixedName[MAX_PATH];
	Sys_StripExtension( szFilename, szFixedName, sizeof( szFixedName ) );
	Sys_AddExtension( ".pix2", szFixedName, sizeof( szFixedName ) );

	SetDlgItemText( hWnd, IDC_PIXTRACE_CAPTUREFILENAME, szFixedName ); 
}

//-----------------------------------------------------------------------------
//	PixTraceDlg_Proc
//
//-----------------------------------------------------------------------------
BOOL CALLBACK PixTraceDlg_Proc( HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam ) 
{ 
	switch ( message ) 
	{ 
	case WM_INITDIALOG:
		PixTraceDlg_Setup( hWnd );
		return TRUE;

	case WM_COMMAND: 
		switch ( LOWORD( wParam ) ) 
		{
		case IDC_PIXTRACE_BROWSE:
			PixTraceDlg_BrowseCaptureFilename( hWnd );
			break;

		case IDC_OK: 
			if ( !PixTraceDlg_GetChanges( hWnd ) )
			{
				break;
			}
			else
			{
				PixTraceDlg_SaveConfig();
			}
		case IDCANCEL:
		case IDC_CANCEL: 
			EndDialog( hWnd, wParam );
			return TRUE; 
		}
		break; 
	}
	return FALSE; 
} 

//-----------------------------------------------------------------------------
//	PixTraceDlg_Open
// 
//-----------------------------------------------------------------------------
void PixTraceDlg_Open( HWND hWndParent )
{
	VProfNode_t*	pNode;
	int				selection;
	LVITEM			lvitem;

	selection = ListView_GetSelectionMark( g_showVProfNodes_hWndListView );
	if ( selection == -1 )
	{
		Sys_MessageBox( "PIX Trace Setup Error", "No VProf Budget Node Selected!" );
		return;
	}
	else
	{
		memset( &lvitem, 0, sizeof( lvitem ) );
		lvitem.mask  = LVIF_PARAM;
		lvitem.iItem = selection;
		ListView_GetItem( g_showVProfNodes_hWndListView, &lvitem );
		pNode = (VProfNode_t *)lvitem.lParam;
		g_pixTraceDlg_selectedNodeName = pNode->name.String();
	}

	int result = DialogBox( g_hInstance, MAKEINTRESOURCE( IDD_PIXTRACE ), hWndParent, (DLGPROC)PixTraceDlg_Proc );
	if ( LOWORD( result ) != IDC_OK )
	{
		return;
	}

	// do capture
	if ( g_connectedToApp )
	{
		// allows completion callback to expect a signal
		g_pixTraceDlg_launchPixOneShot = g_pixTraceDlg_launchPix;

		// ensure prior results are deleted to avoid mistakes
		unlink( g_pixTraceDlg_captureFilename );
		DmDeleteFile( "e:\\capture.pix2", false );

		char szCommand[256];
		V_snprintf( szCommand, sizeof( szCommand ), "vx_vprof_trace \"%s\"", g_pixTraceDlg_selectedNodeName );

		// send the command to application
		if ( !ProcessCommand( szCommand ) )
		{
			g_pixTraceDlg_launchPixOneShot = false;
		}
	}
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_SaveConfig
// 
//-----------------------------------------------------------------------------
void ShowVProfNodes_SaveConfig()
{
	char	buff[256];

	Sys_SetRegistryInteger( "showVProfNodesSortColumn", g_showVProfNodes_sortColumn );
	Sys_SetRegistryInteger( "showVProfNodesSortDescending", g_showVProfNodes_sortDescending );

	WINDOWPLACEMENT wp;
	memset( &wp, 0, sizeof( wp ) );
	wp.length = sizeof( WINDOWPLACEMENT );
	GetWindowPlacement( g_showVProfNodes_hWnd, &wp );
	g_showVProfNodes_windowRect = wp.rcNormalPosition;

	sprintf( buff, "%d %d %d %d", g_showVProfNodes_windowRect.left, g_showVProfNodes_windowRect.top, g_showVProfNodes_windowRect.right, g_showVProfNodes_windowRect.bottom );
	Sys_SetRegistryString( "showVProfNodesWindowRect", buff );
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_LoadConfig	
// 
//-----------------------------------------------------------------------------
void ShowVProfNodes_LoadConfig()
{
	int		numArgs;
	char	buff[256];

	Sys_GetRegistryInteger( "showVProfNodesSortColumn", ID_SVPN_NAME, g_showVProfNodes_sortColumn );
	Sys_GetRegistryInteger( "showVProfNodesSortDescending", false, g_showVProfNodes_sortDescending );

	Sys_GetRegistryString( "showVProfNodesWindowRect", buff, "", sizeof( buff ) );
	numArgs = sscanf( buff, "%d %d %d %d", &g_showVProfNodes_windowRect.left, &g_showVProfNodes_windowRect.top, &g_showVProfNodes_windowRect.right, &g_showVProfNodes_windowRect.bottom );
	if ( numArgs != 4 || g_showVProfNodes_windowRect.left < 0 || g_showVProfNodes_windowRect.top < 0 || g_showVProfNodes_windowRect.right < 0 || g_showVProfNodes_windowRect.bottom < 0 )
	{
		memset( &g_showVProfNodes_windowRect, 0, sizeof( g_showVProfNodes_windowRect ) );
	}
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_Clear
// 
//-----------------------------------------------------------------------------
void ShowVProfNodes_Clear()
{
	// delete all the list view entries
	if ( g_showVProfNodes_hWnd )
	{
		ListView_DeleteAllItems( g_showVProfNodes_hWndListView );
	}

	if ( !g_showVProfNodes_Contents.Count() )
	{
		return;
	}

	g_showVProfNodes_Contents.Purge();
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_CompareFunc
// 
//-----------------------------------------------------------------------------
int CALLBACK ShowVProfNodes_CompareFunc( LPARAM lParam1, LPARAM lParam2, LPARAM lParamSort )
{
	VProfNode_t	*pEntryA = (VProfNode_t *)lParam1;
	VProfNode_t	*pEntryB = (VProfNode_t *)lParam2;

	int sort = 0;
	switch ( g_showVProfNodes_sortColumn )
	{
	case ID_SVPN_NAME:
		sort = stricmp( pEntryA->name.String(), pEntryB->name.String() );
		break;
	case ID_SVPN_BUDGETGROUP:
		sort = stricmp( pEntryA->budgetGroupName.String(), pEntryB->budgetGroupName.String() );
		break;
	case ID_SVPN_CALLS:
		sort = pEntryA->totalCalls - pEntryB->totalCalls;
		break;
	case ID_SVPN_INCLUSIVETIME:
		sort = pEntryA->inclusiveTime - pEntryB->inclusiveTime;
		break;
	case ID_SVPN_EXCLUSIVETIME:
		sort = pEntryA->exclusiveTime - pEntryB->exclusiveTime;
		break;
	}

	// flip the sort order
	if ( g_showVProfNodes_sortDescending )
	{
		sort *= -1;
	}

	return sort;
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_SortItems
// 
//-----------------------------------------------------------------------------
void ShowVProfNodes_SortItems()
{
	if ( !g_showVProfNodes_hWnd )
	{
		// only sort if window is visible
		return;
	}

	ListView_SortItems( g_showVProfNodes_hWndListView, ShowVProfNodes_CompareFunc, 0 );

	LVITEM lvitem;
	memset( &lvitem, 0, sizeof( lvitem ) );
	lvitem.mask = LVIF_PARAM;

	// get each item and reset its list index
	VProfNode_t *pEntry;
	int itemCount = ListView_GetItemCount( g_showVProfNodes_hWndListView );
	for ( int i = 0; i < itemCount; i++ )
	{
		lvitem.iItem = i;
		ListView_GetItem( g_showVProfNodes_hWndListView, &lvitem );

		pEntry = (VProfNode_t *)lvitem.lParam;
		pEntry->listIndex = i;
	}

	// update list view columns with sort key
	for ( int i = 0; i < ARRAYSIZE( g_showVProfNodes_Labels ); i++ )
	{
		char symbol;
		if ( i == g_showVProfNodes_sortColumn )
		{
			symbol = g_showVProfNodes_sortDescending ? '<' : '>';
		}
		else
		{
			symbol = ' ';
		}
		sprintf( g_showVProfNodes_Labels[i].nameBuff, "%s %c", g_showVProfNodes_Labels[i].pName, symbol );

		LVCOLUMN lvc; 
		memset( &lvc, 0, sizeof( lvc ) );
		lvc.mask = LVCF_TEXT; 
		lvc.pszText = ( LPSTR )g_showVProfNodes_Labels[i].nameBuff;

		ListView_SetColumn( g_showVProfNodes_hWndListView, i, &lvc );
	}
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_AddViewItem
// 
//-----------------------------------------------------------------------------
void ShowVProfNodes_AddViewItem( VProfNode_t* pNode )
{
	LVITEM	lvi;

	if ( !g_showVProfNodes_hWnd )
	{
		// only valid if log window is visible
		return;
	}

	sprintf( pNode->totalCallsBuff, "%d", pNode->totalCalls );
	sprintf( pNode->inclusiveTimeBuff, "%10.3f", pNode->inclusiveTime );
	sprintf( pNode->exclusiveTimeBuff, "%10.3f", pNode->exclusiveTime );

	int itemCount = ListView_GetItemCount( g_showVProfNodes_hWndListView );

	// setup and insert at end of list
	memset( &lvi, 0, sizeof( lvi ) );
	lvi.mask = LVIF_TEXT | LVIF_PARAM | LVIF_STATE; 
	lvi.iItem = itemCount;
	lvi.iSubItem = 0;
	lvi.state = 0; 
	lvi.stateMask = 0;
	lvi.pszText = LPSTR_TEXTCALLBACK;  
	lvi.lParam = ( LPARAM )pNode;

	// insert and set the real index 
	pNode->listIndex = ListView_InsertItem( g_showVProfNodes_hWndListView, &lvi );
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_Refresh
// 
//-----------------------------------------------------------------------------
void ShowVProfNodes_Refresh()
{
	// send the command to application which replies with list data
	if ( g_connectedToApp )
	{
		const char *pCommand;
		if ( VProf_GetState() == VPROF_OFF )
		{
			// must run vprof to get budget nodes, leave state as expected
			pCommand = "vprof_on ; wait 10 ; vx_vprof_nodeslist ; vprof_off";
		}
		else
		{
			// get the nodes
			pCommand = "vx_vprof_nodeslist";
		}
		ProcessCommand( pCommand );
	}
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_SizeWindow
// 
//-----------------------------------------------------------------------------
void ShowVProfNodes_SizeWindow( HWND hwnd, int cx, int cy )
{
    if ( cx == 0 || cy == 0 )
    {
        RECT rcClient;
        GetClientRect( hwnd, &rcClient );
        cx = rcClient.right;
        cy = rcClient.bottom;
    }

	// position the ListView
	SetWindowPos( g_showVProfNodes_hWndListView, NULL, 0, 0, cx, cy, SWP_NOZORDER );
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_WndProc
// 
//-----------------------------------------------------------------------------
LRESULT CALLBACK ShowVProfNodes_WndProc( HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam )
{
    WORD			wID = LOWORD( wParam );
	VProfNode_t*	pNode;

	switch ( message )
	{
		case WM_CREATE:
			return 0L;

		case WM_DESTROY:
			ShowVProfNodes_SaveConfig();
			g_showVProfNodes_hWnd = NULL;
			return 0L;
	
		case WM_INITMENU:
			EnableMenuItem( ( HMENU )wParam, IDM_OPTIONS_PIXTRACE, MF_BYCOMMAND | ( g_connectedToApp ? MF_ENABLED : MF_GRAYED ) );
			return 0L;

		case WM_SIZE:
			ShowVProfNodes_SizeWindow( hWnd, LOWORD( lParam ), HIWORD( lParam ) );
			return 0L;

		case WM_NOTIFY:
			switch ( ( ( LPNMHDR )lParam )->code )
			{
				case LVN_COLUMNCLICK:
					NMLISTVIEW*	pnmlv;
					pnmlv = ( NMLISTVIEW* )lParam; 
					if ( g_showVProfNodes_sortColumn == pnmlv->iSubItem )
					{
						// user has clicked on same column - flip the sort
						g_showVProfNodes_sortDescending ^= 1;
					}
					else
					{
						// sort by new column
						g_showVProfNodes_sortColumn = pnmlv->iSubItem;
					}
					ShowVProfNodes_SortItems();
					return 0L;

				case LVN_GETDISPINFO:
					NMLVDISPINFO* plvdi;
					plvdi = ( NMLVDISPINFO* )lParam;
					pNode = ( VProfNode_t* )plvdi->item.lParam;
					switch ( plvdi->item.iSubItem )
					{
						case ID_SVPN_NAME:
							plvdi->item.pszText = (LPSTR)pNode->name.String();
							return 0L;
						case ID_SVPN_BUDGETGROUP:
							plvdi->item.pszText = (LPSTR)pNode->budgetGroupName.String();
							return 0L;
						case ID_SVPN_CALLS:
							plvdi->item.pszText = pNode->totalCallsBuff;
							return 0L;
						case ID_SVPN_INCLUSIVETIME:
							plvdi->item.pszText = pNode->inclusiveTimeBuff;
							return 0L;
						case ID_SVPN_EXCLUSIVETIME:
							plvdi->item.pszText = pNode->exclusiveTimeBuff;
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
			case IDM_OPTIONS_REFRESH:
				ShowVProfNodes_Refresh();
				return 0L;

			case IDM_OPTIONS_PIXTRACE:
				PixTraceDlg_Open( hWnd );
				return 0L;
			}
			break;
	}	

	return ( DefWindowProc( hWnd, message, wParam, lParam ) );
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_Init
// 
//-----------------------------------------------------------------------------
bool ShowVProfNodes_Init()
{
	// set up our window class
	WNDCLASS wndclass;

	memset( &wndclass, 0, sizeof( wndclass ) );
	wndclass.style         = 0;
	wndclass.lpfnWndProc   = ShowVProfNodes_WndProc;
	wndclass.cbClsExtra    = 0;
	wndclass.cbWndExtra    = 0;
	wndclass.hInstance     = g_hInstance;
	wndclass.hIcon         = g_hIcons[ICON_APPLICATION];
	wndclass.hCursor       = LoadCursor( NULL, IDC_ARROW );
	wndclass.hbrBackground = g_hBackgroundBrush;
	wndclass.lpszMenuName  = MAKEINTRESOURCE( MENU_SHOWVPROFNODES );
	wndclass.lpszClassName = "SHOWVPROFNODESCLASS";
	if ( !RegisterClass( &wndclass ) )
		return false;

	ShowVProfNodes_LoadConfig();
	PixTraceDlg_LoadConfig();

	return true;
}

//-----------------------------------------------------------------------------
//	ShowVProfNodes_Open	
// 
//-----------------------------------------------------------------------------
void ShowVProfNodes_Open()
{
	RECT			clientRect;
	HWND			hWnd;
	int				i;

	if ( g_showVProfNodes_hWnd )
	{
		// only one instance
		if ( IsIconic( g_showVProfNodes_hWnd ) )
		{
			ShowWindow( g_showVProfNodes_hWnd, SW_RESTORE );
		}
		SetForegroundWindow( g_showVProfNodes_hWnd );
		return;
	}

	hWnd = CreateWindowEx( 
				WS_EX_CLIENTEDGE,
				"SHOWVPROFNODESCLASS",
				"VProf Budget Nodes",
				WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_SIZEBOX|WS_MINIMIZEBOX|WS_MAXIMIZEBOX,
				0,
				0,
				700,
				400,
				g_hDlgMain,
				NULL,
				g_hInstance,
				NULL );
	g_showVProfNodes_hWnd = hWnd;

	GetClientRect( g_showVProfNodes_hWnd, &clientRect ); 
	hWnd = CreateWindow( 
				WC_LISTVIEW, 
				"", 
				WS_VISIBLE|WS_CHILD|LVS_REPORT|LVS_SHOWSELALWAYS|LVS_SINGLESEL, 
				0, 
				0, 
				clientRect.right-clientRect.left,
				clientRect.bottom-clientRect.top, 
				g_showVProfNodes_hWnd,
				( HMENU )ID_SHOWVPROFNODES_LISTVIEW,
				g_hInstance,
				NULL ); 
	g_showVProfNodes_hWndListView = hWnd;

	// init list view columns
	for ( i=0; i<sizeof( g_showVProfNodes_Labels )/sizeof( g_showVProfNodes_Labels[0] ); i++ )
	{
		LVCOLUMN lvc; 
		memset( &lvc, 0, sizeof( lvc ) );

		lvc.mask     = LVCF_FMT|LVCF_WIDTH|LVCF_TEXT|LVCF_SUBITEM; 
		lvc.iSubItem = 0;
		lvc.cx       = g_showVProfNodes_Labels[i].width;
		lvc.fmt      = LVCFMT_LEFT;
		lvc.pszText  = (LPSTR)g_showVProfNodes_Labels[i].pName;

		ListView_InsertColumn( g_showVProfNodes_hWndListView, i, &lvc );
	}

	ListView_SetBkColor( g_showVProfNodes_hWndListView, g_backgroundColor );
	ListView_SetTextBkColor( g_showVProfNodes_hWndListView, g_backgroundColor );
	ListView_SetTextColor( g_showVProfNodes_hWndListView, g_textColor );

	DWORD style = LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES|LVS_EX_HEADERDRAGDROP;
	ListView_SetExtendedListViewStyleEx( g_showVProfNodes_hWndListView, style, style );

	// populate list view
	for ( int i = 0; i < g_showVProfNodes_Contents.Count(); i++ )
	{
		ShowVProfNodes_AddViewItem( &g_showVProfNodes_Contents[i] );
	}
	ShowVProfNodes_SortItems();

	if ( g_showVProfNodes_windowRect.right && g_showVProfNodes_windowRect.bottom )
	{
		MoveWindow( g_showVProfNodes_hWnd, g_showVProfNodes_windowRect.left, g_showVProfNodes_windowRect.top, g_showVProfNodes_windowRect.right-g_showVProfNodes_windowRect.left, g_showVProfNodes_windowRect.bottom-g_showVProfNodes_windowRect.top, FALSE );
	}
	ShowWindow( g_showVProfNodes_hWnd, SHOW_OPENWINDOW );

	// get data from application
	ShowVProfNodes_Refresh();
}

void SwapDouble( byte *pSrcByte, byte *pDstByte )
{
	pDstByte[0] = pSrcByte[7];
	pDstByte[1] = pSrcByte[6];
	pDstByte[2] = pSrcByte[5];
	pDstByte[3] = pSrcByte[4];
	pDstByte[4] = pSrcByte[3];
	pDstByte[5] = pSrcByte[2];
	pDstByte[6] = pSrcByte[1];
	pDstByte[7] = pSrcByte[0];
}

//-----------------------------------------------------------------------------
// rc_VProfNodeList
//
// Sent from application with VProf node list.
//-----------------------------------------------------------------------------
int rc_VProfNodeList( char *pCommand )
{
	char*			cmdToken;
	int				numEntries;
	int				nodeList;
	int				retAddr;
	int				retVal;
	int				errCode = -1;
	CUtlVector< xrVProfNodeItem_t > localList;
	CUtlDict< int, int > symbols;

	// remove old entries
	ShowVProfNodes_Clear();

	// get number of entries
	cmdToken = GetToken( &pCommand );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &numEntries );

	// get list
	cmdToken = GetToken( &pCommand );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &nodeList );

	// get retAddr
	cmdToken = GetToken( &pCommand );
	if ( !cmdToken[0] )
		goto cleanUp;
	sscanf( cmdToken, "%x", &retAddr );

	// get the caller's list
	localList.SetCount( numEntries );
	DmGetMemory( ( void *)nodeList, numEntries * sizeof( xrVProfNodeItem_t ), localList.Base(), NULL );

	// at least this many
	g_showVProfNodes_Contents.EnsureCapacity( numEntries );

	// build out the resident list
	for ( int i = 0; i < numEntries; i++ )
	{
		if ( !V_stricmp( localList[i].nameString, "root" ) )
		{
			continue;
		}

		int symbolIndex = symbols.Find( localList[i].nameString );
		if ( symbolIndex == symbols.InvalidIndex() )
		{
			// new entry
			int iNodeIndex = g_showVProfNodes_Contents.AddToTail();				

			// add to symbol table
			symbols.Insert( localList[i].nameString, iNodeIndex );

			g_showVProfNodes_Contents[iNodeIndex].name = localList[i].nameString;
			g_showVProfNodes_Contents[iNodeIndex].budgetGroupName = localList[i].budgetGroupString;
			g_showVProfNodes_Contents[iNodeIndex].budgetGroupColor = BigDWord( localList[i].budgetGroupColor );
			g_showVProfNodes_Contents[iNodeIndex].totalCalls = BigDWord( localList[i].totalCalls );
			SwapDouble( (byte *)&localList[i].inclusiveTime, (byte *)&g_showVProfNodes_Contents[iNodeIndex].inclusiveTime );
			SwapDouble( (byte *)&localList[i].exclusiveTime, (byte *)&g_showVProfNodes_Contents[iNodeIndex].exclusiveTime );
		}
		else
		{
			// found
			int iNodeIndex = symbols[symbolIndex];

			// sum with prior entry
			g_showVProfNodes_Contents[iNodeIndex].totalCalls += BigDWord( localList[i].totalCalls );

			double inclusiveTime;
			SwapDouble( (byte *)&localList[i].inclusiveTime, (byte *)&inclusiveTime );
			g_showVProfNodes_Contents[iNodeIndex].inclusiveTime += inclusiveTime;

			double exclusiveTime;
			SwapDouble( (byte *)&localList[i].exclusiveTime, (byte *)&exclusiveTime );
			g_showVProfNodes_Contents[iNodeIndex].exclusiveTime += exclusiveTime;
		}
	}

	for ( int i = 0; i < g_showVProfNodes_Contents.Count(); i++ )
	{
		// add to list view
		ShowVProfNodes_AddViewItem( &g_showVProfNodes_Contents[i] );
	}

	// return the result
	retVal = numEntries;
	int xboxRetVal = BigDWord( retVal );
	DmSetMemory( ( void* )retAddr, sizeof( int ), &xboxRetVal, NULL );

	DebugCommand( "0x%8.8x = VProfNodeList( 0x%8.8x, 0x%8.8x )\n", retVal, numEntries, nodeList );

	// update
	ShowVProfNodes_SortItems();

	// success
	errCode = 0;

cleanUp:	
	return errCode;
}

//-----------------------------------------------------------------------------
// rc_TraceComplete
//
// Sent from application when trace recording ended.
//-----------------------------------------------------------------------------
int rc_TraceComplete( char *pCommand )
{
	int retVal = 0;
	DebugCommand( "0x%8.8x = TraceComplete()\n", retVal );

	ConsoleWindowPrintf( XBX_CLR_DEFAULT, "Trace Completed. Copying capture to %s. A large capture may take a few moments...\n", g_pixTraceDlg_captureFilename );

	// get the file locally
	const char *pRemoteFilename = "e:\\capture.pix2";
	HRESULT hr = DmReceiveFile( g_pixTraceDlg_captureFilename, pRemoteFilename );
	if ( hr != XBDM_NOERR )
	{
		// failed
		ConsoleWindowPrintf( XBX_CLR_RED, "Failed to copy remote capture file '%s' to local '%s'.\n", pRemoteFilename, g_pixTraceDlg_captureFilename );
		return 0;
	}
	
	ConsoleWindowPrintf( XBX_CLR_DEFAULT, "Copied remote '%s' to local '%s'.\n", pRemoteFilename, g_pixTraceDlg_captureFilename );

	if ( g_pixTraceDlg_launchPixOneShot )
	{
		g_pixTraceDlg_launchPixOneShot = false;

		STARTUPINFO si;
		memset( &si, 0, sizeof si );
		si.cb = sizeof( si );

		// form the absolute path to pix.exe, based on expected XEDK environment var
		char szXEDKPath[MAX_PATH];
		if ( !GetEnvironmentVariable( "XEDK", szXEDKPath, sizeof( szXEDKPath ) ) )
		{
			ConsoleWindowPrintf( XBX_CLR_RED, "Missing XEDK Environment Variable. Xbox 360 XDK not installed properly!\n" );
			return 0;
		}
		char szPixPath[MAX_PATH];
		V_ComposeFileName( szXEDKPath, "bin\\win32\\pix.exe", szPixPath, sizeof( szPixPath ) );

		// form a proper command line for the new process
		char szCommandLine[MAX_PATH*4];
		V_snprintf( szCommandLine, sizeof( szCommandLine ), "\"%s\" \"%s\"", szPixPath, g_pixTraceDlg_captureFilename );

		PROCESS_INFORMATION pi;
		if ( !CreateProcess( NULL, szCommandLine, NULL, NULL, FALSE, DETACHED_PROCESS, NULL, NULL, &si, &pi ) )
		{
			ConsoleWindowPrintf( XBX_CLR_RED, "Failed to launch: %s\n", szCommandLine );
		}
	}

	if ( VProf_GetState() == VPROF_OFF )
	{
		// restore expected state
		ProcessCommand( "vprof_off" );
	}

	return 0;
}
