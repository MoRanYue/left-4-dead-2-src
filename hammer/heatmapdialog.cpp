//========= Copyright © 1996-2009, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=====================================================================================//

#include "stdafx.h"
#include "hammer.h"
#include "boundbox.h"
#include "render.h"
#include "render2d.h"
#include "HeatMapDialog.h"
#include "vscript/ivscript.h"
#ifdef USE_VSCRIPT
	#include "scriptsystem.h"
#endif	// #ifdef USE_VSCRIPT
#include "mapdoc.h"

static const char *pszHeatMapNames[ HEATMAPFILTER_MAX ] = 
{
	"heat",			// HEATMAPFILTER_HEAT
	"red",			// HEATMAPFILTER_RED_CHANNEL
	"green",		// HEATMAPFILTER_GREEN_CHANNEL
	"blue"			// HEATMAPFILTER_BLUE_CHANNEL
};

class CUsageMap
{
public:
	CUsageMap( );
	~CUsageMap( );

	void	Reset( );
	void	AddHit( CString &Position, int nChannel );
	void	Generate( int nWidth, int nHeight );
	void	Render2D( CRender2D	*pRender );
	void	RenderPaint( CDC *dc, int bx, int by, int width, int height );

private:
	void	Cleanup( );
	void	HitToColor( float nAmount, Color &Result );

	CUtlVector< Vector >	m_HitLocations[ HEATMAPFILTER_MAX ];
	BoundBox				m_Bounds;
	float					*m_pHits[ HEATMAPFILTER_MAX ];
	int						m_nWidth;
	int						m_nHeight;
	CUtlVector< Color >		m_ColorRanges;
};

class CHeatMapFilter
{
public:
	CHeatMapFilter( );

	void			AddFilter( const char *pszFilter );
	void			RemoveFilter( const char *pszFilter );

	void			GetDescription( CString &Description );
	bool			HasFilter( const char *pszFilter );
	int				GetNumFilters( ) { return m_Filters.Count(); }
	void			GetFilter( int nIndex, CString &Category, CString &Filter );

	CHeatMapFilter	*Duplicate( );

private:

	CUtlVector< CString >	m_Filters;
};







class CScriptHeatManager
{
public:
	CScriptHeatManager( );
	~CScriptHeatManager( );

	int		GetNumFilterCategories( ) { return m_FilterCategories.Count(); }
	void	GetCategoryName( int nCategoryIndex, CString &Name );
	void	GetCategoryOperation( int nCategoryIndex, CString &Operation );
	int		GetCategoryCount( int nCategoryIndex );
	void	GetCategoryFilter( int nCategoryIndex, int nFilterIndex, CString &Name );

	int				GetNumFilters( EHeatMaps eWhich ) { return m_Filters[ eWhich ].Count(); }
	CHeatMapFilter	*GetFilter( EHeatMaps eWhich, int nIndex ) { return m_Filters[ eWhich ][ nIndex ]; }
	void			AddFilter( EHeatMaps eWhich, CHeatMapFilter *mFilter );

	void	AddLogFile( const char *pFileName );
	int		GetNumLogFiles( ) { return m_LogFileNames.Count(); }
	void	DeleteLogFile( int nIndex ) { m_LogFileNames.Remove( nIndex ); }
	void	GenerateMaps( );

	void	Render2D( CRender2D	*pRender );
	void	RenderPaint( CDC *dc, int bx, int by, int width, int height );

public:
	void	AddHeatHit( const char *pszHeat, const char *pszLocation );
	void	AddFilterCategory( const char *szTableName );

private:
	void	SetScope( HSCRIPT Scope );

	void	StartParse( );
	void	AddFinalFilter( const char *pszHeat, int nIndex, const char *pszCategory, const char *pszFilter );
	void	ProcessFile( const char *pszFileName );
	void	EndParse( );

private:
	HSCRIPT							m_Scope;
	HSCRIPT							m_HeatMapScope;
	HSCRIPT							m_BeginProcessFunc;
	HSCRIPT							m_AddFilterFunc;
	HSCRIPT							m_ProcessFileFunc;
	CUtlVector< ScriptVariant_t >	m_FilterCategories;
	CUsageMap						m_UsageMap;
	CUtlVector< CString >			m_LogFileNames;
	CUtlVector< CHeatMapFilter * >	m_Filters[ HEATMAPFILTER_MAX ];
	IScriptVM						*m_pScriptVM;
};

BEGIN_SCRIPTDESC_ROOT_NAMED( CScriptHeatManager, "CScriptHeatManager", SCRIPT_SINGLETON "" )
	DEFINE_SCRIPTFUNC( AddHeatHit, "" )
	DEFINE_SCRIPTFUNC( AddFilterCategory, "" )
