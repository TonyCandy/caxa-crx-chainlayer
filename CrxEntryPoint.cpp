//----------------------------------------------------------------------------
//  CrxEntryPoint.cpp -- CRX 模块入口、命令注册、工具条按钮
//
//  生命周期遵循 CRX 规范：
//    On_kInitAppMsg   注册命令组 + 建工具条按钮
//    On_kUnloadAppMsg 删除工具条 + 反注册命令组
//    DllMain          附加/分离扩展模块实例
//----------------------------------------------------------------------------
#include "StdAfx.h"
#include "resource.h"
#include "crxutcds.h"
#include "CxTrace.h"
#include "ChainJig.h"

#include <stdlib.h>
#include <stdio.h>
#include <wchar.h>
#include <afxdllx.h>

// 端点匹配容差（图形单位，默认 0.01）
double g_CxCxTol = 0.01;

// 整链实时预览开关（cxcxpreview 命令切换，默认开）
bool g_bShowPreview = true;

// 拾取模式：false=逐条即时串链（默认，直观）；true=选择集（支持框选）
bool g_bUseSSGet = false;  // 默认逐条模式（v4 交互：点一条边立即串链高亮，可继续点并集，右键确认）

void CxCxChainLayer();  // 定义于 ChainCmd.cpp
void CxCxChainMove();   // 定义于 TransformCmd.cpp
void CxCxChainCopy();   // 定义于 TransformCmd.cpp

//----------------------------------------------------------------------------
//  工具条按钮
//----------------------------------------------------------------------------
namespace
{

const wchar_t* kToolbarId   = L"CxChainLayer";
const wchar_t* kToolbarName = L"链选改图层";

bool g_bToolbarReady = false;

void RemoveToolbar()
{
    CRxUIManager* pUi = crxUIManagerPtr();
    if (pUi == NULL)
        return;

    CRxToolBars* pBars = pUi->getCRxToolBars();
    if (pBars != NULL)
        pBars->removeCRxToolBar(kToolbarId);

    g_bToolbarReady = false;
    CxTrace(L"ui: toolbar removed");
}

bool g_bRibbonReady = false;

// Ribbon 选项卡：Tab -> Panel -> Button
void EnsureRibbon()
{
    if (g_bRibbonReady)
        return;

    CRxUIManager* pUi = crxUIManagerPtr();
    if (pUi == NULL)
    {
        CxTrace(L"ui: ribbon: crxUIManagerPtr() == NULL");
        return;
    }

    CRxRibbonBar* pRibbon = pUi->getCRxRibbonBar();
    if (pRibbon == NULL)
    {
        CxTrace(L"ui: ribbon: getCRxRibbonBar() == NULL");
        return;
    }

    // 注意：2024 的 Ribbon 接口里，第一个参数虽然叫 ID，但实际会被当作显示名渲染
    //       （官方 HelloRibbonBar 示例也是 ID/文字传同一个值）。第二个参数的语义是
    //       context/标识，不是标题，所以中文标题必须写在第一个参数里。
    CRxRibbonTab* pTab = pRibbon->AppendRibbonTab(L"链选", L"CxChainLayerTab", TRUE);
    if (pTab == NULL)
    {
        CxTrace(L"ui: ribbon: AppendRibbonTab failed");
        return;
    }

    CRxRibbonPanel* pPanel = pTab->AppendRibbonPanel(L"加工图层", L"CxChainLayerPanel", 0);
    if (pPanel == NULL)
    {
        CxTrace(L"ui: ribbon: AppendRibbonPanel failed");
        return;
    }

    pPanel->AppendRibbonButton(L"链选改图层",
                               L"CxChainLayerBtn1",
                               NULL, NULL, 0,
                               L"CXCXCHAIN",
                               L"点一条边，自动选出整条闭合环/相连线串，再改图层");

    pPanel->AppendRibbonButton(L"端点容差",
                               L"CxChainLayerBtn2",
                               NULL, NULL, 1,
                               L"CXCXTOL",
                               L"设置端点匹配容差（默认 0.01）");

    pPanel->AppendRibbonButton(L"链选移动",
                               L"CxChainLayerBtn3",
                               NULL, NULL, 2,
                               L"CXCXMOVE",
                               L"拾取整条轮廓后整体移动（不保留原图）");

    pPanel->AppendRibbonButton(L"链选复制",
                               L"CxChainLayerBtn4",
                               NULL, NULL, 3,
                               L"CXCXCOPY",
                               L"拾取整条轮廓后多重复制（原图保留）");

    g_bRibbonReady = true;
    CxTrace(L"ui: ribbon tab ready");
}

} // namespace

