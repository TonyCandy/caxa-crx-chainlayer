//----------------------------------------------------------------------------
//  ChainPick.cpp -- 采集 + 选择集拾取 + 连通链 + 高亮的公共实现
//
//  交互对齐 CAXA 原生 MOVE/COPY：
//    提示「选择对象」→ 点边或框选（可多选）→ 右键/回车结束选择（RTNORM）
//    → 对选择集里每条边求连通链、合并、染色 → 进入基点拾取
//  不用 crxedEntSel 循环：那个接口在本版本把右键映射成 RTCAN（与 ESC 同值），
//  语义和原生相反。
//----------------------------------------------------------------------------
#include "StdAfx.h"

#include "ChainPick.h"
#include "LayerUtil.h"
#include "CxTrace.h"
#include "ChainJig.h"

#include <algorithm>

extern double g_CxCxTol;     // 端点容差，CrxEntryPoint.cpp 定义
extern bool   g_bUseSSGet;   // 拾取模式：false=逐条即时串链，true=选择集（支持框选）
void CxEnsureToolbar();      // CrxEntryPoint.cpp：确保工具条/Ribbon 存在（幂等）

namespace
{

// 高亮颜色索引（1 = 红）
const CAXA::UInt16 kMarkColor = 1;

//------------------------------------------------------------------ 采集
bool CollectSnapshot(ChainPick& pick, CString& error)
{
    CxTrace(L"collect: enter (tol=%.4f)", g_CxCxTol);

    CRxDbDatabase* pDb = crxdbHostApplicationServices()->workingDatabase();
    if (pDb == NULL)
    {
        error = _T("无法获取当前图形数据库。");
        return false;
    }

    CRxDbBlockTable* pBlockTable = NULL;
    pDb->getBlockTable(pBlockTable, CRxDb::kForRead);
    if (pBlockTable == NULL)
    {
        error = _T("无法打开块表。");
        return false;
    }

    // 统一在模型空间取链：dxf2cnc 的轮廓都在模型空间，布局空间不参与
    CRxDbBlockTableRecord* pSpace = NULL;
    pBlockTable->getAt(CRXDB_MODEL_SPACE, pSpace, CRxDb::kForRead);
    pBlockTable->close();
    if (pSpace == NULL)
    {
        error = _T("无法打开模型空间。");
        return false;
    }

    pick.chain.Clear();
    pick.chain.SetTolerance(g_CxCxTol);

    CRxDbBlockTableRecordIterator* pItr = NULL;
    pSpace->newIterator(pItr, true, true);
    if (pItr == NULL)
    {
        pSpace->close();
        error = _T("无法遍历模型空间。");
        return false;
    }

    for (; !pItr->done(); pItr->step())
    {
        CRxDbEntity* pEnt = NULL;
        if (pItr->getEntity(pEnt, CRxDb::kForRead) != CDraft::eOk || pEnt == NULL)
            continue;

        // 块参照：块内图元不能直接参与，只统计
        if (CRxDbBlockReference::cast(pEnt) != NULL)
        {
            ++pick.nBlockRefs;
            pEnt->close();
            continue;
        }

        CRxDbCurve* pCurve = CRxDbCurve::cast(pEnt);
        if (pCurve == NULL)
        {
            ++pick.nSkipped;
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
            ++pick.nSkipped;
            pEnt->close();
            continue;
        }

        cxchain::Element elem;
        elem.id     = (int)pick.ents.size();
        elem.a.x    = ptStart.x;
        elem.a.y    = ptStart.y;
        elem.b.x    = ptEnd.x;
        elem.b.y    = ptEnd.y;
        elem.closed = (pCurve->isClosed() == CAXA::kTrue);

        CRxDbObjectId idEnt;
        if (pItr->getEntityId(idEnt) == CDraft::eOk && pick.chain.Add(elem))
        {
            pick.ents.push_back(idEnt);
            ++pick.nCurves;
        }

        pEnt->close();
    }

    delete pItr;
    pSpace->close();

    pick.chain.Build();

    CxTrace(L"collect: leave curves=%d blockRefs=%d skipped=%d",
            pick.nCurves, pick.nBlockRefs, pick.nSkipped);
    return true;
}

//------------------------------------------------------------ 查找图元下标
int FindSnapshotIndex(const ChainPick& pick, const CRxDbObjectId& id)
{
    crx_name target;
    target[0] = 0;
    target[1] = 0;
    if (crxdbGetAdsName(target, id) != CDraft::eOk)
        return -1;

    for (size_t i = 0; i < pick.ents.size(); ++i)
    {
        crx_name cur;
        cur[0] = 0;
        cur[1] = 0;
        if (crxdbGetAdsName(cur, pick.ents[i]) != CDraft::eOk)
            continue;
        if (cur[0] == target[0] && cur[1] == target[1])
            return (int)i;
    }
    return -1;
}

//------------------------------------------------------------------ 高亮
void MarkChain(ChainPick& pick)
{
    // v4/v6 方案：选中即临时染红；只染新加入的，并集时已染过的跳过（防还原错乱）
    int nByLayerReadback = 0;
    CAXA::UInt16 szRaw[16] = { 0 };
    int nLogged = 0;

    for (std::set<int>::const_iterator it = pick.chosen.begin();
         it != pick.chosen.end(); ++it)
    {
        bool bAlreadyMarked = false;
        for (size_t k = 0; k < pick.marked.size(); ++k)
        {
            if (pick.marked[k].id == pick.ents[*it])
            {
                bAlreadyMarked = true;
                break;
            }
        }
        if (bAlreadyMarked)
            continue;

        CRxDbEntity* pEnt = NULL;
        if (crxdbOpenObject(pEnt, pick.ents[*it], CRxDb::kForWrite, false)
                != CDraft::eOk || pEnt == NULL)
            continue;

        MarkedEntity item;
        item.id       = pick.ents[*it];
        item.oldColor = pEnt->colorIndex();

        // 诊断：0 = 随层状态的 ACI 占位（本 SDK 实测；256 同理）
        item.bByLayer = (item.oldColor == 0 || item.oldColor == 256);

        if (item.bByLayer)
            ++nByLayerReadback;

        szRaw[nLogged] = (CxCHAR)item.oldColor;   // 记录原始读回值，便于现场定位
        if (nLogged < 15) ++nLogged;

        pEnt->setColorIndex((CAXA::UInt16)1);   // 1 = 红
        pEnt->close();

        pick.marked.push_back(item);
    }

    CxTrace(L"mark: marked=%d byLayerReadback=%d raw0..=%d,%d,%d,%d",
            (int)pick.marked.size(), nByLayerReadback,
            szRaw[0], szRaw[1], szRaw[2],
            (nLogged > 3) ? szRaw[3] : 0);
}



} // namespace

