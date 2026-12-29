#include "UltimateTicTacToe.h"

#include "Search.h"

namespace plota {

namespace {

constexpr int kLines[8][3] = {
    { 0, 1, 2 }, { 3, 4, 5 }, { 6, 7, 8 }, { 0, 3, 6 }, { 1, 4, 7 }, { 2, 5, 8 }, { 0, 4, 8 }, { 2, 4, 6 },
};
constexpr uint16_t kFull = 0x1FF;

struct Tables {
    std::array<bool, 512> wins {};
    // Chance (0..1) that a player ends up winning a small board when both sides fill it at random,
    // indexed by [own stones][enemy stones]. A good measure of how promising a board is.
    std::vector<std::array<float, 512>> chance;
    std::array<std::array<uint64_t, 81>, 2> stone {};
    std::array<uint64_t, 10> next {};
    uint64_t side = 0;

    Tables()
        : chance(512)
    {
        for (int mask = 0; mask < 512; ++mask)
            for (const auto& l : kLines)
                if ((mask >> l[0]) & (mask >> l[1]) & (mask >> l[2]) & 1)
                    wins[size_t(mask)] = true;
        // Fuller boards first, so every successor is already known.
        for (int stones = 9; stones >= 0; --stones) {
            for (int own = 0; own < 512; ++own) {
                for (int enemy = 0; enemy < 512; ++enemy) {
                    if ((own & enemy) || popcount64(uint64_t(own | enemy)) != stones)
                        continue;
                    float value = 0.0f;
                    if (wins[size_t(own)]) {
                        value = 1.0f;
                    } else if (!wins[size_t(enemy)] && stones < 9) {
                        for (int c = 0; c < 9; ++c)
                            if (!(((own | enemy) >> c) & 1))
                                value += chance[size_t(own | (1 << c))][size_t(enemy)] + chance[size_t(own)][size_t(enemy | (1 << c))];
                        value /= float(2 * (9 - stones));
                    }
                    chance[size_t(own)][size_t(enemy)] = value;
                }
            }
        }
        SplitMix64 rng(0x0719A7E777ULL);
        for (auto& p : stone)
            for (auto& v : p)
                v = rng.next();
        for (auto& v : next)
            v = rng.next();
        side = rng.next();
    }
};

const Tables& tables()
{
    static const Tables t;
    return t;
}

} // namespace

int UltimateTicTacToe::cell(int index) const
{
    const int board = index / 9;
    const int bit = 1 << (index % 9);
    if (m_small[0][size_t(board)] & bit)
        return 0;
    return (m_small[1][size_t(board)] & bit) ? 1 : -1;
}

int UltimateTicTacToe::boardWinner(int board) const
{
    const int bit = 1 << board;
    if (m_won[0] & bit)
        return 0;
    if (m_won[1] & bit)
        return 1;
    return (m_drawn & bit) ? 2 : -1;
}

bool UltimateTicTacToe::isBoardPlayable(int board) const
{
    return m_status == Status::Ongoing && boardWinner(board) < 0 && (m_next < 0 || m_next == board);
}

void UltimateTicTacToe::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    for (int b = 0; b < 9; ++b) {
        if (!isBoardPlayable(b))
            continue;
        const int taken = m_small[0][size_t(b)] | m_small[1][size_t(b)];
        for (int c = 0; c < 9; ++c)
            if (!((taken >> c) & 1))
                out.push(Move(-1, b * 9 + c));
    }
}

void UltimateTicTacToe::play(const Move& m)
{
    const Tables& t = tables();
    const int board = m.to / 9;
    const int cell = m.to % 9;
    const size_t me = size_t(m_toMove);
    m_hash ^= t.next[size_t(m_next + 1)] ^ t.stone[me][size_t(m.to)] ^ t.side;
    m_small[me][size_t(board)] = uint16_t(m_small[me][size_t(board)] | (1 << cell));
    if (t.wins[m_small[me][size_t(board)]]) {
        m_won[me] = uint16_t(m_won[me] | (1 << board));
        for (const auto& l : kLines) {
            if ((m_won[me] >> l[0]) & (m_won[me] >> l[1]) & (m_won[me] >> l[2]) & 1) {
                m_status = Status::Win;
                m_winner = int8_t(me);
                m_winLine = { l[0], l[1], l[2] };
                break;
            }
        }
    } else if ((m_small[0][size_t(board)] | m_small[1][size_t(board)]) == kFull) {
        m_drawn = uint16_t(m_drawn | (1 << board));
    }
    const int finished = m_won[0] | m_won[1] | m_drawn;
    if (m_status == Status::Ongoing && finished == kFull) {
        const int a = boardsWon(0);
        const int b = boardsWon(1);
        m_byCount = true;
        if (a == b) {
            m_status = Status::Draw;
        } else {
            m_status = Status::Win;
            m_winner = a > b ? 0 : 1;
        }
    }
    m_next = int8_t((finished >> cell) & 1 ? -1 : cell);
    m_hash ^= t.next[size_t(m_next + 1)];
    m_last = m.to;
    m_toMove ^= 1;
}

