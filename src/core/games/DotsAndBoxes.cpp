#include "DotsAndBoxes.h"

#include "Search.h"

#include <random>
#include <vector>

namespace plota {

namespace {

using D = DotsAndBoxes;

struct Tables {
    std::array<std::array<int, 4>, D::kBoxes> boxEdges {};
    std::array<std::array<int, 2>, D::kEdges> edgeBoxes {};
    std::array<uint64_t, D::kBoxes> boxMask {};

    Tables()
    {
        for (auto& eb : edgeBoxes)
            eb = { -1, -1 };
        for (int r = 0; r < D::kRows; ++r) {
            for (int c = 0; c < D::kCols; ++c) {
                const int b = r * D::kCols + c;
                boxEdges[b] = { D::hEdge(r, c), D::hEdge(r + 1, c), D::vEdge(r, c), D::vEdge(r, c + 1) };
                for (int e : boxEdges[b]) {
                    boxMask[b] |= uint64_t(1) << e;
                    auto& owners = edgeBoxes[e];
                    if (owners[0] < 0)
                        owners[0] = b;
                    else
                        owners[1] = b;
                }
            }
        }
    }
};

const Tables& tables()
{
    static const Tables t;
    return t;
}

} // namespace

const std::array<int, 4>& DotsAndBoxes::boxEdges(int box)
{
    return tables().boxEdges[box];
}

const std::array<int, 2>& DotsAndBoxes::edgeBoxes(int edge)
{
    return tables().edgeBoxes[edge];
}

int DotsAndBoxes::sides(int box) const
{
    return popcount64(m_edges & tables().boxMask[box]);
}

int DotsAndBoxes::boxesCompletedBy(int edge) const
{
    if (hasEdge(edge))
        return 0;
    int n = 0;
    for (int b : tables().edgeBoxes[edge])
        if (b >= 0 && sides(b) == 3)
            ++n;
    return n;
}

bool DotsAndBoxes::isSafe(int edge) const
{
    if (hasEdge(edge))
        return false;
    for (int b : tables().edgeBoxes[edge])
        if (b >= 0 && sides(b) >= 2)
            return false;
    return true;
}

int DotsAndBoxes::sacrificeCost(int edge) const
{
    DotsAndBoxes s = *this;
    const int me = s.m_toMove;
    s.play(Move(-1, edge));
    if (s.m_toMove == me)
        return 0; // it completed a box, not a sacrifice
    const int taker = s.m_toMove;
    const int before = s.m_score[taker];
    while (s.m_status == Status::Ongoing) {
        int capture = -1;
        for (int e = 0; e < kEdges; ++e) {
            if (s.boxesCompletedBy(e) > 0) {
                capture = e;
                break;
            }
        }
        if (capture < 0)
            break;
        s.play(Move(-1, capture));
    }
    return s.m_score[taker] - before;
}

void DotsAndBoxes::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    for (int e = 0; e < kEdges; ++e)
        if (!hasEdge(e))
            out.push(Move(-1, e));
}

void DotsAndBoxes::generateSearch(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    const Tables& t = tables();

    // 1) Boxes can be taken: take one, or decline the last two of a chain (double-dealing).
    int firstCapture = -1;
    for (int e = 0; e < kEdges; ++e) {
        if (boxesCompletedBy(e) > 0) {
            firstCapture = e;
            break;
        }
    }
    if (firstCapture >= 0) {
        out.push(Move(-1, firstCapture));
        for (int e = 0; e < kEdges; ++e) {
            if (boxesCompletedBy(e) != 1)
                continue;
            for (int b : t.edgeBoxes[e]) {
                if (b < 0 || m_owner[b] >= 0 || sides(b) != 2)
                    continue;
                for (int e2 : t.boxEdges[b]) {
                    if (e2 == e || hasEdge(e2) || boxesCompletedBy(e2) != 0)
                        continue;
                    bool createsThreat = false;
                    for (int c : t.edgeBoxes[e2])
                        if (c >= 0 && c != b && sides(c) >= 2)
                            createsThreat = true;
                    const Move dd(-1, e2);
                    if (!createsThreat && !out.contains(dd))
                        out.push(dd);
                }
            }
        }
        return;
    }

    // 2) Safe moves remain: all of them.
    for (int e = 0; e < kEdges; ++e)
        if (isSafe(e))
            out.push(Move(-1, e));
    if (!out.empty())
        return;

    // 3) Every move gives something away: one representative edge of each kind per region.
    std::array<int, kBoxes> parent {};
    for (int i = 0; i < kBoxes; ++i)
        parent[i] = i;
    auto find = [&](int x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    };
    for (int e = 0; e < kEdges; ++e) {
        if (hasEdge(e))
            continue;
        const auto& eb = t.edgeBoxes[e];
        if (eb[0] >= 0 && eb[1] >= 0)
            parent[find(eb[0])] = find(eb[1]);
    }
    // kind: 0 = border edge, 1 = interior between two 2-sided boxes, 2 = touches a junction box
    std::array<std::array<int, 3>, kBoxes> rep {};
    for (auto& r : rep)
        r = { -1, -1, -1 };
    for (int e = 0; e < kEdges; ++e) {
        if (hasEdge(e))
            continue;
        const auto& eb = t.edgeBoxes[e];
        const int any = eb[0] >= 0 ? eb[0] : eb[1];
        const int comp = find(any);
        int kind;
        if (eb[0] < 0 || eb[1] < 0)
            kind = 0;
        else if (sides(eb[0]) == 2 && sides(eb[1]) == 2)
            kind = 1;
        else
            kind = 2;
        if (rep[comp][kind] < 0)
            rep[comp][kind] = e;
    }
    for (const auto& r : rep)
        for (int e : r)
            if (e >= 0)
                out.push(Move(-1, e));
}

