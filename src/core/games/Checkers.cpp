#include "Checkers.h"

#include "Search.h"

namespace plota {

namespace {

constexpr uint64_t kNotA = 0xFEFEFEFEFEFEFEFEULL; // everything except column 0
constexpr uint64_t kNotH = 0x7F7F7F7F7F7F7F7FULL; // everything except column 7
constexpr uint64_t kTopRow = 0xFFULL;
constexpr uint64_t kBottomRow = 0xFFULL << 56;
constexpr int kStep[4] = { -9, -7, 7, 9 }; // up-left, up-right, down-left, down-right

// Moves every bit one diagonal step; bits that would leave the board disappear.
constexpr uint64_t shift(uint64_t b, int dir)
{
    switch (dir) {
    case 0: return (b >> 9) & kNotH;
    case 1: return (b >> 7) & kNotA;
    case 2: return (b << 7) & kNotH;
    default: return (b << 9) & kNotA;
    }
}

// Red men move up (directions 0 and 1), white men move down.
constexpr int firstDir(int player) { return player == 0 ? 0 : 2; }
constexpr uint64_t bitOf(int square) { return uint64_t(1) << square; }

struct Zobrist {
    std::array<std::array<uint64_t, 4>, 64> piece {}; // [square][player * 2 + king]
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

const Zobrist Z;

} // namespace

Checkers::Checkers()
{
    for (int sq = 0; sq < 64; ++sq) {
        if (!isDark(sq))
            continue;
        if (sq / 8 <= 2)
            m_men[1] |= bitOf(sq);
        else if (sq / 8 >= 5)
            m_men[0] |= bitOf(sq);
    }
    for (int p = 0; p < 2; ++p)
        for (uint64_t b = m_men[size_t(p)]; b; b &= b - 1)
            m_hash ^= Z.piece[size_t(lowestBit(b))][size_t(p * 2)];
    m_hash ^= Z.cont[0];
}

int Checkers::piece(int square) const
{
    const uint64_t b = bitOf(square);
    if (m_men[0] & b)
        return 1;
    if (m_kings[0] & b)
        return 2;
    if (m_men[1] & b)
        return -1;
    return (m_kings[1] & b) ? -2 : 0;
}

int Checkers::squareNumber(int square)
{
    if (square < 0 || square >= 64 || !isDark(square))
        return 0;
    return (square / 8) * 4 + (square % 8) / 2 + 1;
}

bool Checkers::canCapture(int player) const
{
    const uint64_t enemies = pieces(player ^ 1);
    const uint64_t empty = ~(pieces(0) | pieces(1));
    for (int d = 0; d < 4; ++d) {
        const bool forward = d / 2 == firstDir(player) / 2;
        const uint64_t movers = m_kings[size_t(player)] | (forward ? m_men[size_t(player)] : 0);
        if (shift(shift(movers, d) & enemies, d) & empty)
            return true;
    }
    return false;
}

bool Checkers::canJumpFrom(int square) const
{
    const int player = (pieces(0) & bitOf(square)) ? 0 : 1;
    const bool king = (m_kings[size_t(player)] & bitOf(square)) != 0;
    const uint64_t enemies = pieces(player ^ 1);
    const uint64_t empty = ~(pieces(0) | pieces(1));
    for (int d = 0; d < 4; ++d)
        if ((king || d / 2 == firstDir(player) / 2) && (shift(shift(bitOf(square), d) & enemies, d) & empty))
            return true;
    return false;
}

bool Checkers::canStep(int player) const
{
    const uint64_t empty = ~(pieces(0) | pieces(1));
    for (int d = 0; d < 4; ++d) {
        const bool forward = d / 2 == firstDir(player) / 2;
        if (shift(m_kings[size_t(player)] | (forward ? m_men[size_t(player)] : 0), d) & empty)
            return true;
    }
    return false;
}

void Checkers::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    const int me = m_toMove;
    const uint64_t enemies = pieces(me ^ 1);
    const uint64_t empty = ~(pieces(0) | pieces(1));
    const uint64_t only = m_continueFrom >= 0 ? bitOf(m_continueFrom) : ~uint64_t(0);
    for (int d = 0; d < 4; ++d) {
        const bool forward = d / 2 == firstDir(me) / 2;
        const uint64_t movers = (m_kings[size_t(me)] | (forward ? m_men[size_t(me)] : 0)) & only;
        for (uint64_t land = shift(shift(movers, d) & enemies, d) & empty; land; land &= land - 1) {
            const int to = lowestBit(land);
            out.push(Move(to - 2 * kStep[d], to, 1));
        }
    }
    if (!out.empty() || m_continueFrom >= 0)
        return;
    for (int d = 0; d < 4; ++d) {
        const bool forward = d / 2 == firstDir(me) / 2;
        const uint64_t movers = m_kings[size_t(me)] | (forward ? m_men[size_t(me)] : 0);
        for (uint64_t land = shift(movers, d) & empty; land; land &= land - 1) {
            const int to = lowestBit(land);
            out.push(Move(to - kStep[d], to, 0));
        }
    }
}

void Checkers::play(const Move& m)
{
    const size_t me = size_t(m_toMove);
    const size_t op = me ^ 1;
    const uint64_t from = bitOf(m.from);
    const uint64_t to = bitOf(m.to);
    const bool wasKing = (m_kings[me] & from) != 0;
    const bool capture = m.flag == 1;

    m_hash ^= Z.cont[size_t(m_continueFrom + 1)];
    m_hash ^= Z.piece[size_t(m.from)][me * 2 + (wasKing ? 1 : 0)];
    if (capture) {
        const int middle = (m.from + m.to) / 2;
        const uint64_t taken = bitOf(middle);
        m_hash ^= Z.piece[size_t(middle)][op * 2 + ((m_kings[op] & taken) ? 1 : 0)];
        m_men[op] &= ~taken;
        m_kings[op] &= ~taken;
    }
    const bool crowned = !wasKing && (to & (me == 0 ? kTopRow : kBottomRow));
    if (wasKing) {
        m_kings[me] = (m_kings[me] & ~from) | to;
    } else {
        m_men[me] &= ~from;
        (crowned ? m_kings[me] : m_men[me]) |= to;
    }
    m_hash ^= Z.piece[size_t(m.to)][me * 2 + (wasKing || crowned ? 1 : 0)];

    if (capture || !wasKing)
        m_noProgress = 0;
    else
        ++m_noProgress;

    if (capture && !crowned && canJumpFrom(m.to)) {
        m_continueFrom = int8_t(m.to);
    } else {
        m_continueFrom = -1;
        m_toMove ^= 1;
        m_hash ^= Z.side;
        if (!canStep(m_toMove) && !canCapture(m_toMove)) {
            m_status = Status::Win;
            m_winner = int8_t(m_toMove ^ 1);
        } else if (m_noProgress >= kNoProgressLimit) {
            m_status = Status::Draw;
        }
    }
    m_hash ^= Z.cont[size_t(m_continueFrom + 1)];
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

int Checkers::stage() const
{
    const int total = pieceCount(0) + pieceCount(1);
    return total >= 18 ? 0 : (total >= 10 ? 1 : 2);
}

void Checkers::features(std::array<int, kFeatures>& f) const
{
    constexpr uint64_t kCentre = 0x00003C3C3C3C0000ULL;
    constexpr uint64_t kSides = 0x8181818181818181ULL;
    f.fill(0);
    const uint64_t empty = ~(pieces(0) | pieces(1));
    for (int k = 0; k < 2; ++k) {
        const int p = k == 0 ? m_toMove : m_toMove ^ 1;
        const int sign = k == 0 ? 1 : -1;
        const uint64_t men = m_men[size_t(p)];
        const uint64_t kings = m_kings[size_t(p)];
        const uint64_t enemies = pieces(p ^ 1);
        f[0] += sign * popcount64(men);
        f[1] += sign * popcount64(kings);
        f[2] += sign * popcount64(men & (p == 0 ? kBottomRow : kTopRow)); // keeps the enemy from crowning
        int advance = 0;
        for (uint64_t b = men; b; b &= b - 1) {
            const int row = lowestBit(b) / 8;
            advance += p == 0 ? 7 - row : row;
        }
        f[3] += sign * advance;
        f[4] += sign * popcount64(men & kCentre);
        f[5] += sign * popcount64(men & kSides);
        int moves = 0;
        for (int d = 0; d < 4; ++d)
            moves += popcount64(shift(kings | (d / 2 == firstDir(p) / 2 ? men : 0), d) & empty);
        f[6] += sign * moves;
        // Men nobody can stop from crowning: no enemy piece in the cone ahead.
        const int a = firstDir(p);
        uint64_t blocked = enemies;
        for (int i = 0; i < 6; ++i)
            blocked |= shift(blocked, 3 - a) | shift(blocked, 2 - a);
        f[7] += sign * popcount64(men & ~blocked);
        f[8] += sign * popcount64(kings & kCentre);
        // Kings without a free square next to them.
        uint64_t mobile = 0;
        for (int d = 0; d < 4; ++d)
            mobile |= shift(empty, d);
        f[9] += sign * popcount64(kings & ~mobile);
    }
    const int total = pieceCount(0) + pieceCount(1);
    f[10] = (f[0] + f[1]) * (24 - total); // an extra piece counts more on an emptier board
    f[11] = 1;
}

int Checkers::evaluate(int player) const
{
    // Fitted to the results of self-play games, separately for three stages of the game.
    static constexpr int kWeights[3][kFeatures] = {
        { 1692, 1196, 64, -106, -32, 4, 43, 114, -200, -51, -16, -58 },
        { 1585, 1651, 169, -12, -119, -36, 30, -71, 48, -122, -56, -13 },
        { -479, -482, 114, 20, -70, -68, 14, -87, 135, -171, 84, -8 },
    };
    std::array<int, kFeatures> f;
    features(f);
    const auto& w = kWeights[stage()];
    int sum = 0;
    for (size_t i = 0; i < f.size(); ++i)
        sum += f[i] * w[i];
    int score = sum / 10;
    if (m_noProgress > 20)
        score = score * (110 - m_noProgress) / 90; // shuffling leads to a draw
    return player == m_toMove ? score : -score;
}

int Checkers::orderScore(const Move& m) const
{
    int s = 0;
    if (m.flag == 1)
        s += (m_kings[size_t(m_toMove ^ 1)] & bitOf((m.from + m.to) / 2)) ? 130 : 100;
    if ((m_men[size_t(m_toMove)] & bitOf(m.from)) && (bitOf(m.to) & (m_toMove == 0 ? kTopRow : kBottomRow)))
        s += 50;
    return s;
}

Move Checkers::think(const Checkers& s, const AiParams& params, const std::atomic<bool>* stop)
{
    // depth, ms, temperature, blunder %, seed, table bits, threads
    static constexpr SearchParams kLevels[kAiLevelCount] = {
        { 3, 500, 24, 8, 1, 16, 1 },
        { 8, 700, 5, 1, 1, 18, 1 },
        { 14, 1100, 0, 0, 1, 20, 1 },
        { 80, 2500, 0, 0, 1, 21, 1 },
        { 80, 4500, 0, 0, 1, 22, 8 },
    };
    Searcher<Checkers> searcher(makeParams(kLevels[clampLevel(params.level)], params), stop);
    return searcher.run(s);
}

Analysis Checkers::analyze(const Checkers& s, int timeMs, const std::atomic<bool>* stop)
{
    return analyzeBySearch(s, 14, timeMs, 18, stop);
}

} // namespace plota
