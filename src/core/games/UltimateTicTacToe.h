#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <atomic>

namespace plota {

// Ultimate Tic-Tac-Toe: nine small boards arranged in a 3x3 grid. The cell you choose inside a
// small board decides in which small board the opponent must play next; if that board is already
// finished they may play anywhere. Three small boards in a row win the game; if no line is
// possible any more the player with more small boards wins.
// Move: to = board * 9 + cell (both counted row by row). Player 0 plays X and starts.
class UltimateTicTacToe {
public:
    static constexpr GameKind kKind = GameKind::UltimateTicTacToe;
    static constexpr bool kChessLike = false;
    static constexpr bool kReduce = true;
    static constexpr int kOrderScale = 1;
    static constexpr double kEvalScale = 225.0;
    static constexpr int kCells = 81;

    UltimateTicTacToe() = default;

    int toMove() const { return m_toMove; }
    int cell(int index) const; // -1 empty, else owner
    int boardWinner(int board) const; // -1 open, 0 / 1 won, 2 drawn
    int activeBoard() const { return m_next; } // board the player to move is sent to, -1 = any open board
    bool isBoardPlayable(int board) const;
    int boardsWon(int player) const { return popcount64(m_won[size_t(player)]); }
    const std::array<int, 3>& winLine() const { return m_winLine; } // boards, -1 when decided on boards won
    int lastMove() const { return m_last; }

    void generate(MoveList& out) const;
    void generateSearch(MoveList& out) const { generate(out); }
    void play(const Move& m);

    Status status() const { return m_status; }
    int winner() const { return m_winner; }
    QString endReason() const;
    QString notation(const Move& m) const;
    int score(int player) const { return boardsWon(player); }

    int evaluate(int player) const;
    int orderScore(const Move& m) const;
    bool isNoisy(const Move& m) const; // wins a small board
    uint64_t hash() const { return m_hash; }

    static Move think(const UltimateTicTacToe& s, const AiParams& params, const std::atomic<bool>* stop);
    static Analysis analyze(const UltimateTicTacToe& s, int timeMs, const std::atomic<bool>* stop);

private:
    std::array<std::array<uint16_t, 9>, 2> m_small {}; // stones per player and board
    std::array<uint16_t, 2> m_won {};                  // small boards won
    uint16_t m_drawn = 0;
    uint64_t m_hash = 0;
    std::array<int, 3> m_winLine { -1, -1, -1 };
    int16_t m_last = -1;
    int8_t m_next = -1;
    int8_t m_toMove = 0;
    int8_t m_winner = -1;
    bool m_byCount = false;
    Status m_status = Status::Ongoing;
};

} // namespace plota
