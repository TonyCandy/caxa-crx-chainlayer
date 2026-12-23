//----------------------------------------------------------------------------
//  ChainCmd.cpp -- 主命令：点一条相连边 -> 自动全选闭合链/相连线串 ->
//                  右键（或回车）确定 -> 弹出改图层对话框 -> 改层
//
//  使用的官方接口：
//    crxedEntSel            拾取单个图元（受 CAXA 拾取过滤约束）
//    crxdbOpenObject        打开图元（读/写）
//    CRxDbCurve             统一取端点与闭合标志
//    crxdbGetObjectId/GetAdsName  图元名与对象 Id 互转
//    colorIndex/setColorIndex     临时高亮（选择集高亮不可用，见下）
//
//  注意：本机 2024 的 CrxEdApi.dll 只导出 crxedSSAdd/SSDel/SSFree/SSGet/
//  SSLength/SSMemb/SSName/SSNameX，**没有 crxedSSSetFirst**（头文件有、库没实现），
//  因此无法用选择集高亮。这里改成"临时改颜色 + 事后还原"，效果等同预览。
//----------------------------------------------------------------------------
#include "StdAfx.h"

#include "ChainEngine.h"
#include "LayerUtil.h"
#include "LayerDialog.h"
#include "CxTrace.h"
#include "ChainPick.h"

#include <set>
#include <vector>
#include <algorithm>

// 端点容差（图形单位），由 CrxEntryPoint.cpp 定义，CXCXTOL 命令可改
extern double g_CxCxTol;

// 定义于 CrxEntryPoint.cpp：确保工具条按钮存在（幂等，失败不报错）
void CxEnsureToolbar();

namespace
{

// 高亮用的颜色索引（1 = 红）
const CAXA::UInt16 kMarkColor = 1;

//------------------------------------------------------------------ 快照
struct DrawingSnapshot
{
    std::vector<CRxDbObjectId> ents;   // 下标与 chain 内部 id 一一对应
    cxchain::ChainBuilder      chain;

    int     nCurves;      // 参与链选的曲线数
    int     nBlockRefs;   // 块参照数（块内图元不参与）
    int     nSkipped;     // 其它图元数（文字/标注/填充等）
    std::set<CString> layersSeen;  // 图元上实际出现过的图层（不遍历图层表）
    bool    bOk;
    CString strError;