END_SCRIPTDESC()

CScriptHeatManager::CScriptHeatManager( )
{
#ifdef USE_VSCRIPT
	ScriptVariant_t Value;

	m_pScriptVM = ScriptSystemCreate();

	HSCRIPT Scope = m_pScriptVM->RegisterInstance( this, "HeatManager" );

	m_pScriptVM->GetValue( "HeatMap", &Value );
	m_HeatMapScope = Value;

	SetScope( m_HeatMapScope );
#endif // #ifdef USE_VSCRIPT
}

CScriptHeatManager::~CScriptHeatManager( )
{
#ifdef USE_VSCRIPT
	m_pScriptVM->ReleaseFunction( m_BeginProcessFunc );
	m_pScriptVM->ReleaseFunction( m_AddFilterFunc );
	m_pScriptVM->ReleaseFunction( m_ProcessFileFunc );
#endif // #ifdef USE_VSCRIPT
}

void CScriptHeatManager::SetScope( HSCRIPT Scope ) 
{ 
#ifdef USE_VSCRIPT
	m_Scope = Scope; 

	ScriptSystemRun( m_pScriptVM, "hammer/HeatMap.lua", NULL, true );

	ScriptVariant_t Value;
	m_pScriptVM->GetValue( "HeatMap", &Value );
	m_HeatMapScope = Value.m_hScript;
	m_Scope = m_HeatMapScope;

	HSCRIPT	InitFunc = m_pScriptVM->LookupFunction( "Init", m_Scope );
	if ( InitFunc )
	{
		m_pScriptVM->Call( InitFunc, m_Scope, true, NULL );
		m_pScriptVM->ReleaseFunction( InitFunc );
	}

	m_BeginProcessFunc = m_pScriptVM->LookupFunction( "BeginProcess", m_Scope );
	m_AddFilterFunc = m_pScriptVM->LookupFunction( "AddFilter", m_Scope );
	m_ProcessFileFunc = m_pScriptVM->LookupFunction( "ProcessFile", m_Scope );
#endif // #ifdef USE_VSCRIPT
}

void CScriptHeatManager::AddHeatHit( const char *pszHeat, const char *pszLocation )
{
//	Msg( "AddHeatHit: %s at %s\n", pszHeat, pszLocation );
	for( int i = 0; i < HEATMAPFILTER_MAX; i++ )
	{
		if ( strcmpi( pszHeat, pszHeatMapNames[ i ] ) == 0 )
		{
			m_UsageMap.AddHit( CString( pszLocation ), i );
			break;
		}
	}
}

void CScriptHeatManager::AddFilterCategory( const char *szTableName )
{
	ScriptVariant_t ReturnVal;
	bool			bResult;

	bResult = m_pScriptVM->GetValue( szTableName, &ReturnVal );
	if ( bResult )
	{
		m_FilterCategories.AddToTail( ReturnVal );
	}
}

void CScriptHeatManager::GetCategoryName( int nCategoryIndex, CString &Name )
{
	ScriptVariant_t ReturnVal;
	bool			bResult;

	bResult = m_pScriptVM->GetValue( m_FilterCategories[ nCategoryIndex ], "Name", &ReturnVal );

	if ( bResult )
	{
		Name = (const char *)ReturnVal;
	}

	m_pScriptVM->ReleaseValue( ReturnVal );
}

void CScriptHeatManager::GetCategoryOperation( int nCategoryIndex, CString &Operation )
{
	ScriptVariant_t ReturnVal;
	bool			bResult;

	bResult = m_pScriptVM->GetValue( m_FilterCategories[ nCategoryIndex ], "Operation", &ReturnVal );

	if ( bResult )
	{
		Operation = (const char *)ReturnVal;
	}

	m_pScriptVM->ReleaseValue( ReturnVal );
}

int CScriptHeatManager::GetCategoryCount( int nCategoryIndex )
{
	int				nCount = 0;
#ifdef USE_VSCRIPT
	ScriptVariant_t ArrayVal;
	bool			bResult;

	bResult = m_pScriptVM->GetValue( m_FilterCategories[ nCategoryIndex ].m_hScript, "Values", &ArrayVal );
	if ( bResult )
	{
		nCount = m_pScriptVM->GetNumTableEntries( ArrayVal.m_hScript );

		m_pScriptVM->ReleaseValue( ArrayVal );
	}
#endif // #ifdef USE_VSCRIPT

	return nCount;
}

