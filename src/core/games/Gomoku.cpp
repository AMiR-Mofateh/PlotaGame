#include "Gomoku.h"

#include "Search.h"

#include <vector>

namespace plota {

namespace {

constexpr int N = Gomoku::kSize;
// Value of adding a stone to a live window that already holds 0..4 of them.
constexpr int kGain[5] = { 1, 6, 26, 90, 3000 };
constexpr int kMaxCandidates = 16;

struct Tables {
    std::array<std::array<int16_t, 5>, Gomoku::kWindows> windows {};
    std::array<std::array<int16_t, 20>, Gomoku::kCells> cellWindows {};
    std::array<uint8_t, Gomoku::kCells> cellWindowCount {};
    std::array<std::array<uint64_t, 2>, Gomoku::kCells> zobrist {};
    uint64_t sideKey = 0;

    Tables()
    {
        const int dirs[4][2] = { { 0, 1 }, { 1, 0 }, { 1, 1 }, { 1, -1 } }; // (dr, dc)
        int w = 0;
        for (const auto& d : dirs) {
            for (int r = 0; r < N; ++r) {
                for (int c = 0; c < N; ++c) {
                    const int er = r + 4 * d[0];
                    const int ec = c + 4 * d[1];
                    if (er < 0 || er >= N || ec < 0 || ec >= N)
                        continue;
                    for (int k = 0; k < 5; ++k) {
                        const int cell = (r + k * d[0]) * N + (c + k * d[1]);
                        windows[w][k] = int16_t(cell);
                        cellWindows[cell][cellWindowCount[cell]++] = int16_t(w);
                    }
                    ++w;
                }
            }
        }
        Q_ASSERT(w == Gomoku::kWindows);
        SplitMix64 rng(0x60A0C0FFEEULL);
        for (auto& z : zobrist) {
            z[0] = rng.next();
            z[1] = rng.next();
        }
        sideKey = rng.next();
    }
};

const Tables T;

} // namespace

Gomoku::Gomoku()
{
    m_board.fill(-1);
    for (int p = 0; p < 2; ++p) {
        m_live[size_t(p)][0] = int16_t(kWindows);
        for (int c = 0; c < kCells; ++c)
            m_gain[size_t(p)][size_t(c)] = int16_t(T.cellWindowCount[size_t(c)] * kGain[0]);
    }
}

void Gomoku::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    for (int i = 0; i < kCells; ++i)
        if (m_board[size_t(i)] < 0)
            out.push(Move(-1, i));
}

// A window goes from `from` own stones to `to` (-1 = no longer winnable for this player).
void Gomoku::shiftWindow(int window, int player, int from, int to)
{
    const size_t p = size_t(player);
    if (from >= 0)
        --m_live[p][size_t(from)];
    if (to >= 0)
        ++m_live[p][size_t(to)];
    const int delta = (to >= 0 && to < 5 ? kGain[to] : 0) - (from >= 0 && from < 5 ? kGain[from] : 0);
    const int fours = (to == 3 ? 1 : 0) - (from == 3 ? 1 : 0);
    for (int c : T.windows[size_t(window)]) {
        m_gain[p][size_t(c)] = int16_t(m_gain[p][size_t(c)] + delta);
        m_makesFour[p][size_t(c)] = uint8_t(m_makesFour[p][size_t(c)] + fours);
    }
}

void Gomoku::play(const Move& m)
{
    const int cell = m.to;
    const int p = m_toMove;
    const int q = p ^ 1;
    m_board[size_t(cell)] = int8_t(p);
    m_hash ^= T.zobrist[size_t(cell)][size_t(p)];
    for (int k = 0; k < T.cellWindowCount[size_t(cell)]; ++k) {
        const int w = T.cellWindows[size_t(cell)][size_t(k)];
        const int a = m_count[size_t(p)][size_t(w)];
        const int b = m_count[size_t(q)][size_t(w)];
        if (b == 0)
            shiftWindow(w, p, a, a + 1);
        if (a == 0)
            shiftWindow(w, q, b, -1);
        m_count[size_t(p)][size_t(w)] = uint8_t(a + 1);
        if (a + 1 == 5 && m_status == Status::Ongoing) {
            m_status = Status::Win;
            m_winner = int8_t(p);
            for (int j = 0; j < 5; ++j)
                m_winLine[size_t(j)] = T.windows[size_t(w)][size_t(j)];
        }
    }
    m_last = int16_t(cell);
    ++m_moves;
    if (m_status == Status::Ongoing && m_moves == kCells)
        m_status = Status::Draw;
    m_toMove = int8_t(q);
    m_hash ^= T.sideKey;
}

