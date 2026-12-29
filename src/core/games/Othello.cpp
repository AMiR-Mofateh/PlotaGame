#include "Othello.h"

#include "Search.h"

#include <chrono>
#include <thread>

namespace plota {

namespace {

constexpr uint64_t kNotA = 0xFEFEFEFEFEFEFEFEULL; // everything except column 0
constexpr uint64_t kNotH = 0x7F7F7F7F7F7F7F7FULL; // everything except column 7

inline uint64_t shiftDir(uint64_t b, int dir)
{
    switch (dir) {
    case 0: return b >> 8;            // up
    case 1: return b << 8;            // down
    case 2: return (b << 1) & kNotA;  // right
    case 3: return (b >> 1) & kNotH;  // left
    case 4: return (b >> 7) & kNotA;  // up-right
    case 5: return (b >> 9) & kNotH;  // up-left
    case 6: return (b << 9) & kNotA;  // down-right
    default: return (b << 7) & kNotH; // down-left
    }
}

// Move ordering only: corners first, squares that give corners away last.
constexpr int kSquareOrder[64] = {
    100, -20, 10, 5, 5, 10, -20, 100,
    -20, -50, -2, -2, -2, -2, -50, -20,
    10, -2, 1, 1, 1, 1, -2, 10,
    5, -2, 1, 0, 0, 1, -2, 5,
    5, -2, 1, 0, 0, 1, -2, 5,
    10, -2, 1, 1, 1, 1, -2, 10,
    -20, -50, -2, -2, -2, -2, -50, -20,
    100, -20, 10, 5, 5, 10, -20, 100,
};

constexpr uint64_t kCornerMask = 0x8100000000000081ULL;
constexpr uint64_t kInner = 0x7E7E7E7E7E7E7E7EULL; // without the outer columns

// Both senses of one line direction at once: a run of enemy discs touching one of ours fills up.
inline uint64_t movesAlong(uint64_t me, uint64_t enemy, int step)
{
    uint64_t run = enemy & ((me << step) | (me >> step));
    for (int i = 0; i < 5; ++i)
        run |= enemy & ((run << step) | (run >> step));
    return (run << step) | (run >> step);
}

inline uint64_t movesFor(uint64_t me, uint64_t op)
{
    const uint64_t inner = op & kInner;
    return (movesAlong(me, inner, 1) | movesAlong(me, op, 8) | movesAlong(me, inner, 7) | movesAlong(me, inner, 9)) & ~(me | op);
}

inline uint64_t flipsBy(uint64_t start, uint64_t me, uint64_t op)
{
    uint64_t flips = 0;
    for (int dir = 0; dir < 8; ++dir) {
        uint64_t line = 0;
        uint64_t x = shiftDir(start, dir);
        while (x & op) {
            line |= x;
            x = shiftDir(x, dir);
        }
        if (x & me)
            flips |= line;
    }
    return flips;
}

inline uint64_t around(uint64_t b)
{
    b |= ((b << 1) & kNotA) | ((b >> 1) & kNotH);
    return b | (b << 8) | (b >> 8);
}

// ------------------------------------------------------------------ evaluation

// Features of a position from the point of view of `me` (to move). The weights below were fitted
// to the final disc margin of self-play games (three rounds of 6,000), separately for five stages.
constexpr int kFeatures = 12;
constexpr int kStages = 5;

void features(uint64_t me, uint64_t op, std::array<int, kFeatures>& f)
{
    const uint64_t occupied = me | op;
    const uint64_t empty = ~occupied;
    const uint64_t rim = around(empty);
    const int myMoves = popcount64(movesFor(me, op));
    const int opMoves = popcount64(movesFor(op, me));
    f[0] = myMoves - opMoves;
    f[1] = 100 * (myMoves - opMoves) / (myMoves + opMoves + 2);
    f[2] = popcount64(me & rim) - popcount64(op & rim);
    f[3] = popcount64(me & kCornerMask) - popcount64(op & kCornerMask);
    // Squares next to a corner that is still empty.
    uint64_t dangerX = 0;
    uint64_t dangerC = 0;
    if (empty & (1ULL << 0)) {
        dangerX |= 1ULL << 9;
        dangerC |= (1ULL << 1) | (1ULL << 8);
    }
    if (empty & (1ULL << 7)) {
        dangerX |= 1ULL << 14;
        dangerC |= (1ULL << 6) | (1ULL << 15);
    }
    if (empty & (1ULL << 56)) {
        dangerX |= 1ULL << 49;
        dangerC |= (1ULL << 57) | (1ULL << 48);
    }
    if (empty & (1ULL << 63)) {
        dangerX |= 1ULL << 54;
        dangerC |= (1ULL << 62) | (1ULL << 55);
    }
    f[4] = popcount64(me & dangerX) - popcount64(op & dangerX);
    f[5] = popcount64(me & dangerC) - popcount64(op & dangerC);
    // Discs that can never flip again, grown from the corners along the edges.
    auto stable = [](uint64_t own) {
        uint64_t s = own & kCornerMask;
        constexpr uint64_t kEdges = 0xFF818181818181FFULL;
        for (int i = 0; i < 6 && s; ++i)
            s |= own & kEdges & (((s << 1) & kNotA) | ((s >> 1) & kNotH) | (s << 8) | (s >> 8));
        return s;
    };
    const uint64_t myStable = stable(me);
    const uint64_t opStable = stable(op);
    f[6] = popcount64(myStable) - popcount64(opStable);
    constexpr uint64_t kEdgeMiddle = 0x3C0081818181003CULL;
    f[7] = popcount64(me & kEdgeMiddle & ~myStable) - popcount64(op & kEdgeMiddle & ~opStable);
    constexpr uint64_t kCentre = 0x00003C3C3C3C0000ULL;
    f[8] = popcount64(me & kCentre) - popcount64(op & kCentre);
    f[9] = popcount64(me) - popcount64(op);
    f[10] = popcount64(empty) & 1; // parity: an odd number of empties favours the player to move
    f[11] = 1;
}

inline int stageOf(int empties) { return empties >= 48 ? 0 : (empties >= 38 ? 1 : (empties >= 28 ? 2 : (empties >= 18 ? 3 : 4))); }

// Hundredths of a disc per unit of each feature.
constexpr int kFeatureWeights[kStages][kFeatures] = {
    { 18, 7, -63, 1818, -1677, -659, 425, 88, 131, -179, -235, -100 },
    { -51, 26, -114, 1489, -1420, -554, 368, 113, 69, -68, -88, -161 },
    { -29, 22, -125, 1223, -1191, -247, 217, 58, 22, -14, -86, -174 },
    { 69, 6, -99, 769, -734, -230, 147, 15, -9, 11, -67, -168 },
    { 90, 11, -83, 470, -488, -151, 91, -42, -25, 42, -84, -103 },
};

int evaluatePosition(uint64_t me, uint64_t op)
{
    std::array<int, kFeatures> f;
    features(me, op, f);
    const auto& w = kFeatureWeights[stageOf(64 - popcount64(me | op))];
    int sum = 0;
    for (int i = 0; i < kFeatures; ++i)
        sum += f[size_t(i)] * w[i];
    return sum / 10;
}

// ------------------------------------------------------------------ exact endgame

// Plays the rest of the game out perfectly: null-window search on the final disc margin with
// parity and mobility ordering and a table shared by all threads.
class EndgameSolver {
public:
    EndgameSolver(int tableBits, int timeMs, const std::atomic<bool>* stop)
        : m_table(tableBits)
        , m_stop(stop)
        , m_deadline(std::chrono::steady_clock::now() + std::chrono::milliseconds(timeMs))
    {
    }