void CScriptHeatManager::GetCategoryFilter( int nCategoryIndex, int nFilterIndex, CString &Name )
{
#ifdef USE_VSCRIPT
	ScriptVariant_t ArrayVal, ReturnVal;
	bool			bResult;

	bResult = m_pScriptVM->GetValue( m_FilterCategories[ nCategoryIndex ].m_hScript, "Values", &ArrayVal );
	if ( bResult )
	{
		bResult = m_pScriptVM->GetValue( ArrayVal.m_hScript, nFilterIndex + 1, &ReturnVal );

		Name = ReturnVal.m_pszString;

		m_pScriptVM->ReleaseValue( ReturnVal );
		m_pScriptVM->ReleaseValue( ArrayVal );
	}
#endif // #ifdef USE_VSCRIPT
}

void CScriptHeatManager::StartParse( )
{
	m_UsageMap.Reset();
#ifdef USE_VSCRIPT
	m_pScriptVM->Call( m_BeginProcessFunc, m_Scope, true, NULL );
#endif // #ifdef USE_VSCRIPT
}

void CScriptHeatManager::AddFinalFilter( const char *pszHeat, int nIndex, const char *pszCategory, const char *pszFilter )
{
	m_pScriptVM->Call( m_AddFilterFunc, m_Scope, true, NULL, pszHeat, nIndex, pszCategory, pszFilter );
}

//15:12:39 Low Perf Report: 29 fps: map maps/c5m3_cemetery.360.bsp; setpos 4332.274414 6128.871094 1.565205; setang 10.489819 -68.354782 0.000000; (#14)

void CScriptHeatManager::ProcessFile( const char *pszFileName )
{
#ifdef USE_VSCRIPT
	m_pScriptVM->Call( m_ProcessFileFunc, m_Scope, true, NULL, pszFileName );
#else
	FILE *FH = fopen( pszFileName, "r" );
	if ( !FH )
	{
		return;
	}

	CMapDoc		*pDoc = CMapDoc::GetActiveMapDoc();
	if ( !pDoc )
	{
		return;
	}

	char	pszMapFileName[ 2048 ];
	strcpy( pszMapFileName, pDoc->GetPathName() );
	strlwr( pszMapFileName );

	while( 1 )
	{
		char	pszLine[ 2048 ];

		if ( fgets( pszLine, sizeof( pszLine ), FH ) == NULL )
		{
			break;
		}

		char	*pszPos = strstr( pszLine, "setpos " );
		if ( pszPos == NULL )
		{
			continue;
		}

		pszPos += strlen( "setpos " );
		char	*pszEndPos = strchr( pszPos, ';' );
		if ( pszEndPos == NULL )
		{
			continue;
		}
		*pszEndPos = 0;

		char	*pszMapPos = strstr( pszLine, "map " );
		if ( pszMapPos == NULL )
		{
			continue;
		}

		pszEndPos = strchr( pszMapPos, ';' );
		if ( pszEndPos == NULL )
		{
			continue;
		}
		*pszEndPos = 0;

		pszEndPos = strchr( pszMapPos, '.' );
		if ( pszEndPos == NULL )
		{
			continue;
		}
		*pszEndPos = 0;

		pszMapPos = strrchr( pszLine, '/' );
		if ( pszMapPos == NULL )
		{
			continue;
		}

		pszMapPos++;
		strlwr( pszMapPos );

		if ( strstr( pszMapFileName, pszMapPos ) == NULL )
		{
			continue;
		}

		m_UsageMap.AddHit( CString( pszPos ), HEATMAPFILTER_HEAT );
	}

	fclose( FH );

#endif // #ifdef USE_VSCRIPT
}

void CScriptHeatManager::EndParse( )
{
	m_UsageMap.Generate( 192, 192 );
	CMapDoc::GetActiveMapDoc()->UpdateAllViews( MAPVIEW_RENDER_NOW );
}

void CScriptHeatManager::AddFilter( EHeatMaps eWhich, CHeatMapFilter *mFilter ) 
{ 
	m_Filters[ eWhich ].AddToTail( mFilter ); 
}

void CScriptHeatManager::AddLogFile( const char *pFileName )
{
	m_LogFileNames.AddToTail( CString( pFileName ) );
}

void CScriptHeatManager::GenerateMaps( )
{
	StartParse();

	for( int i = 0; i < GetNumFilters( HEATMAPFILTER_HEAT ); i++ )
	{
		CHeatMapFilter	*pFilter = GetFilter( HEATMAPFILTER_HEAT, i );

		for( int j = 0; j < pFilter->GetNumFilters(); j++ )
		{
			CString Category, Filter;

			pFilter->GetFilter( j, Category, Filter );

			AddFinalFilter( pszHeatMapNames[ i ], i + 1, Category, Filter );
		}
	}

	for( int i = 0; i < m_LogFileNames.Count(); i++ )
	{
		ProcessFile( m_LogFileNames[ i ] );
	}

	EndParse();
}

