#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <atomic>

namespace plota {

// Othello / Reversi on an 8x8 bitboard. Square index = row * 8 + col, row 0 at the top.
// Player 0 is Black and moves first. Passing is automatic: when the side to move
// has no legal move the turn returns to the opponent (lastMoveCausedPass() tells the UI).
class Othello {
public:
    static constexpr GameKind kKind = GameKind::Othello;
    static constexpr bool kChessLike = false;
    static constexpr bool kReduce = true;
    static constexpr int kOrderScale = 120;
    static constexpr double kEvalScale = 105.0;

    Othello();

    int toMove() const { return m_toMove; }
    int cell(int index) const;
    int discs(int player) const { return popcount64(m_bits[player]); }
    uint64_t legalMask(int player) const;
    uint64_t flipsFor(int square, int player) const;
    bool lastMoveCausedPass() const { return m_passed; }

    void generate(MoveList& out) const;
    void generateSearch(MoveList& out) const { generate(out); }
    void play(const Move& m);

    Status status() const { return m_status; }
    int winner() const { return m_winner; }
    QString endReason() const;
    QString notation(const Move& m) const;
    int score(int player) const { return discs(player); }

    int evaluate(int player) const;
    int orderScore(const Move& m) const;
    bool isNoisy(const Move&) const { return false; }
    uint64_t hash() const;

    // Perfect play to the end of the game; empty when it could not be solved in time.
    std::vector<ScoredMove> solveExactly(int timeMs, int threads, bool allMoves, const std::atomic<bool>* stop) const;

    static Move think(const Othello& s, const AiParams& params, const std::atomic<bool>* stop);
    static Analysis analyze(const Othello& s, int timeMs, const std::atomic<bool>* stop);

private:
    std::array<uint64_t, 2> m_bits { 0, 0 };
    int8_t m_toMove = 0;
    int8_t m_winner = -1;
    bool m_passed = false;
    Status m_status = Status::Ongoing;
};

} // namespace plota
