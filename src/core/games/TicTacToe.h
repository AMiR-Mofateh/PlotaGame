#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <atomic>

namespace plota {

// Classic 3x3 noughts and crosses. Cells are indexed row * 3 + col.
// Player 0 plays X and always starts.
class TicTacToe {
public:
    static constexpr GameKind kKind = GameKind::TicTacToe;
    static constexpr bool kChessLike = false;
    static constexpr bool kReduce = false;
    static constexpr int kOrderScale = 100;
    static constexpr double kEvalScale = 2.0;

    TicTacToe();

    int toMove() const { return m_toMove; }
    int cell(int index) const { return m_cells[index]; } // -1 empty, else owner
    const std::array<int, 3>& winLine() const { return m_winLine; }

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

    static Move think(const TicTacToe& s, const AiParams& params, const std::atomic<bool>* stop);
    static Analysis analyze(const TicTacToe& s, int timeMs, const std::atomic<bool>* stop);

private:
    std::array<int8_t, 9> m_cells {};
    std::array<int, 3> m_winLine { -1, -1, -1 };
    int8_t m_toMove = 0;
    int8_t m_moves = 0;
    int8_t m_winner = -1;
    Status m_status = Status::Ongoing;
};

} // namespace plota
