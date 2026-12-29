#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <atomic>
#include <vector>

namespace plota {

// Connect Four on the classic 7x6 grid, implemented with bitboards.
// Bit layout: column-major, 7 bits per column (6 rows + 1 sentinel), row 0 at the bottom.
// Public row indices used by the UI are top-based (row 0 = top row).
// Player 0 (red) starts. A move uses Move::to = column.
class ConnectFour {
public:
    static constexpr GameKind kKind = GameKind::ConnectFour;
    static constexpr bool kChessLike = false;
    static constexpr bool kReduce = false;
    static constexpr int kOrderScale = 4096;
    static constexpr double kEvalScale = 110.0;
    static constexpr int kCols = 7;
    static constexpr int kRows = 6;

    ConnectFour() = default;

    int toMove() const { return m_toMove; }
    int cell(int row, int col) const;     // -1 empty, else owner; row 0 = top
    int dropRow(int col) const;           // top-based row a disc would land in, -1 if full
    int moveCount() const { return m_moves; }
    std::vector<int> winningCells() const; // row * 7 + col (top based)

    void generate(MoveList& out) const;
    void generateSearch(MoveList& out) const { generate(out); }
    void play(const Move& m);

    Status status() const { return m_status; }
    int winner() const { return m_winner; }
    QString endReason() const;
    QString notation(const Move& m) const;
    int score(int) const { return -1; }

    int evaluate(int player) const;
    int orderScore(const Move& m) const;
    bool isNoisy(const Move&) const { return false; }
    uint64_t hash() const;

    static Move think(const ConnectFour& s, const AiParams& params, const std::atomic<bool>* stop);
    static Analysis analyze(const ConnectFour& s, int timeMs, const std::atomic<bool>* stop);
    static bool hasFour(uint64_t bits);
    // Perfect play: every legal move with its game-theoretic score, best first; empty when the
    // position could not be solved in time.
    std::vector<ScoredMove> solveExactly(int timeMs, int threads, const std::atomic<bool>* stop) const;
    int bookColumn() const; // perfect reply during the first moves, -1 when the book has none

private:
    static uint64_t bitAt(int col, int rowFromBottom) { return uint64_t(1) << (col * (kRows + 1) + rowFromBottom); }

    std::array<uint64_t, 2> m_bits { 0, 0 };
    std::array<int8_t, kCols> m_height {};
    int8_t m_toMove = 0;
    int8_t m_moves = 0;
    int8_t m_winner = -1;
    Status m_status = Status::Ongoing;
};

} // namespace plota
