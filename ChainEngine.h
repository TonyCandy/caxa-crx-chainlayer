//----------------------------------------------------------------------------
//  ChainEngine.h -- 端点连通链搜索引擎（纯 C++，不依赖 CAXA CRX / MFC）
//
//  设计目的：
//    * 把"点一条边 -> 找到整条闭合环或相连线串"的算法与 CAD 接口解耦，
//      可以单独编译、单独回归测试（见 docs 中的测试说明）。
//    * CRX 只用它来把图元的端点喂进来，其余全部与平台无关。
//----------------------------------------------------------------------------
#pragma once

#include <vector>
#include <deque>
#include <unordered_map>

namespace cxchain
{

struct Pt
{
    double x;
    double y;

    Pt() : x(0.0), y(0.0) {}
    Pt(double ax, double ay) : x(ax), y(ay) {}
};

// 参与链搜索的一条曲线：直线 / 圆弧 / 圆 / 多段线（CRxDbCurve 派生）
struct Element
{
    int  id;      // 调用方索引（本插件中 = 快照里的图元下标）
    Pt   a;       // 起点
    Pt   b;       // 终点（闭合图元时等于 a）
    bool closed;  // 自身即闭合（圆、闭合多段线）

    Element() : id(-1), closed(false) {}
};

struct Chain
{
    std::vector<int> ids;     // 链上的图元索引
    bool             closed;  // 是否构成闭合环
    int              openEnds;// 开放端个数（0 表示闭合）

    Chain() : closed(false), openEnds(0) {}
};

class ChainBuilder
{
public:
    ChainBuilder();

    void   SetTolerance(double tol);          // 端点匹配容差（图形单位）
    double Tolerance() const { return m_tol; }

    void   Clear();
    bool   Add(const Element& e);             // 退化（零长）图元返回 false
    void   Build();                           // 建空间索引与邻接表
    bool   Built() const { return m_built; }
    int    Count() const { return (int)m_elems.size(); }

    // 从 seedId 出发，返回整条连通链（含 seedId 本身）
    Chain  Walk(int seedId) const;

    // 从 seedId 出发，按邻接关系给出"路径顺序"（用于把链拼成一条预览多段线）
    std::vector<int> PathOrder(int seedId) const;

private:
    void   IndexPoint(int elemIdx, int which);
    void   Link(int i, int j);

    double m_tol;
    bool   m_built;

    std::vector<Element>               m_elems;
    std::vector<std::vector<int> >     m_adj;
    // 网格 key -> 端点记录（记录 = 元素下标 * 2 + 端点序号）
    std::unordered_map<unsigned long long, std::vector<int> > m_grid;
};

} // namespace cxchain
