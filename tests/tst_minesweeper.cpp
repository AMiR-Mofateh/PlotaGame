#include "games/Minesweeper.h"

#include <QElapsedTimer>
#include <QtTest>

#include <cstdlib>
#include <set>
#include <vector>

using namespace plota;

namespace {

int countMines(const Minesweeper& g)
{
    int n = 0;
    for (int c = 0; c < g.cellCount(); ++c)
        n += g.isMine(c) ? 1 : 0;
    return n;
}

// Reveals cells chosen by the solver (or a safe cell using the ground truth when logic is stuck).
bool clearWithKnowledge(Minesweeper& g, bool allowGroundTruth)
{
    int guard = 0;
    while (!g.isOver() && guard++ < 10000) {
        const auto h = g.hint();
        if (h) {
            if (h->mine)
                g.toggleFlag(h->cell);
            else if (g.isFlagged(h->cell))
                g.toggleFlag(h->cell);
            else
                g.reveal(h->cell);
            continue;
        }
        if (!allowGroundTruth)
            return false;
        for (int c = 0; c < g.cellCount(); ++c) {
            if (!g.isRevealed(c) && !g.isMine(c) && !g.isFlagged(c)) {
                g.reveal(c);
                break;
            }
        }
    }
    return g.state() == Minesweeper::State::Won;
}

} // namespace

class MinesweeperTest : public QObject {
    Q_OBJECT

private slots:
    void levels()
    {
        QCOMPARE(QByteArray(minesweeperLevel(0).id), QByteArray("beginner"));
        QCOMPARE(minesweeperLevel(0).mines, 10);
        QCOMPARE(minesweeperLevel(1).cols * minesweeperLevel(1).rows, 256);
        QCOMPARE(minesweeperLevel(2).mines, 99);
        QCOMPARE(minesweeperLevel(2).cols, 30);
    }

    void firstClickOpensAnArea()
    {
        for (int level = 0; level < kMinesweeperLevels; ++level) {
            const auto& L = minesweeperLevel(level);
            for (uint64_t seed = 1; seed <= 40; ++seed) {
                Minesweeper g(L.cols, L.rows, L.mines, seed);
                const int click = g.index(int(seed * 7) % L.cols, int(seed * 3) % L.rows);
                QCOMPARE(g.state(), Minesweeper::State::Ready);
                const std::vector<int> opened = g.reveal(click);
                QVERIFY(g.isGenerated());
                QCOMPARE(countMines(g), L.mines);
                QVERIFY(g.state() == Minesweeper::State::Playing || g.state() == Minesweeper::State::Won);
                QCOMPARE(g.adjacentMines(click), 0);
                QVERIFY(opened.size() >= 4);
                QCOMPARE(int(opened.size()), g.revealedCount());
            }
        }
    }

    void numbersMatchMines()
    {
        Minesweeper g(30, 16, 99, 77);
        g.generateFor(g.index(10, 8));
        for (int c = 0; c < g.cellCount(); ++c) {
            int n = 0;
            for (int dr = -1; dr <= 1; ++dr)
                for (int dc = -1; dc <= 1; ++dc)
                    if ((dr || dc) && g.contains(g.colOf(c) + dc, g.rowOf(c) + dr))
                        n += g.isMine(g.index(g.colOf(c) + dc, g.rowOf(c) + dr)) ? 1 : 0;
            QCOMPARE(g.adjacentMines(c), n);
        }
    }

    void floodFillMatchesBruteForce()
    {
        for (uint64_t seed = 1; seed <= 25; ++seed) {
            Minesweeper g(16, 16, 40, seed);
            const int click = g.index(8, 8);
            g.reveal(click);
            // Brute force: connected zero region of the click plus its border.
            std::set<int> expected;
            std::vector<int> stack { click };
            std::set<int> seen { click };
            while (!stack.empty()) {
                const int c = stack.back();
                stack.pop_back();
                expected.insert(c);
                if (g.adjacentMines(c) != 0)
                    continue;
                std::array<int, 8> nb {};
                const int n = g.neighbours(c, nb);
                for (int k = 0; k < n; ++k)
                    if (!g.isMine(nb[size_t(k)]) && seen.insert(nb[size_t(k)]).second)
                        stack.push_back(nb[size_t(k)]);
            }
            std::set<int> actual;
            for (int c = 0; c < g.cellCount(); ++c)
                if (g.isRevealed(c))
                    actual.insert(c);
            QCOMPARE(actual, expected);
        }
    }