// 供命令调用：在任何一次执行前确保按钮在
void CxEnsureToolbar()
{
    if (g_bToolbarReady)
        return;

    CRxUIManager* pUi = crxUIManagerPtr();
    if (pUi == NULL)
    {
        CxTrace(L"ui: crxUIManagerPtr() == NULL");
        return;
    }

    CRxToolBars* pBars = pUi->getCRxToolBars();
    if (pBars == NULL)
    {
        CxTrace(L"ui: getCRxToolBars() == NULL");
        return;
    }

    CRxToobar* pBar = pBars->getCRxToolbar(kToolbarId);
    if (pBar == NULL)
        pBar = pBars->addCRxToolBar(kToolbarId, kToolbarName);

    if (pBar == NULL)
    {
        CxTrace(L"ui: addCRxToolBar failed");
        return;
    }

    // 三个功能一组：链选改层 / 链选移动 / 链选复制
    // 按钮 macro 必须是注册时的全局命令名，用本地名会置灰
    if (pBar->getCount() != 3)
    {
        pBars->removeCRxToolBar(kToolbarId);
        pBar = pBars->addCRxToolBar(kToolbarId, kToolbarName);
        if (pBar == NULL)
        {
            CxTrace(L"ui: recreate toolbar failed");
            return;
        }

        pBar->addCRxToolBarButton(0, L"链选改层",
                                  L"点一条边，自动选出整条闭合环/相连线串，再改图层",
                                  L"CXCXCHAIN", false, NULL, NULL);
        pBar->addCRxToolBarButton(1, L"链选移动",
                                  L"拾取整条轮廓后整体移动",
                                  L"CXCXMOVE", false, NULL, NULL);
        pBar->addCRxToolBarButton(2, L"链选复制",
                                  L"拾取整条轮廓后多重复制",
                                  L"CXCXCOPY", false, NULL, NULL);
    }

    pBar->setVisible(true);
    g_bToolbarReady = true;
    CxTrace(L"ui: toolbar ready, items=%u", pBar->getCount());

    // 现代界面（Ribbon）下再挂一个选项卡
    EnsureRibbon();
}

//----------------------------------------------------------------------------
//  命令：CXCXTOL / cxcxtol —— 修改端点容差
//----------------------------------------------------------------------------
namespace
{

void CmdCxSel()
{
    g_bUseSSGet = !g_bUseSSGet;
    crxutPrintf(_T("\n[CXCHAIN] 拾取模式：%s。"),
                g_bUseSSGet ? _T("选择集（可框选，选完一次性串链）")
                            : _T("逐条（每条立即串链，可并集）"));
}

void CmdCxPreview()
{
    g_bShowPreview = !g_bShowPreview;
    crxutPrintf(_T("\n[CXCHAIN] 整链实时预览：%s。"),
                g_bShowPreview ? _T("开启") : _T("关闭"));
}


void CmdCxTolerance()
{
    CString strPrompt;
    strPrompt.Format(_T("\n[CXCHAIN] 当前端点容差 = %.4f，输入新值 <0.0001 ~ 1000.0>:"),
                     g_CxCxTol);

    CxCHAR szInput[64];
    swprintf_s(szInput, _countof(szInput), L"%.4f", g_CxCxTol);

    if (crxedGetString(0, (LPCTSTR)strPrompt, szInput) != RTNORM)
        return;

    const double dVal = _wtof(szInput);
    if (dVal < 0.0001 || dVal > 1000.0)
    {
        crxutPrintf(_T("\n[CXCHAIN] 容差超出范围，未修改。"));
        return;
    }

    g_CxCxTol = dVal;
    crxutPrintf(_T("\n[CXCHAIN] 端点容差已设为 %.4f。"), g_CxCxTol);
}

} // namespace

