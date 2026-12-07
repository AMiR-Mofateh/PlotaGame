#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace plota {

struct MinesweeperLevel {
    const char* id; // stable key used for records ("beginner", "intermediate", "expert")
    int cols;
    int rows;
    int mines;
};

constexpr int kMinesweeperLevels = 3;
const MinesweeperLevel& minesweeperLevel(int index); // 0 beginner, 1 intermediate, 2 expert

// Classic Minesweeper. The mine field is generated on the first reveal so the
// first click always opens an empty region. With `noGuess` the generator only
// accepts fields that can be cleared by pure logic from that first click.
class Minesweeper {
public:
    enum class State : uint8_t { Ready, Playing, Won, Lost };

    struct Deduction {
        int cell = -1;
        bool mine = false;
    };

    Minesweeper(int cols, int rows, int mines, uint64_t seed, bool noGuess = false);

    int cols() const { return m_cols; }
    int rows() const { return m_rows; }
    int cellCount() const { return m_cols * m_rows; }
    int mineCount() const { return m_mines; }
    int index(int col, int row) const { return row * m_cols + col; }
    int colOf(int cell) const { return cell % m_cols; }
    int rowOf(int cell) const { return cell / m_cols; }
    bool contains(int col, int row) const { return col >= 0 && row >= 0 && col < m_cols && row < m_rows; }

    State state() const { return m_state; }
    bool isOver() const { return m_state == State::Won || m_state == State::Lost; }
    bool isGenerated() const { return m_generated; }
    bool wantsNoGuess() const { return m_noGuess; }
    bool isGuessFree() const { return m_guessFree; }

    bool isRevealed(int cell) const { return m_revealed[cell] != 0; }
    bool isFlagged(int cell) const { return m_flagged[cell] != 0; }
    bool isMine(int cell) const { return m_mine[cell] != 0; } // false until generated
    int adjacentMines(int cell) const { return m_adjacent[cell]; }
    int explodedCell() const { return m_exploded; }
    int flagCount() const { return m_flags; }
    int minesLeft() const { return m_mines - m_flags; }
    int revealedCount() const { return m_revealedCount; }
    int safeCellCount() const { return cellCount() - m_mines; }
    int threeBV() const { return m_threeBV; } // minimum clicks to clear without flags (valid once generated)
    int flaggedNeighbours(int cell) const;
    int neighbours(int cell, std::array<int, 8>& out) const;

    // Actions; each returns the cells it newly revealed in flood-fill order.
    std::vector<int> reveal(int cell);
    std::vector<int> chord(int cell); // reveal the neighbours of a number whose mines are all flagged
    bool canChord(int cell) const;
    bool toggleFlag(int cell);

    // Logic solver that only uses what the player can see (revealed numbers; flags are not trusted).
    std::vector<Deduction> deductions() const;
    // One useful deduction: a wrong flag first, then a safe cell, then an unflagged mine.
    std::optional<Deduction> hint() const;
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
    std::vector<int> openFrom(const std::vector<int>& starts);
    void checkWin();

    int m_cols;
    int m_rows;
    int m_mines;
    uint64_t m_seed;
    bool m_noGuess;
    bool m_guessFree = false;
    bool m_generated = false;
    State m_state = State::Ready;
    std::vector<uint8_t> m_mine;
    std::vector<uint8_t> m_adjacent;
    std::vector<uint8_t> m_revealed;
    std::vector<uint8_t> m_flagged;
    std::vector<std::array<int16_t, 8>> m_nb;
    std::vector<uint8_t> m_nbCount;
    int m_flags = 0;
    int m_revealedCount = 0;
    int m_exploded = -1;
    int m_threeBV = 0;
};

} // namespace plota
