#include "Mancala.h"

#include "Search.h"

namespace plota {

Mancala::Mancala()
{
    for (int i = 0; i < kPits; ++i)
        m_pits[i] = (i == 6 || i == 13) ? 0 : kSeedsPerPit;
}

std::vector<int> Mancala::sowPath(int pit) const
{
    std::vector<int> path;
    const int player = pit < 6 ? 0 : 1;
    const int skip = storeOf(player ^ 1);
    int seedsLeft = m_pits[pit];
    int idx = pit;
    while (seedsLeft > 0) {
        idx = (idx + 1) % kPits;
        if (idx == skip)
            continue;
        path.push_back(idx);
        --seedsLeft;
    }
    return path;
}

void Mancala::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    const int first = firstPit(m_toMove);
    for (int i = first; i < first + 6; ++i)
        if (m_pits[i] > 0)
            out.push(Move(-1, i));
}

void Mancala::play(const Move& m)
{
    const int me = m_toMove;
    const int myStore = storeOf(me);
    const int theirStore = storeOf(me ^ 1);
    int seedsLeft = m_pits[m.to];
    m_pits[m.to] = 0;
    int idx = m.to;
    while (seedsLeft > 0) {
        idx = (idx + 1) % kPits;
        if (idx == theirStore)
            continue;
        ++m_pits[idx];
        --seedsLeft;
    }

    m_extraTurn = idx == myStore;
    m_lastCapture = -1;
    const int first = firstPit(me);
    if (!m_extraTurn && idx >= first && idx < first + 6 && m_pits[idx] == 1) {
        const int opp = opposite(idx);
        if (m_pits[opp] > 0) {
            m_pits[myStore] = int8_t(m_pits[myStore] + m_pits[opp] + 1);
            m_pits[opp] = 0;
            m_pits[idx] = 0;
            m_lastCapture = int8_t(opp);
        }
    }

    int side0 = 0, side1 = 0;
    for (int i = 0; i < 6; ++i) {
        side0 += m_pits[i];
        side1 += m_pits[7 + i];
    }
    if (side0 == 0 || side1 == 0) {
        for (int i = 0; i < 6; ++i) {
            m_pits[i] = 0;
            m_pits[7 + i] = 0;
        }
        m_pits[6] = int8_t(m_pits[6] + side0);
        m_pits[13] = int8_t(m_pits[13] + side1);
        if (m_pits[6] == m_pits[13]) {
            m_status = Status::Draw;
        } else {
            m_status = Status::Win;
            m_winner = m_pits[6] > m_pits[13] ? 0 : 1;
        }
    }
    if (!m_extraTurn || m_status != Status::Ongoing)
        m_toMove = int8_t(me ^ 1);
}

QString Mancala::endReason() const
{
    if (m_status == Status::Win)
        return QStringLiteral("most_seeds");
    if (m_status == Status::Draw)
        return QStringLiteral("equal_seeds");
    return {};
}

QString Mancala::notation(const Move& m) const
{
    const int local = m.to < 6 ? m.to : m.to - 7;
    QString text = QString::number(local + 1);
    Mancala next = *this;
    next.play(m);
    if (next.m_extraTurn)
        text += QLatin1Char('+');
    if (next.m_lastCapture >= 0)
        text += QLatin1Char('x');
    return text;
}

int Mancala::evaluate(int player) const
{
    const int mineStore = m_pits[storeOf(player)];
    const int theirStore = m_pits[storeOf(player ^ 1)];
    int mineSide = 0, theirSide = 0;
    const int mf = firstPit(player);
    const int tf = firstPit(player ^ 1);
    for (int i = 0; i < 6; ++i) {
        mineSide += m_pits[mf + i];
        theirSide += m_pits[tf + i];
    }
    return (mineStore - theirStore) * 100 + (mineSide - theirSide) * 20;
}

int Mancala::orderScore(const Move& m) const
{
    const int me = m_toMove;
    const int distance = storeOf(me) - m.to;
    const int seeds = m_pits[m.to];
    if (seeds == distance)
        return 100; // extra turn
    const int landing = m.to + seeds;
    const int first = firstPit(me);
    if (seeds < 13 && landing < first + 6 && m_pits[landing] == 0 && m_pits[opposite(landing)] > 0)
        return 50 + m_pits[opposite(landing)];
    return 0;
}

uint64_t Mancala::hash() const
{
    uint64_t h = 0xCBF29CE484222325ULL;
    for (int8_t v : m_pits) {
        h ^= uint64_t(uint8_t(v));
        h *= 0x100000001B3ULL;
    }
    return mix64(h ^ uint64_t(m_toMove));
}

Move Mancala::think(const Mancala& s, const AiParams& params, const std::atomic<bool>* stop)
{
    static constexpr SearchParams kLevels[4] = {
        { 1, 400, 260, 20, 1, 14 },
        { 4, 600, 60, 4, 1, 16 },
        { 10, 1000, 0, 0, 1, 19 },
        { 24, 2200, 0, 0, 1, 20 },
    };
    Searcher<Mancala> searcher(makeParams(kLevels[clampLevel(params.level)], params), stop);
    return searcher.run(s);
}

} // namespace plota
