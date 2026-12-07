#include "Checkers.h"

#include "Search.h"

#include <cstdlib>

namespace plota {

namespace {

constexpr int kDirs[4][2] = { { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } }; // (dr, dc)

struct Zobrist {
    std::array<std::array<uint64_t, 4>, 64> piece {};
    std::array<uint64_t, 65> cont {};
    uint64_t side = 0;
    Zobrist()
    {
        SplitMix64 rng(0xC4EC4E55ULL);
        for (auto& p : piece)
            for (auto& v : p)
                v = rng.next();
        for (auto& v : cont)
            v = rng.next();
        side = rng.next();
    }
};

const Zobrist& zobrist()
{
    static const Zobrist z;
    return z;
}

int pieceIndex(int p)
{
    switch (p) {
    case 1: return 0;
    case 2: return 1;
    case -1: return 2;
    default: return 3;
    }
}

bool directionAllowed(int piece, int dir)
{
    if (Checkers::isKing(piece))
        return true;
    return piece > 0 ? kDirs[dir][0] < 0 : kDirs[dir][0] > 0;
}

} // namespace

Checkers::Checkers()
{
    m_board.fill(0);
    for (int sq = 0; sq < 64; ++sq) {
        if (!isDark(sq))
            continue;
        const int r = sq / 8;
        if (r <= 2)
            m_board[sq] = -1;
        else if (r >= 5)
            m_board[sq] = 1;
    }
}

int Checkers::squareNumber(int square)
{
    if (square < 0 || square >= 64 || !isDark(square))
        return 0;
    return (square / 8) * 4 + (square % 8) / 2 + 1;
}

int Checkers::pieceCount(int player) const
{
    int n = 0;
    for (int8_t p : m_board)
        if (p != 0 && ownerOf(p) == player)
            ++n;
    return n;
}

bool Checkers::addCaptures(int square, MoveList* out) const
{
    const int p = m_board[square];
    const int me = ownerOf(p);
    const int r = square / 8;
    const int c = square % 8;
    bool any = false;
    for (int d = 0; d < 4; ++d) {
        if (!directionAllowed(p, d))
            continue;
        const int lr = r + 2 * kDirs[d][0];
        const int lc = c + 2 * kDirs[d][1];
        if (lr < 0 || lr > 7 || lc < 0 || lc > 7)
            continue;
        const int mid = m_board[(r + kDirs[d][0]) * 8 + c + kDirs[d][1]];
        if (mid == 0 || ownerOf(mid) == me)
            continue;
        if (m_board[lr * 8 + lc] != 0)
            continue;
        if (!out)
            return true;
        any = true;
        out->push(Move(square, lr * 8 + lc, 1));
    }
    return any;
}

void Checkers::addSteps(int square, MoveList& out) const
{
    const int p = m_board[square];
    const int r = square / 8;
    const int c = square % 8;
    for (int d = 0; d < 4; ++d) {
        if (!directionAllowed(p, d))
            continue;
        const int tr = r + kDirs[d][0];
        const int tc = c + kDirs[d][1];
        if (tr < 0 || tr > 7 || tc < 0 || tc > 7)
            continue;
        if (m_board[tr * 8 + tc] == 0)
            out.push(Move(square, tr * 8 + tc, 0));
    }
}

void Checkers::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    if (m_continueFrom >= 0) {
        addCaptures(m_continueFrom, &out);
        return;
    }
    for (int sq = 0; sq < 64; ++sq)
        if (m_board[sq] != 0 && ownerOf(m_board[sq]) == m_toMove)
            addCaptures(sq, &out);
    if (!out.empty())
        return;
    for (int sq = 0; sq < 64; ++sq)
        if (m_board[sq] != 0 && ownerOf(m_board[sq]) == m_toMove)
            addSteps(sq, out);
}

bool Checkers::hasAnyMove() const
{
    if (m_continueFrom >= 0)
        return true;
    MoveList tmp;
    for (int sq = 0; sq < 64; ++sq) {
        if (m_board[sq] == 0 || ownerOf(m_board[sq]) != m_toMove)
            continue;
        if (addCaptures(sq, nullptr))
            return true;
        addSteps(sq, tmp);
        if (!tmp.empty())
            return true;
    }
    return false;
}

