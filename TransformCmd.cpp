//----------------------------------------------------------------------------
//  TransformCmd.cpp -- 链选移动（CXCXMOVE） / 链选复制（CXCXCOPY）
//
//  交互：逐条拾取（每条立即串链+染色+并集）→ 右键确认 → 指定基点
//        → 目标点/放置点（带整链预览）→ 一次性落变换
//
//  预览：见 ChainJig.h —— 单连通分量用临时多段线做 jig 预览（弧用 bulge 精确
//  表示）；多连通分量自动回退 crxedGetPoint（无预览但能完成）。
//----------------------------------------------------------------------------
#include "StdAfx.h"

#include "ChainPick.h"
#include "ChainJig.h"
#include "CxTrace.h"

#include <vector>

extern double g_CxCxTol;      // 端点容差（CrxEntryPoint.cpp）
extern bool   g_bShowPreview; // 实时预览开关（cxcxpreview）

namespace
{

//------------------------------------------------------------------ 平移：链
bool MoveSnapshotIds(const ChainPick& pick, const CRxGeVector3d& delta)
{
    CRxGeMatrix3d xform;
    xform.setToTranslation(delta);

    bool bOk = true;

    for (std::set<int>::const_iterator it = pick.chosen.begin();
         it != pick.chosen.end(); ++it)
    {
        CRxDbEntity* pEnt = NULL;
        if (crxdbOpenObject(pEnt, pick.ents[*it], CRxDb::kForWrite, false) != CDraft::eOk
            || pEnt == NULL)
        {
            bOk = false;
            continue;
        }

        pEnt->transformBy(xform);
        pEnt->close();
    }
    return bOk;
}

//------------------------------------------------------------------ 平移：Id 组
bool MoveIds(const std::vector<CRxDbObjectId>& ids, const CRxGeVector3d& delta)
{
    CRxGeMatrix3d xform;
    xform.setToTranslation(delta);

    bool bOk = true;

    for (size_t i = 0; i < ids.size(); ++i)
    {
        CRxDbEntity* pEnt = NULL;
        if (crxdbOpenObject(pEnt, ids[i], CRxDb::kForWrite, false) != CDraft::eOk
            || pEnt == NULL)
        {
            bOk = false;
            continue;
        }

        pEnt->transformBy(xform);
        pEnt->close();
    }
    return bOk;
}

//---------------------------------------------------------- 克隆一整套（零位移）
bool CloneSet(const ChainPick& pick, std::vector<CRxDbObjectId>& out)
{
    out.clear();

    CRxDbDatabase* pDb = crxdbHostApplicationServices()->workingDatabase();
    if (pDb == NULL)
        return false;

    CRxDbBlockTable* pBlockTable = NULL;
    pDb->getBlockTable(pBlockTable, CRxDb::kForRead);
    if (pBlockTable == NULL)
        return false;

    CRxDbBlockTableRecord* pSpace = NULL;
    pBlockTable->getAt(CRXDB_MODEL_SPACE, pSpace, CRxDb::kForWrite);
    pBlockTable->close();
    if (pSpace == NULL)
        return false;

    bool bOk = true;

    for (std::set<int>::const_iterator it = pick.chosen.begin();
         it != pick.chosen.end(); ++it)
    {
        CRxDbEntity* pSrc = NULL;
        if (crxdbOpenObject(pSrc, pick.ents[*it], CRxDb::kForRead, false) != CDraft::eOk
            || pSrc == NULL)
        {
            bOk = false;
            continue;
        }

        CRxObject*   pCloned = pSrc->clone();
        CRxDbEntity* pNew    = CRxDbEntity::cast(pCloned);

        if (pNew != NULL)
        {
            CRxDbObjectId newId;
            if (pSpace->appendAcDbEntity(newId, pNew) == CDraft::eOk)
                out.push_back(newId);
            else
                bOk = false;

            pNew->close();
        }
        else
        {
            if (pCloned != NULL)
            {
                CRxDbObject* pObj = CRxDbObject::cast(pCloned);
                if (pObj != NULL)
                    pObj->close();
            }
            bOk = false;
        }

        pSrc->close();
    }

    pSpace->close();

    CxTrace(L"clone: count=%d ok=%d", (int)out.size(), bOk ? 1 : 0);
    return bOk && !out.empty();
}

//------------------------------------------------------------------ 取点
// 优先整链预览；多连通分量/关闭预览时回退原生取点（保证命令一定能完成）
int AcquirePoint(const ChainPick&    pick,
                 const CRxGePoint3d& ptBase,
                 crx_point           ptOut,
                 const CxCHAR*       pszPrompt)
{
    if (g_bShowPreview)
    {
        ChainPreview preview;
        if (BuildChainPreview(pick, preview))
        {
            const int r = AcquirePreviewPoint(preview, ptBase, ptOut, pszPrompt);
            DestroyChainPreview(preview);
            return r;
        }
        CxTrace(L"preview: fallback GetPoint (multi component)");
    }

    crx_point ptBaseIn;
    ptBaseIn[0] = ptBase.x;
    ptBaseIn[1] = ptBase.y;
    ptBaseIn[2] = ptBase.z;
    return crxedGetPoint(ptBaseIn, pszPrompt, ptOut);
}

//------------------------------------------------------------------ 主体
void ChainTransform(bool bCopy)
{
    const CxCHAR* pszTag = bCopy ? L"chaincopy" : L"chainmove";
    CxTrace(L"cmd[%ls]: start", pszTag);

    ChainPick pick;
    CString   strErr;

    const int rc = PickChainInteractive(pick, strErr, pszTag);
    if (rc != 1)
    {
        if (!strErr.IsEmpty())
            crxutPrintf(_T("\n[CXCHAIN] %s"), (LPCTSTR)strErr);
        return;
    }

    // 开放链/自相交不再拦截提示（按要求关闭），直接进入后续流程
    if (!EnsureChainEditable(pick, strErr))
    {
        AfxMessageBox(strErr, MB_OK | MB_ICONSTOP);
        UnmarkChain(pick);
        CxTrace(L"cmd[%ls]: blocked by locked/frozen layer", pszTag);
        return;
    }

    //---------------------------------------------------------- 基点
    crx_point ptBase;
    ptBase[0] = ptBase[1] = ptBase[2] = 0.0;

    if (crxedGetPoint(NULL, _T("\n[CXCHAIN] 请指定基点 <ESC=取消>:"), ptBase) != RTNORM)
    {
        UnmarkChain(pick);
        crxutPrintf(_T("\n[CXCHAIN] 已取消，未做任何修改。"));
        CxTrace(L"cmd[%ls]: cancel at base point", pszTag);
        return;
    }

    CxTrace(L"cmd[%ls]: base=(%.3f,%.3f) chosen=%d preview=%d",
            pszTag, ptBase[0], ptBase[1], (int)pick.chosen.size(),
            g_bShowPreview ? 1 : 0);

    // 基点点完先还原临时高亮色：复制时 clone 会继承颜色，不先还原副本会一直是红的
    UnmarkChain(pick);

    CRxGePoint3d basePt(ptBase[0], ptBase[1], ptBase[2]);

    //---------------------------------------------------------- 移动
    if (!bCopy)
    {
        crx_point ptDst;
        ptDst[0] = ptDst[1] = ptDst[2] = 0.0;

        if (AcquirePoint(pick, basePt, ptDst,
                         _T("\n[CXCHAIN] 请指定目标点 <ESC=取消>:")) != RTNORM)
        {
            crxutPrintf(_T("\n[CXCHAIN] 已取消，未做任何修改。"));
            CxTrace(L"cmd[%ls]: cancel at destination", pszTag);
            return;
        }

        const double dx = ptDst[0] - ptBase[0];
        const double dy = ptDst[1] - ptBase[1];

        if (!MoveSnapshotIds(pick, CRxGeVector3d(dx, dy, 0.0)))
        {
            crxutPrintf(_T("\n[CXCHAIN] 部分图元移动失败。"));
            CxTrace(L"cmd[%ls]: move failed", pszTag);
            return;
        }

        crxutPrintf(_T("\n[CXCHAIN] 移动完成：%d 条图元，位移 (%.3f, %.3f)。"),
                    (int)pick.chosen.size(), dx, dy);
        CxTrace(L"cmd[%ls]: end moved=%d delta=(%.3f,%.3f)",
                pszTag, (int)pick.chosen.size(), dx, dy);
        return;
    }

    //---------------------------------------------------------- 复制（多套）
    int nRound = 0;
    int nTotal = 0;

    for (;;)
    {
        CString strPrompt;
        if (nRound == 0)
            strPrompt = _T("\n[CXCHAIN] 指定放置点 <可连续放置，右键/回车结束>:");
        else
            strPrompt.Format(_T("\n[CXCHAIN] 已放置 %d 套、%d 条，继续指定放置点 <右键结束>:"),
                             nRound, nTotal);

        crx_point ptDst;
        ptDst[0] = ptDst[1] = ptDst[2] = 0.0;

        if (AcquirePoint(pick, basePt, ptDst, (LPCTSTR)strPrompt) != RTNORM)
        {
            CxTrace(L"cmd[%ls]: end copy loop", pszTag);
            break;
        }

        const double dx = ptDst[0] - ptBase[0];
        const double dy = ptDst[1] - ptBase[1];

        size_t nPlaced = 0;

        std::vector<CRxDbObjectId> pending;
        if (!CloneSet(pick, pending))
        {
            crxutPrintf(_T("\n[CXCHAIN] 复制失败：无法生成副本。"));
            CxTrace(L"cmd[%ls]: clone failed", pszTag);
            break;
        }

        MoveIds(pending, CRxGeVector3d(dx, dy, 0.0));
        nPlaced = pending.size();

        ++nRound;
        nTotal += (int)nPlaced;

        crxutPrintf(_T("\n[CXCHAIN] 第 %d 套：复制 %d 条，位移 (%.3f, %.3f)。"),
                    nRound, (int)nPlaced, dx, dy);
    }

    if (nTotal == 0)
        crxutPrintf(_T("\n[CXCHAIN] 未放置任何副本。"));
    else
        crxutPrintf(_T("\n[CXCHAIN] 复制完成：%d 套，共 %d 条图元（原图保留）。"),
                    nRound, nTotal);

    CxTrace(L"cmd[%ls]: end rounds=%d total=%d", pszTag, nRound, nTotal);
}

} // namespace

//============================================================================
//  命令入口
//============================================================================
void CxCxChainMove()
{
    ChainTransform(false);
}

void CxCxChainCopy()
{
    ChainTransform(true);
}
