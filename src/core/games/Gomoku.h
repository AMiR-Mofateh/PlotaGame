#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <atomic>

namespace plota {

// Freestyle Gomoku on a 15x15 board: five (or more) in a row wins. Black (player 0) starts.
// Cells are indexed row * 15 + col with row 0 at the top.
// The position keeps stone counts for every 5-cell window and, per cell, how much each player
// would gain by playing there. Both are updated incrementally, so finding threats and ordering
// candidate moves is cheap for the AI.
class Gomoku {
public:
    static constexpr GameKind kKind = GameKind::Gomoku;
    static constexpr bool kChessLike = false;
    static constexpr bool kReduce = true;
    static constexpr int kOrderScale = 6;
    static constexpr double kEvalScale = 150.0;
    static constexpr int kSize = 15;
    static constexpr int kCells = kSize * kSize;
    static constexpr int kWindows = 572;

    Gomoku();

    int toMove() const { return m_toMove; }
    int cell(int index) const { return m_board[size_t(index)]; }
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
    int orderScore(const Move& m) const;
    bool isNoisy(const Move& m) const { return m_makesFour[size_t(m_toMove)][size_t(m.to)] > 0; }
    bool isQuiet() const { return m_live[0][4] == 0 && m_live[1][4] == 0; }
    uint64_t hash() const { return m_hash; }

    // Plies until the player to move wins with a chain of fours that each force a single reply
    // (0 = none found within `budget` tries).
    int forcedWin(int budget) const;
    // Cells that would complete five for `player`; returns how many (at most `max` are stored).
    int fiveCells(int player, int* out, int max) const;

    static Move think(const Gomoku& s, const AiParams& params, const std::atomic<bool>* stop);
    static Analysis analyze(const Gomoku& s, int timeMs, const std::atomic<bool>* stop);

private:
    void shiftWindow(int window, int player, int from, int to);
    bool winsWithFour(int cell, int player) const; // playing there leaves two ways to make five
    int chainOfFours(int depth, int& budget) const;

    std::array<int8_t, kCells> m_board {};
    std::array<std::array<uint8_t, kWindows>, 2> m_count {};
    std::array<std::array<int16_t, 6>, 2> m_live {};           // windows with n own and no enemy stones
    std::array<std::array<int16_t, kCells>, 2> m_gain {};      // value of playing a cell
    std::array<std::array<uint8_t, kCells>, 2> m_makesFour {}; // live windows with three stones through a cell
    std::array<int16_t, 5> m_winLine { -1, -1, -1, -1, -1 };
    uint64_t m_hash = 0;
    int16_t m_last = -1;
    int16_t m_moves = 0;
    int8_t m_toMove = 0;
    int8_t m_winner = -1;
    Status m_status = Status::Ongoing;
};

} // namespace plota