void Checkers::play(const Move& m)
{
    int p = m_board[m.from];
    const bool wasMan = !isKing(p);
    const bool capture = m.flag == 1;
    m_board[m.from] = 0;
    if (capture)
        m_board[(m.from + m.to) / 2] = 0;

    bool crowned = false;
    const int toRow = m.to / 8;
    if (p == 1 && toRow == 0) {
        p = 2;
        crowned = true;
    } else if (p == -1 && toRow == 7) {
        p = -2;
        crowned = true;
    }
    m_board[m.to] = int8_t(p);
    m_lastWasCapture = capture;

    if (capture || wasMan)
        m_noProgress = 0;
    else
        ++m_noProgress;

    if (capture && !crowned && addCaptures(m.to, nullptr)) {
        m_continueFrom = int8_t(m.to);
    } else {
        m_continueFrom = -1;
        m_toMove ^= 1;
    }

    if (!hasAnyMove()) {
        m_status = Status::Win;
        m_winner = int8_t(m_toMove ^ 1);
    } else if (m_noProgress >= kNoProgressLimit) {
        m_status = Status::Draw;
    }
}

QString Checkers::endReason() const
{
    if (m_status == Status::Win)
        return pieceCount(m_winner ^ 1) == 0 ? QStringLiteral("no_pieces") : QStringLiteral("no_moves");
    if (m_status == Status::Draw)
        return QStringLiteral("no_progress");
    return {};
}

QString Checkers::notation(const Move& m) const
{
    return QStringLiteral("%1%2%3")
        .arg(squareNumber(m.from))
        .arg(m.flag == 1 ? QLatin1Char('x') : QLatin1Char('-'))
        .arg(squareNumber(m.to));
}

int Checkers::evaluate(int player) const
{
    int sum[2] = { 0, 0 };
    int pieces[2] = { 0, 0 };
    for (int sq = 0; sq < 64; ++sq) {
        const int p = m_board[sq];
        if (p == 0)
            continue;
        const int o = ownerOf(p);
        const int r = sq / 8;
        const int c = sq % 8;
        int v;
        if (isKing(p)) {
            v = 165;
        } else {
            v = 100;
            const int advance = o == 0 ? 7 - r : r;
            v += advance * 4;
            if ((o == 0 && r == 7) || (o == 1 && r == 0))
                v += 10; // guarding the back row stops enemy crowning
        }
        if (c >= 2 && c <= 5 && r >= 2 && r <= 5)
            v += 5;
        if (c == 0 || c == 7)
            v -= 3;
        sum[o] += v;
        ++pieces[o];
    }
    int score = sum[player] - sum[player ^ 1];
    const int total = pieces[0] + pieces[1];
    // When ahead, simplify; when behind, avoid trades.
    if (score > 0)
        score += (24 - total) * 3;
    else if (score < 0)
        score -= (24 - total) * 3;
    return score;
}

int Checkers::orderScore(const Move& m) const
{
    int s = 0;
    if (m.flag == 1)
        s += 100;
    const int p = m_board[m.from];
    if ((p == 1 && m.to / 8 == 0) || (p == -1 && m.to / 8 == 7))
        s += 50;
    return s;
}

uint64_t Checkers::hash() const
{
    const Zobrist& z = zobrist();
    uint64_t h = 0;
    for (int sq = 0; sq < 64; ++sq)
        if (m_board[sq] != 0)
            h ^= z.piece[sq][pieceIndex(m_board[sq])];
    if (m_toMove)
        h ^= z.side;
    h ^= z.cont[m_continueFrom + 1];
    return h;
}

Move Checkers::think(const Checkers& s, const AiParams& params, const std::atomic<bool>* stop)
{
    static constexpr SearchParams kLevels[4] = {
        { 2, 500, 45, 15, 1, 16 },
        { 4, 700, 12, 3, 1, 18 },
        { 10, 1100, 0, 0, 1, 20 },
        { 30, 2500, 0, 0, 1, 21 },
    };
    Searcher<Checkers> searcher(makeParams(kLevels[clampLevel(params.level)], params), stop);
    return searcher.run(s);
}

} // namespace plota