    void flagsAndChord()
    {
        bool testedGood = false;
        bool testedBad = false;
        for (uint64_t seed = 1; seed <= 200 && !(testedGood && testedBad); ++seed) {
            for (int variant = 0; variant < 2; ++variant) {
                Minesweeper g(16, 16, 40, seed);
                g.reveal(g.index(8, 8));
                // A revealed number with at least one hidden safe neighbour.
                int target = -1;
                for (int c = 0; c < g.cellCount() && target < 0; ++c) {
                    if (!g.isRevealed(c) || g.adjacentMines(c) == 0)
                        continue;
                    std::array<int, 8> nb {};
                    const int n = g.neighbours(c, nb);
                    for (int k = 0; k < n; ++k)
                        if (!g.isRevealed(nb[size_t(k)]) && !g.isMine(nb[size_t(k)]))
                            target = c;
                }
                if (target < 0)
                    continue;
                std::array<int, 8> nb {};
                const int n = g.neighbours(target, nb);
                if (variant == 0) {
                    for (int k = 0; k < n; ++k)
                        if (g.isMine(nb[size_t(k)]))
                            QVERIFY(g.toggleFlag(nb[size_t(k)]));
                    QVERIFY(g.canChord(target));
                    const std::vector<int> opened = g.chord(target);
                    QVERIFY(!opened.empty());
                    QVERIFY(g.state() != Minesweeper::State::Lost);
                    for (int k = 0; k < n; ++k)
                        QVERIFY(g.isRevealed(nb[size_t(k)]) || g.isMine(nb[size_t(k)]));
                    testedGood = true;
                } else {
                    // Flag the right number of cells but put one flag on a safe cell.
                    int flags = 0;
                    int wrong = -1;
                    for (int k = 0; k < n; ++k)
                        if (!g.isRevealed(nb[size_t(k)]) && !g.isMine(nb[size_t(k)]) && wrong < 0)
                            wrong = nb[size_t(k)];
                    QVERIFY(g.toggleFlag(wrong));
                    ++flags;
                    for (int k = 0; k < n && flags < g.adjacentMines(target); ++k) {
                        if (g.isMine(nb[size_t(k)])) {
                            QVERIFY(g.toggleFlag(nb[size_t(k)]));
                            ++flags;
                        }
                    }
                    bool hiddenMine = false;
                    for (int k = 0; k < n; ++k)
                        hiddenMine |= g.isMine(nb[size_t(k)]) && !g.isFlagged(nb[size_t(k)]);
                    if (!hiddenMine || flags != g.adjacentMines(target))
                        continue;
                    QVERIFY(g.canChord(target));
                    g.chord(target);
                    QCOMPARE(g.state(), Minesweeper::State::Lost);
                    QVERIFY(g.isMine(g.explodedCell()));
                    testedBad = true;
                }
            }
        }
        QVERIFY(testedGood);
        QVERIFY(testedBad);
    }

    void winAndLoss()
    {
        Minesweeper win(9, 9, 10, 5);
        win.reveal(win.index(4, 4));
        for (int c = 0; c < win.cellCount(); ++c)
            if (!win.isMine(c))
                win.reveal(c);
        QCOMPARE(win.state(), Minesweeper::State::Won);
        QCOMPARE(win.minesLeft(), 0);
        for (int c = 0; c < win.cellCount(); ++c)
            QCOMPARE(win.isFlagged(c), win.isMine(c));
        QVERIFY(win.reveal(0).empty()); // no actions after the end

        Minesweeper lose(9, 9, 10, 6);
        lose.reveal(lose.index(4, 4));
        int mine = -1;
        for (int c = 0; c < lose.cellCount() && mine < 0; ++c)
            if (lose.isMine(c))
                mine = c;
        QVERIFY(lose.toggleFlag(mine));
        QVERIFY(lose.reveal(mine).empty()); // flagged cells are protected
        QVERIFY(lose.toggleFlag(mine));
        lose.reveal(mine);
        QCOMPARE(lose.state(), Minesweeper::State::Lost);
        QCOMPARE(lose.explodedCell(), mine);
    }

