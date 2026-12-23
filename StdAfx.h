//----------------------------------------------------------------------------
//  StdAfx.h -- 预编译头（照 CAXA CRX 官方示例的顺序排列，勿随意调整）
//----------------------------------------------------------------------------
#pragma once

#pragma pack (push, 8)
#pragma warning(disable: 4786 4996)
// CRX 的官方头文件是 GBK 注释，用 /utf-8 编译会报 C4828；只影响注释，屏蔽掉
#pragma warning(disable: 4828)

#define STRICT

#ifndef VC_EXTRALEAN
#define VC_EXTRALEAN
#endif

#ifndef WINVER
#define WINVER 0x0501
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#endif
#ifndef _WIN32_IE
#define _WIN32_IE 0x0600
#endif

#include <map>
#include <vector>
#include <set>
#include <string>

//------------------------------------------------------------------ MFC
#include <afxwin.h>
#include <afxext.h>
#ifndef _AFX_NO_OLE_SUPPORT
#include <afxole.h>
#include <afxodlgs.h>
#include <afxdisp.h>
#endif
#include <afxdtctl.h>
#ifndef _AFX_NO_AFXCMN_SUPPORT
#include <afxcmn.h>
#endif

//------------------------------------------------------------------ CRX 库
#pragma comment (lib ,"Crx.lib")
#pragma comment (lib ,"CrxDb.lib")
#pragma comment (lib ,"CrxEdApi.lib")
#pragma comment (lib ,"CrxGe.lib")
#pragma comment (lib ,"CrxGi.lib")
#pragma comment (lib ,"CrxUi.lib")
#pragma comment (lib ,"CrxSpt.lib")

#include "CRxDefine.h"

//------------------------------------------------------------------ CRX 内核 / 编辑器
#include "rxdict.h"
#include "crxcmd.h"
#include "crxEntryPoint.h"
#include "CRxExtensionModule.h"

//------------------------------------------------------------------ 数据库对象
#include "dbmain.h"
#include "dbsymtb.h"
#include "dbents.h"
#include "dbcurve.h"
#include "dbpl.h"
#include "dbapserv.h"
#include "dbtrans.h"
#include "dbjig.h"
#include "crxdbcds.h"

//------------------------------------------------------------------ 几何
#include "gepnt3d.h"
#include "gept3dar.h"
#include "gemat3d.h"

//------------------------------------------------------------------ 交互 / 输出
#include "crxedcds.h"
#include "cdscodes.h"
#include "crxutcds.h"
#include "crxed.h"

//------------------------------------------------------------------ UI
#include "cduiBaseDialog.h"
#include "CrxCusUI.h"
#include "crxutmem.h"

#pragma pack (pop)