void CScriptHeatManager::Render2D( CRender2D *pRender )
{
	m_UsageMap.Render2D( pRender );
}

void CScriptHeatManager::RenderPaint( CDC *dc, int bx, int by, int width, int height )
{
	m_UsageMap.RenderPaint( dc, bx, by, width, height );
}

CScriptHeatManager	*g_ScriptHeatManager = NULL;










CUsageMap::CUsageMap( ) 
{ 
	m_Bounds.ResetBounds();

	for( int nChannel = 0; nChannel < HEATMAPFILTER_MAX; nChannel++ )
	{
		m_pHits[ nChannel ] = NULL;
	}

	m_ColorRanges.AddToTail( Color( 0, 0, 127 ) );
	m_ColorRanges.AddToTail( Color( 0, 255, 255 ) );
	m_ColorRanges.AddToTail( Color( 0, 255, 0 ) );
	m_ColorRanges.AddToTail( Color( 255, 255, 0 ) );
	m_ColorRanges.AddToTail( Color( 255, 0, 0 ) );
	m_ColorRanges.AddToTail( Color( 255, 255, 255 ) );
}

CUsageMap::~CUsageMap( )
{
	Cleanup();
}

void CUsageMap::Reset( )
{
	for( int i = 0; i < HEATMAPFILTER_MAX; i++ )
	{
		m_HitLocations[ i ].RemoveAll();
	}
}

void CUsageMap::AddHit( CString &Position, int nChannel )
{
	Vector	vPosition;
	int		nCount;

	nCount = sscanf( Position, "%g %g %g", &vPosition.x, &vPosition.y, &vPosition.z );
	if ( nCount != 3 )
	{
		return;
	}

	m_HitLocations[ nChannel ].AddToTail( vPosition );

	m_Bounds.UpdateBounds( vPosition );
}

void CUsageMap::Cleanup( )
{
	for( int nChannel = 0; nChannel < HEATMAPFILTER_MAX; nChannel++ )
	{
		if ( m_pHits[ nChannel ] )
		{
			free( m_pHits[ nChannel ] );
			m_pHits[ nChannel ] = NULL;
		}
	}
}

const float flExpandSize = 1024.0f;

void CUsageMap::Generate( int nWidth, int nHeight )
{
	Cleanup();

	m_nWidth = nWidth;
	m_nHeight = nHeight;

	Vector	vBoundSize;

	m_Bounds.UpdateBounds( m_Bounds.bmins - Vector( flExpandSize, flExpandSize, 0.0f ) );
	m_Bounds.UpdateBounds( m_Bounds.bmaxs + Vector( flExpandSize, flExpandSize, 0.0f ) );
	m_Bounds.GetBoundsSize( vBoundSize );

	int m_Radius = 7;
	int m_Radius2 = m_Radius * m_Radius;

	for( int nChannel = 0; nChannel < HEATMAPFILTER_MAX; nChannel++ )
	{
		m_pHits[ nChannel ] = ( float * )malloc( sizeof( float ) * m_nWidth * m_nHeight );
		memset( m_pHits[ nChannel ], 0, sizeof( float ) * m_nWidth * m_nHeight );

		for( int i = 0; i < m_HitLocations[ nChannel ].Count(); i++ )
		{
			int nXPos = ( m_HitLocations[ nChannel ][ i ].x - m_Bounds.bmins.x ) / vBoundSize.x * m_nWidth;
			int nYPos = ( m_HitLocations[ nChannel ][ i ].y - m_Bounds.bmins.y ) / vBoundSize.y * m_nHeight;

			for( int x = -m_Radius; x <= m_Radius; x++ )
			{
				for( int y = -m_Radius; y <= m_Radius; y++ )
				{
					int nFinalX = nXPos + x;
					int nFinalY = nYPos + y;

					if ( nFinalX < 0 || nFinalX >= m_nWidth ||
						 nFinalY < 0 || nFinalY >= m_nHeight )
					{
						continue;
					}

					float nDistance = m_Radius2 - ( ( x * x ) + ( y * y ) );
					if ( nDistance < 0.0f )
					{
						continue;
					}

					float *pPos = m_pHits[ nChannel ] + ( ( nFinalY * m_nWidth ) + nFinalX );
					*pPos += nDistance;
				}
			}
		}

		// Get Maximum Value
		float	nMaxValue = 0.0f;
		float	*pPos = m_pHits[ nChannel ];
		for( int x = 0; x < m_nWidth; x++ )
		{
			for( int y = 0; y < m_nHeight; y++ )
			{
				if ( ( *pPos ) > nMaxValue )
				{
					nMaxValue = *pPos;
				}
				pPos++;
			}
		}

		if ( nMaxValue == 0.0f )
		{
			continue;
		}

		// Normalize
		pPos = m_pHits[ nChannel ];
		for( int x = 0; x < m_nWidth; x++ )
		{
			for( int y = 0; y < m_nHeight; y++ )
			{
				*pPos = ( *pPos ) / nMaxValue;
				pPos++;
			}
		}
	}
}

