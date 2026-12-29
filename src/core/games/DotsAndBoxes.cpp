#include "DotsAndBoxes.h"

#include "IGame.h"
#include "Search.h"

#include <chrono>
#include <cmath>
#include <memory>
#include <random>
#include <thread>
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

    // 2) Safe moves remain: all of them, and once few are left also the cheapest sacrifices
    //    (giving away one or two boxes can decide who has to open the long chains).
    for (int e = 0; e < kEdges; ++e)
        if (isSafe(e))
            out.push(Move(-1, e));
    if (!out.empty()) {
        if (out.size() <= 7) {
            int added = 0;
            for (int e = 0; e < kEdges && added < 3; ++e) {
                if (hasEdge(e) || isSafe(e))
                    continue;
                if (sacrificeCost(e) <= 2) {
                    out.push(Move(-1, e));
                    ++added;
                }
            }
        }
        return;
    }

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

// ------------------------------------------------------------------ endgame theory

bool DotsAndBoxes::regions(Regions& out) const
{
    out = Regions();
    const Tables& t = tables();
    uint32_t seen = 0;
    for (int start = 0; start < kBoxes; ++start) {
        if ((seen >> start) & 1u || m_owner[size_t(start)] >= 0)
            continue;
        int stack[kBoxes];
        int top = 0;
        stack[top++] = start;
        seen |= 1u << start;
        int boxes = 0;
        uint64_t open = 0;
        bool joint = false;
        while (top > 0) {
            const int b = stack[--top];
            ++boxes;
            const uint64_t missing = t.boxMask[size_t(b)] & ~m_edges;
            open |= missing;
            joint |= popcount64(missing) != 2;
            for (uint64_t m = missing; m; m &= m - 1) {
                const auto& eb = t.edgeBoxes[size_t(lowestBit(m))];
                for (int c : eb) {
                    if (c >= 0 && !((seen >> c) & 1u)) {
                        seen |= 1u << c;
                        stack[top++] = c;
                    }
                }
            }
        }
        if (out.count < kMaxRegions) {
            out.size[size_t(out.count)] = int8_t(boxes);
            out.loop[size_t(out.count)] = !joint && popcount64(open) == boxes;
            ++out.count;
        }
        out.simple &= !joint;
    }
    out.simple &= out.count < kMaxRegions;
    return out.simple;
}

namespace {

// Net boxes for the player in control when the other one has to open this region and `rest`
// is what control of everything else is worth. The controller either takes the whole region
// (and must open the next one) or keeps control by leaving the last two boxes of a chain, or
// four of a loop. A chain of one or two cannot be declined.
int openedRegion(int size, bool loop, int rest)
{
    if (loop)
        return size - 4 + std::abs(rest - 4);
    if (size <= 2)
        return size - rest;
    return size - 2 + std::abs(rest - 2);
}

// Exact value for the controller when only separate chains and loops are left: the opener picks
// the order that gives away the least.
int controlValue(const DotsAndBoxes::Regions& r)
{
    const int n = r.count;
    if (n == 0)
        return 0;
    if (n <= 9) {
        int best[1 << 9];
        best[0] = 0;
        for (int mask = 1; mask < (1 << n); ++mask) {
            int value = 1000;
            for (int i = 0; i < n; ++i)
                if (mask & (1 << i))
                    value = std::min(value, openedRegion(r.size[size_t(i)], r.loop[size_t(i)], best[mask ^ (1 << i)]));
            best[mask] = value;
        }
        return best[(1 << n) - 1];
    }
    // Many tiny regions: open the cheapest first.
    std::array<int, DotsAndBoxes::kMaxRegions> order {};
    for (int i = 0; i < n; ++i)
        order[size_t(i)] = i;
    auto cost = [&](int i) { return r.loop[size_t(i)] ? r.size[size_t(i)] - 8 : (r.size[size_t(i)] <= 2 ? -20 + r.size[size_t(i)] : r.size[size_t(i)] - 4); };
    std::sort(order.begin(), order.begin() + n, [&](int a, int b) { return cost(a) < cost(b); });
    int value = 0;
    for (int k = n - 1; k >= 0; --k)
        value = openedRegion(r.size[size_t(order[size_t(k)])], r.loop[size_t(order[size_t(k)])], value);
    return value;
}

} // namespace