    DrawingSnapshot() : nCurves(0), nBlockRefs(0), nSkipped(0), bOk(false) {}
};


//------------------------------------------------------------------ 采集
void CollectSnapshot(DrawingSnapshot& snap)
{
    CxTrace(L"collect: enter (tol=%.4f)", g_CxCxTol);

    CRxDbDatabase* pDb = crxdbHostApplicationServices()->workingDatabase();
    if (pDb == NULL)
    {
        snap.strError = _T("无法获取当前图形数据库。");
        return;
    }

    CRxDbBlockTable* pBlockTable = NULL;
    pDb->getBlockTable(pBlockTable, CRxDb::kForRead);
    if (pBlockTable == NULL)
    {
        snap.strError = _T("无法打开块表。");
        return;
    }

    // 统一在模型空间取链：dxf2cnc 的轮廓都在模型空间，布局空间不参与
    CRxDbBlockTableRecord* pSpace = NULL;
    pBlockTable->getAt(CRXDB_MODEL_SPACE, pSpace, CRxDb::kForRead);
    pBlockTable->close();
    if (pSpace == NULL)
    {
        snap.strError = _T("无法打开模型空间。");
        return;
    }

    snap.chain.Clear();
    snap.chain.SetTolerance(g_CxCxTol);

    CRxDbBlockTableRecordIterator* pItr = NULL;
    pSpace->newIterator(pItr, true, true);
    if (pItr == NULL)
    {
        pSpace->close();
        snap.strError = _T("无法遍历模型空间。");
        return;
    }

    for (; !pItr->done(); pItr->step())
    {
        CRxDbEntity* pEnt = NULL;
        if (pItr->getEntity(pEnt, CRxDb::kForRead) != CDraft::eOk || pEnt == NULL)
            continue;

        // 块参照：块内图元不能直接改层，只统计数量并提示
        if (CRxDbBlockReference::cast(pEnt) != NULL)
        {
            ++snap.nBlockRefs;
            pEnt->close();
            continue;
        }

        CRxDbCurve* pCurve = CRxDbCurve::cast(pEnt);

        // 顺手记下图元所在图层：用来填对话框列表，避免去遍历图层表
        const CxCHAR* pszEntLayer = pEnt->layer();
        if (pszEntLayer != NULL && pszEntLayer[0] != 0)
            snap.layersSeen.insert(CString(pszEntLayer));

        if (pCurve == NULL)
        {
            ++snap.nSkipped;
            pEnt->close();
            continue;
        }

        CRxGePoint3d ptStart;
        CRxGePoint3d ptEnd;
        const bool bHasEnds =
            (pCurve->getStartPoint(ptStart) == CDraft::eOk) &&
            (pCurve->getEndPoint(ptEnd) == CDraft::eOk);

        if (!bHasEnds)
        {
            ++snap.nSkipped;
            pEnt->close();
            continue;
        }

        cxchain::Element elem;
        elem.id     = (int)snap.ents.size();
        elem.a.x    = ptStart.x;
        elem.a.y    = ptStart.y;
        elem.b.x    = ptEnd.x;
        elem.b.y    = ptEnd.y;
        elem.closed = (pCurve->isClosed() == CAXA::kTrue);

        CRxDbObjectId idEnt;
        if (pItr->getEntityId(idEnt) == CDraft::eOk && snap.chain.Add(elem))
        {
            snap.ents.push_back(idEnt);
            ++snap.nCurves;
        }

        pEnt->close();
    }

    delete pItr;
    pSpace->close();

    snap.chain.Build();
    snap.bOk = true;

    CxTrace(L"collect: leave curves=%d blockRefs=%d skipped=%d",
            snap.nCurves, snap.nBlockRefs, snap.nSkipped);
}

//------------------------------------------------------------ 查找图元下标
int FindSnapshotIndex(const DrawingSnapshot& snap, const CRxDbObjectId& id)
{
    crx_name target;
    target[0] = 0;
    target[1] = 0;
    if (crxdbGetAdsName(target, id) != CDraft::eOk)
        return -1;

    for (size_t i = 0; i < snap.ents.size(); ++i)
    {
        crx_name cur;
        cur[0] = 0;
        cur[1] = 0;
        if (crxdbGetAdsName(cur, snap.ents[i]) != CDraft::eOk)
            continue;
        if (cur[0] == target[0] && cur[1] == target[1])
            return (int)i;
    }
    return -1;
}

//------------------------------------------------------------------ 高亮
void MarkChain(const DrawingSnapshot& snap, const std::set<int>& chosen,
               std::vector<MarkedEntity>& marked)
{
    for (std::set<int>::const_iterator it = chosen.begin(); it != chosen.end(); ++it)
    {
        const CRxDbObjectId& id = snap.ents[*it];

        bool bAlready = false;
        for (size_t k = 0; k < marked.size(); ++k)
        {
            if (marked[k].id == id)
            {
                bAlready = true;
                break;
            }
        }
        if (bAlready)
            continue;

        CRxDbEntity* pEnt = NULL;
        if (crxdbOpenObject(pEnt, id, CRxDb::kForWrite, false) != CDraft::eOk
            || pEnt == NULL)
            continue;

        MarkedEntity item;
        item.id       = id;
        item.oldColor = pEnt->colorIndex();

        if (pEnt->setColorIndex(kMarkColor) == CDraft::eOk)
            marked.push_back(item);

        pEnt->close();
    }
}

void UnmarkAll(std::vector<MarkedEntity>& marked)
{
    for (size_t k = 0; k < marked.size(); ++k)
    {
        CRxDbEntity* pEnt = NULL;
        if (crxdbOpenObject(pEnt, marked[k].id, CRxDb::kForWrite, false) != CDraft::eOk
            || pEnt == NULL)
            continue;

        CxRestoreEntityColor(pEnt, marked[k], (CAXA::UInt16)0);
        pEnt->close();
    }
    marked.clear();
}

//------------------------------------------------------------------ 改层
// 模式 B：把图层记录的"颜色对象"整个拷给图元（对象对对象，不经 ACI 数字）。
// 图层记录自身的颜色永远是合法显式色（否则图层列表本身就无法显示），
// 所以这条路不可能产出黑色。
// 实测不可用的写法（都会渲染成黑）。
// 线型/线宽：图层记录的线型 ID/线宽值，同样对象对对象。
void ApplyStyleFromLayer(CRxDbEntity* pEnt, const CxCHAR* pszLayer)
{
    CRxDbDatabase* pDb = crxdbHostApplicationServices()->workingDatabase();
    if (pDb == NULL || pszLayer == NULL || pszLayer[0] == 0)
        return;

    CRxDbLayerTable* pTbl = NULL;
    pDb->getLayerTable(pTbl, CRxDb::kForRead);
    if (pTbl == NULL)
        return;

    CRxDbObjectId recId;
    const CDraft::ErrorStatus esGet = pTbl->getAt(pszLayer, recId);
    pTbl->close();
    if (esGet != CDraft::eOk)
    {
        CxTrace(L"styleB: layer %ls not found", pszLayer);
        return;
    }

    CRxDbObject* pObj = NULL;
    if (crxdbOpenObject(pObj, recId, CRxDb::kForRead, false) != CDraft::eOk
        || pObj == NULL)
        return;

    CRxDbLayerTableRecord* pRec = CRxDbLayerTableRecord::cast(pObj);
    if (pRec == NULL)
    {
        pObj->close();
        return;
    }

    // 颜色：整个 CRxCmColor 对象拷贝（含颜色方式字节），不经 ACI 数字
    const CRxCmColor layColor = pRec->color();
    pEnt->setColor(layColor);

    // 线型：直接引用图层记录的线型 ID
    pEnt->setLinetype(pRec->linetypeObjectId());

    // 线宽：抄图层线宽值
    pEnt->setLineWeight(pRec->lineWeight());

    CxTrace(L"styleB: copied layer style, layer=%ls", pszLayer);

    pRec->close();
}

int ApplyLayer(const DrawingSnapshot& snap, const std::set<int>& chosen,
               const CxCHAR* pszLayer, bool bStyleByLayer, int& nFailed)
{
    int nOk = 0;
    nFailed = 0;

    for (std::set<int>::const_iterator it = chosen.begin(); it != chosen.end(); ++it)
    {
        CRxDbEntity* pEnt = NULL;
        if (crxdbOpenObject(pEnt, snap.ents[*it], CRxDb::kForWrite, false) != CDraft::eOk
            || pEnt == NULL)
        {
            ++nFailed;
            continue;
        }

        if (pEnt->setLayer(pszLayer) == CDraft::eOk)
        {
            // 模式 B：整对象拷贝目标图层样式（颜色/线型/线宽）
            if (bStyleByLayer)
                ApplyStyleFromLayer(pEnt, pszLayer);

            ++nOk;
        }
        else
        {
            ++nFailed;
        }

        pEnt->close();
    }
    return nOk;
}

} // namespace