    bool expired() const { return m_expired.load(std::memory_order_relaxed); }

    struct Result {
        int square = -1;
        int margin = 0;
    };

    // Best square and final margin (own discs minus the opponent's) for the player to move.
    // `all` additionally receives the exact margin of every legal move.
    Result solve(uint64_t me, uint64_t op, int threads, std::vector<Result>* all = nullptr)
    {
        std::vector<int> squares;
        for (uint64_t m = movesFor(me, op); m; m &= m - 1)
            squares.push_back(lowestBit(m));
        std::vector<int> cost;
        for (int sq : squares) {
            const uint64_t flips = flipsBy(1ULL << sq, me, op);
            const uint64_t mine = me | flips | (1ULL << sq);
            cost.push_back(popcount64(movesFor(op & ~flips, mine)) * 4 - (kSquareOrder[sq] >= 100 ? 20 : 0));
        }
        std::vector<int> order(squares.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = int(i);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return cost[size_t(a)] < cost[size_t(b)]; });

        Result result;
        auto run = [&](int id, Result& out) {
            int64_t nodes = 0;
            int best = -100;
            for (size_t k = 0; k < order.size() && !m_done.load(std::memory_order_relaxed); ++k) {
                // Helpers look at the later moves first and leave their results in the table.
                const size_t i = id > 0 && k > 0 ? 1 + (k - 1 + size_t(id)) % (order.size() - 1) : k;
                const int sq = squares[size_t(order[i])];
                const uint64_t flips = flipsBy(1ULL << sq, me, op);
                const uint64_t mine = me | flips | (1ULL << sq);
                const uint64_t theirs = op & ~flips;
                int margin;
                if (best == -100 || all) {
                    margin = -search(theirs, mine, -64, 64, nodes);
                } else {
                    margin = -search(theirs, mine, -best - 1, -best, nodes);
                    if (margin > best && !expired())
                        margin = -search(theirs, mine, -64, -margin + 1, nodes);
                }
                if (expired())
                    return;
                if (id == 0 && all)
                    all->push_back({ sq, margin });
                if (margin > best) {
                    best = margin;
                    out = { sq, margin };
                }
            }
        };
        std::vector<std::thread> pool;
        std::vector<Result> scratch(size_t(std::max(1, threads)));
        for (int t = 1; t < threads; ++t)
            pool.emplace_back(run, t, std::ref(scratch[size_t(t)]));
        run(0, result);
        m_done.store(true);
        const bool finished = !expired();
        m_expired.store(true); // releases the helpers
        for (std::thread& t : pool)
            t.join();
        if (!finished)
            return {};
        return result;
    }

private:
    int search(uint64_t me, uint64_t op, int alpha, int beta, int64_t& nodes)
    {
        if ((++nodes & 4095) == 0 &&
            ((m_stop && m_stop->load(std::memory_order_relaxed)) || std::chrono::steady_clock::now() >= m_deadline))
            m_expired.store(true, std::memory_order_relaxed);
        if (expired())
            return 0;
        const uint64_t moves = movesFor(me, op);
        if (!moves) {
            if (!movesFor(op, me))
                return popcount64(me) - popcount64(op);
            return -search(op, me, -beta, -alpha, nodes);
        }
        const uint64_t empty = ~(me | op);
        const int empties = popcount64(empty);
        if (empties == 1) {
            const uint64_t flips = flipsBy(moves, me, op);
            return popcount64(me) - popcount64(op) + 2 * popcount64(flips) + 1;
        }

        uint64_t key = 0;
        const int alphaOrig = alpha;
        int hashMove = -1;
        if (empties >= 8) {
            key = mix64(me * 0x9E3779B97F4A7C15ULL ^ mix64(op));
            const TransTable::Entry e = m_table.probe(key);
            if (e.hit) {
                if (e.flag == TransTable::kExact)
                    return e.score;
                if (e.flag == TransTable::kLower)
                    alpha = std::max(alpha, e.score);
                else
                    beta = std::min(beta, e.score);
                if (alpha >= beta)
                    return e.score;
                hashMove = e.move.to;
            }
        }

        struct Candidate {
            uint64_t square;
            uint64_t flips;
            int order;
        };
        Candidate list[32];
        int n = 0;
        // Regions with an odd number of empties first: the player to move gets the last move there.
        uint64_t odd = 0;
        for (uint64_t quadrant : { 0x000000000F0F0F0FULL, 0x00000000F0F0F0F0ULL, 0x0F0F0F0F00000000ULL, 0xF0F0F0F000000000ULL })
            if (popcount64(empty & quadrant) & 1)
                odd |= quadrant;
        for (uint64_t m = moves; m && n < 32; m &= m - 1) {
            const int sq = lowestBit(m);
            const uint64_t bit = 1ULL << sq;
            Candidate c { bit, flipsBy(bit, me, op), 0 };
            c.order = (odd & bit) ? -6 : 0;
            if (empties >= 7) {
                const uint64_t mine = me | c.flips | bit;
                const uint64_t theirs = op & ~c.flips;
                const uint64_t replies = movesFor(theirs, mine);
                c.order += 5 * popcount64(replies) + 6 * popcount64(replies & kCornerMask) - ((kCornerMask & bit) ? 14 : 0);
                if (sq == hashMove)
                    c.order = -1000;
            }
            int j = n++;
            for (; j > 0 && list[j - 1].order > c.order; --j)
                list[j] = list[j - 1];
            list[j] = c;
        }
        int best = -100;
        int bestSquare = -1;
        for (int i = 0; i < n; ++i) {
            const uint64_t mine = me | list[i].flips | list[i].square;
            const uint64_t theirs = op & ~list[i].flips;
            int score;
            if (i == 0 || beta - alpha == 1) {
                score = -search(theirs, mine, -beta, -alpha, nodes);
            } else {
                score = -search(theirs, mine, -alpha - 1, -alpha, nodes);
                if (score > alpha && score < beta)
                    score = -search(theirs, mine, -beta, -score, nodes);
            }
            if (expired())
                return 0;
            if (score > best) {
                best = score;
                bestSquare = lowestBit(list[i].square);
            }
            alpha = std::max(alpha, score);
            if (alpha >= beta)
                break;
        }
        if (empties >= 8)
            m_table.store(key, Move(-1, bestSquare), best, empties,
                          best <= alphaOrig ? TransTable::kUpper : (best >= beta ? TransTable::kLower : TransTable::kExact));
        return best;
    }

