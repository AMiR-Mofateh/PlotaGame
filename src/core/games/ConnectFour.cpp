#include "ConnectFour.h"

#include "Search.h"

#include <chrono>
#include <memory>
#include <thread>

namespace plota {

namespace {

struct Windows {
    std::vector<uint64_t> masks;
    uint64_t center = 0;
    Windows()
    {
        auto bit = [](int col, int row) { return uint64_t(1) << (col * (ConnectFour::kRows + 1) + row); };
        const int dirs[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
        for (const auto& d : dirs) {
            for (int c = 0; c < ConnectFour::kCols; ++c) {
                for (int r = 0; r < ConnectFour::kRows; ++r) {
                    const int endC = c + 3 * d[0];
                    const int endR = r + 3 * d[1];
                    if (endC < 0 || endC >= ConnectFour::kCols || endR < 0 || endR >= ConnectFour::kRows)
                        continue;
                    uint64_t mask = 0;
                    for (int k = 0; k < 4; ++k)
                        mask |= bit(c + k * d[0], r + k * d[1]);
                    masks.push_back(mask);
                }
            }
        }
        for (int r = 0; r < ConnectFour::kRows; ++r)
            center |= bit(3, r);
    }
};

const Windows& windows()
{
    static const Windows w;
    return w;
}

} // namespace

bool ConnectFour::hasFour(uint64_t b)
{
    uint64_t m = b & (b >> 1); // vertical
    if (m & (m >> 2))
        return true;
    m = b & (b >> 7); // horizontal
    if (m & (m >> 14))
        return true;
    m = b & (b >> 6); // diagonal "\"
    if (m & (m >> 12))
        return true;
    m = b & (b >> 8); // diagonal "/"
    if (m & (m >> 16))
        return true;
    return false;
}

int ConnectFour::cell(int row, int col) const
{
    const uint64_t bit = bitAt(col, kRows - 1 - row);
    if (m_bits[0] & bit)
        return 0;
    if (m_bits[1] & bit)
        return 1;
    return -1;
}

int ConnectFour::dropRow(int col) const
{
    if (col < 0 || col >= kCols || m_height[col] >= kRows)
        return -1;
    return kRows - 1 - m_height[col];
}

std::vector<int> ConnectFour::winningCells() const
{
    std::vector<int> cells;
    if (m_status != Status::Win)
        return cells;
    const uint64_t mine = m_bits[m_winner];
    for (uint64_t mask : windows().masks) {
        if ((mine & mask) == mask) {
            for (int c = 0; c < kCols; ++c)
                for (int r = 0; r < kRows; ++r)
                    if (mask & bitAt(c, r)) {
                        const int idx = (kRows - 1 - r) * kCols + c;
                        if (std::find(cells.begin(), cells.end(), idx) == cells.end())
                            cells.push_back(idx);
                    }
        }
    }
    return cells;
}

void ConnectFour::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    static constexpr int kOrder[kCols] = { 3, 2, 4, 1, 5, 0, 6 };
    for (int col : kOrder)
        if (m_height[col] < kRows)
            out.push(Move(-1, col));
}

void ConnectFour::play(const Move& m)
{
    const int col = m.to;
    m_bits[m_toMove] |= bitAt(col, m_height[col]);
    ++m_height[col];
    ++m_moves;
    if (hasFour(m_bits[m_toMove])) {
        m_status = Status::Win;
        m_winner = m_toMove;
    } else if (m_moves == kCols * kRows) {
        m_status = Status::Draw;
    }
    m_toMove ^= 1;
}

QString ConnectFour::endReason() const
{
    if (m_status == Status::Win)
        return QStringLiteral("four_in_row");
    if (m_status == Status::Draw)
        return QStringLiteral("board_full");
    return {};
}

QString ConnectFour::notation(const Move& m) const
{
    return QString::number(m.to + 1);
}

int ConnectFour::evaluate(int player) const
{
    static constexpr int kWeight[5] = { 0, 1, 6, 40, 1000 };
    const uint64_t mine = m_bits[player];
    const uint64_t theirs = m_bits[player ^ 1];
    int score = 0;
    for (uint64_t mask : windows().masks) {
        const int a = popcount64(mine & mask);
        const int b = popcount64(theirs & mask);
        if (b == 0)
            score += kWeight[a];
        else if (a == 0)
            score -= kWeight[b];
    }
    score += 4 * (popcount64(mine & windows().center) - popcount64(theirs & windows().center));
    return score;
}

int ConnectFour::orderScore(const Move& m) const
{
    static constexpr int kPref[kCols] = { 0, 1, 2, 3, 2, 1, 0 };
    // Prefer immediate wins, then blocks, then central columns.
    const uint64_t bit = bitAt(m.to, m_height[m.to]);
    if (hasFour(m_bits[m_toMove] | bit))
        return 1000;
    if (hasFour(m_bits[m_toMove ^ 1] | bit))
        return 500;
    return kPref[m.to];
}

uint64_t ConnectFour::hash() const
{
    const uint64_t mask = m_bits[0] | m_bits[1];
    return mix64(m_bits[m_toMove] + mask + (uint64_t(m_toMove) << 63));
}

// ------------------------------------------------------------------ perfect play

namespace {

// Exact Connect Four solver: null-window alpha-beta over bitboards that never considers moves which
// hand the opponent an immediate win, orders the rest by the threats they create and shares a
// lock-free table of score bounds between threads.
// Scores: 0 = draw, +n = the player to move wins with n of their own discs still unplayed
// (so quick wins score higher), -n = the opponent does.
constexpr int kSlots = ConnectFour::kCols * ConnectFour::kRows;
constexpr int kMinScore = -(kSlots / 2) + 3;
constexpr int kMaxScore = (kSlots + 1) / 2 - 3;
constexpr int kColumn = ConnectFour::kRows + 1;
constexpr uint64_t kBottomRow = 0x40810204081ULL;
constexpr uint64_t kBoardMask = kBottomRow * 0x3F;
constexpr int kColumnOrder[ConnectFour::kCols] = { 3, 2, 4, 1, 5, 0, 6 };

constexpr uint64_t columnMask(int col) { return uint64_t(0x3F) << (col * kColumn); }

// Empty cells that would complete four in a row for `stones`.
uint64_t winningCellsOf(uint64_t stones, uint64_t occupied)
{
    uint64_t r = (stones << 1) & (stones << 2) & (stones << 3); // vertical
    for (int step : { kColumn, kColumn - 1, kColumn + 1 }) {     // horizontal and both diagonals
        uint64_t p = (stones << step) & (stones << 2 * step);
        r |= p & (stones << 3 * step);
        r |= p & (stones >> step);
        p = (stones >> step) & (stones >> 2 * step);
        r |= p & (stones << step);
        r |= p & (stones >> 3 * step);
    }
    return r & (kBoardMask ^ occupied);
}

struct FourState {
    uint64_t mine = 0;     // stones of the player to move
    uint64_t occupied = 0;
    int moves = 0;

