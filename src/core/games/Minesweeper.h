#pragma once

#include "games/MinesweeperSolver.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace plota {

struct MinesweeperLevel {
    const char* id; // stable key used for records ("beginner", "intermediate", ...)
    int cols;
    int rows;
    int mines;
};

constexpr int kMinesweeperLevels = 5;
// 0 beginner, 1 intermediate, 2 expert, 3 master, 4 nightmare
const MinesweeperLevel& minesweeperLevel(int index);

// How much thinking a guess-free field demands.
enum class MineLogic : uint8_t {
    Basic,    // one or two numbers at a time are always enough
    Tricky,   // now and then several numbers have to be combined
    Fiendish, // long chains of numbers, again and again
};

struct MinesweeperSetup {
    int cols = 9;
    int rows = 9;
    int mines = 10;
    uint64_t seed = 1;
    bool noGuess = false;
    MineLogic logic = MineLogic::Basic; // only for guess-free fields
    int lives = 1;                      // mines you may step on before the game is lost, plus one
    std::vector<uint8_t> shape;         // 1 = playable cell; empty = the whole rectangle
    int candidates = 1;                 // guess-free fields to choose the most interesting one from
};

// Minesweeper on any shape of field. The mines are laid when the first cell is opened, so the
// first click always opens an empty region. With `noGuess` the field is built so that it can be
// cleared by pure logic from that first click: wherever the solver gets stuck, mines are moved
// until it can go on.
class Minesweeper {
public:
    enum class State : uint8_t { Ready, Playing, Won, Lost };

    struct Deduction {
        int cell = -1;
        bool mine = false;
    };

    // What the numbers say about opening one particular tile.
    struct Odds {
        float risk = -1.0f; // chance that it is a mine
        int better = -1;    // the safest other tile, -1 if there is none
        float betterRisk = -1.0f;
    };

    // How the solver cleared a generated field.
    struct Rating {
        int pairSteps = 0;
        int chainSteps = 0; // steps that needed several numbers or the mine count
    };

    explicit Minesweeper(const MinesweeperSetup& setup);
    Minesweeper(int cols, int rows, int mines, uint64_t seed, bool noGuess = false);

    const MinesweeperSetup& setup() const { return m_setup; }
    int cols() const { return m_topology.cols; }
    int rows() const { return m_topology.rows; }
    int cellCount() const { return m_topology.cells(); }
    int mineCount() const { return m_mines; }
    int index(int col, int row) const { return row * cols() + col; }
    int colOf(int cell) const { return cell % cols(); }
    int rowOf(int cell) const { return cell / cols(); }
    bool contains(int col, int row) const { return col >= 0 && row >= 0 && col < cols() && row < rows(); }
    bool isPlayable(int cell) const { return m_topology.valid[size_t(cell)] != 0; } // part of the field's shape

    State state() const { return m_state; }
    bool isOver() const { return m_state == State::Won || m_state == State::Lost; }
    bool isGenerated() const { return m_generated; }
    bool wantsNoGuess() const { return m_setup.noGuess; }
    bool isGuessFree() const { return m_guessFree; }
    const Rating& rating() const { return m_rating; }

    bool isRevealed(int cell) const { return m_revealed[size_t(cell)] != 0; }
    bool isFlagged(int cell) const { return m_flagged[size_t(cell)] != 0; }
    bool isMine(int cell) const { return m_mine[size_t(cell)] != 0; } // false until generated
    bool isBlown(int cell) const { return m_blown[size_t(cell)] != 0; } // stepped on, but the game went on
    int adjacentMines(int cell) const { return m_adjacent[size_t(cell)]; }
    int explodedCell() const { return m_exploded; }
    int flagCount() const { return m_flags; }
    int minesLeft() const { return m_mines - m_flags; }
    int revealedCount() const { return m_revealedCount; }
    int safeCellCount() const { return m_topology.validCount - m_mines; }
    int livesLeft() const { return m_livesLeft; }
    int livesLost() const { return m_livesLost; }
    int threeBV() const { return m_threeBV; } // minimum clicks to clear without flags (valid once generated)
    int flaggedNeighbours(int cell) const;
    int neighbours(int cell, std::array<int, 8>& out) const;

    // Actions; each returns the cells it newly revealed in flood-fill order. Stepping on a mine
    // returns that mine: the game is lost, or one life shorter (isBlown).
    std::vector<int> reveal(int cell);
    std::vector<int> chord(int cell); // reveal the neighbours of a number whose mines are all flagged
    bool canChord(int cell) const;
    bool toggleFlag(int cell);
    // Flags every hidden neighbour of a number that has exactly as many of them as mines.
    std::vector<int> flagObvious(int cell);
    // Carries on after a loss as if there had been one more life.
    bool revive();
    bool wasRevived() const { return m_revived; }

    // Logic solver that only uses what the player can see (revealed numbers; flags are not trusted).
    std::vector<Deduction> deductions() const;
    // One useful deduction: a wrong flag first, then a safe cell, then an unflagged mine.
    std::optional<Deduction> hint() const;
    // The easiest next step with the numbers that prove it; steps the flags already show are skipped.
    MineStep explainedHint() const;
    // Exact chance of a mine for every hidden cell (-1 elsewhere).
    std::vector<float> risks() const;
    // Bad luck or a mistake? Compares opening `cell` with the safest alternative.
    Odds odds(int cell) const;
    // Unrevealed, unflagged cell that is least likely to hold a mine (when logic is stuck).
    int bestGuess() const;

    // Generates the field as if `firstCell` had been clicked, without revealing anything.
    void generateFor(int firstCell);
    // True when logic alone clears this (generated) field starting from `firstCell`.
    bool solvableFrom(int firstCell) const;

private:
    void generate(int safeCell);
    void placeMines(int safeCell, uint64_t& rng);
    void computeNumbers();
    void computeThreeBV();
    int openingSize(int cell) const; // tiles that open together with `cell`
    void moveMine(int from, int to, MineSolver* solver);
    bool clearByLogic(MineSolver& solver, MineRule limit, Rating& rating) const;
    void openInSolver(MineSolver& solver, int cell) const;
    bool repair(int safeCell, MineRule limit, uint64_t& rng, Rating& rating);
    void harden(int safeCell, int wanted, int tries, uint64_t& rng, Rating& rating);
    MineSolver visibleState() const;
    std::vector<int> openFrom(const std::vector<int>& starts);
    void stepOnMine(int cell);
    void checkWin();

    MinesweeperSetup m_setup;
    MineTopology m_topology;
    int m_mines = 0;
    bool m_guessFree = false;
    bool m_generated = false;
    bool m_revived = false;
    State m_state = State::Ready;
    Rating m_rating;
    std::vector<uint8_t> m_mine;
    std::vector<uint8_t> m_adjacent;
    std::vector<uint8_t> m_revealed;
    std::vector<uint8_t> m_flagged;
    std::vector<uint8_t> m_blown;
    int m_flags = 0;
    int m_revealedCount = 0;
    int m_exploded = -1;
    int m_threeBV = 0;
    int m_livesLeft = 1;
    int m_livesLost = 0;
};

} // namespace plota