void CUsageMap::HitToColor( float nAmount, Color &Result )
{
	if ( nAmount <= 0.0f )
	{
		Result[ 0 ] = Result[ 1 ] = Result[ 2 ] = 0;
		return;
	}

	int		nPrimaryIndex = nAmount * m_ColorRanges.Count();
	float	nSecondaryPercent = ( nAmount * m_ColorRanges.Count() ) - nPrimaryIndex;
	float	nPrimaryPercent = 1.0f - nSecondaryPercent;

	if ( nPrimaryIndex >= m_ColorRanges.Count() - 1 )
	{
		Result = m_ColorRanges[ m_ColorRanges.Count() - 1 ];
		return;
	}

	Result[ 0 ] = ( nPrimaryPercent * m_ColorRanges[ nPrimaryIndex ][ 0 ] ) +
				( nSecondaryPercent * m_ColorRanges[ nPrimaryIndex + 1 ][ 0 ] );
	Result[ 1 ] = ( nPrimaryPercent * m_ColorRanges[ nPrimaryIndex ][ 1 ] ) +
		( nSecondaryPercent * m_ColorRanges[ nPrimaryIndex + 1 ][ 1 ] );
	Result[ 2 ] = ( nPrimaryPercent * m_ColorRanges[ nPrimaryIndex ][ 2 ] ) +
		( nSecondaryPercent * m_ColorRanges[ nPrimaryIndex + 1 ][ 2 ] );
}

void CUsageMap::Render2D( CRender2D *pRender )
{
	Vector		vBoundSize;
	Color		color;
	Vector		MinCoord, MaxCoord, MinDrawCoord, MaxDrawCoord;
	Vector2D	DrawMins, DrawMaxs;

	pRender->PushRenderMode( RENDER_MODE_INSTANCE_OVERLAY );
	bool bPopMode = pRender->BeginClientSpace();

	m_Bounds.GetBoundsSize( vBoundSize );

	MinDrawCoord.z = MaxDrawCoord.z = 0;

	for( int x = 0; x < m_nWidth; x++ )
	{
		for( int y = 0; y < m_nHeight; y++ )
		{
			float *pPosHeat = m_pHits[ 0 ] + ( ( y * m_nWidth ) + x );
			float *pPosRed = m_pHits[ 1 ] + ( ( y * m_nWidth ) + x );
			float *pPosGreen = m_pHits[ 2 ] + ( ( y * m_nWidth ) + x );
			float *pPosBlue = m_pHits[ 3 ] + ( ( y * m_nWidth ) + x );

			if ( ( *pPosHeat ) == 0.0f && ( *pPosRed ) == 0.0f && ( *pPosGreen ) == 0.0f && ( *pPosBlue ) == 0.0f )
			{
				continue;
			}

			MinDrawCoord.x = ( x * vBoundSize.x / m_nWidth ) + m_Bounds.bmins.x;
			MinDrawCoord.y = ( y * vBoundSize.y / m_nHeight ) + m_Bounds.bmins.y;
			MaxDrawCoord.x = ( ( x + 1 ) * vBoundSize.x / m_nWidth ) + m_Bounds.bmins.x;
			MaxDrawCoord.y = ( ( y + 1 ) * vBoundSize.y / m_nHeight ) + m_Bounds.bmins.y;

			HitToColor( *pPosHeat, color );
#if 0
			if ( ( *pPosRed ) > 0.0f )
			{
				color[ 0 ] = ( ( *pPosRed ) * 192 ) + 63;
			}
			else
			{
				color[ 0 ] = 0;
			}
			if ( ( *pPosGreen ) > 0.0f )
			{
				color[ 1 ] = ( ( *pPosGreen ) * 192 ) + 63;
			}
			else
			{
				color[ 1 ] = 0;
			}
			if ( ( *pPosBlue ) > 0.0f )
			{
				color[ 2 ] = ( ( *pPosBlue ) * 192 ) + 63;
			}
			else
			{
				color[ 2 ] = 0;
			}
#endif
			color[ 3 ] = 192;
//			color.SetColor( 255, 0, 0, 127 + ( ( *pPos ) * 128 ) );
			pRender->SetDrawColor( color );

			pRender->TransformPoint( DrawMins, MinDrawCoord );
			pRender->TransformPoint( DrawMaxs, MaxDrawCoord );

			float nTempY = DrawMins.y;
			DrawMins.y = DrawMaxs.y;
			DrawMaxs.y = nTempY;

			pRender->DrawFilledRect( DrawMins, DrawMaxs, ( byte * )&color, false );
		}
	}

	if ( bPopMode )
	{
		pRender->EndClientSpace();
	}
	pRender->PopRenderMode();
}