void DotsAndBoxes::play(const Move& m)
{
    const Tables& t = tables();
    const int e = m.to;
    m_edges |= uint64_t(1) << e;
    bool completed = false;
    for (int b : t.edgeBoxes[e]) {
        if (b >= 0 && m_owner[b] < 0 && sides(b) == 4) {
            m_owner[b] = m_toMove;
            ++m_score[m_toMove];
            completed = true;
        }
    }
    if (!completed)
        m_toMove ^= 1;
    if (popcount64(m_edges) == kEdges) {
        if (m_score[0] == m_score[1]) {
            m_status = Status::Draw;
        } else {
            m_status = Status::Win;
            m_winner = m_score[0] > m_score[1] ? 0 : 1;
        }
    }
}

QString DotsAndBoxes::endReason() const
{
    if (m_status == Status::Win)
        return QStringLiteral("most_boxes");
    if (m_status == Status::Draw)
        return QStringLiteral("equal_boxes");
    return {};
}

QString DotsAndBoxes::notation(const Move& m) const
{
    auto dot = [](int row, int col) { return QStringLiteral("%1%2").arg(QChar(u'A' + col)).arg(row + 1); };
    const int e = m.to;
    if (isHorizontal(e)) {
        const int r = e / kCols;
        const int c = e % kCols;
        return dot(r, c) + QLatin1Char('-') + dot(r, c + 1);
    }
    const int v = e - kHEdges;
    const int r = v / (kCols + 1);
    const int c = v % (kCols + 1);
    return dot(r, c) + QLatin1Char('-') + dot(r + 1, c);
}

int DotsAndBoxes::evaluate(int player) const
{
    return (m_score[player] - m_score[player ^ 1]) * 100;
}

int DotsAndBoxes::orderScore(const Move& m) const
{
    return boxesCompletedBy(m.to) * 10;
}

uint64_t DotsAndBoxes::hash() const
{
    return mix64(m_edges | (uint64_t(m_toMove) << 62)) ^ mix64(uint64_t(m_score[0]) * 64 + uint64_t(m_score[1]) + 0x5bd1e995ULL);
}

Move DotsAndBoxes::think(const DotsAndBoxes& s, const AiParams& params, const std::atomic<bool>* stop)
{
    std::mt19937 rng(params.seed ? params.seed : 1u);
    const int level = clampLevel(params.level);
    MoveList all;
    s.generate(all);
    if (all.empty())
        return Move();

    std::vector<int> captures, safe, unsafe;
    for (const Move& m : all) {
        if (s.boxesCompletedBy(m.to) > 0)
            captures.push_back(m.to);
        else if (s.isSafe(m.to))
            safe.push_back(m.to);
        else
            unsafe.push_back(m.to);
    }
    auto pick = [&](const std::vector<int>& v) { return Move(-1, v[rng() % v.size()]); };
    auto cheapest = [&]() {
        int bestCost = 1 << 20;
        std::vector<int> best;
        for (int e : unsafe) {
            const int cost = s.sacrificeCost(e);
            if (cost < bestCost) {
                bestCost = cost;
                best.clear();
            }
            if (cost == bestCost)
                best.push_back(e);
        }
        return best.empty() ? Move(-1, all[0].to) : pick(best);
    };

    if (level == 0) {
        if (!captures.empty() && rng() % 100 < 75)
            return pick(captures);
        if (!safe.empty() && rng() % 100 < 70)
            return pick(safe);
        return Move(-1, all[int(rng() % unsigned(all.size()))].to);
    }
    if (!captures.empty() && !safe.empty())
        return pick(captures);
    if (!safe.empty())
        return pick(safe);
    if (level == 1)
        return captures.empty() ? cheapest() : pick(captures);

    // Hard / Expert: search the endgame (chains, loops, double-dealing).
    SearchParams base { 64, level == 2 ? 1200 : 2600, 0, 0, 1, 18 };
    Searcher<DotsAndBoxes> searcher(makeParams(base, params), stop);
    const Move m = searcher.run(s);
    if (m.isValid())
        return m;
    return captures.empty() ? cheapest() : pick(captures);
}

} // namespace plota
