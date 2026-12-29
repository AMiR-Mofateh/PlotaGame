#include "MinesweeperSolver.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <utility>

namespace plota {

MineTopology::MineTopology(int c, int r, const std::vector<uint8_t>& shape)
    : cols(c)
    , rows(r)
{
    const size_t n = size_t(cols * rows);
    nb.assign(n, {});
    nbCount.assign(n, 0);
    valid = shape.size() == n ? shape : std::vector<uint8_t>(n, 1);
    for (int cell = 0; cell < cols * rows; ++cell) {
        if (!valid[size_t(cell)])
            continue;
        ++validCount;
        const int col = cell % cols;
        const int row = cell / cols;
        for (int dr = -1; dr <= 1; ++dr) {
            for (int dc = -1; dc <= 1; ++dc) {
                const int cc = col + dc;
                const int rr = row + dr;
                if ((dr == 0 && dc == 0) || cc < 0 || rr < 0 || cc >= cols || rr >= rows || !valid[size_t(rr * cols + cc)])
                    continue;
                nb[size_t(cell)][nbCount[size_t(cell)]++] = int16_t(rr * cols + cc);
            }
        }
    }
}

// ------------------------------------------------------------------ frontier model

struct MineSolver::Group {
    std::vector<int16_t> cells;
    std::vector<int> constraints;
};

struct MineSolver::Constraint {
    int cell = 0;
    int left = 0;
    std::vector<int> groups;
};

struct MineSolver::Component {
    std::vector<int> groups;
    std::vector<int> constraints;
    // Weighted number of arrangements by total mines, and the same split by mines per group.
    std::vector<double> ways;
    std::vector<std::vector<double>> mineShare; // [group][total]: sum of weight * mines / size
    bool complete = false;                      // false: too many arrangements to enumerate
};

struct MineSolver::Frontier {
    std::vector<Group> groups;
    std::vector<Constraint> constraints;
    std::vector<Component> components;
    int cells = 0;
};

// ------------------------------------------------------------------ bookkeeping

MineSolver::MineSolver(const MineTopology& topology, int mines)
    : m_t(topology)
    , m_mines(mines)
{
    reset();
}

void MineSolver::reset()
{
    const size_t n = size_t(m_t.cells());
    m_known.assign(n, -1);
    m_number.assign(n, -1);
    m_hidden.assign(n, 0);
    m_left.assign(n, 0);
    m_queued.assign(n, 0);
    m_singleQueue.clear();
    m_pairQueue.clear();
    m_fresh.clear();
    m_unknownTotal = m_t.validCount;
    m_minesFound = 0;
    for (size_t c = 0; c < n; ++c)
        if (!m_t.valid[c])
            m_known[c] = 0;
}

void MineSolver::touch(int cell)
{
    uint8_t& q = m_queued[size_t(cell)];
    if (!(q & 1)) {
        q |= 1;
        m_singleQueue.push_back(int16_t(cell));
    }
    if (!(q & 2)) {
        q |= 2;
        m_pairQueue.push_back(int16_t(cell));
    }
}

void MineSolver::set(int cell, int value)
{
    if (m_known[size_t(cell)] != -1)
        return;
    m_known[size_t(cell)] = int8_t(value);
    --m_unknownTotal;
    m_minesFound += value;
    if (value == 0)
        m_fresh.push_back(cell);
    for (int k = 0; k < m_t.nbCount[size_t(cell)]; ++k) {
        const int c = m_t.nb[size_t(cell)][size_t(k)];
        if (m_number[size_t(c)] < 0)
            continue;
        --m_hidden[size_t(c)];
        m_left[size_t(c)] = int8_t(m_left[size_t(c)] - value);
        touch(c);
    }
}

void MineSolver::reveal(int cell, int number)
{
    if (m_number[size_t(cell)] >= 0)
        return;
    const size_t before = m_fresh.size();
    set(cell, 0);
    m_fresh.resize(before);
    m_number[size_t(cell)] = int8_t(number);
    int hidden = 0;
    int mines = 0;
    for (int k = 0; k < m_t.nbCount[size_t(cell)]; ++k) {
        const int n = m_t.nb[size_t(cell)][size_t(k)];
        hidden += m_known[size_t(n)] == -1 ? 1 : 0;
        mines += m_known[size_t(n)] == 1 ? 1 : 0;
    }
    m_hidden[size_t(cell)] = int8_t(hidden);
    m_left[size_t(cell)] = int8_t(number - mines);
    touch(cell);
}

void MineSolver::markMine(int cell)
{
    set(cell, 1);
}

void MineSolver::adjust(int cell, int delta)
{
    if (m_number[size_t(cell)] < 0)
        return;
    m_number[size_t(cell)] = int8_t(m_number[size_t(cell)] + delta);
    m_left[size_t(cell)] = int8_t(m_left[size_t(cell)] + delta);
    touch(cell);
}

bool MineSolver::lastCells()
{
    const int remaining = m_mines - m_minesFound;
    if (m_unknownTotal == 0 || (remaining != 0 && remaining != m_unknownTotal))
        return false;
    for (int c = 0; c < m_t.cells(); ++c)
        if (m_known[size_t(c)] == -1)
            set(c, remaining == 0 ? 0 : 1);
    return true;
}

std::vector<int> MineSolver::takeSafe()
{
    return std::exchange(m_fresh, {});
}

int MineSolver::hiddenAround(int cell, int16_t* out) const
{
    int n = 0;
    for (int k = 0; k < m_t.nbCount[size_t(cell)]; ++k)
        if (m_known[size_t(m_t.nb[size_t(cell)][size_t(k)])] == -1)
            out[n++] = m_t.nb[size_t(cell)][size_t(k)];
    return n;
}

// ------------------------------------------------------------------ one and two numbers

bool MineSolver::singles()
{
    bool progress = false;
    while (!m_singleQueue.empty()) {
        const int c = m_singleQueue.back();
        m_singleQueue.pop_back();
        m_queued[size_t(c)] &= uint8_t(~1);
        const int hidden = m_hidden[size_t(c)];
        const int left = m_left[size_t(c)];
        if (hidden == 0 || (left != 0 && left != hidden))
            continue;
        int16_t cells[8];
        const int n = hiddenAround(c, cells);
        for (int i = 0; i < n; ++i)
            set(cells[i], left == 0 ? 0 : 1);
        progress |= n > 0;
    }
    return progress;
}

// Compares two numbers that share hidden cells. Mines that only the second one sees minus mines
// that only the first one sees is fixed, which sometimes decides those cells.
bool MineSolver::pairStep(int a, int b, MineStep* out)
{
    if (m_number[size_t(b)] < 0 || m_hidden[size_t(b)] == 0)
        return false;
    int16_t ua[8];
    int16_t ub[8];
    const int na = hiddenAround(a, ua);
    const int nbn = hiddenAround(b, ub);
    int16_t onlyA[8];
    int16_t onlyB[8];
    int nA = 0;
    int nB = 0;
    for (int i = 0; i < na; ++i)
        if (std::find(ub, ub + nbn, ua[i]) == ub + nbn)
            onlyA[nA++] = ua[i];
    if (nA == na)
        return false; // nothing in common
    for (int j = 0; j < nbn; ++j)
        if (std::find(ua, ua + na, ub[j]) == ua + na)
            onlyB[nB++] = ub[j];
    if (nA + nB == 0)
        return false;
    const int d = m_left[size_t(b)] - m_left[size_t(a)];
    int valueA = -1;
    if (d == nB)
        valueA = 0;
    else if (-d == nA)
        valueA = 1;
    if (valueA < 0)
        return false;
    if (out) {
        out->rule = MineRule::Pair;
        out->sources = { a, b };
        for (int i = 0; i < nA; ++i)
            (valueA ? out->mines : out->safe).push_back(onlyA[i]);
        for (int i = 0; i < nB; ++i)
            (valueA ? out->safe : out->mines).push_back(onlyB[i]);
        return true;
    }
    for (int i = 0; i < nA; ++i)
        set(onlyA[i], valueA);
    for (int i = 0; i < nB; ++i)
        set(onlyB[i], valueA ^ 1);
    return true;
}

bool MineSolver::pairs()
{
    while (!m_pairQueue.empty()) {
        const int a = m_pairQueue.back();
        m_pairQueue.pop_back();
        m_queued[size_t(a)] &= uint8_t(~2);
        if (m_hidden[size_t(a)] == 0)
            continue;
        const int col = a % m_t.cols;
        const int row = a / m_t.cols;
        for (int r = std::max(0, row - 2); r <= std::min(m_t.rows - 1, row + 2); ++r) {
            for (int c = std::max(0, col - 2); c <= std::min(m_t.cols - 1, col + 2); ++c) {
                const int b = r * m_t.cols + c;
                if (b != a && pairStep(a, b, nullptr))
                    return true;
            }
        }
    }
    return false;
}

// ------------------------------------------------------------------ many numbers at once

MineSolver::Frontier MineSolver::frontier() const
{
    Frontier f;
    const int cells = m_t.cells();
    std::vector<int> constraintOf(size_t(cells), -1);
    for (int c = 0; c < cells; ++c) {
        if (m_number[size_t(c)] >= 0 && m_hidden[size_t(c)] > 0) {
            constraintOf[size_t(c)] = int(f.constraints.size());
            Constraint k;
            k.cell = c;
            k.left = m_left[size_t(c)];
            f.constraints.push_back(k);
        }
    }
    // Hidden cells that touch the same numbers are interchangeable.
    std::map<std::vector<int>, int> index;
    for (int c = 0; c < cells; ++c) {
        if (m_known[size_t(c)] != -1)
            continue;
        std::vector<int> touching;
        for (int k = 0; k < m_t.nbCount[size_t(c)]; ++k) {
            const int id = constraintOf[size_t(m_t.nb[size_t(c)][size_t(k)])];
            if (id >= 0)
                touching.push_back(id);
        }
        if (touching.empty())
            continue;
        ++f.cells;
        const auto [it, fresh] = index.try_emplace(touching, int(f.groups.size()));
        if (fresh) {
            Group g;
            g.constraints = touching;
            f.groups.push_back(g);
            for (int id : touching)
                f.constraints[size_t(id)].groups.push_back(it->second);
        }
        f.groups[size_t(it->second)].cells.push_back(int16_t(c));
    }
    // Independent parts of the frontier are solved separately.
    std::vector<uint8_t> seen(f.constraints.size(), 0);
    for (size_t start = 0; start < f.constraints.size(); ++start) {
        if (seen[start])
            continue;
        Component comp;
        std::vector<uint8_t> seenGroup(f.groups.size(), 0);
        comp.constraints.push_back(int(start));
        seen[start] = 1;
        for (size_t q = 0; q < comp.constraints.size(); ++q) {
            for (int g : f.constraints[size_t(comp.constraints[q])].groups) {
                if (seenGroup[size_t(g)])
                    continue;
                seenGroup[size_t(g)] = 1;
                comp.groups.push_back(g);
                for (int id : f.groups[size_t(g)].constraints) {
                    if (!seen[size_t(id)]) {
                        seen[size_t(id)] = 1;
                        comp.constraints.push_back(id);
                    }
                }
            }
        }
        f.components.push_back(std::move(comp));
    }
    return f;
}

namespace {

double choose(int n, int k)
{
    static const auto table = [] {
        std::array<std::array<double, 9>, 9> t {};
        for (size_t i = 0; i < 9; ++i) {
            t[i][0] = 1.0;
            for (size_t j = 1; j <= i; ++j)
                t[i][j] = t[i - 1][j - 1] + (j <= i - 1 ? t[i - 1][j] : 0.0);
        }
        return t;
    }();
    return table[size_t(n)][size_t(k)];
}

} // namespace

// Enumerates every way to distribute mines over the groups of a component.
bool MineSolver::solveComponent(const Frontier& f, Component& c) const
{
    const size_t n = c.groups.size();
    int cells = 0;
    for (int g : c.groups)
        cells += int(f.groups[size_t(g)].cells.size());
    c.ways.assign(size_t(cells + 1), 0.0);
    c.mineShare.assign(n, std::vector<double>(size_t(cells + 1), 0.0));
    std::vector<int> left(f.constraints.size(), 0); // mines still to place
    std::vector<int> room(f.constraints.size(), 0); // cells still undecided
    for (int id : c.constraints) {
        left[size_t(id)] = f.constraints[size_t(id)].left;
        for (int g : f.constraints[size_t(id)].groups)
            room[size_t(id)] += int(f.groups[size_t(g)].cells.size());
    }
    std::vector<int> mines(n, 0);
    int budget = 400000;
    auto place = [&](auto&& self, size_t i, int total, double weight) -> bool {
        if (--budget < 0)
            return false;
        if (i == n) {
            c.ways[size_t(total)] += weight;
            for (size_t k = 0; k < n; ++k)
                if (mines[k] > 0)
                    c.mineShare[k][size_t(total)] += weight * mines[k] / double(f.groups[size_t(c.groups[k])].cells.size());
            return true;
        }
        const Group& g = f.groups[size_t(c.groups[i])];
        const int size = int(g.cells.size());
        int most = size;
        int least = 0;
        for (int id : g.constraints) {
            most = std::min(most, left[size_t(id)]);
            least = std::max(least, left[size_t(id)] - (room[size_t(id)] - size));
        }
        for (int id : g.constraints)
            room[size_t(id)] -= size;
        bool ok = true;
        for (int k = least; k <= most && ok; ++k) {
            for (int id : g.constraints)
                left[size_t(id)] -= k;
            mines[i] = k;
            ok = self(self, i + 1, total + k, weight * choose(size, k));
            for (int id : g.constraints)
                left[size_t(id)] += k;
        }
        mines[i] = 0;
        for (int id : g.constraints)
            room[size_t(id)] += size;
        return ok;
    };
    c.complete = place(place, 0, 0, 1.0);
    return c.complete;
}

// A small set of numbers that already forces this group to be all mines (1) or all safe (0).
std::vector<int> MineSolver::explain(const Frontier& f, const Component& c, int group, int value) const
{
    // Can the chosen numbers alone be satisfied with the group doing the opposite?
    auto contradicts = [&](const std::vector<int>& chosen) {
        std::vector<int> groups { group };
        std::vector<uint8_t> active(f.constraints.size(), 0);
        for (int id : chosen)
            active[size_t(id)] = 1;
        for (int id : chosen)
            for (int g : f.constraints[size_t(id)].groups)
                if (std::find(groups.begin(), groups.end(), g) == groups.end())
                    groups.push_back(g);
        std::vector<int> left(f.constraints.size(), 0);
        std::vector<int> room(f.constraints.size(), 0);
        for (int id : chosen) {
            left[size_t(id)] = f.constraints[size_t(id)].left;
            for (int g : f.constraints[size_t(id)].groups)
                room[size_t(id)] += int(f.groups[size_t(g)].cells.size());
        }
        int budget = 60000;
        auto place = [&](auto&& self, size_t i) -> bool { // true = an arrangement exists
            if (--budget < 0)
                return true;
            if (i == groups.size())
                return true;
            const Group& g = f.groups[size_t(groups[i])];
            const int size = int(g.cells.size());
            int most = size;
            int least = 0;
            if (i == 0) {
                if (value == 1)
                    most = size - 1;
                else
                    least = 1;
            }
            for (int id : g.constraints) {
                if (!active[size_t(id)])
                    continue;
                most = std::min(most, left[size_t(id)]);
                least = std::max(least, left[size_t(id)] - (room[size_t(id)] - size));
            }
            for (int id : g.constraints)
                if (active[size_t(id)])
                    room[size_t(id)] -= size;
            bool found = false;
            for (int k = least; k <= most && !found; ++k) {
                for (int id : g.constraints)
                    if (active[size_t(id)])
                        left[size_t(id)] -= k;
                found = self(self, i + 1);
                for (int id : g.constraints)
                    if (active[size_t(id)])
                        left[size_t(id)] += k;
            }
            for (int id : g.constraints)
                if (active[size_t(id)])
                    room[size_t(id)] += size;
            return found;
        };
        return !place(place, 0);
    };
    // Start with the numbers nearest to the cell and widen until they suffice, then drop what is not needed.
    const int cell = f.groups[size_t(group)].cells.front();
    std::vector<int> near = c.constraints;
    auto distance = [&](int id) {
        const int other = f.constraints[size_t(id)].cell;
        return std::max(std::abs(other % m_t.cols - cell % m_t.cols), std::abs(other / m_t.cols - cell / m_t.cols));
    };
    std::stable_sort(near.begin(), near.end(), [&](int a, int b) { return distance(a) < distance(b); });
    std::vector<int> chosen;
    for (size_t size = 3; ; size = std::min(near.size(), size + 3)) {
        chosen.assign(near.begin(), near.begin() + long(std::min(size, near.size())));
        if (contradicts(chosen))
            break;
        if (size >= near.size())
            return {}; // needs the whole frontier (or more effort than a hint is worth)
    }
    for (size_t i = chosen.size(); i-- > 0;) {
        std::vector<int> fewer = chosen;
        fewer.erase(fewer.begin() + long(i));
        if (!fewer.empty() && contradicts(fewer))
            chosen = std::move(fewer);
    }
    std::vector<int> cells;
    for (int id : chosen)
        cells.push_back(f.constraints[size_t(id)].cell);
    return cells;
}

bool MineSolver::chains(MineStep* out)
{
    Frontier f = frontier();
    bool progress = false;
    for (Component& c : f.components) {
        if (!solveComponent(f, c))
            continue;
        const double total = std::accumulate(c.ways.begin(), c.ways.end(), 0.0);
        if (total <= 0.0)
            continue; // contradictory input, cannot happen on a real field
        int bestGroup = -1;
        int bestValue = 0;
        for (size_t k = 0; k < c.groups.size(); ++k) {
            const double share = std::accumulate(c.mineShare[k].begin(), c.mineShare[k].end(), 0.0);
            const bool safe = share <= 0.0;
            const bool mine = share >= total * (1.0 - 1e-12);
            if (!safe && !mine)
                continue;
            if (!out) {
                for (int16_t cell : f.groups[size_t(c.groups[k])].cells)
                    set(cell, mine ? 1 : 0);
                progress = true;
            } else if (bestGroup < 0 || (bestValue == 1 && safe)) {
                bestGroup = int(k);
                bestValue = mine ? 1 : 0;
            }
        }
        if (out && bestGroup >= 0) {
            const int g = c.groups[size_t(bestGroup)];
            MineStep step;
            step.rule = MineRule::Chain;
            step.sources = explain(f, c, g, bestValue);
            for (int16_t cell : f.groups[size_t(g)].cells)
                (bestValue ? step.mines : step.safe).push_back(cell);
            if (!out->isValid() || (out->safe.empty() && !step.safe.empty()))
                *out = std::move(step);
            progress = true;
            if (!out->safe.empty())
                return true;
        }
    }
    return progress;
}

std::vector<float> MineSolver::risk()
{
    const int cells = m_t.cells();
    std::vector<float> result(size_t(cells), -1.0f);
    for (int c = 0; c < cells; ++c)
        if (m_t.valid[size_t(c)] && m_known[size_t(c)] >= 0 && m_number[size_t(c)] < 0)
            result[size_t(c)] = float(m_known[size_t(c)]);
    if (m_unknownTotal == 0)
        return result;
    Frontier f = frontier();
    const int remaining = m_mines - m_minesFound;
    const int sea = m_unknownTotal - f.cells; // hidden cells far from every number
    bool complete = true;
    for (Component& c : f.components)
        complete &= solveComponent(f, c);
    if (!complete) {
        // Too tangled to count: the usual local estimate.
        const float density = float(remaining) / float(std::max(1, m_unknownTotal));
        for (int c = 0; c < cells; ++c) {
            if (m_known[size_t(c)] != -1)
                continue;
            float worst = -1.0f;
            for (int k = 0; k < m_t.nbCount[size_t(c)]; ++k) {
                const int n = m_t.nb[size_t(c)][size_t(k)];
                if (m_number[size_t(n)] >= 0 && m_hidden[size_t(n)] > 0)
                    worst = std::max(worst, float(m_left[size_t(n)]) / float(m_hidden[size_t(n)]));
            }
            result[size_t(c)] = std::clamp(worst < 0.0f ? density : worst, 0.01f, 0.99f);
        }
        return result;
    }

    // Arrangements of the sea for each number of mines on the frontier, relative to the largest.
    auto logChoose = [](int n, int k) {
        return k < 0 || k > n ? -1e300 : std::lgamma(n + 1.0) - std::lgamma(k + 1.0) - std::lgamma(n - k + 1.0);
    };
    const int most = f.cells;
    std::vector<double> seaWays(size_t(most + 1), 0.0);
    double top = -1e300;
    for (int t = 0; t <= most; ++t)
        top = std::max(top, logChoose(sea, remaining - t));
    for (int t = 0; t <= most; ++t) {
        const double w = logChoose(sea, remaining - t);
        seaWays[size_t(t)] = w <= -1e299 ? 0.0 : std::exp(w - top);
    }
    // For every component: how the others and the sea combine for a given number of its own mines.
    const size_t n = f.components.size();
    auto convolve = [&](const std::vector<double>& a, const std::vector<double>& b) {
        std::vector<double> r(size_t(most + 1), 0.0);
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i] > 0.0)
                for (size_t j = 0; j < b.size() && i + j <= size_t(most); ++j)
                    r[i + j] += a[i] * b[j];
        return r;
    };
    std::vector<std::vector<double>> before(n + 1);
    std::vector<std::vector<double>> after(n + 1);
    before[0] = { 1.0 };
    after[n] = { 1.0 };
    auto scaled = [](std::vector<double> v) {
        const double biggest = *std::max_element(v.begin(), v.end());
        if (biggest > 0.0)
            for (double& x : v)
                x /= biggest;
        return v;
    };
    for (size_t i = 0; i < n; ++i)
        before[i + 1] = scaled(convolve(before[i], f.components[i].ways));
    for (size_t i = n; i-- > 0;)
        after[i] = scaled(convolve(after[i + 1], f.components[i].ways));
    for (size_t i = 0; i < n; ++i) {
        const Component& c = f.components[i];
        const std::vector<double> others = convolve(before[i], after[i + 1]);
        std::vector<double> factor(c.ways.size(), 0.0);
        double total = 0.0;
        for (size_t own = 0; own < c.ways.size(); ++own) {
            for (size_t rest = 0; rest < others.size() && own + rest <= size_t(most); ++rest)
                factor[own] += others[rest] * seaWays[own + rest];
            total += c.ways[own] * factor[own];
        }
        if (total <= 0.0)
            continue;
        for (size_t k = 0; k < c.groups.size(); ++k) {
            double mine = 0.0;
            double impossible = 0.0; // weight of arrangements where the cell is not a mine
            for (size_t own = 0; own < c.ways.size(); ++own) {
                mine += c.mineShare[k][own] * factor[own];
                impossible += (c.ways[own] - c.mineShare[k][own]) * factor[own];
            }
            float p = float(mine / total);
            if (mine <= 0.0)
                p = 0.0f;
            else if (impossible <= total * 1e-12)
                p = 1.0f;
            else
                p = std::clamp(p, 0.0005f, 0.9995f);
            for (int16_t cell : f.groups[size_t(c.groups[k])].cells)
                result[size_t(cell)] = p;
        }
    }
    if (sea > 0) {
        const std::vector<double>& all = before[n];
        double total = 0.0;
        double mines = 0.0;
        for (size_t t = 0; t < all.size() && t <= size_t(most); ++t) {
            const double w = all[t] * seaWays[t];
            total += w;
            mines += w * double(remaining - int(t));
        }
        const double p = total > 0.0 ? mines / (total * sea) : double(remaining) / sea;
        const float value = p <= 1e-9 ? 0.0f : (p >= 1.0 - 1e-9 ? 1.0f : float(std::clamp(p, 0.0005, 0.9995)));
        for (int c = 0; c < cells; ++c)
            if (m_known[size_t(c)] == -1 && result[size_t(c)] < 0.0f)
                result[size_t(c)] = value;
    }
    return result;
}