QString Gomoku::endReason() const
{
    if (m_status == Status::Win)
        return QStringLiteral("five_in_row");
    if (m_status == Status::Draw)
        return QStringLiteral("board_full");
    return {};
}

QString Gomoku::notation(const Move& m) const
{
    const int row = m.to / N;
    const int col = m.to % N;
    return QStringLiteral("%1%2").arg(QChar(u'A' + col)).arg(N - row);
}

int Gomoku::fiveCells(int player, int* out, int max) const
{
    if (m_live[size_t(player)][4] == 0)
        return 0;
    int n = 0;
    for (int w = 0; w < kWindows; ++w) {
        if (m_count[size_t(player)][size_t(w)] != 4 || m_count[size_t(player ^ 1)][size_t(w)] != 0)
            continue;
        for (int c : T.windows[size_t(w)]) {
            if (m_board[size_t(c)] >= 0)
                continue;
            bool known = false;
            for (int i = 0; i < std::min(n, max); ++i)
                known |= out[i] == c;
            if (!known) {
                if (n < max)
                    out[n] = c;
                ++n;
            }
        }
    }
    return n;
}

bool Gomoku::winsWithFour(int cell, int player) const
{
    if (m_makesFour[size_t(player)][size_t(cell)] < 2)
        return false;
    int other = -1;
    for (int k = 0; k < T.cellWindowCount[size_t(cell)]; ++k) {
        const int w = T.cellWindows[size_t(cell)][size_t(k)];
        if (m_count[size_t(player)][size_t(w)] != 3 || m_count[size_t(player ^ 1)][size_t(w)] != 0)
            continue;
        for (int c : T.windows[size_t(w)]) {
            if (c == cell || m_board[size_t(c)] >= 0)
                continue;
            if (other >= 0 && other != c)
                return true;
            other = c;
        }
    }
    return false;
}

int Gomoku::chainOfFours(int depth, int& budget) const
{
    const int me = m_toMove;
    const int op = me ^ 1;
    if (m_live[size_t(me)][4] > 0)
        return 1;
    int forced = -1;
    if (m_live[size_t(op)][4] > 0) {
        int cells[2];
        if (fiveCells(op, cells, 2) != 1)
            return 0;
        forced = cells[0]; // the attack only continues if this block makes a four itself
        if (m_makesFour[size_t(me)][size_t(forced)] == 0)
            return 0;
    }
    if (m_live[size_t(me)][3] == 0)
        return 0;
    for (int c = 0; c < kCells; ++c) {
        if (m_board[size_t(c)] < 0 && m_makesFour[size_t(me)][size_t(c)] > 0 && (forced < 0 || c == forced) && winsWithFour(c, me))
            return 3;
    }
    if (depth <= 0)
        return 0;
    for (int c = 0; c < kCells; ++c) {
        if (m_board[size_t(c)] >= 0 || m_makesFour[size_t(me)][size_t(c)] == 0 || (forced >= 0 && c != forced))
            continue;
        if (--budget < 0)
            return 0;
        Gomoku next = *this;
        next.play(Move(-1, c));
        int reply[2];
        if (next.fiveCells(me, reply, 2) != 1)
            continue;
        next.play(Move(-1, reply[0]));
        if (next.m_status != Status::Ongoing)
            continue;
        const int plies = next.chainOfFours(depth - 1, budget);
        if (plies > 0)
            return plies + 2;
    }
    return 0;
}

int Gomoku::forcedWin(int budget) const
{
    if (m_status != Status::Ongoing)
        return 0;
    if (m_live[size_t(m_toMove)][4] > 0)
        return 1;
    if (budget <= 0 || m_live[size_t(m_toMove)][3] == 0)
        return 0;
    return chainOfFours(12, budget);
}