QString UltimateTicTacToe::endReason() const
{
    if (m_status == Status::Win)
        return m_byCount ? QStringLiteral("most_boards") : QStringLiteral("three_boards");
    if (m_status == Status::Draw)
        return QStringLiteral("equal_boards");
    return {};
}

QString UltimateTicTacToe::notation(const Move& m) const
{
    // Column a-i and row 1-9 (from the bottom) on the whole 9x9 grid.
    const int col = (m.to / 9 % 3) * 3 + m.to % 9 % 3;
    const int row = (m.to / 9 / 3) * 3 + m.to % 9 / 3;
    QString text = QStringLiteral("%1%2").arg(QChar(u'a' + col)).arg(9 - row);
    if (isNoisy(m))
        text += QLatin1Char('+'); // wins the small board
    return text;
}

bool UltimateTicTacToe::isNoisy(const Move& m) const
{
    return tables().wins[size_t(m_small[size_t(m_toMove)][size_t(m.to / 9)] | (1 << (m.to % 9)))];
}

int UltimateTicTacToe::evaluate(int player) const
{
    static constexpr float kBoardWeight[9] = { 3, 2, 3, 2, 4, 2, 3, 2, 3 };
    const Tables& t = tables();
    float mine[9];
    float theirs[9];
    for (int b = 0; b < 9; ++b) {
        const int owner = boardWinner(b);
        if (owner >= 0) {
            mine[b] = owner == player ? 1.0f : 0.0f;
            theirs[b] = owner == (player ^ 1) ? 1.0f : 0.0f;
        } else {
            const auto& own = m_small[size_t(player)][size_t(b)];
            const auto& enemy = m_small[size_t(player ^ 1)][size_t(b)];
            mine[b] = t.chance[own][enemy];
            theirs[b] = t.chance[enemy][own];
        }
    }
    float score = 0.0f;
    for (const auto& l : kLines)
        score += mine[l[0]] * mine[l[1]] * mine[l[2]] - theirs[l[0]] * theirs[l[1]] * theirs[l[2]];
    score *= 420.0f;
    for (int b = 0; b < 9; ++b)
        score += (mine[b] - theirs[b]) * kBoardWeight[b] * 9.0f;
    int value = int(score);
    // Being free to choose any board is an advantage for the player to move.
    const int tempo = m_next < 0 ? 34 : 8;
    value += player == m_toMove ? tempo : -tempo;
    return value;
}

int UltimateTicTacToe::orderScore(const Move& m) const
{
    const Tables& t = tables();
    const int board = m.to / 9;
    const int cell = m.to % 9;
    const int own = m_small[size_t(m_toMove)][size_t(board)];
    const int enemy = m_small[size_t(m_toMove ^ 1)][size_t(board)];
    int s = int((t.chance[size_t(own | (1 << cell))][size_t(enemy)] - t.chance[size_t(own)][size_t(enemy)]) * 9000.0f);
    if (t.wins[size_t(own | (1 << cell))])
        s += 9000;
    const int finished = m_won[0] | m_won[1] | m_drawn;
    if ((finished >> cell) & 1)
        s -= 5000; // sends the opponent anywhere
    else if (t.chance[m_small[size_t(m_toMove ^ 1)][size_t(cell)]][m_small[size_t(m_toMove)][size_t(cell)]] > 0.62f)
        s -= 2500; // sends them to a board they are about to win
    return s;
}

Move UltimateTicTacToe::think(const UltimateTicTacToe& s, const AiParams& params, const std::atomic<bool>* stop)
{
    // depth, ms, temperature, blunder %, seed, table bits, threads
    static constexpr SearchParams kLevels[kAiLevelCount] = {
        { 2, 400, 45, 9, 1, 14, 1 },
        { 5, 600, 10, 2, 1, 16, 1 },
        { 8, 1000, 0, 0, 1, 19, 1 },
        { 80, 2400, 0, 0, 1, 21, 1 },
        { 80, 4500, 0, 0, 1, 22, 8 },
    };
    const int level = clampLevel(params.level);
    if (s.lastMove() < 0) // an empty board: any opening will do, prefer the middle board
        return Move(-1, 4 * 9 + int(mix64(params.seed) % 9));
    Searcher<UltimateTicTacToe> searcher(makeParams(kLevels[level], params), stop);
    return searcher.run(s);
}

Analysis UltimateTicTacToe::analyze(const UltimateTicTacToe& s, int timeMs, const std::atomic<bool>* stop)
{
    return analyzeBySearch(s, 10, timeMs, 18, stop);
}

} // namespace plota
