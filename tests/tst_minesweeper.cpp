#include "games/Minesweeper.h"
#include "games/MinesweeperStages.h"

#include <QElapsedTimer>
#include <QtTest>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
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
        QCOMPARE(kMinesweeperLevels, 5);
        double density = 0.0;
        for (int i = 0; i < kMinesweeperLevels; ++i) {
            const auto& L = minesweeperLevel(i);
            QVERIFY(double(L.mines) / (L.cols * L.rows) > density); // every level is denser than the one before
            density = double(L.mines) / (L.cols * L.rows);
        }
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

    void solverMatchesBruteForce()
    {
        // Small fields: enumerate every arrangement that fits the visible numbers and compare the
        // exact chances and the deductions with it.
        int certain = 0;
        for (uint64_t seed = 1; seed <= 60; ++seed) {
            Minesweeper g(6, 5, 7, seed);
            g.reveal(g.index(int(seed % 6), int(seed % 5)));
            for (int step = 0; step < int(seed % 3) && g.state() == Minesweeper::State::Playing; ++step)
                for (int c = 0; c < g.cellCount(); ++c)
                    if (!g.isRevealed(c) && !g.isMine(c)) {
                        g.reveal(c);
                        break;
                    }
            if (g.state() != Minesweeper::State::Playing)
                continue;
            std::vector<int> hidden;
            for (int c = 0; c < g.cellCount(); ++c)
                if (!g.isRevealed(c))
                    hidden.push_back(c);
            if (hidden.size() > 20)
                continue;
            std::vector<double> count(size_t(g.cellCount()), 0.0);
            double total = 0;
            for (uint32_t mask = 0; mask < (1u << hidden.size()); ++mask) {
                if (std::popcount(mask) != g.mineCount())
                    continue;
                std::vector<uint8_t> mine(size_t(g.cellCount()), 0);
                for (size_t i = 0; i < hidden.size(); ++i)
                    mine[size_t(hidden[i])] = (mask >> i) & 1;
                bool fits = true;
                for (int c = 0; c < g.cellCount() && fits; ++c) {
                    if (!g.isRevealed(c))
                        continue;
                    std::array<int, 8> nb {};
                    const int n = g.neighbours(c, nb);
                    int sum = 0;
                    for (int k = 0; k < n; ++k)
                        sum += mine[size_t(nb[size_t(k)])];
                    fits = sum == g.adjacentMines(c);
                }
                if (!fits)
                    continue;
                ++total;
                for (int c : hidden)
                    count[size_t(c)] += mine[size_t(c)];
            }
            QVERIFY(total > 0);
            const std::vector<float> risks = g.risks();
            for (int c : hidden) {
                QVERIFY(std::abs(risks[size_t(c)] - count[size_t(c)] / total) < 1e-3);
                certain += count[size_t(c)] == 0 || count[size_t(c)] == total ? 1 : 0;
            }
            // Everything that is certain must be found by the deductions, too.
            std::set<int> found;
            for (const auto& d : g.deductions()) {
                QCOMPARE(d.mine, g.isMine(d.cell));
                found.insert(d.cell);
            }
            for (int c : hidden)
                if (count[size_t(c)] == 0 || count[size_t(c)] == total)
                    QVERIFY(found.count(c) == 1);
        }
        QVERIFY(certain > 100);
    }

    void explainedHintsAreTrueAndUseVisibleNumbers()
    {
        for (int logic = 0; logic < 3; ++logic) {
            MinesweeperSetup setup;
            setup.cols = 16;
            setup.rows = 12;
            setup.mines = 34;
            setup.noGuess = true;
            setup.logic = MineLogic(logic);
            for (uint64_t seed = 1; seed <= 6; ++seed) {
                setup.seed = seed;
                Minesweeper g(setup);
                g.reveal(g.index(8, 6));
                QVERIFY(g.isGuessFree());
                int guard = 0;
                while (g.state() == Minesweeper::State::Playing && ++guard < 400) {
                    const MineStep step = g.explainedHint();
                    QVERIFY(step.isValid());
                    QVERIFY(!step.safe.empty() || !step.mines.empty());
                    for (int c : step.sources) {
                        QVERIFY(g.isRevealed(c));
                        QVERIFY(g.adjacentMines(c) > 0);
                    }
                    for (int c : step.mines) {
                        QVERIFY(g.isMine(c));
                        QVERIFY(!g.isFlagged(c)); // nothing the player has marked already
                        QVERIFY(g.toggleFlag(c));
                    }
                    for (int c : step.safe) {
                        QVERIFY(!g.isMine(c));
                        g.reveal(c);
                    }
                }
                QCOMPARE(g.state(), Minesweeper::State::Won);
            }
        }
    }

    void harderLogicNeedsMoreThinking()
    {
        int chains[3] = {};
        for (int logic = 0; logic < 3; ++logic) {
            for (uint64_t seed = 1; seed <= 4; ++seed) {
                MinesweeperSetup setup;
                setup.cols = 20;
                setup.rows = 16;
                setup.mines = 62;
                setup.noGuess = true;
                setup.logic = MineLogic(logic);
                setup.seed = seed;
                Minesweeper g(setup);
                const int start = g.index(10, 8);
                g.generateFor(start);
                QVERIFY(g.isGuessFree());
                QVERIFY(g.solvableFrom(start));
                chains[logic] += g.rating().chainSteps;
                // The same seed gives the same field on every computer.
                Minesweeper again(setup);
                again.generateFor(start);
                for (int c = 0; c < g.cellCount(); ++c)
                    QCOMPARE(again.isMine(c), g.isMine(c));
            }
        }
        QCOMPARE(chains[0], 0);
        QVERIFY(chains[1] >= 4);
        QVERIFY(chains[2] > chains[1] * 2);
    }

    void livesAndSecondChance()
    {
        MinesweeperSetup setup;
        setup.cols = 12;
        setup.rows = 10;
        setup.mines = 24;
        setup.lives = 3;
        setup.seed = 9;
        Minesweeper g(setup);
        g.reveal(g.index(6, 5));
        std::vector<int> mines;
        for (int c = 0; c < g.cellCount(); ++c)
            if (g.isMine(c))
                mines.push_back(c);
        QCOMPARE(g.livesLeft(), 3);
        QCOMPARE(g.reveal(mines[0]), std::vector<int> { mines[0] });
        QCOMPARE(g.state(), Minesweeper::State::Playing);
        QCOMPARE(g.livesLeft(), 2);
        QVERIFY(g.isBlown(mines[0]));
        QCOMPARE(g.minesLeft(), g.mineCount() - 1); // a blown mine counts as found
        QVERIFY(!g.toggleFlag(mines[0]));
        g.reveal(mines[1]);
        QCOMPARE(g.livesLeft(), 1);
        g.reveal(mines[2]);
        QCOMPARE(g.state(), Minesweeper::State::Lost);
        QCOMPARE(g.explodedCell(), mines[2]);
        QVERIFY(g.reveal(0).empty());

        // A second chance goes back to the moment before; the field can still be won.
        QVERIFY(g.revive());
        QVERIFY(g.wasRevived());
        QCOMPARE(g.state(), Minesweeper::State::Playing);
        QCOMPARE(g.livesLeft(), 1);
        QVERIFY(!g.revive());
        QVERIFY(clearWithKnowledge(g, true));
        for (int c : mines)
            QVERIFY(!g.isRevealed(c));
    }

    void quickFlagsMarkOnlyMines()
    {
        int flagged = 0;
        for (uint64_t seed = 1; seed <= 30; ++seed) {
            Minesweeper g(16, 16, 40, seed);
            g.reveal(g.index(8, 8));
            for (int c = 0; c < g.cellCount(); ++c) {
                if (!g.isRevealed(c))
                    continue;
                for (int flag : g.flagObvious(c)) {
                    QVERIFY(g.isMine(flag));
                    QVERIFY(g.isFlagged(flag));
                    ++flagged;
                }
                QVERIFY(g.flagObvious(c).empty()); // nothing is flagged twice
            }
        }
        QVERIFY(flagged > 30);
    }

    void oddsExplainALoss()
    {
        int certain = 0;
        for (uint64_t seed = 1; seed <= 20; ++seed) {
            Minesweeper g(16, 16, 40, seed);
            g.reveal(g.index(8, 8));
            const std::vector<float> risks = g.risks();
            for (int c = 0; c < g.cellCount(); ++c) {
                if (g.isRevealed(c))
                    continue;
                const Minesweeper::Odds odds = g.odds(c);
                QCOMPARE(odds.risk, risks[size_t(c)]);
                QVERIFY(odds.better != c);
                if (odds.better >= 0) {
                    for (int other = 0; other < g.cellCount(); ++other)
                        if (other != c && risks[size_t(other)] >= 0.0f)
                            QVERIFY(odds.betterRisk <= risks[size_t(other)]);
                    if (odds.betterRisk <= 0.0005f) {
                        QVERIFY(!g.isMine(odds.better));
                        ++certain;
                    }
                }
                break; // one tile per field is enough
            }
        }
        QVERIFY(certain > 5);
    }

    void everyStageIsFairAndPlayable()
    {
        int lastPar = 0;
        for (int n = 1; n <= kMinesweeperStages; ++n) {
            const MinesweeperStage stage = minesweeperStage(n);
            QCOMPARE(stage.number, n);
            QCOMPARE(stage.chapter, (n - 1) / kStagesPerChapter);
            QVERIFY(stage.setup.noGuess);
            QCOMPARE(stage.setup.lives, 3);
            QVERIFY(stage.setup.cols <= 32 && stage.setup.rows <= 20);
            QVERIFY(stage.parSeconds >= 15);
            // Generating all sixty would take a while: the last chapters are sampled.
            if (n > 45 && n % 5 != 0)
                continue;
            Minesweeper g(stage.setup);
            QVERIFY(g.isPlayable(stage.startCell));
            g.generateFor(stage.startCell);
            QVERIFY2(g.isGuessFree(), qPrintable(QString::number(n)));
            QVERIFY(g.solvableFrom(stage.startCell));
            QCOMPARE(countMines(g), g.mineCount());
            for (int c = 0; c < g.cellCount(); ++c)
                QVERIFY(g.isPlayable(c) || !g.isMine(c));
            const int opened = int(g.reveal(stage.startCell).size());
            QVERIFY(opened >= 9);
            QVERIFY(opened < g.safeCellCount());
            if (n % 10 == 1) {
                QVERIFY(stage.parSeconds > lastPar); // every chapter starts harder than the one before
                lastPar = stage.parSeconds;
            }
        }
    }

    void shapedFieldsAndDailies()
    {
        for (MineShape shape : { MineShape::Ellipse, MineShape::Diamond, MineShape::Ring, MineShape::Cross, MineShape::Heart,
                                 MineShape::Hourglass, MineShape::Skull, MineShape::Islands, MineShape::Crown }) {
            const std::vector<uint8_t> mask = mineShapeMask(shape, 24, 18);
            QCOMPARE(int(mask.size()), 24 * 18);
            const int cells = int(std::count(mask.begin(), mask.end(), 1));
            QVERIFY(cells > 24 * 18 / 3 && cells < 24 * 18);
            MinesweeperSetup setup;
            setup.cols = 24;
            setup.rows = 18;
            setup.mines = cells / 6;
            setup.shape = mask;
            setup.noGuess = true;
            setup.seed = 5;
            Minesweeper g(setup);
            const int start = minesweeperStartCell(setup);
            g.reveal(start);
            QVERIFY(g.isGuessFree());
            QCOMPARE(g.safeCellCount(), cells - setup.mines);
            for (int c = 0; c < g.cellCount(); ++c) {
                if (g.isPlayable(c))
                    continue;
                QVERIFY(g.reveal(c).empty());
                QVERIFY(!g.toggleFlag(c));
                QVERIFY(g.risks()[size_t(c)] < 0.0f);
            }
            QVERIFY(clearWithKnowledge(g, false));
        }
        // A new field every day, harder towards the end of the week.
        for (int weekday = 0; weekday < 7; ++weekday) {
            const MinesweeperStage a = minesweeperDaily(2461400 + weekday, weekday);
            const MinesweeperStage b = minesweeperDaily(2461401 + weekday, weekday);
            QVERIFY(a.setup.seed != b.setup.seed);
        }
        QVERIFY(minesweeperDaily(2461400, 6).parSeconds > minesweeperDaily(2461400, 0).parSeconds);
        QCOMPARE(minesweeperStars(0, 50000, 60, false), 3);
        QCOMPARE(minesweeperStars(1, 50000, 60, false), 2);
        QCOMPARE(minesweeperStars(2, 90000, 60, false), 1);
        QCOMPARE(minesweeperStars(0, 50000, 60, true), 1);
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