void CUsageMap::RenderPaint( CDC *dc, int bx, int by, int width, int height )
{
}





CHeatMapFilter::CHeatMapFilter( )
{

}

void CHeatMapFilter::AddFilter( const char *pszFilter )
{
	m_Filters.AddToTail( pszFilter );
}

void CHeatMapFilter::RemoveFilter( const char *pszFilter )
{
	m_Filters.FindAndRemove( pszFilter );
}

void CHeatMapFilter::GetDescription( CString &Description )
{
	Description = "";
	for( int i = 0; i < m_Filters.Count(); i++ )
	{
		if ( i > 0 )
		{
			Description += " + ";
		}
		Description += "(";
		Description += m_Filters[ i ];
		Description += ")";
	}
}

bool CHeatMapFilter::HasFilter( const char *pszFilter )
{
	return m_Filters.IsValidIndex( m_Filters.Find( pszFilter ) );
}

CHeatMapFilter *CHeatMapFilter::Duplicate( )
{
	CHeatMapFilter	*pNewFilter = new CHeatMapFilter();

	pNewFilter->m_Filters = m_Filters;

	return pNewFilter;
}

void CHeatMapFilter::GetFilter( int nIndex, CString &Category, CString &Filter )
{
	int	nSeperator = m_Filters[ nIndex ].Find( ' ' );

	Category = m_Filters[ nIndex ].Mid( 0, nSeperator );
	Filter = m_Filters[ nIndex ].Mid( nSeperator + 3 );
}









// CHeatMapDialog dialog

IMPLEMENT_DYNAMIC(CHeatMapDialog, CDialog)

CHeatMapDialog::CHeatMapDialog(CWnd* pParent /*=NULL*/)
	: CDialog(CHeatMapDialog::IDD, pParent)
{
	m_NewFilter = NULL;
	m_EditFilter = NULL;
	m_EditFilterTreeItem = NULL;

	if ( g_ScriptHeatManager == NULL ) 
	{
		g_ScriptHeatManager = new CScriptHeatManager();
	}

#if 0
	ScriptSystemRun( "test.lua", NULL, true );

	HSCRIPT	ProcessLineFunc = m_pScriptVM->LookupFunction( "ProcessLine", Scope );
	ScriptVariant_t ReturnVal;
	m_pScriptVM->Call( ProcessLineFunc, Scope, true, &ReturnVal, "testfrommycode" );
#endif
}

CHeatMapDialog::~CHeatMapDialog()
{
}

void CHeatMapDialog::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_AVAILABLE_FILTERS, m_AvailableFilterCtrl);
	DDX_Control(pDX, IDC_CURRENT_FILTERS, m_CurrentFilterCtrl);
	DDX_Control(pDX, IDC_HEATMAP_FILTERS, m_HeatMapFiltersControl);
	DDX_Control(pDX, IDC_LOG_FILE_LIST, m_LogFileListControl);
}

BOOL CHeatMapDialog::OnInitDialog()
{
	CDialog::OnInitDialog();

//	m_LogFileListControl.InsertString( -1, "u:\\stats\\L0507005.log" );
//	g_ScriptHeatManager->AddLogFile( "u:\\stats\\L0507005.log" );

	return TRUE;
}

void CHeatMapDialog::PopulateHeatMapInfo( )
{
	PopulateAvailableFilters();
	PopulateFilters();
}

void CHeatMapDialog::Render2D( CRender2D *pRender )
{
	g_ScriptHeatManager->Render2D( pRender );
}

void CHeatMapDialog::PopulateAvailableFilters( )
{
	m_AvailableFilterCtrl.ResetContent();

	for( int i = 0; i < g_ScriptHeatManager->GetNumFilterCategories(); i++ )
	{
		CString	CategoryName;
		CString	CategoryOperation;
		int		nCategoryCount;

		g_ScriptHeatManager->GetCategoryName( i, CategoryName );
		g_ScriptHeatManager->GetCategoryOperation( i, CategoryOperation );

		nCategoryCount = g_ScriptHeatManager->GetCategoryCount( i );

		for( int j = 0; j < nCategoryCount; j++ )
		{
			CString		FilterName;

			g_ScriptHeatManager->GetCategoryFilter( i, j, FilterName );

			CString	FullName = CategoryName;
			FullName += " - ";
			FullName += FilterName;

			if ( m_EditFilter && m_EditFilter->HasFilter( FullName ) && CategoryOperation != "or" )
			{
				continue;
			}
			m_AvailableFilterCtrl.AddString( FullName );
		}
	}
}