bool DotsAndBoxes::knownMargin(int& margin) const
{
    if (m_status != Status::Ongoing)
        return false;
    for (int b = 0; b < kBoxes; ++b)
        if (m_owner[size_t(b)] < 0 && sides(b) == 3)
            return false; // something to take first
    for (uint64_t open = ~m_edges & ((uint64_t(1) << kEdges) - 1); open; open &= open - 1)
        if (isSafe(lowestBit(open)))
            return false;
    Regions r;
    if (!regions(r))
        return false;
    margin = m_score[size_t(m_toMove)] - m_score[size_t(m_toMove ^ 1)] - controlValue(r);
    return true;
}

int DotsAndBoxes::safeCount() const
{
    int n = 0;
    for (uint64_t open = ~m_edges & ((uint64_t(1) << kEdges) - 1); open; open &= open - 1)
        n += isSafe(lowestBit(open)) ? 1 : 0;
    return n;
}

namespace {

// Monte Carlo tree search for the opening, where counting chains is still out of reach: random
// safe lines are played out and the resulting chains are valued with the theory above.
class BoxesTree {
public:
    BoxesTree(const DotsAndBoxes& root, uint32_t seed)
        : m_root(root)
        , m_rng(seed)
    {
        m_nodes.push_back({});
        expand(0, root);
    }

    void run(int timeMs, int maxPlayouts, const std::atomic<bool>* stop)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeMs);
        for (int i = 0; i < maxPlayouts; ++i) {
            if ((i & 63) == 0 && ((stop && stop->load(std::memory_order_relaxed)) || std::chrono::steady_clock::now() >= end))
                break;
            playout();
        }
    }

    // Visits and mean result per root move.
    void collect(std::vector<Move>& moves, std::vector<double>& visits, std::vector<double>& wins) const
    {
        const Node& root = m_nodes[0];
        if (moves.empty()) {
            for (int c = 0; c < root.children; ++c) {
                moves.push_back(Move(-1, m_nodes[size_t(root.first + c)].edge));
                visits.push_back(0);
                wins.push_back(0);
            }
        }
        for (int c = 0; c < root.children; ++c) {
            const Node& n = m_nodes[size_t(root.first + c)];
            for (size_t i = 0; i < moves.size(); ++i) {
                if (moves[i].to == n.edge) {
                    visits[i] += n.visits;
                    wins[i] += n.wins;
                }
            }
        }
    }