    uint64_t playable() const { return (occupied + kBottomRow) & kBoardMask; }
    bool canWinNow() const { return winningCellsOf(mine, occupied) & playable(); }
    void play(uint64_t cell)
    {
        mine ^= occupied;
        occupied |= cell;
        ++moves;
    }
    // Moves that do not lose at once (0 = every move loses).
    uint64_t sensibleMoves() const
    {
        uint64_t possible = playable();
        const uint64_t danger = winningCellsOf(mine ^ occupied, occupied);
        const uint64_t forced = possible & danger;
        if (forced) {
            if (forced & (forced - 1))
                return 0; // two threats at once cannot both be stopped
            possible = forced;
        }
        return possible & ~(danger >> 1); // do not play right below a winning cell of the opponent
    }
    uint64_t key() const { return mine + occupied; }
};

class PerfectSolver {
public:
    PerfectSolver(int tableBits, const std::atomic<bool>* stop, int timeMs)
        : m_table(new std::atomic<uint64_t>[size_t(1) << tableBits]())
        , m_shift(64 - tableBits)
        , m_stop(stop)
        , m_deadline(std::chrono::steady_clock::now() + std::chrono::milliseconds(timeMs))
    {
    }

    bool expired() const { return m_expired.load(std::memory_order_relaxed); }

