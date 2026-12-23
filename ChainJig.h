//----------------------------------------------------------------------------
//  ChainJig.h -- 整链预览（v6 方案：单连通临时多段线）
//
//  规则：
//    * 整条链能用一条折线表示（单连通分量）-> 临时 CRxDbPolyline 做 jig 预览；
//    * 多条互不相连的分量 -> BuildChainPreview 返回 false，调用方回退
//      crxedGetPoint（无预览，但命令一定能走完，不会卡死）；
//    * entity() 必须返回非 NULL 的可绘制实体（返回 NULL 会让 drag() 卡死）。
//----------------------------------------------------------------------------
#pragma once

#include "ChainPick.h"

struct ChainPreview
{
    CRxDbPolyline* pPoly;    // 未入库的临时折线
    bool           bReady;

    ChainPreview() : pPoly(NULL), bReady(false) {}
};

// 建预览（单连通才能建）
bool BuildChainPreview(const ChainPick& pick, ChainPreview& preview);

// 释放临时折线
void DestroyChainPreview(ChainPreview& preview);

// jig 拖动取点；RTNORM 成功
int  AcquirePreviewPoint(ChainPreview&       preview,
                         const CRxGePoint3d& ptBase,
                         crx_point           ptOut,
                         const CxCHAR*       pszPrompt);