private:
    struct Node {
        int first = 0;
        int16_t children = -1; // -1 = not expanded
        int16_t edge = -1;
        int8_t mover = 0;
        int visits = 0;
        double wins = 0; // for the player who moved here
    };

    void expand(int index, const DotsAndBoxes& state)
    {
        MoveList moves;
        state.generateSearch(moves);
        const int first = int(m_nodes.size());
        for (const Move& m : moves) {
            Node n;
            n.edge = m.to;
            n.mover = int8_t(state.toMove());
            m_nodes.push_back(n);
        }
        m_nodes[size_t(index)].first = first;
        m_nodes[size_t(index)].children = int16_t(moves.size());
    }

    double resultFor0(DotsAndBoxes s)
    {
        for (;;) {
            if (s.status() != Status::Ongoing) {
                const int d = s.score(0) - s.score(1);
                return value(d);
            }
            int captures[8];
            int nc = 0;
            int safe[DotsAndBoxes::kEdges];
            int ns = 0;
            for (int e = 0; e < DotsAndBoxes::kEdges; ++e) {
                if (s.hasEdge(e))
                    continue;
                if (nc < 8 && s.boxesCompletedBy(e) > 0)
                    captures[nc++] = e;
                else if (s.isSafe(e))
                    safe[ns++] = e;
            }
            if (nc > 0) {
                s.play(Move(-1, captures[0]));
                continue;
            }
            if (ns > 0) {
                s.play(Move(-1, safe[m_rng() % unsigned(ns)]));
                continue;
            }
            DotsAndBoxes::Regions r;
            s.regions(r);
            const int me = s.toMove();
            const int margin = s.score(me) - s.score(me ^ 1) - controlValue(r);
            return value(me == 0 ? margin : -margin);
        }
    }

    static double value(int margin)
    {
        if (margin == 0)
            return 0.5;
        const double bonus = 0.004 * std::min(std::abs(margin), 20);
        return margin > 0 ? 0.92 + bonus : 0.08 - bonus;
    }

    void playout()
    {
        DotsAndBoxes state = m_root;
        int path[80];
        int length = 0;
        int index = 0;
        path[length++] = 0;
        while (m_nodes[size_t(index)].children > 0 && length < 79) {
            const Node& parent = m_nodes[size_t(index)];
            const double log = std::log(double(std::max(1, parent.visits)));
            int best = parent.first;
            double bestScore = -1.0;
            for (int c = 0; c < parent.children; ++c) {
                const Node& n = m_nodes[size_t(parent.first + c)];
                const double score = n.visits == 0 ? 10.0 + double(m_rng() & 1023) / 1024.0
                                                   : n.wins / n.visits + 0.9 * std::sqrt(log / n.visits);
                if (score > bestScore) {
                    bestScore = score;
                    best = parent.first + c;
                }
            }
            index = best;
            state.play(Move(-1, m_nodes[size_t(index)].edge));
            path[length++] = index;
        }
        if (state.status() == Status::Ongoing && m_nodes[size_t(index)].children < 0 && m_nodes[size_t(index)].visits >= 8 &&
            m_nodes.size() < 1500000)
            expand(index, state);
        const double r = resultFor0(state);
        for (int i = 0; i < length; ++i) {
            Node& n = m_nodes[size_t(path[i])];
            ++n.visits;
            n.wins += n.mover == 0 ? r : 1.0 - r;
        }
    }

    DotsAndBoxes m_root;
    std::mt19937 m_rng;
    std::vector<Node> m_nodes;
};

} // namespace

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
        if (!captures.empty() && rng() % 100 < 85)
            return pick(captures);
        if (!safe.empty() && rng() % 100 < 75)
            return pick(safe);
        return Move(-1, all[int(rng() % unsigned(all.size()))].to);
    }
    if (level == 1) {
        // Knows how to count the chains and give two boxes back, but does not always think of it.
        if (safe.empty() && rng() % 100 < 60) {
            Searcher<DotsAndBoxes> searcher(makeParams({ 80, 300, 0, 0, 1, 16, 1 }, params), stop);
            const Move m = searcher.run(s);
            if (m.isValid())
                return m;
        }
        if (!captures.empty())
            return pick(captures);
        return safe.empty() ? cheapest() : pick(safe);
    }

    static constexpr int kTime[kAiLevelCount] = { 0, 0, 1000, 2400, 4200 };
    static constexpr int kExactFrom[kAiLevelCount] = { 0, 0, 9, 18, 26 };
    static constexpr int kPlayouts[kAiLevelCount] = { 0, 0, 6000, 400000, 4000000 };
    int budget = params.maxTimeMs > 0 ? std::min(params.maxTimeMs, kTime[level]) : kTime[level];
    if (int(safe.size()) <= kExactFrom[level]) {
        // Few enough lines left: count the chains exactly, double-dealing included.
        SearchParams search { 80, std::max(60, budget * 6 / 10), 0, 0, 1, level >= 3 ? 21 : 18, level == 4 ? 8 : 1 };
        search = makeParams(search, params);
        search.timeMs = std::max(60, std::min(search.timeMs, budget * 6 / 10));
        Searcher<DotsAndBoxes> searcher(search, stop);
        const Move m = searcher.run(s);
        const int value = searcher.stats().score;
        const bool proven = std::abs(value) >= kMateThreshold || searcher.stats().depth + s.edgesDrawn() >= kEdges;
        // A lost position is played for swindles: the sampling below looks for the line in which
        // an imperfect opponent goes wrong most often.
        const bool lost = value <= -kMateThreshold;
        if (m.isValid() && (safe.empty() || (proven && !lost)))
            return m;
        budget = lost ? std::min(budget / 4, 300) : std::max(60, budget * 4 / 10);
    }
    const int threads = level == 4 ? searchThreads(8) : 1;
    std::vector<std::unique_ptr<BoxesTree>> trees;
    for (int i = 0; i < threads; ++i)
        trees.push_back(std::make_unique<BoxesTree>(s, params.seed * 31u + unsigned(i) * 7919u + 1u));
    std::vector<std::thread> pool;
    for (int i = 1; i < threads; ++i)
        pool.emplace_back([&, i] { trees[size_t(i)]->run(budget, kPlayouts[level], stop); });
    trees[0]->run(budget, kPlayouts[level], stop);
    for (std::thread& t : pool)
        t.join();
    std::vector<Move> moves;
    std::vector<double> visits, wins;
    for (const auto& tree : trees)
        tree->collect(moves, visits, wins);
    size_t best = 0;
    for (size_t i = 1; i < moves.size(); ++i)
        if (visits[i] > visits[best])
            best = i;
    if (!moves.empty() && visits[best] > 0)
        return moves[best];
    return captures.empty() ? (safe.empty() ? cheapest() : pick(safe)) : pick(captures);
}

