#include "TicTacToe.h"

#include "Search.h"

namespace plota {

namespace {
constexpr int kLines[8][3] = {
    { 0, 1, 2 }, { 3, 4, 5 }, { 6, 7, 8 }, // rows
    { 0, 3, 6 }, { 1, 4, 7 }, { 2, 5, 8 }, // columns
    { 0, 4, 8 }, { 2, 4, 6 },              // diagonals
};
}

TicTacToe::TicTacToe()
{
    m_cells.fill(-1);
}

void TicTacToe::generate(MoveList& out) const
{
    if (m_status != Status::Ongoing)
        return;
    for (int i = 0; i < 9; ++i)
        if (m_cells[i] < 0)
            out.push(Move(-1, i));
}

void TicTacToe::play(const Move& m)
{
    m_cells[m.to] = m_toMove;
    ++m_moves;
    for (const auto& line : kLines) {
        if (m_cells[line[0]] == m_toMove && m_cells[line[1]] == m_toMove && m_cells[line[2]] == m_toMove) {
            m_status = Status::Win;
            m_winner = m_toMove;
            m_winLine = { line[0], line[1], line[2] };
            break;
        }
    }
    if (m_status == Status::Ongoing && m_moves == 9)
        m_status = Status::Draw;
    m_toMove ^= 1;
}

QString TicTacToe::endReason() const
{
    if (m_status == Status::Win)
        return QStringLiteral("three_in_row");
    if (m_status == Status::Draw)
        return QStringLiteral("board_full");
    return {};
}

QString TicTacToe::notation(const Move& m) const
{
    const int row = m.to / 3;
    const int col = m.to % 3;
    return QStringLiteral("%1%2").arg(QChar(u'A' + col)).arg(3 - row);
}

int TicTacToe::evaluate(int player) const
{
    // Count lines that are still winnable; good enough for shallow searches.
    int score = 0;
    for (const auto& line : kLines) {
        int mine = 0, theirs = 0;
        for (int c : line) {
            if (m_cells[c] == player)
                ++mine;
            else if (m_cells[c] >= 0)
                ++theirs;
        }
        if (theirs == 0)
            score += mine * mine;
        else if (mine == 0)
            score -= theirs * theirs;
    }
    return score;
}

int TicTacToe::orderScore(const Move& m) const
{
    static constexpr int kPref[9] = { 3, 2, 3, 2, 4, 2, 3, 2, 3 };
    return kPref[m.to];
}

uint64_t TicTacToe::hash() const
{
    uint64_t key = 0;
    for (int i = 0; i < 9; ++i)
        key = key * 3 + uint64_t(m_cells[i] + 1);
    return mix64(key * 2 + uint64_t(m_toMove));
}

Move TicTacToe::think(const TicTacToe& s, const AiParams& params, const std::atomic<bool>* stop)
{
    static constexpr SearchParams kLevels[kAiLevelCount] = {
        { 1, 400, 2, 25, 1, 10, 1 },
        { 3, 400, 1, 6, 1, 10, 1 },
        { 9, 800, 0, 0, 1, 12, 1 },
        { 9, 800, 0, 0, 1, 12, 1 },
        { 9, 800, 0, 0, 1, 12, 1 },
    };
    Searcher<TicTacToe> searcher(makeParams(kLevels[clampLevel(params.level)], params), stop);
    return searcher.run(s);
}

Analysis TicTacToe::analyze(const TicTacToe& s, int timeMs, const std::atomic<bool>* stop)
{
    return analyzeBySearch(s, 9, timeMs, 12, stop);
}

} // namespace plota