//============================================================================
//  命令：CXCXCHAIN / cxchain
//============================================================================
void CxCxChainLayer()
{
    CxEnsureToolbar();
    CxTrace(L"cmd: cxchain start");

    DrawingSnapshot snap;
    CollectSnapshot(snap);

    if (!snap.bOk)
    {
        crxutPrintf(_T("\n[CXCHAIN] %s"), (LPCTSTR)snap.strError);
        return;
    }
    if (snap.nCurves == 0)
    {
        crxutPrintf(_T("\n[CXCHAIN] 模型空间没有直线/圆弧/圆/多段线。"));
        return;
    }

    crxutPrintf(_T("\n[CXCHAIN] 模型空间曲线 %d 条，端点容差 %.4f。"),
                snap.nCurves, g_CxCxTol);
    if (snap.nBlockRefs > 0)
    {
        crxutPrintf(_T("\n[CXCHAIN] 另有 %d 个块参照：块内图元不参与链选，需先炸开。"),
                    snap.nBlockRefs);
    }

    //---------------------------------------------------------- 拾取 + 串链
    std::set<int>               chosen;
    std::vector<MarkedEntity>   marked;
    bool                        bConfirmed = false;

    for (;;)
    {
        CString strPrompt;
        strPrompt.Format(_T("\n[CXCHAIN] 拾取轮廓上任意一条边（已选 %d 条）<右键/回车=确认，ESC=取消>:"),
                         (int)chosen.size());

        crx_name  ename;
        ename[0] = 0;
        ename[1] = 0;
        crx_point ptPick;
        ptPick[0] = ptPick[1] = ptPick[2] = 0.0;

        const int rc = crxedEntSel((LPCTSTR)strPrompt, ename, ptPick);

        if (rc == RTNORM)
        {
            CRxDbObjectId idPick;
            if (crxdbGetObjectId(idPick, ename) != CDraft::eOk)
            {
                crxutPrintf(_T("\n  无法识别所选图元，已跳过。"));
                continue;
            }

            const int idx = FindSnapshotIndex(snap, idPick);
            if (idx < 0)
            {
                crxutPrintf(_T("\n  该图元不是可参与链选的曲线，已跳过。"));
                continue;
            }

            const cxchain::Chain ch = snap.chain.Walk(idx);
            for (size_t k = 0; k < ch.ids.size(); ++k)
                chosen.insert(ch.ids[k]);

            CxTrace(L"pick: idx=%d chain=%d closed=%d openEnds=%d total=%d",
                    idx, (int)ch.ids.size(), ch.closed ? 1 : 0, ch.openEnds, (int)chosen.size());

            MarkChain(snap, chosen, marked);
            CxTrace(L"pick: marked=%d", (int)marked.size());

            if (ch.ids.size() == 1 && ch.closed)
            {
                crxutPrintf(_T("\n  本次：闭合图元（圆/闭合多段线）。累计 %d 条。"),
                            (int)chosen.size());
            }
            else
            {
                crxutPrintf(_T("\n  本次链 %d 条（%s，开放端 %d 个），累计 %d 条。"),
                            (int)ch.ids.size(),
                            ch.closed ? _T("闭合环") : _T("未闭合"),
                            ch.openEnds,
                            (int)chosen.size());
            }
            continue;
        }

        if (rc == RTCAN)
        {
            UnmarkAll(marked);
            crxutPrintf(_T("\n[CXCHAIN] 已取消。"));
            return;
        }

        // RTNONE：右键或回车 => 确定
        bConfirmed = true;
        break;
    }

    if (!bConfirmed || chosen.empty())
    {
        UnmarkAll(marked);
        crxutPrintf(_T("\n[CXCHAIN] 未选择任何图元。"));
        return;
    }

    //---------------------------------------------------------- 选目标图层
    CxTrace(L"main: confirmed, chosen=%d -> build layer list", (int)chosen.size());

    // 不去遍历图层表（2024 上这一步会让进程直接死掉），
    // 改用“图元上实际用过的图层” + 当前图层，用户介完全够用，
    // 需要新图层名时可直接输入，后面 Exists/Ensure 会处理。
    std::vector<CString> layers(snap.layersSeen.begin(), snap.layersSeen.end());
    std::sort(layers.begin(), layers.end());
    CxTrace(L"main: candidate layers=%d", (int)layers.size());

    CString strCurrent = LayerUtil::LayerOf(snap.ents[*chosen.begin()]);
    CxTrace(L"main: current layer=%ls", (LPCTSTR)strCurrent);

    if (!strCurrent.IsEmpty()
        && std::find(layers.begin(), layers.end(), strCurrent) == layers.end())
    {
        layers.push_back(strCurrent);
        std::sort(layers.begin(), layers.end());
    }

    CString strInfo;
    strInfo.Format(_T("已选中 %d 条图元；当前图层：%s"),
                   (int)chosen.size(),
                   strCurrent.IsEmpty() ? _T("<未知>") : (LPCTSTR)strCurrent);

    CString strHint;
    strHint.Format(_T("端点容差 %.4f（命令 cxcxtol 可修改）。\n"
                      "勾选模式 B 时同时套用目标图层的颜色/线型/线宽（套用图层当前值）。"),
                   g_CxCxTol);

    CChainLayerDialog dlg;
    dlg.SetContext(strInfo, strHint, strCurrent, layers);

    INT_PTR nRet = IDCANCEL;
    {
        CxTrace(L"dialog: before DoModal");
        // CRX 模块资源切换，保证对话框模板从本 DLL 取
        CCrxModuleResourceOverride resOverride;
        nRet = dlg.DoModal();
        CxTrace(L"dialog: after DoModal ret=%d", (int)nRet);
    }

    if (nRet == -1)
    {
        // 对话框资源没找到（DoModal 失败）：退回命令行输入，不去碰界面
        CxTrace(L"dialog: DoModal failed -> fallback to prompt");
        CxCHAR szBuf[128] = { 0 };
        wcsncpy_s(szBuf, _countof(szBuf), (LPCTSTR)strCurrent, _TRUNCATE);
        if (crxedGetString(0, _T("\n[CXCHAIN] 输入目标图层名 <回车=当前图层>:"), szBuf) != RTNORM)
        {
            UnmarkAll(marked);
            crxutPrintf(_T("\n[CXCHAIN] 已取消。"));
            return;
        }
        dlg.m_strLayer     = szBuf;
        dlg.m_bAutoCreate  = TRUE;
        nRet               = IDOK;
    }

    if (nRet != IDOK)
    {
        UnmarkAll(marked);
        crxutPrintf(_T("\n[CXCHAIN] 已取消。"));
        return;
    }

    CString strTarget = dlg.m_strLayer;
    strTarget.Trim();
    if (strTarget.IsEmpty())
    {
        UnmarkAll(marked);
        crxutPrintf(_T("\n[CXCHAIN] 目标图层为空，未修改。"));
        return;
    }

    //---------------------------------------------------------- 建层 + 改层
    CxTrace(L"main: exists? layer=%ls", (LPCTSTR)strTarget);
    if (!LayerUtil::Exists((LPCTSTR)strTarget))
    {
        if (!dlg.m_bAutoCreate)
        {
            UnmarkAll(marked);
            crxutPrintf(_T("\n[CXCHAIN] 图层 \"%s\" 不存在，且未勾选自动创建。"),
                        (LPCTSTR)strTarget);
            return;
        }

        CString strErr;
        CxTrace(L"main: ensure layer");
        if (!LayerUtil::Ensure((LPCTSTR)strTarget, strErr))
        {
            UnmarkAll(marked);
            crxutPrintf(_T("\n[CXCHAIN] %s"), (LPCTSTR)strErr);
            return;
        }
        CxTrace(L"main: layer created");
        crxutPrintf(_T("\n[CXCHAIN] 已新建图层 \"%s\"。"), (LPCTSTR)strTarget);
    }

    // 图层锁定/冻结检查：按图层名 getAt 单条打开（不迭代层表，不会崩）
    {
        std::set<CString> checked;
        CString strBlocked;

        for (std::set<int>::const_iterator it = chosen.begin();
             it != chosen.end(); ++it)
        {
            const CString strLayer = LayerUtil::LayerOf(snap.ents[*it]);
            if (strLayer.IsEmpty() || checked.count(strLayer) > 0)
                continue;
            checked.insert(strLayer);

            if (IsLayerLockedOrFrozen((LPCTSTR)strLayer))
            {
                strBlocked = strLayer;
                break;
            }
        }

        if (!strBlocked.IsEmpty())
        {
            UnmarkAll(marked);
            CString strMsg;
            strMsg.Format(_T("部分图元锁定，无法操作（图层 \"%s\" 已锁定或冻结）。"),
                          (LPCTSTR)strBlocked);
            AfxMessageBox(strMsg, MB_OK | MB_ICONSTOP);
            crxutPrintf(_T("\n[CXCHAIN] %s"), (LPCTSTR)strMsg);
            CxTrace(L"main: blocked by locked layer %ls", (LPCTSTR)strBlocked);
            return;
        }
    }

    // 先把临时高亮颜色还原，再改图层
    CxTrace(L"main: unmark %d", (int)marked.size());
    UnmarkAll(marked);

    int nFailed = 0;
    const int nOk = ApplyLayer(snap, chosen, (LPCTSTR)strTarget, dlg.m_bStyleByLayer != FALSE, nFailed);
    CxTrace(L"main: apply ok=%d failed=%d layer=%ls", nOk, nFailed, (LPCTSTR)strTarget);

    if (nFailed == 0)
    {
        crxutPrintf(_T("\n[CXCHAIN] 完成：%d 条图元已改到图层 \"%s\"（样式%s）。"),
                    nOk, (LPCTSTR)strTarget,
                    (dlg.m_bStyleByLayer != FALSE) ? _T("已套用图层颜色/线型/线宽") : _T("保持原样"));
    }
    else
    {
        crxutPrintf(_T("\n[CXCHAIN] 部分完成：成功 %d 条，失败 %d 条（图层 \"%s\"）。"),
                    nOk, nFailed, (LPCTSTR)strTarget);
    }
}
