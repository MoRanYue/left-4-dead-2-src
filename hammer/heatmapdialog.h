//========= Copyright © 1996-2009, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=====================================================================================//

#ifndef __HEATMAPDIALOG_H
#define __HEATMAPDIALOG_H
#ifdef _WIN32
#pragma once
#endif

#include "afxwin.h"
#include "afxcmn.h"


class CLogFile;
class CHeatMapFilter;
class CRender2D;

//#define USE_VSCRIPT	1


enum EHeatMaps
{
	HEATMAPFILTER_HEAT = 0,
	HEATMAPFILTER_RED_CHANNEL,
	HEATMAPFILTER_GREEN_CHANNEL,
	HEATMAPFILTER_BLUE_CHANNEL,

	HEATMAPFILTER_MAX
};

// CHeatMapDialog dialog

class CHeatMapDialog : public CDialog
{
	DECLARE_DYNAMIC(CHeatMapDialog)

public:
	CHeatMapDialog(CWnd* pParent = NULL);   // standard constructor
	virtual ~CHeatMapDialog();

// Dialog Data
	enum { IDD = IDD_HEATMAPS };

	void	PopulateHeatMapInfo( );
	void	Render2D( CRender2D	*pRender );

protected:
	void	PopulateAvailableFilters( );
	void	PopulateFilters( );
	void	UpdateSelection( );
	void	CreateNewHeatMap( );

	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual BOOL OnInitDialog();

	CHeatMapFilter	*m_NewFilter;
	CHeatMapFilter	*m_EditFilter;
	HTREEITEM		m_EditFilterTreeItem;
	HTREEITEM		m_Categories[ HEATMAPFILTER_MAX ];

	DECLARE_MESSAGE_MAP()

public:
	CListBox m_AvailableFilterCtrl;
	CListBox m_CurrentFilterCtrl;
	CTreeCtrl m_HeatMapFiltersControl;
	CListBox m_LogFileListControl;

	afx_msg void OnShowWindow(BOOL bShow, UINT nStatus);
	afx_msg void OnLbnDblclkAvailableFilters();
	afx_msg void OnLbnDblclkCurrentFilters();
	afx_msg void OnPaint();
	afx_msg void OnBnClickedHeatmapInsert();
	afx_msg void OnBnClickedHeatmapRemove();
	afx_msg void OnTvnSelchangedHeatmapFilters(NMHDR *pNMHDR, LRESULT *pResult);
	afx_msg void OnBnClickedHeatmapNew();
	afx_msg void OnBnClickedHeatmapGenerate();
	afx_msg void OnBnClickedRemoveLog();
	afx_msg void OnBnClickedAddLog();
};

#endif // __HEATMAPDIALOG_H