    // Exact score of `s`, or only its sign when `weak`. The result is meaningless after expired().
    int solve(const FourState& s, bool weak, int64_t& nodes)
    {
        if (s.moves >= kSlots)
            return 0;
        if (s.canWinNow())
            return (kSlots + 1 - s.moves) / 2;
        int low = -(kSlots - s.moves) / 2;
        int high = (kSlots + 1 - s.moves) / 2;
        if (weak) {
            low = -1;
            high = 1;
        }
        while (low < high && !expired()) {
            int middle = low + (high - low) / 2;
            if (middle <= 0 && low / 2 < middle)
                middle = low / 2;
            else if (middle >= 0 && high / 2 > middle)
                middle = high / 2;
            const int r = negamax(s, middle, middle + 1, nodes);
            if (r <= middle)
                high = r;
            else
                low = r;
        }
        return low;
    }

private:
    int negamax(const FourState& s, int alpha, int beta, int64_t& nodes)
    {
        if ((++nodes & 4095) == 0 &&
            ((m_stop && m_stop->load(std::memory_order_relaxed)) || std::chrono::steady_clock::now() >= m_deadline))
            m_expired.store(true, std::memory_order_relaxed);
        if (expired())
            return 0;
        const uint64_t possible = s.sensibleMoves();
        if (possible == 0)
            return -(kSlots - s.moves) / 2;
        if (s.moves >= kSlots - 2)
            return 0;
        const int lowest = -(kSlots - 2 - s.moves) / 2;
        if (alpha < lowest) {
            alpha = lowest;
            if (alpha >= beta)
                return alpha;
        }
        int highest = (kSlots - 1 - s.moves) / 2;
        if (beta > highest) {
            beta = highest;
            if (alpha >= beta)
                return beta;
        }
        const uint64_t key = s.key();
        std::atomic<uint64_t>& slot = m_table[(key * 0x9E3779B97F4A7C15ULL) >> m_shift];
        const uint64_t stored = slot.load(std::memory_order_relaxed);
        if ((stored >> 8) == key) {
            const int v = int(stored & 0xFF);
            if (v > kMaxScore - kMinScore + 1) { // lower bound
                const int bound = v + 2 * kMinScore - kMaxScore - 2;
                if (alpha < bound) {
                    alpha = bound;
                    if (alpha >= beta)
                        return alpha;
                }
            } else if (v > 0) { // upper bound
                const int bound = v + kMinScore - 1;
                if (beta > bound) {
                    beta = bound;
                    if (alpha >= beta)
                        return beta;
                }
            }
        }

        // Most new threats first; central columns break ties.
        uint64_t cells[ConnectFour::kCols];
        int scores[ConnectFour::kCols];
        int n = 0;
        for (int i = ConnectFour::kCols - 1; i >= 0; --i) {
            const uint64_t cell = possible & columnMask(kColumnOrder[i]);
            if (!cell)
                continue;
            const int score = popcount64(winningCellsOf(s.mine | cell, s.occupied));
            int j = n++;
            for (; j > 0 && scores[j - 1] > score; --j) {
                cells[j] = cells[j - 1];
                scores[j] = scores[j - 1];
            }
            cells[j] = cell;
            scores[j] = score;
        }
        while (n > 0) {
            FourState next = s;
            next.play(cells[--n]);
            const int score = -negamax(next, -beta, -alpha, nodes);
            if (expired())
                return 0;
            if (score >= beta) {
                slot.store((key << 8) | uint64_t(score + kMaxScore - 2 * kMinScore + 2), std::memory_order_relaxed);
                return score;
            }
            alpha = std::max(alpha, score);
        }
        slot.store((key << 8) | uint64_t(alpha - kMinScore + 1), std::memory_order_relaxed);
        return alpha;
    }