//----------------------------------------------------------------------------
//  扩展模块
//----------------------------------------------------------------------------
AC_IMPLEMENT_EXTENSION_MODULE(CxChainLayerDLL)

//----------------------------------------------------------------------------
//  CRX 应用对象
//----------------------------------------------------------------------------
class CCxChainLayerApp : public AcRxArxApp
{
public:
    CCxChainLayerApp() : AcRxArxApp()
    {
    }

    virtual AcRx::AppRetCode On_kInitAppMsg(void* pkt)
    {
        AcRx::AppRetCode retCode = AcRxArxApp::On_kInitAppMsg(pkt);

        CxTrace(L"app: On_kInitAppMsg");

        // 命令组内注册，卸载时整组移除
        crxedRegCmds->addCommand(_T("CxChainLayer"),
                                 _T("CXCXCHAIN"),
                                 _T("cxchain"),
                                 ACRX_CMD_MODAL,
                                 &CxCxChainLayer);

        crxedRegCmds->addCommand(_T("CxChainLayer"),
                                 _T("CXCXTOL"),
                                 _T("cxcxtol"),
                                 ACRX_CMD_MODAL,
                                 &CmdCxTolerance);

        crxedRegCmds->addCommand(_T("CxChainLayer"),
                                 _T("CXCXMOVE"),
                                 _T("chainmove"),
                                 ACRX_CMD_MODAL,
                                 &CxCxChainMove);

        crxedRegCmds->addCommand(_T("CxChainLayer"),
                                 _T("CXCXCOPY"),
                                 _T("chaincopy"),
                                 ACRX_CMD_MODAL,
                                 &CxCxChainCopy);

        crxedRegCmds->addCommand(_T("CxChainLayer"),
                                 _T("CXCXPREVIEW"),
                                 _T("cxcxpreview"),
                                 ACRX_CMD_MODAL,
                                 &CmdCxPreview);

        crxedRegCmds->addCommand(_T("CxChainLayer"),
                                 _T("CXCXSEL"),
                                 _T("cxcxsel"),
                                 ACRX_CMD_MODAL,
                                 &CmdCxSel);
        // 建工具条按钮（此时界面可能还没就绪，失败会在第一次执行命令时重试）
        CxEnsureToolbar();

        crxutPrintf(_T("\n[CXCHAIN] 已加载：cxchain = 链选改图层，cxcxtol = 端点容差。"));
        return retCode;
    }

    virtual AcRx::AppRetCode On_kUnloadAppMsg(void* pkt)
    {
        AcRx::AppRetCode retCode = AcRxArxApp::On_kUnloadAppMsg(pkt);

        CxTrace(L"app: On_kUnloadAppMsg");
        RemoveToolbar();
        crxedRegCmds->removeGroup(_T("CxChainLayer"));
        return retCode;
    }

    virtual void RegisterServerComponents()
    {
    }
};

IMPLEMENT_ARX_ENTRYPOINT(CCxChainLayerApp)

//----------------------------------------------------------------------------
//  DLL 入口
//----------------------------------------------------------------------------
extern "C"
BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved)
{
    UNREFERENCED_PARAMETER(lpReserved);

    if (dwReason == DLL_PROCESS_ATTACH)
    {
        _hdllInstance = hInstance;
        CxChainLayerDLL.AttachInstance(hInstance);
        CxTrace(L"dll: attach");
    }
    else if (dwReason == DLL_PROCESS_DETACH)
    {
        CxTrace(L"dll: detach");
        CxChainLayerDLL.DetachInstance();
    }
    return TRUE;
}
