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

int Mancala::stage() const
{
    const int left = 48 - m_pits[6] - m_pits[13];
    return left >= 32 ? 0 : (left >= 16 ? 1 : 2);
}

void Mancala::features(std::array<int, kFeatures>& f) const
{
    f.fill(0);
    for (int k = 0; k < 2; ++k) {
        const int p = k == 0 ? m_toMove : m_toMove ^ 1;
        const int sign = k == 0 ? 1 : -1;
        const int first = firstPit(p);
        const int store = storeOf(p);
        f[0] += sign * m_pits[size_t(store)];
        int side = 0;
        int extra = 0;
        int capture = 0;
        int empty = 0;
        for (int i = 0; i < 6; ++i) {
            const int pit = first + i;
            const int seeds = m_pits[size_t(pit)];
            side += seeds;
            if (seeds == 0) {
                ++empty;
                continue;
            }
            const int distance = store - pit;
            if (seeds == distance)
                ++extra; // the last seed lands in the store: move again
            const int landing = pit + seeds;
            if (seeds < distance && m_pits[size_t(landing)] == 0)
                capture = std::max<int>(capture, m_pits[size_t(opposite(landing))]);
        }
        f[1] += sign * side;
        f[2] += sign * extra;
        f[k == 0 ? 3 : 4] = capture; // the player to move strikes first
        f[5] += sign * empty;
        f[6] += sign * (m_pits[size_t(first)] + m_pits[size_t(first + 1)]);     // seeds kept at home
        f[7] += sign * (m_pits[size_t(first + 4)] + m_pits[size_t(first + 5)]); // seeds about to leave
    }
    f[8] = 1;
}

int Mancala::evaluate(int player) const
{
    // Fitted to the results of self-play games, separately for three stages of the game.
    static constexpr int kWeights[3][kFeatures] = {
        { 418, -46, 534, 249, -111, -78, 42, 144, 581 },
        { 353, 54, 305, 437, -194, -504, 103, 21, 128 },
        { 380, 176, 141, 495, -127, -395, 90, -106, -65 },
    };
    std::array<int, kFeatures> f;
    features(f);
    const auto& w = kWeights[stage()];
    int sum = 0;
    for (size_t i = 0; i < f.size(); ++i)
        sum += f[i] * w[i];
    const int score = sum / 10;
    return player == m_toMove ? score : -score;
}

bool Mancala::knownMargin(int& margin) const
{
    // More than half of the seeds in one store: the result is certain.
    const int mine = m_pits[size_t(storeOf(m_toMove))];
    const int theirs = m_pits[size_t(storeOf(m_toMove ^ 1))];
    if (m_status != Status::Ongoing || (mine <= 24 && theirs <= 24))
        return false;
    margin = mine > 24 ? mine : -theirs;
    return true;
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
    static constexpr SearchParams kLevels[kAiLevelCount] = {
        { 1, 400, 60, 12, 1, 14, 1 },
        { 5, 600, 18, 3, 1, 16, 1 },
        { 12, 1000, 0, 0, 1, 20, 1 },
        { 100, 2200, 0, 0, 1, 22, 1 },
        { 100, 4500, 0, 0, 1, 23, 8 },
    };
    Searcher<Mancala> searcher(makeParams(kLevels[clampLevel(params.level)], params), stop);
    return searcher.run(s);
}

Analysis Mancala::analyze(const Mancala& s, int timeMs, const std::atomic<bool>* stop)
{
    return analyzeBySearch(s, 16, timeMs, 18, stop);
}

} // namespace plota