//============================================================================
//  对外接口
//============================================================================
// 选择集模式（v5 行为）：一次性选完再串链，支持框选
static int PickBySelectionSet(ChainPick& pick, CString& error, const CxCHAR* pszTag);

int PickChainInteractive(ChainPick& pick, CString& error, const CxCHAR* pszTag)
{
    if (g_bUseSSGet)
        return PickBySelectionSet(pick, error, pszTag);

    CxEnsureToolbar();
    CxTrace(L"pick[%ls]: start (ssget mode)", pszTag);

    if (!CollectSnapshot(pick, error))
    {
        CxTrace(L"pick[%ls]: collect failed: %ls", pszTag, (LPCTSTR)error);
        return -1;
    }

    if (pick.nCurves == 0)
    {
        error = _T("模型空间没有直线/圆弧/圆/多段线。");
        return -1;
    }

    CString strInfo;
    strInfo.Format(_T("\n[CXCHAIN] 模型空间曲线 %d 条，端点容差 %.4f。"),
                   pick.nCurves, g_CxCxTol);
    if (pick.nBlockRefs > 0)
    {
        strInfo.AppendFormat(_T("\n[CXCHAIN] 另有 %d 个块参照：块内图元不参与，需先炸开。"),
                             pick.nBlockRefs);
    }
    crxutPrintf(_T("%s"), (LPCTSTR)strInfo);

    //---------------------------------------------------------- 逐条拾取（实时串链）
    // 每点一条边立刻串链并染色；可继续点下一条（并集）；右键/回车确认。
    // 说明：本版本 crxedEntSel 的右键/ESC 都返回 RTCAN，无法区分，
    //       所以规则是"已选 -> 确认；未选 -> 取消"，真正的取消在基点提示里做。
    bool bAllClosed = true;
    int  nMaxOpen   = 0;

    for (;;)
    {
        CString strPrompt;
        if (pick.chosen.empty())
            strPrompt = _T("\n[CXCHAIN] 拾取轮廓上任意一条边 <右键/回车=确认，ESC=取消>:");
        else
            strPrompt.Format(_T("\n[CXCHAIN] 已选 %d 条，继续拾取或 <右键/回车=确认>:"),
                             (int)pick.chosen.size());

        crx_name  ename;
        ename[0] = 0;
        ename[1] = 0;
        crx_point ptPick;
        ptPick[0] = ptPick[1] = ptPick[2] = 0.0;

        const int rc = crxedEntSel((LPCTSTR)strPrompt, ename, ptPick);

        if (rc != RTNORM)
        {
            CxTrace(L"pick[%ls]: entsel rc=%d chosen=%d -> %ls", pszTag, rc,
                    (int)pick.chosen.size(), pick.chosen.empty() ? L"cancel" : L"confirm");
            break;
        }

        CRxDbObjectId idPick;
        if (crxdbGetObjectId(idPick, ename) != CDraft::eOk)
        {
            crxutPrintf(_T("\n  无法识别所选图元，已跳过。"));
            continue;
        }

        const int idx = FindSnapshotIndex(pick, idPick);
        if (idx < 0)
        {
            crxutPrintf(_T("\n  该图元不是可参与链选的曲线，已跳过。"));
            continue;
        }

        const cxchain::Chain ch = pick.chain.Walk(idx);
        for (size_t k = 0; k < ch.ids.size(); ++k)
            pick.chosen.insert(ch.ids[k]);

        MarkChain(pick);

        CxTrace(L"pick[%ls]: idx=%d chain=%d closed=%d openEnds=%d total=%d",
                pszTag, idx, (int)ch.ids.size(), ch.closed ? 1 : 0,
                ch.openEnds, (int)pick.chosen.size());

        if (ch.ids.size() == 1 && ch.closed)
        {
            crxutPrintf(_T("\n  本次：闭合图元（圆/闭合多段线）。累计 %d 条。"),
                        (int)pick.chosen.size());
        }
        else
        {
            crxutPrintf(_T("\n  本次链 %d 条（%s，开放端 %d 个），累计 %d 条。"),
                        (int)ch.ids.size(),
                        ch.closed ? _T("闭合环") : _T("未闭合"),
                        ch.openEnds,
                        (int)pick.chosen.size());
        }

        if (!ch.closed)
        {
            bAllClosed = false;
            if (ch.openEnds > nMaxOpen)
                nMaxOpen = ch.openEnds;
        }
    }

    if (pick.chosen.empty())
    {
        UnmarkChain(pick);
        crxutPrintf(_T("\n[CXCHAIN] 未选择任何图元。"));
        CxTrace(L"pick[%ls]: empty selection -> cancel", pszTag);
        return 0;
    }

    pick.closed   = bAllClosed;
    pick.openEnds = nMaxOpen;

    crxutPrintf(_T("\n[CXCHAIN] 连通链：%d 条图元（%s，开放端 %d 个）。"),
                (int)pick.chosen.size(),
                pick.closed ? _T("闭合环") : _T("未闭合"),
                pick.openEnds);

    CxTrace(L"pick[%ls]: confirmed chosen=%d closed=%d openEnds=%d",
            pszTag, (int)pick.chosen.size(), pick.closed ? 1 : 0, pick.openEnds);
    return 1;
}

