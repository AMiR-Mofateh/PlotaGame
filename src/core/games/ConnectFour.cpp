#include "ConnectFour.h"

#include "Search.h"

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

Move ConnectFour::think(const ConnectFour& s, const AiParams& params, const std::atomic<bool>* stop)
{
    static constexpr SearchParams kLevels[4] = {
        { 2, 500, 25, 20, 1, 16 },
        { 4, 600, 6, 4, 1, 18 },
        { 10, 900, 0, 0, 1, 20 },
        { 30, 2200, 0, 0, 1, 21 },
    };
    Searcher<ConnectFour> searcher(makeParams(kLevels[clampLevel(params.level)], params), stop);
    return searcher.run(s);
}

} // namespace plota
