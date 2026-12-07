#include "Gomoku.h"

#include "Search.h"

#include <vector>

namespace plota {

namespace {

constexpr int N = Gomoku::kSize;
constexpr int kWeight[6] = { 0, 2, 16, 130, 1600, 0 };
constexpr int kFiveGain = 100000;
constexpr int kMaxCandidates = 12;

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

const Tables& tables()
{
    static const Tables t;
    return t;
}

} // namespace

Gomoku::Gomoku()
{
    m_board.fill(-1);
    tables();
}

void Gomoku::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    for (int i = 0; i < kCells; ++i)
        if (m_board[i] < 0)
            out.push(Move(-1, i));
}

void Gomoku::cellPotential(int cell, int player, int& attack, int& defend) const
{
    const Tables& t = tables();
    attack = 0;
    defend = 0;
    const auto& mine = m_count[player];
    const auto& theirs = m_count[player ^ 1];
    for (int k = 0; k < t.cellWindowCount[cell]; ++k) {
        const int w = t.cellWindows[cell][k];
        const int a = mine[w];
        const int b = theirs[w];
        if (b == 0)
            attack += a == 4 ? kFiveGain : kWeight[a + 1] - kWeight[a];
        if (a == 0)
            defend += b == 4 ? kFiveGain : kWeight[b + 1] - kWeight[b];
    }
}

void Gomoku::generateSearch(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    if (m_moves == 0) {
        out.push(Move(-1, (N / 2) * N + N / 2));
        return;
    }

    std::array<bool, kCells> near {};
    for (int i = 0; i < kCells; ++i) {
        if (m_board[i] < 0)
            continue;
        const int r = i / N;
        const int c = i % N;
        for (int dr = -2; dr <= 2; ++dr) {
            for (int dc = -2; dc <= 2; ++dc) {
                const int rr = r + dr;
                const int cc = c + dc;
                if (rr < 0 || rr >= N || cc < 0 || cc >= N)
                    continue;
                const int j = rr * N + cc;
                if (m_board[j] < 0)
                    near[j] = true;
            }
        }
    }

    struct Candidate {
        int cell;
        int score;
        int attack;
        int defend;
    };
    std::vector<Candidate> cands;
    cands.reserve(96);
    bool winning = false;
    bool mustBlock = false;
    for (int i = 0; i < kCells; ++i) {
        if (!near[i])
            continue;
        int attack = 0, defend = 0;
        cellPotential(i, m_toMove, attack, defend);
        if (attack >= kFiveGain)
            winning = true;
        if (defend >= kFiveGain)
            mustBlock = true;
        cands.push_back({ i, attack * 11 / 10 + defend, attack, defend });
    }

    if (winning) {
        for (const auto& c : cands)
            if (c.attack >= kFiveGain) {
                out.push(Move(-1, c.cell));
                return;
            }
    }
    if (mustBlock) {
        for (const auto& c : cands)
            if (c.defend >= kFiveGain)
                out.push(Move(-1, c.cell));
        return;
    }

    std::stable_sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) {
        return a.score > b.score;
    });
    const int n = std::min<int>(int(cands.size()), kMaxCandidates);
    for (int i = 0; i < n; ++i)
        out.push(Move(-1, cands[i].cell));
}

void Gomoku::play(const Move& m)
{
    const Tables& t = tables();
    const int cell = m.to;
    const int p = m_toMove;
    const int q = p ^ 1;
    m_board[cell] = int8_t(p);
    m_hash ^= t.zobrist[cell][p];
    for (int k = 0; k < t.cellWindowCount[cell]; ++k) {
        const int w = t.cellWindows[cell][k];
        const int a = m_count[p][w];
        const int b = m_count[q][w];
        if (b == 0)
            m_sum[p] += kWeight[a + 1] - kWeight[a];
        else if (a == 0)
            m_sum[q] -= kWeight[b];
        m_count[p][w] = uint8_t(a + 1);
        if (a + 1 == 5 && m_status == Status::Ongoing) {
            m_status = Status::Win;
            m_winner = int8_t(p);
            for (int j = 0; j < 5; ++j)
                m_winLine[j] = t.windows[w][j];
        }
    }
    m_last = int16_t(cell);
    ++m_moves;
    if (m_status == Status::Ongoing && m_moves == kCells)
        m_status = Status::Draw;
    m_toMove = int8_t(q);
    m_hash ^= t.sideKey;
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

int Gomoku::evaluate(int player) const
{
    const int mine = m_sum[player];
    const int theirs = m_sum[player ^ 1];
    // The side to move is a tempo ahead: its threats are worth more.
    if (player == m_toMove)
        return mine * 6 / 5 - theirs;
    return mine - theirs * 6 / 5;
}

Move Gomoku::think(const Gomoku& s, const AiParams& params, const std::atomic<bool>* stop)
{
    static constexpr SearchParams kLevels[4] = {
        { 1, 500, 260, 6, 1, 14 },
        { 2, 800, 40, 0, 1, 16 },
        { 4, 1500, 0, 0, 1, 18 },
        { 10, 3000, 0, 0, 1, 19 },
    };
    Searcher<Gomoku> searcher(makeParams(kLevels[clampLevel(params.level)], params), stop);
    return searcher.run(s);
}

} // namespace plota