//============================================================================
//  选择集模式（cxcxsel 切换；支持框选）
//============================================================================
static int PickBySelectionSet(ChainPick& pick, CString& error, const CxCHAR* pszTag)
{
    CxEnsureToolbar();
    CxTrace(L"pick[%ls]: start (ssget mode)", pszTag);

    if (!CollectSnapshot(pick, error))
        return -1;

    if (pick.nCurves == 0)
    {
        error = _T("模型空间没有直线/圆弧/圆/多段线。");
        return -1;
    }

    crxutPrintf(_T("\n[CXCHAIN] 模型空间曲线 %d 条，端点容差 %.4f。"),
                pick.nCurves, g_CxCxTol);

    crx_name ss;
    ss[0] = 0;
    ss[1] = 0;

    const int rc = crxedSSGet(_T("\n[CXCHAIN] 选择对象 <右键/回车=完成，ESC=取消>:"),
                              NULL, NULL, NULL, ss);

    CxTrace(L"pick[%ls]: ssget rc=%d", pszTag, rc);

    if (rc != RTNORM)
    {
        if (ss[0] != 0 || ss[1] != 0)
            crxedSSFree(ss);
        return 0;
    }

    long nSel = 0;
    crxedSSLength(ss, &nSel);
    CxTrace(L"pick[%ls]: selected=%ld", pszTag, nSel);

    bool bAllClosed = true;
    int  nMaxOpen   = 0;

    for (long i = 0; i < nSel; ++i)
    {
        crx_name ename;
        ename[0] = 0;
        ename[1] = 0;
        crxedSSName(ss, i, ename);
        if (ename[0] == 0 && ename[1] == 0)
            continue;

        CRxDbObjectId idPick;
        if (crxdbGetObjectId(idPick, ename) != CDraft::eOk)
            continue;

        const int idx = FindSnapshotIndex(pick, idPick);
        if (idx < 0)
            continue;

        const cxchain::Chain ch = pick.chain.Walk(idx);
        for (size_t k = 0; k < ch.ids.size(); ++k)
            pick.chosen.insert(ch.ids[k]);

        if (!ch.closed)
        {
            bAllClosed = false;
            if (ch.openEnds > nMaxOpen)
                nMaxOpen = ch.openEnds;
        }
    }

    crxedSSFree(ss);

    if (pick.chosen.empty())
    {
        error = _T("未找到连通轮廓（所选图元不是直线/圆弧/圆/多段线）。");
        return -1;
    }

    MarkChain(pick);

    pick.closed   = bAllClosed;
    pick.openEnds = nMaxOpen;

    crxutPrintf(_T("\n[CXCHAIN] 连通链：%d 条图元（%s，开放端 %d 个）。"),
                (int)pick.chosen.size(),
                pick.closed ? _T("闭合环") : _T("未闭合"),
                pick.openEnds);

    CxTrace(L"pick[%ls]: confirmed chosen=%d closed=%d",
            pszTag, (int)pick.chosen.size(), pick.closed ? 1 : 0);
    return 1;
}