bool MineSolver::count(MineStep* out)
{
    if (m_unknownTotal == 0)
        return false;
    const std::vector<float> p = risk();
    MineStep step;
    step.rule = MineRule::Count;
    for (int c = 0; c < m_t.cells(); ++c) {
        if (m_known[size_t(c)] != -1)
            continue;
        if (p[size_t(c)] == 0.0f)
            step.safe.push_back(c);
        else if (p[size_t(c)] == 1.0f)
            step.mines.push_back(c);
    }
    if (step.safe.empty() && step.mines.empty())
        return false;
    if (out)
        *out = std::move(step);
    else
        apply(step);
    return true;
}

// ------------------------------------------------------------------ public interface

MineRule MineSolver::advance(MineRule limit)
{
    if (singles())
        return MineRule::Single;
    if (limit >= MineRule::Pair && pairs())
        return MineRule::Pair;
    if (lastCells())
        return MineRule::Pair; // counting to zero is as easy as comparing two numbers
    if (limit >= MineRule::Chain && chains(nullptr))
        return MineRule::Chain;
    // Counting only helps near the end, when few hidden cells are out of sight.
    if (limit >= MineRule::Count && count(nullptr))
        return MineRule::Count;
    return MineRule::None;
}

MineStep MineSolver::nextStep(MineRule limit)
{
    MineStep fallback;
    const int cells = m_t.cells();
    for (int c = 0; c < cells; ++c) {
        if (m_number[size_t(c)] < 0 || m_hidden[size_t(c)] == 0)
            continue;
        const int left = m_left[size_t(c)];
        if (left != 0 && left != m_hidden[size_t(c)])
            continue;
        if (left != 0 && fallback.isValid())
            continue;
        MineStep step;
        step.rule = MineRule::Single;
        step.sources = { c };
        int16_t hidden[8];
        const int n = hiddenAround(c, hidden);
        for (int i = 0; i < n; ++i)
            (left == 0 ? step.safe : step.mines).push_back(hidden[i]);
        if (left == 0)
            return step;
        fallback = std::move(step);
    }
    if (fallback.isValid() || limit < MineRule::Pair)
        return fallback;
    for (int a = 0; a < cells; ++a) {
        if (m_number[size_t(a)] < 0 || m_hidden[size_t(a)] == 0)
            continue;
        const int col = a % m_t.cols;
        const int row = a / m_t.cols;
        for (int r = std::max(0, row - 2); r <= std::min(m_t.rows - 1, row + 2); ++r) {
            for (int k = std::max(0, col - 2); k <= std::min(m_t.cols - 1, col + 2); ++k) {
                const int b = r * m_t.cols + k;
                if (b == a)
                    continue;
                MineStep step;
                if (!pairStep(a, b, &step))
                    continue;
                if (!step.safe.empty())
                    return step;
                if (!fallback.isValid())
                    fallback = std::move(step);
            }
        }
    }
    if (fallback.isValid() || limit < MineRule::Chain)
        return fallback;
    if (chains(&fallback) || limit < MineRule::Count)
        return fallback;
    count(&fallback);
    return fallback;
}

void MineSolver::apply(const MineStep& step)
{
    for (int c : step.safe)
        set(c, 0);
    for (int c : step.mines)
        set(c, 1);
}

} // namespace plota