    TransTable m_table;
    const std::atomic<bool>* m_stop;
    std::chrono::steady_clock::time_point m_deadline;
    std::atomic<bool> m_expired { false };
    std::atomic<bool> m_done { false };
};

int marginToScore(int margin)
{
    if (margin == 0)
        return 0;
    return margin > 0 ? kWinScore - 200 + margin : -kWinScore + 200 + margin;
}

} // namespace

Othello::Othello()
{
    // d4 / e5 white, e4 / d5 black (row 3 = "4", row 4 = "5").
    m_bits[1] = (uint64_t(1) << 27) | (uint64_t(1) << 36);
    m_bits[0] = (uint64_t(1) << 28) | (uint64_t(1) << 35);
}

int Othello::cell(int index) const
{
    const uint64_t bit = uint64_t(1) << index;
    if (m_bits[0] & bit)
        return 0;
    if (m_bits[1] & bit)
        return 1;
    return -1;
}

uint64_t Othello::legalMask(int player) const
{
    return movesFor(m_bits[size_t(player)], m_bits[size_t(player ^ 1)]);
}

uint64_t Othello::flipsFor(int square, int player) const
{
    const uint64_t start = uint64_t(1) << square;
    if ((m_bits[0] | m_bits[1]) & start)
        return 0;
    return flipsBy(start, m_bits[size_t(player)], m_bits[size_t(player ^ 1)]);
}