void CHeatMapDialog::PopulateFilters( )
{
	m_CurrentFilterCtrl.ResetContent();

	if ( m_EditFilter == NULL )
	{
		return;
	}

	for( int i = 0; i < m_EditFilter->GetNumFilters(); i++ )
	{
		CString	Category, Filter;

		m_EditFilter->GetFilter( i, Category, Filter );

		CString	FullName = Category;
		FullName += " - ";
		FullName += Filter;

		m_CurrentFilterCtrl.AddString( FullName );
	}
}

void CHeatMapDialog::UpdateSelection( )
{
	if ( m_EditFilterTreeItem != NULL )
	{
		CString		Description;

		m_EditFilter->GetDescription( Description );
		m_HeatMapFiltersControl.SetItemText( m_EditFilterTreeItem, Description );
	}
}

BEGIN_MESSAGE_MAP(CHeatMapDialog, CDialog)
	ON_WM_SHOWWINDOW()
	ON_LBN_DBLCLK(IDC_AVAILABLE_FILTERS, &CHeatMapDialog::OnLbnDblclkAvailableFilters)
	ON_LBN_DBLCLK(IDC_CURRENT_FILTERS, &CHeatMapDialog::OnLbnDblclkCurrentFilters)
	ON_WM_PAINT()
	ON_BN_CLICKED(IDC_HEATMAP_INSERT, &CHeatMapDialog::OnBnClickedHeatmapInsert)
	ON_BN_CLICKED(IDC_HEATMAP_REMOVE, &CHeatMapDialog::OnBnClickedHeatmapRemove)
	ON_NOTIFY(TVN_SELCHANGED, IDC_HEATMAP_FILTERS, &CHeatMapDialog::OnTvnSelchangedHeatmapFilters)
	ON_BN_CLICKED(IDC_HEATMAP_NEW, &CHeatMapDialog::OnBnClickedHeatmapNew)
	ON_BN_CLICKED(IDC_HEATMAP_GENERATE, &CHeatMapDialog::OnBnClickedHeatmapGenerate)
	ON_BN_CLICKED(IDC_REMOVE_LOG, &CHeatMapDialog::OnBnClickedRemoveLog)
	ON_BN_CLICKED(IDC_ADD_LOG, &CHeatMapDialog::OnBnClickedAddLog)
END_MESSAGE_MAP()


// CHeatMapDialog message handlers

void CHeatMapDialog::OnShowWindow(BOOL bShow, UINT nStatus)
{
	CDialog::OnShowWindow(bShow, nStatus);

	m_HeatMapFiltersControl.DeleteAllItems();
	m_Categories[ HEATMAPFILTER_HEAT ] = m_HeatMapFiltersControl.InsertItem( "Heat Map", TVI_ROOT, TVI_LAST );
	m_HeatMapFiltersControl.SetItemData( m_Categories[ HEATMAPFILTER_HEAT ], HEATMAPFILTER_HEAT );
	m_Categories[ HEATMAPFILTER_RED_CHANNEL ] = m_HeatMapFiltersControl.InsertItem( "Red Channel", TVI_ROOT, TVI_LAST );
	m_HeatMapFiltersControl.SetItemData( m_Categories[ HEATMAPFILTER_RED_CHANNEL ], HEATMAPFILTER_RED_CHANNEL );
	m_Categories[ HEATMAPFILTER_GREEN_CHANNEL ] = m_HeatMapFiltersControl.InsertItem( "Green Channel", TVI_ROOT, TVI_LAST );
	m_HeatMapFiltersControl.SetItemData( m_Categories[ HEATMAPFILTER_GREEN_CHANNEL ], HEATMAPFILTER_GREEN_CHANNEL );
	m_Categories[ HEATMAPFILTER_BLUE_CHANNEL ] = m_HeatMapFiltersControl.InsertItem( "Blue Channel", TVI_ROOT, TVI_LAST );
	m_HeatMapFiltersControl.SetItemData( m_Categories[ HEATMAPFILTER_BLUE_CHANNEL ], HEATMAPFILTER_BLUE_CHANNEL );

	CreateNewHeatMap();
	PopulateHeatMapInfo();
}