void UnmarkChain(ChainPick& pick)
{
    for (size_t k = 0; k < pick.marked.size(); ++k)
    {
        CRxDbEntity* pEnt = NULL;
        if (crxdbOpenObject(pEnt, pick.marked[k].id, CRxDb::kForWrite, false)
                != CDraft::eOk || pEnt == NULL)
            continue;

        CxRestoreEntityColor(pEnt, pick.marked[k], (CAXA::UInt16)0);
        pEnt->close();
    }

    if (!pick.marked.empty())
        CxTrace(L"mark: restored=%d", (int)pick.marked.size());

    pick.marked.clear();
}

bool EnsureChainEditable(const ChainPick& pick, CString& error)
{
    error.Empty();

    std::map<CString, bool> cache;

    for (std::set<int>::const_iterator it = pick.chosen.begin();
         it != pick.chosen.end(); ++it)
    {
        const CString strLayer = LayerUtil::LayerOf(pick.ents[*it]);
        if (strLayer.IsEmpty())
            continue;

        std::map<CString, bool>::const_iterator hit = cache.find(strLayer);
        bool bLocked = false;

        if (hit != cache.end())
        {
            bLocked = hit->second;
        }
        else
        {
            bLocked = IsLayerLockedOrFrozen((LPCTSTR)strLayer);
            cache[strLayer] = bLocked;
        }

        if (bLocked)
        {
            error.Format(_T("部分图元锁定，无法操作（图层 \"%s\" 已锁定或冻结）。"),
                         (LPCTSTR)strLayer);
            CxTrace(L"editable: blocked by layer %ls", (LPCTSTR)strLayer);
            return false;
        }
    }
    return true;
}

