//----------------------------------------------------------------------------
//  ChainJig.cpp -- v6 方案：单连通临时多段线预览
//----------------------------------------------------------------------------
#include "StdAfx.h"

#include "ChainJig.h"
#include "CxTrace.h"

#include "dbcurve.h"
#include "dbents.h"
#include "dbpl.h"

#include <vector>

extern double g_CxCxTol;

namespace
{

// 单条曲线采样成折线点（弧 24 段，直线 1 段）
bool SampleCurve(const CRxDbObjectId& id, std::vector<CRxGePoint3d>& pts)
{
    CRxDbEntity* pEnt = NULL;
    if (crxdbOpenObject(pEnt, id, CRxDb::kForRead, false) != CDraft::eOk
        || pEnt == NULL)
        return false;

    bool bOk = false;

    CRxDbCurve* pCurve = CRxDbCurve::cast(pEnt);
    if (pCurve == NULL)
    {
        CxTrace(L"sample: not a curve -> skip");
        pEnt->close();
        return false;
    }

    {
        double dStart = 0.0;
        double dEnd   = 0.0;

        if (pCurve->getStartParam(dStart) == CDraft::eOk
            && pCurve->getEndParam(dEnd) == CDraft::eOk)
        {
            int nSeg = 24;
            if (CRxDbLine::cast(pEnt) != NULL)
                nSeg = 1;

            for (int i = 0; i <= nSeg; ++i)
            {
                const double t = dStart + (dEnd - dStart) * ((double)i / (double)nSeg);

                CRxGePoint3d pt;
                if (pCurve->getPointAtParam(t, pt) == CDraft::eOk)
                    pts.push_back(pt);
            }

            bOk = (pts.size() >= 2);
        }
        else
        {
            CxTrace(L"sample: param fail -> skip");
        }
    }

    pEnt->close();
    return bOk;
}

double Dist2(const CRxGePoint3d& a, const CRxGePoint3d& b)
{
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return dx * dx + dy * dy;
}

//--------------------------------------------------------------- 预览 jig
class CChainPreviewJig : public CRxEdJig
{
public:
    CChainPreviewJig(CRxDbPolyline*      pPoly,
                     const CRxGePoint3d& ptBase,
                     const CxCHAR*       pszPrompt)
        : m_pPoly(pPoly)
        , m_ptBase(ptBase)
        , m_ptCur(ptBase)
        , m_ptLast(ptBase)
    {
        if (pszPrompt != NULL && pszPrompt[0] != 0)
            setDispPrompt(pszPrompt);
    }

    virtual DragStatus sampler()
    {
        setUserInputControls((UserInputControls)
            (kGovernedByOrthoMode | kAccept3dCoordinates | kNoZeroResponseAccepted));

        return acquirePoint(m_ptCur, m_ptBase);
    }

    virtual CAXA::Boolean update()
    {
        const double dx = m_ptCur.x - m_ptLast.x;
        const double dy = m_ptCur.y - m_ptLast.y;
        const double dz = m_ptCur.z - m_ptLast.z;

        if (m_pPoly != NULL && (dx != 0.0 || dy != 0.0 || dz != 0.0))
        {
            CRxGeMatrix3d xform;
            xform.setToTranslation(CRxGeVector3d(dx, dy, dz));
            m_pPoly->transformBy(xform);
            m_ptLast = m_ptCur;
        }

        return CAXA::kTrue;
    }

    virtual CRxDbEntity* entity() const
    {
        // 必须非 NULL：返回 NULL 会让 drag() 采样循环退不出来（v7 卡死）
        return m_pPoly;
    }

    const CRxGePoint3d& Current() const { return m_ptCur; }

private:
    CRxDbPolyline* m_pPoly;
    CRxGePoint3d   m_ptBase;
    CRxGePoint3d   m_ptCur;
    CRxGePoint3d   m_ptLast;
};

} // namespace

