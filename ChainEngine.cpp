//----------------------------------------------------------------------------
//  ChainEngine.cpp -- 端点连通链搜索实现
//
//  算法：
//    1) 每条开放曲线登记两个端点，按 tol 大小的网格做空间哈希；
//    2) 任一端点在 3x3 邻域内找到距离 <= tol 的其它端点，即建立双向邻接；
//    3) 从种子图元做 BFS，得到整个连通分量；
//    4) 分量内所有节点度数均为 2（或种子本身是闭合图元）=> 判为闭合环。
//
//  复杂度：建索引 O(n)，BFS O(n + e)，与图纸规模线性相关。
//----------------------------------------------------------------------------
#include "ChainEngine.h"

#include <cmath>
#include <algorithm>

namespace cxchain
{

namespace
{

inline double Dist2(const Pt& p, const Pt& q)
{
    const double dx = p.x - q.x;
    const double dy = p.y - q.y;
    return dx * dx + dy * dy;
}

// 把二维格子坐标压成一个 64 位 key（无符号移位，负坐标也安全且不 UB）
inline unsigned long long CellKey(long long cx, long long cy)
{
    return ((unsigned long long)cx << 32) ^ ((unsigned long long)cy & 0xFFFFFFFFull);
}

} // namespace

ChainBuilder::ChainBuilder()
    : m_tol(0.01), m_built(false)
{
}

void ChainBuilder::SetTolerance(double tol)
{
    if (tol < 1e-6)
        tol = 1e-6;
    if (tol != m_tol)
    {
        m_tol   = tol;
        m_built = false;
    }
}

void ChainBuilder::Clear()
{
    m_elems.clear();
    m_adj.clear();
    m_grid.clear();
    m_built = false;
}

bool ChainBuilder::Add(const Element& e)
{
    if (!e.closed)
    {
        // 零长度（或几乎零长度）图元不参与链，避免把重合点全串在一起
        if (Dist2(e.a, e.b) <= 1e-18)
            return false;
    }
    m_elems.push_back(e);
    m_built = false;
    return true;
}

void ChainBuilder::IndexPoint(int elemIdx, int which)
{
    const Pt& p = (which == 0) ? m_elems[elemIdx].a : m_elems[elemIdx].b;
    const long long cx = (long long)std::floor(p.x / m_tol);
    const long long cy = (long long)std::floor(p.y / m_tol);
    m_grid[CellKey(cx, cy)].push_back(elemIdx * 2 + which);
}

void ChainBuilder::Build()
{
    m_adj.assign(m_elems.size(), std::vector<int>());
    m_grid.clear();

    if (m_tol <= 0.0)
        m_tol = 1e-6;

    for (size_t i = 0; i < m_elems.size(); ++i)
    {
        // 闭合图元不参与端点搭接：圆、闭合多段线本身就是一个环
        if (m_elems[i].closed)
            continue;
        IndexPoint((int)i, 0);
        IndexPoint((int)i, 1);
    }

    const double tol2 = m_tol * m_tol;

    for (size_t i = 0; i < m_elems.size(); ++i)
    {
        const Element& ei = m_elems[i];
        if (ei.closed)
            continue;

        for (int w = 0; w < 2; ++w)
        {
            const Pt& p = (w == 0) ? ei.a : ei.b;
            const long long cx = (long long)std::floor(p.x / m_tol);
            const long long cy = (long long)std::floor(p.y / m_tol);

            for (long long dx = -1; dx <= 1; ++dx)
            {
                for (long long dy = -1; dy <= 1; ++dy)
                {
                    std::unordered_map<unsigned long long, std::vector<int> >::const_iterator it =
                        m_grid.find(CellKey(cx + dx, cy + dy));
                    if (it == m_grid.end())
                        continue;

                    const std::vector<int>& bucket = it->second;
                    for (size_t k = 0; k < bucket.size(); ++k)
                    {
                        const int rec = bucket[k];
                        const int j   = rec / 2;
                        if (j == (int)i)
                            continue;

                        const Pt& q = ((rec % 2) == 0) ? m_elems[j].a : m_elems[j].b;
                        if (Dist2(p, q) <= tol2)
                            Link((int)i, j);
                    }
                }
            }
        }
    }

    m_built = true;
}

void ChainBuilder::Link(int i, int j)
{
    std::vector<int>& ai = m_adj[i];
    for (size_t k = 0; k < ai.size(); ++k)
    {
        if (ai[k] == j)
            return; // 已连
    }
    ai.push_back(j);

    std::vector<int>& aj = m_adj[j];
    for (size_t k = 0; k < aj.size(); ++k)
    {
        if (aj[k] == i)
            return;
    }
    aj.push_back(i);
}

Chain ChainBuilder::Walk(int seedId) const
{
    Chain c;

    if (seedId < 0 || seedId >= (int)m_elems.size())
        return c;

    if (!m_built)
        const_cast<ChainBuilder*>(this)->Build();

    // 圆 / 闭合多段线：自身即闭合链
    if (m_elems[seedId].closed)
    {
        c.ids.push_back(seedId);
        c.closed   = true;
        c.openEnds = 0;
        return c;
    }

    std::vector<char> vis(m_elems.size(), 0);
    std::deque<int>   q;
    q.push_back(seedId);
    vis[seedId] = 1;

    while (!q.empty())
    {
        const int i = q.front();
        q.pop_front();
        c.ids.push_back(i);

        const std::vector<int>& nb = m_adj[i];
        for (size_t k = 0; k < nb.size(); ++k)
        {
            const int j = nb[k];
            if (!vis[j])
            {
                vis[j] = 1;
                q.push_back(j);
            }
        }
    }

    bool ring = (c.ids.size() >= 2);
    c.openEnds = 0;

    for (size_t k = 0; k < c.ids.size(); ++k)
    {
        const int deg = (int)m_adj[c.ids[k]].size();
        if (deg < 2)
        {
            ++c.openEnds;
            ring = false;
        }
        else if (deg > 2)
        {
            // 分叉点（T 型、三星位）：不当作一条闭合环处理
            ring = false;
        }
    }

    c.closed = ring;
    return c;
}

std::vector<int> ChainBuilder::PathOrder(int seedId) const
{
    std::vector<int> order;

    if (seedId < 0 || seedId >= (int)m_elems.size())
        return order;

    if (!m_built)
        const_cast<ChainBuilder*>(this)->Build();

    std::vector<char> used(m_elems.size(), 0);

    // 先从 seed 往一头走（记入 back，之后反接在 order 头部）
    std::vector<int> back;
    int cur = seedId;
    used[cur] = 1;

    for (;;)
    {
        int next = -1;
        const std::vector<int>& nb = m_adj[cur];
        for (size_t k = 0; k < nb.size(); ++k)
        {
            if (!used[nb[k]])
            {
                next = nb[k];
                break;
            }
        }
        if (next < 0)
            break;
        used[next] = 1;
        back.push_back(next);
        cur = next;
    }

    // 再从 seed 往另一头走
    order.push_back(seedId);
    cur = seedId;
    for (;;)
    {
        int next = -1;
        const std::vector<int>& nb = m_adj[cur];
        for (size_t k = 0; k < nb.size(); ++k)
        {
            if (!used[nb[k]])
            {
                next = nb[k];
                break;
            }
        }
        if (next < 0)
            break;
        used[next] = 1;
        order.push_back(next);
        cur = next;
    }

    // 反接 back：back[0] 紧邻 seed，反排后末项紧邻 seed
    for (int i = (int)back.size() - 1; i >= 0; --i)
        order.insert(order.begin(), back[i]);

    return order;
}

} // namespace cxchain