void Othello::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    uint64_t moves = legalMask(m_toMove);
    while (moves) {
        const int sq = lowestBit(moves);
        moves &= moves - 1;
        out.push(Move(-1, sq));
    }
}

void Othello::play(const Move& m)
{
    const int me = m_toMove;
    const uint64_t flips = flipsFor(m.to, me);
    m_bits[me] |= flips | (uint64_t(1) << m.to);
    m_bits[me ^ 1] &= ~flips;
    m_passed = false;

    if (legalMask(me ^ 1)) {
        m_toMove = int8_t(me ^ 1);
    } else if (legalMask(me)) {
        m_passed = true; // opponent must pass, same player moves again
    } else {
        const int a = discs(0);
        const int b = discs(1);
        if (a == b) {
            m_status = Status::Draw;
        } else {
            m_status = Status::Win;
            m_winner = a > b ? 0 : 1;
        }
        m_toMove = int8_t(me ^ 1);
    }
}

QString Othello::endReason() const
{
    if (m_status == Status::Win)
        return QStringLiteral("most_discs");
    if (m_status == Status::Draw)
        return QStringLiteral("equal_discs");
    return {};
}

QString Othello::notation(const Move& m) const
{
    return QStringLiteral("%1%2").arg(QChar(u'a' + m.to % 8)).arg(m.to / 8 + 1);
}