//============================================================================
//  建预览：只有"一条折线能表示整条链"时才建
//============================================================================
bool BuildChainPreview(const ChainPick& pick, ChainPreview& preview)
{
    preview = ChainPreview();

    if (pick.chosen.empty())
        return false;

    //-------------------------------------------- 单连通判定
    const int seed = *pick.chosen.begin();
    const std::vector<int> order = pick.chain.PathOrder(seed);

    if ((int)order.size() != (int)pick.chosen.size())
    {
        // 链有分叉或多条独立链：一条折线画不全，跳线预览是假象 -> 回退
        CxTrace(L"preview: branched/multi (%d of %d) -> GetPoint",
                (int)order.size(), (int)pick.chosen.size());
        return false;
    }

    //-------------------------------------------- 采样并拼点
    std::vector<CRxGePoint3d> all;
    const double dLink2 = g_CxCxTol * g_CxCxTol * 2.25;   // 接缝允许 1.5*tol
    const double dEps2  = 1.0e-12;
    int nSampled = 0;

    for (size_t k = 0; k < order.size(); ++k)
    {
        std::vector<CRxGePoint3d> pts;
        if (!SampleCurve(pick.ents[order[k]], pts))
        {
            // 个别图元采样失败（样条等）：跳过；若在链中间，接缝校验会兜底
            CxTrace(L"preview: elem %d sample failed, skipped", (int)k);
            continue;
        }

        if (!all.empty())
        {
            const double dHead = Dist2(all.back(), pts.front());
            const double dTail = Dist2(all.back(), pts.back());

            // 方向对齐：哪一头接得上尾部就翻哪头（只做相对比较）
            if (dTail < dHead)
                std::reverse(pts.begin(), pts.end());

            // 接缝校验：必须真正接上尾部；接不上=分叉/断开，宁可不预览
            if (Dist2(all.back(), pts.front()) > dLink2)
            {
                CxTrace(L"preview: jump at elem %d -> GetPoint", (int)k);
                return false;
            }
        }

        for (size_t i = 0; i < pts.size(); ++i)
        {
            if (all.empty() || Dist2(all.back(), pts[i]) > dEps2)
                all.push_back(pts[i]);
        }

        ++nSampled;
    }

    if (nSampled == 0 || all.size() < 2)
        return false;

    //-------------------------------------------- 生成临时多段线
    CRxDbPolyline* pPoly = new CRxDbPolyline();

    for (size_t i = 0; i < all.size(); ++i)
    {
        pPoly->addVertexAt((unsigned int)i,
                           CRxGePoint2d(all[i].x, all[i].y),
                           0.0, 0.0, 0.0);
    }

    // 闭合：只有首尾真正接上才闭合，避免闭合段横穿图形
    if (pick.closed && Dist2(all.front(), all.back()) <= dLink2)
        pPoly->setClosed(CAXA::kTrue);

    preview.pPoly  = pPoly;
    preview.bReady = true;

    CxTrace(L"preview: polyline verts=%d closed=%d",
            (int)all.size(), pick.closed ? 1 : 0);
    return true;
}

//============================================================================
//  释放
//============================================================================
void DestroyChainPreview(ChainPreview& preview)
{
    if (preview.pPoly != NULL)
    {
        delete preview.pPoly;
        preview.pPoly = NULL;
    }

    preview.bReady = false;
}

//============================================================================
//  jig 取点
//============================================================================
int AcquirePreviewPoint(ChainPreview&       preview,
                        const CRxGePoint3d& ptBase,
                        crx_point           ptOut,
                        const CxCHAR*       pszPrompt)
{
    if (!preview.bReady || preview.pPoly == NULL)
        return RTNONE;

    CChainPreviewJig jig(preview.pPoly, ptBase, pszPrompt);
    const CRxEdJig::DragStatus st = jig.drag();

    const CRxGePoint3d& pt = jig.Current();

    CxTrace(L"preview: drag status=%d at (%.3f,%.3f)", (int)st, pt.x, pt.y);

    if (st != CRxEdJig::kNormal)
        return RTNONE;

    ptOut[0] = pt.x;
    ptOut[1] = pt.y;
    ptOut[2] = pt.z;
    return RTNORM;
}