//-------------------------------------------------- 图层锁定 / 冻结检查
bool IsLayerLockedOrFrozen(const CxCHAR* pszLayer)
{
    CRxDbDatabase* pDb = crxdbHostApplicationServices()->workingDatabase();
    if (pDb == NULL || pszLayer == NULL || pszLayer[0] == 0)
        return false;

    CRxDbLayerTable* pTbl = NULL;
    pDb->getLayerTable(pTbl, CRxDb::kForRead);
    if (pTbl == NULL)
        return false;

    // 用 getAt(name, id) —— 不用会崩的图层表迭代器
    CRxDbObjectId recId;
    const CDraft::ErrorStatus es = pTbl->getAt(pszLayer, recId);
    pTbl->close();

    if (es != CDraft::eOk)
        return false;

    CRxDbObject* pObj = NULL;
    if (crxdbOpenObject(pObj, recId, CRxDb::kForRead, false) != CDraft::eOk
        || pObj == NULL)
        return false;

    bool bLocked = false;
    CRxDbLayerTableRecord* pRec = CRxDbLayerTableRecord::cast(pObj);
    if (pRec != NULL)
    {
        bLocked = (pRec->isLocked() || pRec->isFrozen());
        pRec->close();
    }
    else
    {
        pObj->close();
    }
    return bLocked;
}

//============================================================================
//  颜色还原净化（供 ChainPick / ChainCmd 共用）
//============================================================================
CAXA::UInt16 CxRestoreColorIndex(CAXA::UInt16 nReadBack)
{
    // 本 SDK 的 colorIndex() 把"随层(256)"读回成 0（随块）。
    // 写回 0 会让图元渲染成黑色（已实测两次：v17 抄色号、v18 染红还原）。
    // 实际图纸里真正"随块"的曲线极少，且随层曲线显示就是图层色，
    // 统一净化成 256（随层）损失最小。
    return (nReadBack == 0) ? (CAXA::UInt16)256 : nReadBack;
}

//============================================================================
//  颜色还原（供 ChainPick / ChainCmd 共用）
//
//  本 SDK 颜色模型（实测归纳）：
//    * 随层图元 colorIndex() 读回 0（不是 256）；
//    * setColorIndex(0 或 256) 都会把图元渲染成黑色；
//    * 随层必须用 CRxCmColor::setColorMethod(kByLayer) + entity::setColor 写。
//============================================================================
void CxRestoreEntityColor(CRxDbEntity* pEnt, const MarkedEntity& mk,
                          CAXA::UInt16 nByLayerAci)
{
    if (pEnt == NULL)
        return;

    if (mk.bByLayer)
    {
        CRxCmColor cc;
        const CDraft::ErrorStatus es = cc.setColorMethod(CRxCmEntityColor::kByLayer);
        pEnt->setColor(cc);
        CxTrace(L"restore: byLayer obj es=%d", (int)es);
    }
    else
    {
        pEnt->setColorIndex(mk.oldColor);   // 1..255 显式色
    }
}

