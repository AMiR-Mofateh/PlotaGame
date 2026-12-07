#include "Othello.h"

#include "Search.h"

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

constexpr int kWeights[64] = {
    100, -20, 10, 5, 5, 10, -20, 100,
    -20, -50, -2, -2, -2, -2, -50, -20,
    10, -2, 1, 1, 1, 1, -2, 10,
    5, -2, 1, 0, 0, 1, -2, 5,
    5, -2, 1, 0, 0, 1, -2, 5,
    10, -2, 1, 1, 1, 1, -2, 10,
    -20, -50, -2, -2, -2, -2, -50, -20,
    100, -20, 10, 5, 5, 10, -20, 100,
};

// Corner -> squares whose penalty disappears once the corner is taken.
constexpr int kCorners[4][4] = {
    { 0, 1, 8, 9 },
    { 7, 6, 15, 14 },
    { 56, 57, 48, 49 },
    { 63, 62, 55, 54 },
};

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
    const uint64_t me = m_bits[player];
    const uint64_t op = m_bits[player ^ 1];
    const uint64_t empty = ~(me | op);
    uint64_t moves = 0;
    for (int dir = 0; dir < 8; ++dir) {
        uint64_t x = shiftDir(me, dir) & op;
        x |= shiftDir(x, dir) & op;
        x |= shiftDir(x, dir) & op;
        x |= shiftDir(x, dir) & op;
        x |= shiftDir(x, dir) & op;
        x |= shiftDir(x, dir) & op;
        moves |= shiftDir(x, dir) & empty;
    }
    return moves;
}

uint64_t Othello::flipsFor(int square, int player) const
{
    const uint64_t me = m_bits[player];
    const uint64_t op = m_bits[player ^ 1];
    const uint64_t start = uint64_t(1) << square;
    if ((me | op) & start)
        return 0;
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
    const uint64_t me = m_bits[player];
    const uint64_t op = m_bits[player ^ 1];
    const uint64_t occupied = me | op;
    const int empties = 64 - popcount64(occupied);

    int positional = 0;
    uint64_t b = me;
    while (b) {
        positional += kWeights[lowestBit(b)];
        b &= b - 1;
    }
    b = op;
    while (b) {
        positional -= kWeights[lowestBit(b)];
        b &= b - 1;
    }
    // Squares next to an occupied corner are no longer dangerous.
    for (const auto& corner : kCorners) {
        if (!(occupied & (uint64_t(1) << corner[0])))
            continue;
        for (int k = 1; k < 4; ++k) {
            const uint64_t bit = uint64_t(1) << corner[k];
            const int w = kWeights[corner[k]];
            if (me & bit)
                positional += 8 - w;
            else if (op & bit)
                positional -= 8 - w;
        }
    }

    const int mobility = popcount64(legalMask(player)) - popcount64(legalMask(player ^ 1));
    int score = positional + mobility * 8;
    if (empties <= 12)
        score += (popcount64(me) - popcount64(op)) * (16 - empties);
    return score;
}

int Othello::orderScore(const Move& m) const
{
    return kWeights[m.to];
}

uint64_t Othello::hash() const
{
    return mix64(m_bits[0] * 0x9E3779B97F4A7C15ULL ^ mix64(m_bits[1] + uint64_t(m_toMove)));
}

Move Othello::think(const Othello& s, const AiParams& params, const std::atomic<bool>* stop)
{
    static constexpr SearchParams kLevels[4] = {
        { 1, 400, 45, 15, 1, 14 },
        { 3, 600, 10, 3, 1, 16 },
        { 8, 1000, 0, 0, 1, 19 },
        { 20, 2400, 0, 0, 1, 20 },
    };
    Searcher<Othello> searcher(makeParams(kLevels[clampLevel(params.level)], params), stop);
    return searcher.run(s);
}

} // namespace plota