void CHeatMapDialog::OnLbnDblclkAvailableFilters()
{
	int	Index = m_AvailableFilterCtrl.GetCurSel();

	if ( Index == LB_ERR )
	{
		return;
	}

	CString	Text;

	m_AvailableFilterCtrl.GetText( Index, Text );
	Index = m_CurrentFilterCtrl.AddString( Text );
	m_EditFilter->AddFilter( Text );

	PopulateAvailableFilters();
	UpdateSelection();
}

void CHeatMapDialog::OnLbnDblclkCurrentFilters()
{
	int	Index = m_CurrentFilterCtrl.GetCurSel();

	if ( Index == LB_ERR )
	{
		return;
	}

	CString	Text;

	m_CurrentFilterCtrl.GetText( Index, Text );
	m_CurrentFilterCtrl.DeleteString( Index );

	m_EditFilter->RemoveFilter( Text );
	PopulateAvailableFilters();
	UpdateSelection();
}

void CHeatMapDialog::OnPaint()
{
	CPaintDC dc(this); // device context for painting
	// TODO: Add your message handler code here
	// Do not call CDialog::OnPaint() for painting messages
}

void CHeatMapDialog::CreateNewHeatMap( )
{
	if ( m_NewFilter )
	{
		delete m_NewFilter;
	}

	m_NewFilter = new CHeatMapFilter();
	m_EditFilter = m_NewFilter;
	m_EditFilterTreeItem = NULL;
}

void CHeatMapDialog::OnBnClickedHeatmapInsert()
{
	HTREEITEM	hItem = m_HeatMapFiltersControl.GetSelectedItem();
	if ( hItem == NULL )
	{
		return;
	}

	HTREEITEM	hParent = m_HeatMapFiltersControl.GetParentItem( hItem );
	if ( hParent == NULL )
	{
		hParent = hItem;
	}

	EHeatMaps nValue = ( EHeatMaps )m_HeatMapFiltersControl.GetItemData( hParent );

	if ( m_NewFilter == NULL )
	{
		m_NewFilter = m_EditFilter->Duplicate();
		m_EditFilter = m_NewFilter;
	}

	CString		Description;

	g_ScriptHeatManager->AddFilter( nValue, m_NewFilter );
	m_NewFilter->GetDescription( Description );
	m_EditFilterTreeItem = m_HeatMapFiltersControl.InsertItem( Description, hParent, TVI_LAST );
	m_HeatMapFiltersControl.SetItemData( m_EditFilterTreeItem, ( DWORD_PTR )m_NewFilter );
	m_HeatMapFiltersControl.EnsureVisible( m_EditFilterTreeItem );
	m_HeatMapFiltersControl.SelectItem( m_EditFilterTreeItem );

	m_NewFilter = NULL;
}

void CHeatMapDialog::OnBnClickedHeatmapRemove()
{
	// TODO: Add your control notification handler code here
}

void CHeatMapDialog::OnTvnSelchangedHeatmapFilters(NMHDR *pNMHDR, LRESULT *pResult)
{
	HTREEITEM pTreeItem = m_HeatMapFiltersControl.GetSelectedItem();
	if ( pTreeItem )
	{
		HTREEITEM	hParent = m_HeatMapFiltersControl.GetParentItem( pTreeItem );
		if ( hParent != NULL )
		{	// we are really a filter category!
			m_EditFilter = ( CHeatMapFilter * )m_HeatMapFiltersControl.GetItemData( pTreeItem );
			m_EditFilterTreeItem = pTreeItem;
			PopulateHeatMapInfo();
		}
	}

	*pResult = 0;
}

void CHeatMapDialog::OnBnClickedHeatmapNew()
{
	CreateNewHeatMap();
	PopulateHeatMapInfo();
}

void CHeatMapDialog::OnBnClickedHeatmapGenerate()
{
	g_ScriptHeatManager->GenerateMaps( );
}

void CHeatMapDialog::OnBnClickedRemoveLog()
{
	int nIndex = m_LogFileListControl.GetCurSel();

	if ( nIndex != LB_ERR )
	{
		m_LogFileListControl.DeleteString( nIndex );
		g_ScriptHeatManager->DeleteLogFile( nIndex );
	}
}

void CHeatMapDialog::OnBnClickedAddLog()
{
	CFileDialog dlg( TRUE, NULL, NULL, OFN_LONGNAMES | OFN_HIDEREADONLY | OFN_NOCHANGEDIR, "Log Files (*.log;*.txt)|*.log;*.txt||" );
	int iRvl = dlg.DoModal();

	if ( iRvl == IDCANCEL )
	{
		return;
	}

	//
	// Get the directory they browsed to for next time.
	//
	CString str = dlg.GetPathName();

	m_LogFileListControl.InsertString( -1, str );
	g_ScriptHeatManager->AddLogFile( str );
}