//============================================================================
//  自相交检测：把链上每条曲线采样成线段，两两做严格交叉测试
//  （共享端点/相触不算交叉；相邻图元的接缝端点会被排除）
//============================================================================
namespace
{

struct Seg2D
{
    double x1, y1, x2, y2;
    int    elemIdx;   // 所属图元下标
    bool   bSharedEnd;// 端点是图元接缝（允许与其它段端点相触）
};

// 点相对线段的方位：1=左, -1=右, 0=在线上（容差 1e-9，端点也算 0）
int SideOf(double ax, double ay, double bx, double by, double px, double py)
{
    const double v = (bx - ax) * (py - ay) - (by - ay) * (px - ax);
    if (v >  1.0e-9) return 1;
    if (v < -1.0e-9) return -1;
    return 0;
}

bool SegStrictCross(const Seg2D& s, const Seg2D& t)
{
    const int d1 = SideOf(s.x1, s.y1, s.x2, s.y2, t.x1, t.y1);
    const int d2 = SideOf(s.x1, s.y1, s.x2, s.y2, t.x2, t.y2);
    const int d3 = SideOf(t.x1, t.y1, t.x2, t.y2, s.x1, s.y1);
    const int d4 = SideOf(t.x1, t.y1, t.x2, t.y2, s.x2, s.y2);

    // 严格交叉：两端点分居对方线两侧（端点落在对方线上 -> 某个 d=0 -> 不命中，
    // 因此链上相邻图元的接缝端点、图元间共享端点都不会误报）
    if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0))
        && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0)))
        return true;

    // 共线重叠：四点都在对方线上，且投影区间交叠"长度"超过阈值才算
    // （相邻共线段只共享一个端点，交叠长度=0，不会误报）
    if (d1 == 0 && d2 == 0 && d3 == 0 && d4 == 0)
    {
        double s0, s1, t0, t1;
        if (fabs(s.x2 - s.x1) > fabs(s.y2 - s.y1))
        {
            s0 = (s.x1 < s.x2 ? s.x1 : s.x2);  s1 = (s.x1 < s.x2 ? s.x2 : s.x1);
            t0 = (t.x1 < t.x2 ? t.x1 : t.x2);  t1 = (t.x1 < t.x2 ? t.x2 : t.x1);
        }
        else
        {
            s0 = (s.y1 < s.y2 ? s.y1 : s.y2);  s1 = (s.y1 < s.y2 ? s.y2 : s.y1);
            t0 = (t.y1 < t.y2 ? t.y1 : t.y2);  t1 = (t.y1 < t.y2 ? t.y2 : t.y1);
        }

        const double lo = (s0 > t0 ? s0 : t0);
        const double hi = (s1 < t1 ? s1 : t1);
        if (hi - lo > 1.0e-6)
            return true;
    }

    return false;
}

} // namespace

bool ChainSelfIntersects(const ChainPick& pick)
{
    std::vector<Seg2D> segs;
    int nSampled = 0;

    for (std::set<int>::const_iterator it = pick.chosen.begin();
         it != pick.chosen.end(); ++it)
    {
        CRxDbEntity* pEnt = NULL;
        if (crxdbOpenObject(pEnt, pick.ents[*it], CRxDb::kForRead, false)
                != CDraft::eOk || pEnt == NULL)
            continue;

        CRxDbCurve* pCurve = CRxDbCurve::cast(pEnt);
        if (pCurve != NULL)
        {
            double dS = 0.0, dE = 0.0;
            if (pCurve->getStartParam(dS) == CDraft::eOk
                && pCurve->getEndParam(dE) == CDraft::eOk)
            {
                const int nN = (CRxDbLine::cast(pEnt) != NULL) ? 1 : 16;

                CRxGePoint3d ptPrev;
                if (pCurve->getPointAtParam(dS, ptPrev) == CDraft::eOk)
                {
                    ++nSampled;
                    for (int i = 1; i <= nN; ++i)
                    {
                        CRxGePoint3d pt;
                        pCurve->getPointAtParam(dS + (dE - dS) * i / (double)nN, pt);

                        Seg2D sg;
                        sg.x1 = ptPrev.x; sg.y1 = ptPrev.y;
                        sg.x2 = pt.x;     sg.y2 = pt.y;
                        sg.elemIdx  = *it;
                        sg.bSharedEnd = false;
                        segs.push_back(sg);
                        ptPrev = pt;
                    }
                }
            }
        }

        pEnt->close();
    }

    CxTrace(L"selfint: segs=%d sampled=%d", (int)segs.size(), nSampled);
    if (segs.size() < 2u)
        return false;

    for (size_t i = 0; i < segs.size(); ++i)
    {
        for (size_t j = i + 1; j < segs.size(); ++j)
        {
            if (SegStrictCross(segs[i], segs[j]))
            {
                CxTrace(L"selfint: cross at seg %d/%d", (int)i, (int)j);
                return true;
            }
        }
    }
    return false;
}