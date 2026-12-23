//----------------------------------------------------------------------------
//  ChainPick.h -- 三个命令共用的"拾取 + 串链 + 高亮"模块
//
//  链选改层 / 链选移动 / 链选复制 都走这一套：
//    采集模型空间曲线 -> 端点连通 -> 逐条临时染色 -> 右键确认
//----------------------------------------------------------------------------
#pragma once

#include <vector>
#include <set>
#include <map>

#include "ChainEngine.h"

// 临时高亮记录（原颜色，用于还原）
struct MarkedEntity
{
    CRxDbObjectId id;
    CAXA::UInt16  oldColor;   // 读回的 ACI（0/256 视为随层状态）
    bool          bByLayer;   // true=读回即随层状态，还原必须走颜色对象

    MarkedEntity() : oldColor(256), bByLayer(true) {}
};

struct ChainPick
{
    std::vector<CRxDbObjectId> ents;      // 快照图元（下标 == chain 内部 id）
    cxchain::ChainBuilder      chain;
    std::vector<MarkedEntity>  marked;    // 已染色的图元
    std::set<int>              chosen;    // 用户选中的链集合

    bool closed;      // 全部链是否闭合
    int  openEnds;    // 最大开放端数
    int  nCurves;     // 参与链选的曲线数
    int  nBlockRefs;  // 块参照数
    int  nSkipped;    // 其它图元数

    ChainPick()
        : closed(false), openEnds(0)
        , nCurves(0), nBlockRefs(0), nSkipped(0)
    {
    }
};

// 交互式选链。
// 返回： 1 已由右键/回车确认；0 用户取消（ESC/空选择）；-1 失败（error 有原因）
int PickChainInteractive(ChainPick& pick, CString& error, const CxCHAR* pszTag);

// 还原临时高亮颜色（任何退出路径都要调）
void UnmarkChain(ChainPick& pick);

// 锁定/冻结校验：链上只要有一条图元在锁定或冻结图层上就返回 false
bool EnsureChainEditable(const ChainPick& pick, CString& error);
// 按图层名检查是否锁定或冻结（按名 getAt，不迭代层表，2024 安全）
bool IsLayerLockedOrFrozen(const CxCHAR* pszLayer);

// 自相交检测：链内任意两段线严格交叉（端点相触不算）返回 true
bool ChainSelfIntersects(const ChainPick& pick);

// 颜色还原：bByLayer 时用 CRxCmColor 方式字节写随层；
// 显式色用 setColorIndex；nByLayerAci = 随层在 ACI 场的占位值（本 SDK 实测 0）
void CxRestoreEntityColor(CRxDbEntity* pEnt, const MarkedEntity& mk,
                          CAXA::UInt16 nByLayerAci);