namespace {

struct BoxesValue {
    int score = 0;       // for the player who asked
    bool proven = false; // the result of the game is certain
    Move best;
};

// The value of an endgame position for `player`. Forced replies are played out first: a search has
// nothing to choose there.
BoxesValue solveBoxes(DotsAndBoxes s, int player, int timeMs, int tableBits, const std::atomic<bool>* stop)
{
    BoxesValue v;
    while (s.status() == Status::Ongoing) {
        MoveList replies;
        s.generateSearch(replies);
        if (replies.size() != 1)
            break;
        if (!v.best.isValid())
            v.best = replies[0];
        s.play(replies[0]);
    }
    int margin = 0;
    if (s.status() != Status::Ongoing) {
        margin = s.score(player) - s.score(player ^ 1);
        v.proven = true;
    } else if (s.knownMargin(margin)) {
        if (s.toMove() != player)
            margin = -margin;
        v.proven = true;
    }
    if (v.proven) {
        v.score = margin > 0 ? kWinScore - 3000 + margin : (margin < 0 ? -kWinScore + 3000 + margin : 0);
        return v;
    }
    SearchParams p { 80, std::max(12, timeMs), 0, 0, 1, tableBits, 1 };
    Searcher<DotsAndBoxes> searcher(p, stop);
    const Move m = searcher.run(s);
    if (!v.best.isValid())
        v.best = m;
    v.score = s.toMove() == player ? searcher.stats().score : -searcher.stats().score;
    v.proven = std::abs(v.score) >= kMateThreshold;
    return v;
}

} // namespace

Analysis DotsAndBoxes::analyze(const DotsAndBoxes& s, int timeMs, const std::atomic<bool>* stop)
{
    Analysis a;
    MoveList all;
    s.generate(all);
    if (all.empty())
        return a;
    const auto chanceToScore = [](double p) { return int(std::lround(kEvalScale * std::log(p / (1.0 - p)))); };
    constexpr double kDoubt = 0.04; // moves that cannot be told apart for certain are not blamed for more
    if (s.safeCount() <= 10) {
        const int me = s.toMove();
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeMs);
        const BoxesValue root = solveBoxes(s, me, timeMs / 2, 18, stop);
        const double best = std::clamp(scoreToChance(root.score, kEvalScale), 0.05, 0.95);
        const bool lost = root.proven && root.score < 0;
        for (const Move& m : all) {
            int score = root.score;
            if (!lost && m != root.best) { // when everything loses, no move is to blame
                DotsAndBoxes next = s;
                next.play(m);
                const int left = int(std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count());
                const BoxesValue v = solveBoxes(next, me, std::max(12, left / 4), 16, stop);
                if (root.proven && v.proven)
                    score = std::min(root.score, v.score);
                else
                    score = std::min(root.score, chanceToScore(best - kDoubt));
            }
            a.moves.push_back({ m, score });
        }
        a.depth = 60;
    } else {
        BoxesTree tree(s, 12345u);
        tree.run(timeMs, 200000, stop);
        std::vector<Move> moves;
        std::vector<double> visits, wins;
        tree.collect(moves, visits, wins);
        size_t top = 0;
        for (size_t i = 1; i < moves.size(); ++i)
            if (visits[i] > visits[top])
                top = i;
        // Measured over self-play: so early a lead in the playouts is worth about half of what it
        // promises, and every box given away for nothing costs about 5 %.
        const auto real = [](double p) { return 0.5 + 0.5 * (std::clamp(p, 0.02, 0.98) - 0.5); };
        const double best = moves.empty() || visits[top] <= 0 ? 0.5 : real(wins[top] / visits[top]);
        for (const Move& m : all) {
            double p = std::max(0.02, best - 0.001 - 0.05 * s.sacrificeCost(m.to));
            for (size_t i = 0; i < moves.size(); ++i) {
                if (moves[i] != m)
                    continue;
                // The playouts are samples: only a clear difference counts against a move.
                const double mean = visits[i] > 0 ? real(wins[i] / visits[i]) : best;
                const double doubt = visits[i] > 0 ? 2.5 * std::sqrt(std::max(0.01, mean * (1.0 - mean)) / visits[i]) : 1.0;
                p = i == top ? best : std::clamp(mean + doubt + kDoubt, 0.02, std::max(0.02, best - 0.001));
            }
            a.moves.push_back({ m, chanceToScore(p) });
        }
        a.depth = 10;
    }
    std::stable_sort(a.moves.begin(), a.moves.end(), [](const ScoredMove& x, const ScoredMove& y) { return x.score > y.score; });
    return a;
}

} // namespace plota
