#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <atomic>

namespace plota {

// Freestyle Gomoku on a 15x15 board: five (or more) in a row wins. Black (player 0) starts.
// Cells are indexed row * 15 + col with row 0 at the top.
// The position keeps per-window stone counts for every 5-cell window on the board so
// evaluation and threat detection are incremental and cheap for the AI.
class Gomoku {
public:
    static constexpr GameKind kKind = GameKind::Gomoku;
    static constexpr bool kChessLike = false;
    static constexpr int kSize = 15;
    static constexpr int kCells = kSize * kSize;
    static constexpr int kWindows = 572;

    Gomoku();

    int toMove() const { return m_toMove; }
    int cell(int index) const { return m_board[index]; }
    int lastMove() const { return m_last; }
    int moveCount() const { return m_moves; }
    const std::array<int16_t, 5>& winLine() const { return m_winLine; }

    void generate(MoveList& out) const;
    void generateSearch(MoveList& out) const;
    void play(const Move& m);

    Status status() const { return m_status; }
    int winner() const { return m_winner; }
    QString endReason() const;
    QString notation(const Move& m) const;
    int score(int) const { return -1; }

    int evaluate(int player) const;
    int orderScore(const Move&) const { return 0; } // generateSearch already sorts
    bool isNoisy(const Move&) const { return false; }
    uint64_t hash() const { return m_hash; }

    static Move think(const Gomoku& s, const AiParams& params, const std::atomic<bool>* stop);

private:
    void cellPotential(int cell, int player, int& attack, int& defend) const;

    std::array<int8_t, kCells> m_board {};
    std::array<std::array<uint8_t, kWindows>, 2> m_count {};
    std::array<int32_t, 2> m_sum { 0, 0 };
    std::array<int16_t, 5> m_winLine { -1, -1, -1, -1, -1 };
    uint64_t m_hash = 0;
    int16_t m_last = -1;
    int16_t m_moves = 0;
    int8_t m_toMove = 0;
    int8_t m_winner = -1;
    Status m_status = Status::Ongoing;
};

} // namespace plota
