#include "Minesweeper.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <utility>

namespace plota {

namespace {

constexpr MinesweeperLevel kLevels[kMinesweeperLevels] = {
    { "beginner", 9, 9, 10 },
    { "intermediate", 16, 16, 40 },
    { "expert", 30, 16, 99 },
};

uint64_t nextRandom(uint64_t& state)
{
    uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// Deduction engine over a partially known field. Cells are -1 (unknown), 0 (safe) or 1 (mine);
// revealed cells carry their number and act as constraints. Every rule is sound, so anything it
// concludes is guaranteed by the visible information.
class Solver {
public:
    Solver(int cols, int rows, int mines, const std::vector<std::array<int16_t, 8>>& nb, const std::vector<uint8_t>& nbCount)
        : known(size_t(cols * rows), -1)
        , number(size_t(cols * rows), -1)
        , unknownCount(cols * rows)
        , m_cols(cols)
        , m_rows(rows)
        , m_mines(mines)
        , m_nb(nb)
        , m_nbCount(nbCount)
    {
    }

    bool set(int cell, int8_t value)
    {
        if (known[cell] != -1)
            return false;
        known[cell] = value;
        --unknownCount;
        if (value == 1)
            ++knownMines;
        return true;
    }

    void solve()
    {
        for (;;) {
            collectConstraints();
            if (singles())
                continue;
            if (pairs())
                continue;
            if (global())
                continue;
            break;
        }
    }

    std::vector<int8_t> known;
    std::vector<int8_t> number;
    int knownMines = 0;
    int unknownCount = 0;

    int unknownAround(int c, int16_t* out, int& remaining) const
    {
        int n = 0;
        int mines = 0;
        for (int k = 0; k < m_nbCount[c]; ++k) {
            const int x = m_nb[c][k];
            if (known[x] == -1)
                out[n++] = int16_t(x);
            else if (known[x] == 1)
                ++mines;
        }
        remaining = number[c] - mines;
        return n;
    }

private:
    void collectConstraints()
    {
        m_constraints.clear();
        const int cells = m_cols * m_rows;
        for (int c = 0; c < cells; ++c) {
            if (number[c] < 0)
                continue;
            for (int k = 0; k < m_nbCount[c]; ++k) {
                if (known[m_nb[c][k]] == -1) {
                    m_constraints.push_back(c);
                    break;
                }
            }
        }
    }

    bool singles()
    {
        bool progress = false;
        for (int c : m_constraints) {
            int16_t u[8];
            int remaining = 0;
            const int n = unknownAround(c, u, remaining);
            if (n == 0)
                continue;
            if (remaining == 0) {
                for (int i = 0; i < n; ++i)
                    progress |= set(u[i], 0);
            } else if (remaining == n) {
                for (int i = 0; i < n; ++i)
                    progress |= set(u[i], 1);
            }
        }
        return progress;
    }

    bool pairs()
    {
        bool progress = false;
        for (int a : m_constraints) {
            int16_t ua[8];
            int ra = 0;
            const int na = unknownAround(a, ua, ra);
            if (na == 0)
                continue;
            const int ac = a % m_cols;
            const int ar = a / m_cols;
            for (int dr = -2; dr <= 2; ++dr) {
                for (int dc = -2; dc <= 2; ++dc) {
                    if (dr == 0 && dc == 0)
                        continue;
                    const int bc = ac + dc;
                    const int br = ar + dr;
                    if (bc < 0 || br < 0 || bc >= m_cols || br >= m_rows)
                        continue;
                    const int b = br * m_cols + bc;
                    if (number[b] < 0)
                        continue;
                    int16_t ub[8];
                    int rb = 0;
                    const int nbn = unknownAround(b, ub, rb);
                    if (nbn == 0)
                        continue;
                    int16_t onlyA[8];
                    int16_t onlyB[8];
                    int nA = 0;
                    int nB = 0;
                    int common = 0;
                    for (int i = 0; i < na; ++i) {
                        if (std::find(ub, ub + nbn, ua[i]) != ub + nbn)
                            ++common;
                        else
                            onlyA[nA++] = ua[i];
                    }
                    if (common == 0)
                        continue;
                    for (int j = 0; j < nbn; ++j)
                        if (std::find(ua, ua + na, ub[j]) == ua + na)
                            onlyB[nB++] = ub[j];
                    if (nA + nB == 0)
                        continue;
                    // mines(onlyB) - mines(onlyA) = rb - ra
                    const int d = rb - ra;
                    if (d == nB) {
                        for (int i = 0; i < nB; ++i)
                            progress |= set(onlyB[i], 1);
                        for (int i = 0; i < nA; ++i)
                            progress |= set(onlyA[i], 0);
                    } else if (-d == nA) {
                        for (int i = 0; i < nA; ++i)
                            progress |= set(onlyA[i], 1);
                        for (int i = 0; i < nB; ++i)
                            progress |= set(onlyB[i], 0);
                    }
                }
            }
        }
        return progress;
    }

    bool global()
    {
        if (unknownCount == 0)
            return false;
        const int remaining = m_mines - knownMines;
        if (remaining != 0 && remaining != unknownCount)
            return false;
        const int8_t value = remaining == 0 ? 0 : 1;
        bool progress = false;
        const int cells = m_cols * m_rows;
        for (int c = 0; c < cells; ++c)
            if (known[c] == -1)
                progress |= set(c, value);
        return progress;
    }

    int m_cols;
    int m_rows;
    int m_mines;
    const std::vector<std::array<int16_t, 8>>& m_nb;
    const std::vector<uint8_t>& m_nbCount;
    std::vector<int> m_constraints;
};

} // namespace

const MinesweeperLevel& minesweeperLevel(int index)
{
    return kLevels[std::clamp(index, 0, kMinesweeperLevels - 1)];
}

Minesweeper::Minesweeper(int cols, int rows, int mines, uint64_t seed, bool noGuess)
    : m_cols(std::clamp(cols, 2, 60))
    , m_rows(std::clamp(rows, 2, 40))
    , m_mines(0)
    , m_seed(seed)
    , m_noGuess(noGuess)
{
    const int cells = m_cols * m_rows;
    m_mines = std::clamp(mines, 1, cells - 1);
    m_mine.assign(size_t(cells), 0);
    m_adjacent.assign(size_t(cells), 0);
    m_revealed.assign(size_t(cells), 0);
    m_flagged.assign(size_t(cells), 0);
    m_nb.assign(size_t(cells), {});
    m_nbCount.assign(size_t(cells), 0);
    for (int c = 0; c < cells; ++c) {
        const int col = colOf(c);
        const int row = rowOf(c);
        for (int dr = -1; dr <= 1; ++dr)
            for (int dc = -1; dc <= 1; ++dc)
                if ((dr || dc) && contains(col + dc, row + dr))
                    m_nb[c][m_nbCount[c]++] = int16_t(index(col + dc, row + dr));
    }
}

int Minesweeper::neighbours(int cell, std::array<int, 8>& out) const
{
    for (int k = 0; k < m_nbCount[cell]; ++k)
        out[k] = m_nb[cell][k];
    return m_nbCount[cell];
}

int Minesweeper::flaggedNeighbours(int cell) const
{
    int n = 0;
    for (int k = 0; k < m_nbCount[cell]; ++k)
        n += m_flagged[m_nb[cell][k]];
    return n;
}

void Minesweeper::placeMines(int safeCell, uint64_t& rng)
{
    std::fill(m_mine.begin(), m_mine.end(), 0);
    const int cells = cellCount();
    const int sc = colOf(safeCell);
    const int sr = rowOf(safeCell);
    std::vector<int> pool;
    pool.reserve(size_t(cells));
    for (int c = 0; c < cells; ++c)
        if (std::abs(colOf(c) - sc) > 1 || std::abs(rowOf(c) - sr) > 1)
            pool.push_back(c);
    if (int(pool.size()) < m_mines) { // very dense custom field: only the clicked cell is protected
        pool.clear();
        for (int c = 0; c < cells; ++c)
            if (c != safeCell)
                pool.push_back(c);
    }
    for (int i = 0; i < m_mines; ++i) {
        const int j = i + int(nextRandom(rng) % uint64_t(pool.size() - size_t(i)));
        std::swap(pool[size_t(i)], pool[size_t(j)]);
        m_mine[size_t(pool[size_t(i)])] = 1;
    }
}

void Minesweeper::computeNumbers()
{
    const int cells = cellCount();
    for (int c = 0; c < cells; ++c) {
        int n = 0;
        for (int k = 0; k < m_nbCount[c]; ++k)
            n += m_mine[m_nb[c][k]];
        m_adjacent[c] = uint8_t(n);
    }
}

void Minesweeper::computeThreeBV()
{
    const int cells = cellCount();
    std::vector<uint8_t> mark(size_t(cells), 0);
    std::vector<int> queue;
    int count = 0;
    for (int c = 0; c < cells; ++c) {
        if (m_mine[c] || m_adjacent[c] != 0 || mark[c])
            continue;
        ++count;
        queue.assign(1, c);
        mark[c] = 1;
        for (size_t q = 0; q < queue.size(); ++q) {
            const int x = queue[q];
            if (m_adjacent[x] != 0)
                continue;
            for (int k = 0; k < m_nbCount[x]; ++k) {
                const int y = m_nb[x][k];
                if (!mark[y] && !m_mine[y]) {
                    mark[y] = 1;
                    queue.push_back(y);
                }
            }
        }
    }
    for (int c = 0; c < cells; ++c)
        if (!m_mine[c] && !mark[c])
            ++count;
    m_threeBV = count;
}

void Minesweeper::generate(int safeCell)
{
    uint64_t rng = m_seed ^ (0xD1B54A32D192ED03ULL * uint64_t(safeCell + 1));
    if (m_noGuess) {
        const auto start = std::chrono::steady_clock::now();
        for (int attempt = 0;; ++attempt) {
            placeMines(safeCell, rng);
            computeNumbers();
            if (solvableFrom(safeCell)) {
                m_guessFree = true;
                break;
            }
            const auto elapsed = std::chrono::steady_clock::now() - start;
            if (attempt >= 20000 || elapsed > std::chrono::milliseconds(1500))
                break; // keep the last field; it may need a guess somewhere
        }
    } else {
        placeMines(safeCell, rng);
        computeNumbers();
    }
    computeThreeBV();
    m_generated = true;
}

void Minesweeper::generateFor(int firstCell)
{
    if (!m_generated && firstCell >= 0 && firstCell < cellCount())
        generate(firstCell);
}

bool Minesweeper::solvableFrom(int firstCell) const
{
    Solver s(m_cols, m_rows, m_mines, m_nb, m_nbCount);
    const int cells = cellCount();
    std::vector<int> queue;
    auto open = [&](int start) {
        queue.assign(1, start);
        for (size_t q = 0; q < queue.size(); ++q) {
            const int c = queue[q];
            if (s.number[c] >= 0)
                continue;
            s.set(c, 0);
            s.number[c] = int8_t(m_adjacent[c]);
            if (m_adjacent[c] != 0)
                continue;
            for (int k = 0; k < m_nbCount[c]; ++k)
                if (s.number[m_nb[c][k]] < 0)
                    queue.push_back(m_nb[c][k]);
        }
    };
    if (m_mine[firstCell])
        return false;
    open(firstCell);
    for (;;) {
        s.solve();
        bool opened = false;
        for (int c = 0; c < cells; ++c) {
            if (s.known[c] == 0 && s.number[c] < 0) {
                if (m_mine[c])
                    return false; // cannot happen with a sound solver
                open(c);
                opened = true;
            }
        }
        if (!opened)
            break;
    }
    for (int c = 0; c < cells; ++c)
        if (!m_mine[c] && s.number[c] < 0)
            return false;
    return true;
}

std::vector<int> Minesweeper::openFrom(const std::vector<int>& starts)
{
    std::vector<int> out;
    for (int s : starts) {
        if (m_revealed[s] || m_flagged[s] || m_mine[s])
            continue;
        m_revealed[s] = 1;
        ++m_revealedCount;
        out.push_back(s);
    }
    for (size_t q = 0; q < out.size(); ++q) {
        const int c = out[q];
        if (m_adjacent[c] != 0)
            continue;
        for (int k = 0; k < m_nbCount[c]; ++k) {
            const int n = m_nb[c][k];
            if (m_revealed[n] || m_flagged[n] || m_mine[n])
                continue;
            m_revealed[n] = 1;
            ++m_revealedCount;
            out.push_back(n);
        }
    }
    return out;
}

void Minesweeper::checkWin()
{
    if (m_state != State::Playing || m_revealedCount != safeCellCount())
        return;
    m_state = State::Won;
    for (int c = 0; c < cellCount(); ++c)
        m_flagged[c] = m_mine[c];
    m_flags = m_mines;
}

std::vector<int> Minesweeper::reveal(int cell)
{
    if (cell < 0 || cell >= cellCount() || isOver() || m_revealed[cell] || m_flagged[cell])
        return {};
    if (!m_generated)
        generate(cell);
    m_state = State::Playing;
    if (m_mine[cell]) {
        m_revealed[cell] = 1;
        m_exploded = cell;
        m_state = State::Lost;
        return { cell };
    }
    std::vector<int> opened = openFrom({ cell });
    checkWin();
    return opened;
}

bool Minesweeper::canChord(int cell) const
{
    if (cell < 0 || cell >= cellCount() || m_state != State::Playing || !m_revealed[cell] || m_adjacent[cell] == 0)
        return false;
    if (flaggedNeighbours(cell) != m_adjacent[cell])
        return false;
    for (int k = 0; k < m_nbCount[cell]; ++k) {
        const int n = m_nb[cell][k];
        if (!m_revealed[n] && !m_flagged[n])
            return true;
    }
    return false;
}

std::vector<int> Minesweeper::chord(int cell)
{
    if (!canChord(cell))
        return {};
    std::vector<int> targets;
    int mineHit = -1;
    for (int k = 0; k < m_nbCount[cell]; ++k) {
        const int n = m_nb[cell][k];
        if (m_revealed[n] || m_flagged[n])
            continue;
        if (m_mine[n]) {
            if (mineHit < 0)
                mineHit = n;
        } else {
            targets.push_back(n);
        }
    }
    std::vector<int> opened = openFrom(targets);
    if (mineHit >= 0) {
        m_revealed[mineHit] = 1;
        m_exploded = mineHit;
        m_state = State::Lost;
        opened.push_back(mineHit);
        return opened;
    }
    checkWin();
    return opened;
}

bool Minesweeper::toggleFlag(int cell)
{
    if (cell < 0 || cell >= cellCount() || isOver() || m_revealed[cell])
        return false;
    m_flagged[cell] ^= 1;
    m_flags += m_flagged[cell] ? 1 : -1;
    return true;
}

std::vector<Minesweeper::Deduction> Minesweeper::deductions() const
{
    std::vector<Deduction> out;
    if (!m_generated || isOver())
        return out;
    Solver s(m_cols, m_rows, m_mines, m_nb, m_nbCount);
    const int cells = cellCount();
    for (int c = 0; c < cells; ++c) {
        if (m_revealed[c]) {
            s.set(c, 0);
            s.number[c] = int8_t(m_adjacent[c]);
        }
    }
    s.solve();
    for (int c = 0; c < cells; ++c)
        if (!m_revealed[c] && s.known[c] != -1)
            out.push_back({ c, s.known[c] == 1 });
    return out;
}

std::optional<Minesweeper::Deduction> Minesweeper::hint() const
{
    const std::vector<Deduction> all = deductions();
    for (const Deduction& d : all)
        if (!d.mine && m_flagged[d.cell])
            return d; // a flag sits on a safe cell
    for (const Deduction& d : all)
        if (!d.mine)
            return d;
    for (const Deduction& d : all)
        if (d.mine && !m_flagged[d.cell])
            return d;
    return std::nullopt;
}

int Minesweeper::bestGuess() const
{
    if (!m_generated)
        return index(m_cols / 2, m_rows / 2);
    if (isOver())
        return -1;
    Solver s(m_cols, m_rows, m_mines, m_nb, m_nbCount);
    const int cells = cellCount();
    for (int c = 0; c < cells; ++c) {
        if (m_revealed[c]) {
            s.set(c, 0);
            s.number[c] = int8_t(m_adjacent[c]);
        }
    }
    s.solve();
    const int remaining = m_mines - s.knownMines;
    const double density = s.unknownCount > 0 ? double(remaining) / s.unknownCount : 1.0;
    int best = -1;
    double bestScore = 1e9;
    for (int c = 0; c < cells; ++c) {
        if (m_revealed[c] || m_flagged[c])
            continue;
        if (s.known[c] == 0)
            return c; // provably safe
        if (s.known[c] == 1)
            continue;
        double p = -1.0;
        for (int k = 0; k < m_nbCount[c]; ++k) {
            const int n = m_nb[c][k];
            if (s.number[n] < 0)
                continue;
            int16_t u[8];
            int rem = 0;
            const int cnt = s.unknownAround(n, u, rem);
            if (cnt > 0)
                p = std::max(p, double(rem) / cnt);
        }
        if (p < 0)
            p = density;
        // Prefer cells with fewer neighbours (corners and edges open areas more often).
        const double score = p + m_nbCount[c] * 0.0005;
        if (score < bestScore) {
            bestScore = score;
            best = c;
        }
    }
    return best;
}

} // namespace plota