int Othello::evaluate(int player) const
{
    const int score = evaluatePosition(m_bits[size_t(m_toMove)], m_bits[size_t(m_toMove ^ 1)]);
    return player == m_toMove ? score : -score;
}

int Othello::orderScore(const Move& m) const
{
    return kSquareOrder[m.to];
}

uint64_t Othello::hash() const
{
    return mix64(m_bits[0] * 0x9E3779B97F4A7C15ULL ^ mix64(m_bits[1] + uint64_t(m_toMove)));
}

std::vector<ScoredMove> Othello::solveExactly(int timeMs, int threads, bool allMoves, const std::atomic<bool>* stop) const
{
    if (m_status != Status::Ongoing)
        return {};
    EndgameSolver solver(threads > 1 ? 22 : 20, timeMs, stop);
    std::vector<EndgameSolver::Result> all;
    const EndgameSolver::Result best = solver.solve(m_bits[size_t(m_toMove)], m_bits[size_t(m_toMove ^ 1)], threads, allMoves ? &all : nullptr);
    if (best.square < 0)
        return {};
    if (!allMoves)
        return { { Move(-1, best.square), marginToScore(best.margin) } };
    std::vector<ScoredMove> out;
    for (const auto& r : all)
        out.push_back({ Move(-1, r.square), marginToScore(r.margin) });
    std::stable_sort(out.begin(), out.end(), [](const ScoredMove& a, const ScoredMove& b) { return a.score > b.score; });
    return out;
}

Move Othello::think(const Othello& s, const AiParams& params, const std::atomic<bool>* stop)
{
    static constexpr SearchParams kLevels[kAiLevelCount] = {
        { 2, 400, 34, 8, 1, 14, 1 },
        { 6, 600, 8, 2, 1, 17, 1 },
        { 11, 1000, 0, 0, 1, 19, 1 },
        { 60, 2400, 0, 0, 1, 20, 1 },
        { 60, 4500, 0, 0, 1, 22, 8 },
    };
    const int level = clampLevel(params.level);
    const int empties = 64 - s.discs(0) - s.discs(1);
    static constexpr int kSolveFrom[kAiLevelCount] = { 0, 0, 12, 18, 21 };
    SearchParams search = makeParams(kLevels[level], params);
    if (empties <= kSolveFrom[level]) {
        const int budget = search.timeMs * 7 / 10;
        const auto solved = s.solveExactly(budget, level == 4 ? searchThreads(8) : 1, false, stop);
        if (!solved.empty())
            return solved.front().move;
        search.timeMs -= budget;
    }
    Searcher<Othello> searcher(search, stop);
    return searcher.run(s);
}

Analysis Othello::analyze(const Othello& s, int timeMs, const std::atomic<bool>* stop)
{
    if (64 - s.discs(0) - s.discs(1) <= 14) {
        Analysis a;
        a.moves = s.solveExactly(timeMs, 1, true, stop);
        a.depth = 60;
        if (a.isValid())
            return a;
    }
    return analyzeBySearch(s, 10, timeMs, 18, stop);
}

} // namespace plota
