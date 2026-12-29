#include "Minesweeper.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace plota {

namespace {

constexpr MinesweeperLevel kLevels[kMinesweeperLevels] = {
    { "beginner", 9, 9, 10 },
    { "intermediate", 16, 16, 40 },
    { "expert", 30, 16, 99 },
    { "master", 30, 20, 130 },
    { "nightmare", 30, 24, 175 },
};

uint64_t nextRandom(uint64_t& state)
{
    uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

MinesweeperSetup simpleSetup(int cols, int rows, int mines, uint64_t seed, bool noGuess)
{
    MinesweeperSetup s;
    s.cols = cols;
    s.rows = rows;
    s.mines = mines;
    s.seed = seed;
    s.noGuess = noGuess;
    return s;
}

} // namespace

const MinesweeperLevel& minesweeperLevel(int index)
{
    return kLevels[std::clamp(index, 0, kMinesweeperLevels - 1)];
}

Minesweeper::Minesweeper(int cols, int rows, int mines, uint64_t seed, bool noGuess)
    : Minesweeper(simpleSetup(cols, rows, mines, seed, noGuess))
{
}

Minesweeper::Minesweeper(const MinesweeperSetup& setup)
    : m_setup(setup)
    , m_topology(std::clamp(setup.cols, 2, 60), std::clamp(setup.rows, 2, 40), setup.shape)
{
    const size_t cells = size_t(cellCount());
    m_mines = std::clamp(setup.mines, 1, m_topology.validCount - 1);
    m_livesLeft = std::max(1, setup.lives);
    m_mine.assign(cells, 0);
    m_adjacent.assign(cells, 0);
    m_revealed.assign(cells, 0);
    m_flagged.assign(cells, 0);
    m_blown.assign(cells, 0);
}

int Minesweeper::neighbours(int cell, std::array<int, 8>& out) const
{
    const int n = m_topology.nbCount[size_t(cell)];
    for (int k = 0; k < n; ++k)
        out[size_t(k)] = m_topology.nb[size_t(cell)][size_t(k)];
    return n;
}

int Minesweeper::flaggedNeighbours(int cell) const
{
    int n = 0;
    for (int k = 0; k < m_topology.nbCount[size_t(cell)]; ++k)
        n += m_flagged[size_t(m_topology.nb[size_t(cell)][size_t(k)])];
    return n;
}

// ------------------------------------------------------------------ laying the mines

void Minesweeper::placeMines(int safeCell, uint64_t& rng)
{
    std::fill(m_mine.begin(), m_mine.end(), 0);
    const int cells = cellCount();
    const int sc = colOf(safeCell);
    const int sr = rowOf(safeCell);
    std::vector<int> pool;
    pool.reserve(size_t(cells));
    for (int c = 0; c < cells; ++c)
        if (isPlayable(c) && (std::abs(colOf(c) - sc) > 1 || std::abs(rowOf(c) - sr) > 1))
            pool.push_back(c);
    if (int(pool.size()) < m_mines) { // very dense custom field: only the clicked cell is protected
        pool.clear();
        for (int c = 0; c < cells; ++c)
            if (isPlayable(c) && c != safeCell)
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
    for (int c = 0; c < cellCount(); ++c) {
        int n = 0;
        for (int k = 0; k < m_topology.nbCount[size_t(c)]; ++k)
            n += m_mine[size_t(m_topology.nb[size_t(c)][size_t(k)])];
        m_adjacent[size_t(c)] = uint8_t(n);
    }
}

void Minesweeper::computeThreeBV()
{
    const int cells = cellCount();
    std::vector<uint8_t> mark(size_t(cells), 0);
    std::vector<int> queue;
    int count = 0;
    for (int c = 0; c < cells; ++c) {
        if (!isPlayable(c) || m_mine[size_t(c)] || m_adjacent[size_t(c)] != 0 || mark[size_t(c)])
            continue;
        ++count;
        queue.assign(1, c);
        mark[size_t(c)] = 1;
        for (size_t q = 0; q < queue.size(); ++q) {
            const int x = queue[q];
            if (m_adjacent[size_t(x)] != 0)
                continue;
            for (int k = 0; k < m_topology.nbCount[size_t(x)]; ++k) {
                const int y = m_topology.nb[size_t(x)][size_t(k)];
                if (!mark[size_t(y)] && !m_mine[size_t(y)]) {
                    mark[size_t(y)] = 1;
                    queue.push_back(y);
                }
            }
        }
    }
    for (int c = 0; c < cells; ++c)
        if (isPlayable(c) && !m_mine[size_t(c)] && !mark[size_t(c)])
            ++count;
    m_threeBV = count;
}

void Minesweeper::moveMine(int from, int to, MineSolver* solver)
{
    for (const auto& [cell, delta] : { std::pair { from, -1 }, std::pair { to, 1 } }) {
        m_mine[size_t(cell)] = delta > 0 ? 1 : 0;
        for (int k = 0; k < m_topology.nbCount[size_t(cell)]; ++k) {
            const int n = m_topology.nb[size_t(cell)][size_t(k)];
            m_adjacent[size_t(n)] = uint8_t(m_adjacent[size_t(n)] + delta);
            if (solver)
                solver->adjust(n, delta);
        }
    }
}

void Minesweeper::openInSolver(MineSolver& solver, int cell) const
{
    std::vector<int> queue { cell };
    for (size_t q = 0; q < queue.size(); ++q) {
        const int c = queue[q];
        if (solver.numberAt(c) >= 0)
            continue;
        solver.reveal(c, m_adjacent[size_t(c)]);
        if (m_adjacent[size_t(c)] != 0)
            continue;
        for (int k = 0; k < m_topology.nbCount[size_t(c)]; ++k)
            if (solver.numberAt(m_topology.nb[size_t(c)][size_t(k)]) < 0)
                queue.push_back(m_topology.nb[size_t(c)][size_t(k)]);
    }
}

// Lets the solver play on from its current knowledge; true when every safe cell gets opened.
bool Minesweeper::clearByLogic(MineSolver& solver, MineRule limit, Rating& rating) const
{
    for (;;) {
        const MineRule used = solver.advance(limit);
        if (used == MineRule::None)
            break;
        if (used == MineRule::Pair)
            ++rating.pairSteps;
        else if (used > MineRule::Pair)
            ++rating.chainSteps;
        for (int c : solver.takeSafe())
            openInSolver(solver, c);
    }
    return solver.unknownCount() == 0;
}

// Moves mines around wherever the solver gets stuck until the whole field can be cleared by logic.
bool Minesweeper::repair(int safeCell, MineRule limit, uint64_t& rng, Rating& rating)
{
    MineSolver solver(m_topology, m_mines);
    auto restart = [&] {
        solver.reset();
        rating = Rating();
        openInSolver(solver, safeCell);
        return clearByLogic(solver, limit, rating);
    };
    if (restart())
        return true;
    const int cells = cellCount();
    std::vector<int> numbers;
    std::vector<int> seaMines;
    std::vector<int> seaSafe;
    for (int round = 0; round < 700; ++round) {
        // Stuck: pick a hidden cell at the border of the open area and flip what it holds by
        // trading with a cell nobody can see yet.
        numbers.clear();
        seaMines.clear();
        seaSafe.clear();
        for (int c = 0; c < cells; ++c) {
            if (solver.numberAt(c) >= 0) {
                if (solver.hiddenAround(c) > 0)
                    numbers.push_back(c);
                continue;
            }
            if (solver.known(c) != -1)
                continue;
            bool visible = false;
            for (int k = 0; k < m_topology.nbCount[size_t(c)] && !visible; ++k)
                visible = solver.numberAt(m_topology.nb[size_t(c)][size_t(k)]) >= 0;
            if (!visible)
                (m_mine[size_t(c)] ? seaMines : seaSafe).push_back(c);
        }
        int border = -1;
        if (!numbers.empty()) {
            const int number = numbers[size_t(nextRandom(rng) % numbers.size())];
            int hidden[8];
            int n = 0;
            for (int k = 0; k < m_topology.nbCount[size_t(number)]; ++k)
                if (solver.known(m_topology.nb[size_t(number)][size_t(k)]) == -1)
                    hidden[n++] = m_topology.nb[size_t(number)][size_t(k)];
            border = hidden[nextRandom(rng) % uint64_t(n)];
        }
        const bool holdsMine = border >= 0 && m_mine[size_t(border)];
        const std::vector<int>& sea = holdsMine ? seaSafe : seaMines;
        int partner = -1;
        if (border >= 0 && !sea.empty()) {
            partner = sea[size_t(nextRandom(rng) % sea.size())];
        } else {
            // No hidden sea left: trade between any two undecided cells of different kind.
            std::vector<int> with, without;
            for (int c = 0; c < cells; ++c)
                if (solver.known(c) == -1)
                    (m_mine[size_t(c)] ? with : without).push_back(c);
            if (with.empty() || without.empty())
                return false;
            border = with[size_t(nextRandom(rng) % with.size())];
            partner = without[size_t(nextRandom(rng) % without.size())];
        }
        if (m_mine[size_t(border)])
            moveMine(border, partner, &solver);
        else
            moveMine(partner, border, &solver);
        // What was known stays true, so the solver simply carries on. Earlier steps may have
        // relied on numbers that changed since: a clean run from the start has the last word.
        Rating scratch;
        if (clearByLogic(solver, limit, scratch) && restart())
            return true;
    }
    return false;
}

// Trades mines at random and keeps every change that makes the field demand more thinking while
// it stays solvable, until `wanted` long deductions are needed.
void Minesweeper::harden(int safeCell, int wanted, int tries, uint64_t& rng, Rating& rating)
{
    std::vector<int> mines;
    std::vector<int> free;
    for (int c = 0; c < cellCount(); ++c) {
        if (!isPlayable(c) || (std::abs(colOf(c) - colOf(safeCell)) <= 1 && std::abs(rowOf(c) - rowOf(safeCell)) <= 1))
            continue;
        (m_mine[size_t(c)] ? mines : free).push_back(c);
    }
    if (mines.empty() || free.empty())
        return;
    const auto worth = [](const Rating& r) { return r.chainSteps * 6 + r.pairSteps; };
    MineSolver solver(m_topology, m_mines);
    for (int i = 0; i < tries && rating.chainSteps < wanted; ++i) {
        int& from = mines[size_t(nextRandom(rng) % mines.size())];
        int& to = free[size_t(nextRandom(rng) % free.size())];
        moveMine(from, to, nullptr);
        solver.reset();
        openInSolver(solver, safeCell);
        Rating changed;
        if (clearByLogic(solver, MineRule::Count, changed) && worth(changed) >= worth(rating)) {
            rating = changed;
            std::swap(from, to);
        } else {
            moveMine(to, from, nullptr);
        }
    }
}

void Minesweeper::generate(int safeCell)
{
    uint64_t rng = m_setup.seed ^ (0xD1B54A32D192ED03ULL * uint64_t(safeCell + 1));
    if (!m_setup.noGuess) {
        placeMines(safeCell, rng);
        computeNumbers();
    } else {
        // Everything is counted in attempts, not milliseconds: the same seed always gives the
        // same field, on every computer (daily challenge, stages).
        const bool basic = m_setup.logic == MineLogic::Basic;
        const MineRule limit = basic ? MineRule::Pair : MineRule::Count;
        const int cells = m_topology.validCount;
        std::vector<uint8_t> best;
        int bestWorth = -1000000;
        int found = 0;
        for (int attempt = 0; attempt < 60 && found < std::max(1, m_setup.candidates); ++attempt) {
            placeMines(safeCell, rng);
            computeNumbers();
            Rating rating;
            if (!repair(safeCell, limit, rng, rating))
                continue;
            ++found;
            computeThreeBV();
            // A field that lies half open after the first click leaves little to do.
            const int gift = std::max(0, openingSize(safeCell) - safeCellCount() / 5);
            const int worth = m_threeBV + rating.pairSteps * 4 + rating.chainSteps * 12 - gift;
            if (worth > bestWorth) {
                bestWorth = worth;
                best = m_mine;
                m_rating = rating;
            }
        }
        if (found > 0) {
            m_guessFree = true;
            m_mine = best;
            computeNumbers();
        }
        if (m_guessFree && !basic) {
            const bool fiendish = m_setup.logic == MineLogic::Fiendish;
            const int wanted = fiendish ? std::max(3, cells / 40) : std::max(1, cells / 110);
            harden(safeCell, wanted, fiendish ? 900 : 260, rng, m_rating);
        }
    }
    computeThreeBV();
    m_generated = true;
}

int Minesweeper::openingSize(int cell) const
{
    std::vector<uint8_t> seen(size_t(cellCount()), 0);
    std::vector<int> queue { cell };
    seen[size_t(cell)] = 1;
    for (size_t q = 0; q < queue.size(); ++q) {
        const int c = queue[q];
        if (m_adjacent[size_t(c)] != 0)
            continue;
        for (int k = 0; k < m_topology.nbCount[size_t(c)]; ++k) {
            const int n = m_topology.nb[size_t(c)][size_t(k)];
            if (!seen[size_t(n)]) {
                seen[size_t(n)] = 1;
                queue.push_back(n);
            }
        }
    }
    return int(queue.size());
}

void Minesweeper::generateFor(int firstCell)
{
    if (!m_generated && firstCell >= 0 && firstCell < cellCount() && isPlayable(firstCell))
        generate(firstCell);
}

bool Minesweeper::solvableFrom(int firstCell) const
{
    if (m_mine[size_t(firstCell)])
        return false;
    MineSolver solver(m_topology, m_mines);
    openInSolver(solver, firstCell);
    Rating rating;
    return clearByLogic(solver, MineRule::Count, rating);
}

// ------------------------------------------------------------------ playing

std::vector<int> Minesweeper::openFrom(const std::vector<int>& starts)
{
    std::vector<int> out;
    auto open = [&](int c) {
        if (m_revealed[size_t(c)] || m_flagged[size_t(c)] || m_mine[size_t(c)])
            return;
        m_revealed[size_t(c)] = 1;
        ++m_revealedCount;
        out.push_back(c);
    };
    for (int s : starts)
        open(s);
    for (size_t q = 0; q < out.size(); ++q) {
        const int c = out[q];
        if (m_adjacent[size_t(c)] != 0)
            continue;
        for (int k = 0; k < m_topology.nbCount[size_t(c)]; ++k)
            open(m_topology.nb[size_t(c)][size_t(k)]);
    }
    return out;
}

void Minesweeper::checkWin()
{
    if (m_state != State::Playing || m_revealedCount != safeCellCount())
        return;
    m_state = State::Won;
    for (int c = 0; c < cellCount(); ++c)
        m_flagged[size_t(c)] = m_mine[size_t(c)];
    m_flags = m_mines;
}

void Minesweeper::stepOnMine(int cell)
{
    ++m_livesLost;
    --m_livesLeft;
    if (m_livesLeft <= 0) {
        m_revealed[size_t(cell)] = 1;
        m_exploded = cell;
        m_state = State::Lost;
        return;
    }
    // One life less: the mine is out in the open now and counts as flagged.
    m_blown[size_t(cell)] = 1;
    if (!m_flagged[size_t(cell)]) {
        m_flagged[size_t(cell)] = 1;
        ++m_flags;
    }
}

std::vector<int> Minesweeper::reveal(int cell)
{
    if (cell < 0 || cell >= cellCount() || !isPlayable(cell) || isOver() || m_revealed[size_t(cell)] || m_flagged[size_t(cell)])
        return {};
    if (!m_generated)
        generate(cell);
    m_state = State::Playing;
    if (m_mine[size_t(cell)]) {
        stepOnMine(cell);
        return { cell };
    }
    std::vector<int> opened = openFrom({ cell });
    checkWin();
    return opened;
}

bool Minesweeper::canChord(int cell) const
{
    if (cell < 0 || cell >= cellCount() || m_state != State::Playing || !m_revealed[size_t(cell)] || m_adjacent[size_t(cell)] == 0)
        return false;
    if (flaggedNeighbours(cell) != m_adjacent[size_t(cell)])
        return false;
    for (int k = 0; k < m_topology.nbCount[size_t(cell)]; ++k) {
        const int n = m_topology.nb[size_t(cell)][size_t(k)];
        if (!m_revealed[size_t(n)] && !m_flagged[size_t(n)])
            return true;
    }
    return false;
}

std::vector<int> Minesweeper::chord(int cell)
{
    if (!canChord(cell))
        return {};
    std::vector<int> targets;
    std::vector<int> hits;
    for (int k = 0; k < m_topology.nbCount[size_t(cell)]; ++k) {
        const int n = m_topology.nb[size_t(cell)][size_t(k)];
        if (!m_revealed[size_t(n)] && !m_flagged[size_t(n)])
            (m_mine[size_t(n)] ? hits : targets).push_back(n);
    }
    std::vector<int> opened = openFrom(targets);
    for (int mine : hits) {
        stepOnMine(mine);
        opened.push_back(mine);
        if (m_state == State::Lost)
            return opened;
    }
    checkWin();
    return opened;
}

bool Minesweeper::toggleFlag(int cell)
{
    if (cell < 0 || cell >= cellCount() || !isPlayable(cell) || isOver() || m_revealed[size_t(cell)] || m_blown[size_t(cell)])
        return false;
    m_flagged[size_t(cell)] ^= 1;
    m_flags += m_flagged[size_t(cell)] ? 1 : -1;
    return true;
}

std::vector<int> Minesweeper::flagObvious(int cell)
{
    std::vector<int> flagged;
    if (cell < 0 || cell >= cellCount() || m_state != State::Playing || !m_revealed[size_t(cell)] || m_adjacent[size_t(cell)] == 0)
        return flagged;
    int hidden = 0;
    for (int k = 0; k < m_topology.nbCount[size_t(cell)]; ++k)
        hidden += m_revealed[size_t(m_topology.nb[size_t(cell)][size_t(k)])] ? 0 : 1;
    if (hidden != m_adjacent[size_t(cell)])
        return flagged;
    for (int k = 0; k < m_topology.nbCount[size_t(cell)]; ++k) {
        const int n = m_topology.nb[size_t(cell)][size_t(k)];
        if (!m_revealed[size_t(n)] && !m_flagged[size_t(n)] && toggleFlag(n))
            flagged.push_back(n);
    }
    return flagged;
}

bool Minesweeper::revive()
{
    if (m_state != State::Lost || m_exploded < 0)
        return false;
    m_revealed[size_t(m_exploded)] = 0;
    m_blown[size_t(m_exploded)] = 1;
    if (!m_flagged[size_t(m_exploded)]) {
        m_flagged[size_t(m_exploded)] = 1;
        ++m_flags;
    }
    m_exploded = -1;
    m_livesLeft = 1;
    m_revived = true;
    m_state = State::Playing;
    checkWin();
    return true;
}

// ------------------------------------------------------------------ help

MineSolver Minesweeper::visibleState() const
{
    MineSolver solver(m_topology, m_mines);
    for (int c = 0; c < cellCount(); ++c) {
        if (m_blown[size_t(c)])
            solver.markMine(c);
        else if (m_revealed[size_t(c)] && !m_mine[size_t(c)])
            solver.reveal(c, m_adjacent[size_t(c)]);
    }
    return solver;
}

std::vector<Minesweeper::Deduction> Minesweeper::deductions() const
{
    std::vector<Deduction> out;
    if (!m_generated || isOver())
        return out;
    MineSolver solver = visibleState();
    while (solver.advance(MineRule::Count) != MineRule::None) {
    }
    for (int c = 0; c < cellCount(); ++c)
        if (isPlayable(c) && !m_revealed[size_t(c)] && !m_blown[size_t(c)] && solver.known(c) != -1)
            out.push_back({ c, solver.known(c) == 1 });
    return out;
}

std::optional<Minesweeper::Deduction> Minesweeper::hint() const
{
    const std::vector<Deduction> all = deductions();
    for (const Deduction& d : all)
        if (!d.mine && m_flagged[size_t(d.cell)])
            return d; // a flag sits on a safe cell
    for (const Deduction& d : all)
        if (!d.mine)
            return d;
    for (const Deduction& d : all)
        if (d.mine && !m_flagged[size_t(d.cell)])
            return d;
    return std::nullopt;
}

MineStep Minesweeper::explainedHint() const
{
    if (!m_generated || isOver())
        return {};
    MineSolver solver = visibleState();
    for (int guard = 0; guard < cellCount(); ++guard) {
        MineStep step = solver.nextStep();
        if (!step.isValid())
            return {};
        const auto isNew = [&](int c) { return !m_flagged[size_t(c)]; };
        if (!step.safe.empty() || std::any_of(step.mines.begin(), step.mines.end(), isNew)) {
            // Only point at what the player has not marked yet.
            step.mines.erase(std::remove_if(step.mines.begin(), step.mines.end(), [&](int c) { return !isNew(c); }), step.mines.end());
            return step;
        }
        solver.apply(step); // the flags on the field already say this
    }
    return {};
}

std::vector<float> Minesweeper::risks() const
{
    if (!m_generated || m_state != State::Playing)
        return std::vector<float>(size_t(cellCount()), -1.0f);
    MineSolver solver = visibleState();
    while (solver.advance(MineRule::Pair) != MineRule::None) {
    }
    std::vector<float> p = solver.risk();
    for (int c = 0; c < cellCount(); ++c)
        if (m_revealed[size_t(c)] || m_blown[size_t(c)] || !isPlayable(c))
            p[size_t(c)] = -1.0f;
    return p;
}

Minesweeper::Odds Minesweeper::odds(int cell) const
{
    Odds odds;
    if (cell < 0 || cell >= cellCount())
        return odds;
    const std::vector<float> p = risks();
    odds.risk = p[size_t(cell)];
    for (int c = 0; c < cellCount(); ++c) {
        if (p[size_t(c)] < 0.0f || c == cell || m_flagged[size_t(c)])
            continue;
        if (odds.better < 0 || p[size_t(c)] < odds.betterRisk) {
            odds.better = c;
            odds.betterRisk = p[size_t(c)];
        }
    }
    return odds;
}

int Minesweeper::bestGuess() const
{
    if (!m_generated) {
        int best = -1;
        double nearest = 1e9;
        for (int c = 0; c < cellCount(); ++c) {
            const double d = std::abs(colOf(c) - (cols() / 2)) + std::abs(rowOf(c) - (rows() / 2));
            if (isPlayable(c) && d < nearest) {
                nearest = d;
                best = c;
            }
        }
        return best;
    }
    if (isOver())
        return -1;
    const std::vector<float> p = risks();
    int best = -1;
    double lowest = 1e9;
    for (int c = 0; c < cellCount(); ++c) {
        if (p[size_t(c)] < 0.0f || m_flagged[size_t(c)])
            continue;
        // Corners and edges open an area more often: they win ties.
        const double score = double(p[size_t(c)]) + m_topology.nbCount[size_t(c)] * 0.0005;
        if (score < lowest) {
            lowest = score;
            best = c;
        }
    }
    return best;
}

} // namespace plota