    void solverIsSound()
    {
        int checked = 0;
        for (uint64_t seed = 1; seed <= 60; ++seed) {
            const auto& L = minesweeperLevel(int(seed % 3));
            Minesweeper g(L.cols, L.rows, L.mines, seed);
            g.reveal(g.index(L.cols / 2, L.rows / 2));
            std::srand(unsigned(seed));
            for (int step = 0; step < 40 && !g.isOver(); ++step) {
                for (const auto& d : g.deductions()) {
                    QCOMPARE(d.mine, g.isMine(d.cell));
                    ++checked;
                }
                // Advance with a random safe cell (ground truth) to reach varied positions.
                int c = std::rand() % g.cellCount();
                for (int tries = 0; tries < g.cellCount() && (g.isRevealed(c) || g.isMine(c)); ++tries)
                    c = (c + 1) % g.cellCount();
                if (!g.isRevealed(c) && !g.isMine(c))
                    g.reveal(c);
            }
        }
        QVERIFY(checked > 1000);
    }

    void guessFreeBoardsAreClearedByLogic()
    {
        for (int level = 0; level < kMinesweeperLevels; ++level) {
            const auto& L = minesweeperLevel(level);
            int guessFree = 0;
            const int boards = level == 2 ? 6 : 12;
            qint64 worstMs = 0;
            for (int i = 0; i < boards; ++i) {
                Minesweeper g(L.cols, L.rows, L.mines, 1000 + uint64_t(i) * 7919, true);
                QElapsedTimer t;
                t.start();
                const int first = g.index(L.cols / 2, L.rows / 2);
                g.reveal(first);
                worstMs = std::max(worstMs, t.elapsed());
                if (!g.isGuessFree())
                    continue;
                ++guessFree;
                QVERIFY(clearWithKnowledge(g, false));
            }
            qInfo("%s: %d/%d guess-free, slowest generation %lld ms", L.id, guessFree, boards, qlonglong(worstMs));
            QVERIFY(guessFree >= boards - 1);
            QVERIFY(worstMs < 2500);
        }
    }

    void threeBVMatchesAnOptimalClicker()
    {
        for (uint64_t seed = 1; seed <= 30; ++seed) {
            Minesweeper g(16, 16, 40, seed);
            g.generateFor(g.index(0, 0));
            const int bv = g.threeBV();
            int clicks = 0;
            // Openings first, then the remaining numbers: exactly 3BV clicks clear the board.
            for (int c = 0; c < g.cellCount(); ++c)
                if (!g.isMine(c) && g.adjacentMines(c) == 0 && !g.isRevealed(c)) {
                    g.reveal(c);
                    ++clicks;
                }
            for (int c = 0; c < g.cellCount(); ++c)
                if (!g.isMine(c) && !g.isRevealed(c)) {
                    g.reveal(c);
                    ++clicks;
                }
            QCOMPARE(g.state(), Minesweeper::State::Won);
            QCOMPARE(clicks, bv);
        }
    }

    void hintsAndGuesses()
    {
        Minesweeper g(9, 9, 10, 3);
        QVERIFY(!g.hint().has_value());           // nothing to deduce before the first click
        QCOMPARE(g.bestGuess(), g.index(4, 4));   // start in the middle
        g.reveal(g.index(4, 4));
        QVERIFY(clearWithKnowledge(g, true));
        // A wrong flag is reported first.
        Minesweeper w(16, 16, 40, 9);
        w.reveal(w.index(8, 8));
        const auto all = w.deductions();
        for (const auto& d : all) {
            if (!d.mine) {
                QVERIFY(w.toggleFlag(d.cell));
                const auto h = w.hint();
                QVERIFY(h.has_value());
                QCOMPARE(h->cell, d.cell);
                QVERIFY(!h->mine);
                break;
            }
        }
        const int guess = w.bestGuess();
        QVERIFY(guess >= 0 && !w.isRevealed(guess));
    }
};

QTEST_GUILESS_MAIN(MinesweeperTest)
#include "tst_minesweeper.moc"