    std::unique_ptr<std::atomic<uint64_t>[]> m_table;
    int m_shift;
    const std::atomic<bool>* m_stop;
    std::chrono::steady_clock::time_point m_deadline;
    std::atomic<bool> m_expired { false };
};

struct SolvedMove {
    int col = -1;
    int score = 0;
    bool solved = false; // win / draw / loss is certain
    bool exact = false;  // the distance to the end is certain as well
};

// Solves every legal move, first win/draw/loss, then the exact distance of the best ones.
std::vector<SolvedMove> solveMoves(PerfectSolver& solver, const FourState& root, int threads)
{
    std::vector<SolvedMove> moves;
    const uint64_t playable = root.playable();
    for (int col : kColumnOrder)
        if (playable & columnMask(col))
            moves.push_back({ col, 0, false, false });
    const uint64_t wins = winningCellsOf(root.mine, root.occupied) & playable;

    std::vector<std::atomic<int>> state(moves.size()); // 0 open, 1 solved
    std::vector<int> value(moves.size(), 0);
    auto pass = [&](bool weak, const std::vector<bool>& wanted) {
        for (size_t i = 0; i < moves.size(); ++i)
            state[i].store(wanted[i] ? 0 : 1);
        std::atomic<int> guard { 0 };
        auto work = [&](int id) {
            int64_t nodes = 0;
            for (size_t step = 0; step < moves.size(); ++step) {
                const size_t i = (step + size_t(id)) % moves.size();
                if (state[i].load() == 1 || solver.expired())
                    continue;
                const uint64_t cell = playable & columnMask(moves[i].col);
                int score;
                if (wins & cell) {
                    score = (kSlots + 1 - root.moves) / 2;
                } else {
                    FourState next = root;
                    next.play(cell);
                    score = -solver.solve(next, weak, nodes);
                }
                if (solver.expired())
                    return;
                int expected = 0;
                if (state[i].compare_exchange_strong(expected, 1)) {
                    value[i] = score;
                    guard.fetch_add(1);
                }
            }
        };
        std::vector<std::thread> pool;
        for (int t = 1; t < threads; ++t)
            pool.emplace_back(work, t);
        work(0);
        for (std::thread& t : pool)
            t.join();
    };

    std::vector<bool> all(moves.size(), true);
    pass(true, all);
    int best = -100;
    for (size_t i = 0; i < moves.size(); ++i) {
        if (state[i].load() != 1)
            continue;
        moves[i].solved = true;
        moves[i].score = value[i];
        best = std::max(best, value[i] > 0 ? 1 : (value[i] < 0 ? -1 : 0));
    }
    if (solver.expired())
        return moves;
    std::vector<bool> top(moves.size(), false);
    for (size_t i = 0; i < moves.size(); ++i) {
        const int sign = moves[i].score > 0 ? 1 : (moves[i].score < 0 ? -1 : 0);
        top[i] = sign == best && best != 0;
        if (best == 0)
            moves[i].exact = sign == 0;
    }
    if (best == 0)
        return moves;
    pass(false, top);
    for (size_t i = 0; i < moves.size(); ++i) {
        if (top[i] && state[i].load() == 1) {
            moves[i].score = value[i];
            moves[i].exact = true;
        }
    }
    return moves;
}

} // namespace

std::vector<ScoredMove> ConnectFour::solveExactly(int timeMs, int threads, const std::atomic<bool>* stop) const
{
    if (m_status != Status::Ongoing)
        return {};
    FourState root;
    root.mine = m_bits[size_t(m_toMove)];
    root.occupied = m_bits[0] | m_bits[1];
    root.moves = m_moves;
    std::vector<ScoredMove> out;
    PerfectSolver solver(threads > 1 ? 23 : 21, stop, timeMs);
    for (const SolvedMove& m : solveMoves(solver, root, threads)) {
        if (!m.solved)
            return {};
        // Same scale as the search: quick wins and slow losses are preferred.
        int score = 0;
        if (m.score > 0)
            score = kWinScore - 2 * (kSlots / 2 - m.score);
        else if (m.score < 0)
            score = -kWinScore + 2 * (kSlots / 2 + m.score);
        out.push_back({ Move(-1, m.col), score });
    }
    std::stable_sort(out.begin(), out.end(), [](const ScoredMove& a, const ScoredMove& b) { return a.score > b.score; });
    return out;
}

Move ConnectFour::think(const ConnectFour& s, const AiParams& params, const std::atomic<bool>* stop)
{
    static constexpr SearchParams kLevels[kAiLevelCount] = {
        { 2, 400, 14, 10, 1, 15, 1 },
        { 5, 600, 5, 3, 1, 18, 1 },
        { 13, 900, 0, 0, 1, 20, 1 },
        { 42, 1500, 0, 0, 1, 21, 1 },
        { 42, 2500, 0, 0, 1, 21, 4 },
    };
    const int level = clampLevel(params.level);
    if (level == 4) {
        const int column = s.bookColumn();
        if (column >= 0)
            return Move(-1, column);
    }
    if (level >= 3) {
        const int budget = params.maxTimeMs > 0 ? std::min(params.maxTimeMs, level == 3 ? 900 : 3500) : (level == 3 ? 900 : 3500);
        if (level == 4 || s.moveCount() >= 12) {
            const std::vector<ScoredMove> solved = s.solveExactly(budget, level == 3 ? 1 : searchThreads(8), stop);
            if (!solved.empty()) {
                // Several equally good moves: vary, but keep to the centre when possible.
                int same = 1;
                while (same < int(solved.size()) && solved[size_t(same)].score == solved[0].score)
                    ++same;
                return solved[size_t(mix64(params.seed) % uint64_t(std::min(same, 2)))].move;
            }
        }
    }
    Searcher<ConnectFour> searcher(makeParams(kLevels[level], params), stop);
    return searcher.run(s);
}

Analysis ConnectFour::analyze(const ConnectFour& s, int timeMs, const std::atomic<bool>* stop)
{
    if (s.moveCount() >= 10) {
        Analysis a;
        a.moves = s.solveExactly(timeMs / 2, 1, stop);
        a.depth = kSlots - s.moveCount();
        if (a.isValid())
            return a;
    }
    return analyzeBySearch(s, 16, timeMs, 19, stop);
}

} // namespace plota