void Gomoku::generateSearch(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    if (m_moves == 0) {
        out.push(Move(-1, (N / 2) * N + N / 2));
        return;
    }
    const int me = m_toMove;
    const int op = me ^ 1;
    // Five on the board next move: take it, or stop the opponent's.
    int cells[8];
    if (m_live[size_t(me)][4] > 0 && fiveCells(me, cells, 1) > 0) {
        out.push(Move(-1, cells[0]));
        return;
    }
    if (m_live[size_t(op)][4] > 0) {
        const int n = std::min(8, fiveCells(op, cells, 8));
        for (int i = 0; i < n; ++i)
            out.push(Move(-1, cells[i]));
        return;
    }
    // A four with two ends wins by force.
    bool danger = false;
    std::array<bool, kCells> relevant;
    if (m_live[size_t(me)][3] > 0)
        for (int c = 0; c < kCells; ++c)
            if (m_board[size_t(c)] < 0 && winsWithFour(c, me)) {
                out.push(Move(-1, c));
                return;
            }
    if (m_live[size_t(op)][3] > 0) {
        for (int c = 0; c < kCells; ++c) {
            if (m_board[size_t(c)] >= 0 || !winsWithFour(c, op))
                continue;
            if (!danger) {
                danger = true;
                relevant.fill(false);
            }
            relevant[size_t(c)] = true;
            for (int k = 0; k < T.cellWindowCount[size_t(c)]; ++k) {
                const int w = T.cellWindows[size_t(c)][size_t(k)];
                if (m_count[size_t(op)][size_t(w)] == 3 && m_count[size_t(me)][size_t(w)] == 0)
                    for (int x : T.windows[size_t(w)])
                        relevant[size_t(x)] = true;
            }
        }
    }

    struct Candidate {
        int cell;
        int score;
    };
    Candidate best[kMaxCandidates];
    int n = 0;
    const auto& mine = m_gain[size_t(me)];
    const auto& theirs = m_gain[size_t(op)];
    for (int c = 0; c < kCells; ++c) {
        if (m_board[size_t(c)] >= 0)
            continue;
        if (danger && !relevant[size_t(c)] && m_makesFour[size_t(me)][size_t(c)] == 0)
            continue; // only blocks and own fours help against an open three
        const int score = mine[size_t(c)] * 11 / 10 + theirs[size_t(c)];
        if (n == kMaxCandidates && score <= best[n - 1].score)
            continue;
        int j = n < kMaxCandidates ? n++ : n - 1;
        for (; j > 0 && best[j - 1].score < score; --j)
            best[j] = best[j - 1];
        best[j] = { c, score };
    }
    for (int i = 0; i < n; ++i)
        out.push(Move(-1, best[i].cell));
}

int Gomoku::orderScore(const Move& m) const
{
    return m_gain[size_t(m_toMove)][size_t(m.to)] * 11 / 10 + m_gain[size_t(m_toMove ^ 1)][size_t(m.to)];
}

int Gomoku::evaluate(int player) const
{
    // Live windows with one to four stones; the player to move is a tempo ahead, so the same
    // shape is worth more to them.
    static constexpr int kMine[5] = { 0, 2, 13, 60, 900 };
    static constexpr int kTheirs[5] = { 0, 2, 10, 36, 400 };
    const auto& a = m_live[size_t(m_toMove)];
    const auto& b = m_live[size_t(m_toMove ^ 1)];
    int score = 0;
    for (size_t i = 1; i < 5; ++i)
        score += a[i] * kMine[i] - b[i] * kTheirs[i];
    return player == m_toMove ? score : -score;
}

Move Gomoku::think(const Gomoku& s, const AiParams& params, const std::atomic<bool>* stop)
{
    // depth, ms, temperature, blunder %, seed, table bits, threads
    static constexpr SearchParams kLevels[kAiLevelCount] = {
        { 2, 500, 40, 8, 1, 14, 1 },
        { 4, 800, 14, 2, 1, 16, 1 },
        { 8, 1400, 0, 0, 1, 18, 1 },
        { 40, 3000, 0, 0, 1, 19, 1 },
        { 40, 5000, 0, 0, 1, 21, 8 },
    };
    static constexpr int kTactics[kAiLevelCount] = { 0, 10, 60, 150, 250 };
    const int level = clampLevel(params.level);
    if (s.moveCount() == 1) {
        // The first reply: next to the stone, on a random side, for some variety.
        const int row = s.lastMove() / N;
        const int col = s.lastMove() % N;
        std::vector<Move> near;
        for (int dr = -1; dr <= 1; ++dr)
            for (int dc = -1; dc <= 1; ++dc)
                if ((dr || dc) && row + dr >= 3 && row + dr < N - 3 && col + dc >= 3 && col + dc < N - 3)
                    near.push_back(Move(-1, (row + dr) * N + col + dc));
        if (!near.empty())
            return near[size_t(mix64(params.seed) % near.size())];
    }
    SearchParams search = makeParams(kLevels[level], params);
    search.tactics = kTactics[level];
    Searcher<Gomoku> searcher(search, stop);
    return searcher.run(s);
}

Analysis Gomoku::analyze(const Gomoku& s, int timeMs, const std::atomic<bool>* stop)
{
    return analyzeBySearch(s, 6, timeMs, 18, stop, {}, 60);
}

} // namespace plota
