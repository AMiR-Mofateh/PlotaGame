#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <atomic>

namespace plota {

// English draughts (American checkers) on the dark squares of an 8x8 board.
// Square index = row * 8 + col, row 0 at the top. Player 0 (red) starts at the
// bottom and moves up; player 1 (white) starts at the top and moves down.
// Rules: captures are mandatory, multi-jumps continue as separate moves by the
// same player (only the jumping piece may continue), a man that reaches the far
// row is crowned and its turn ends. A player who cannot move loses. 80 plies
// without a capture or a man move is a draw.
// Move: from, to; flag = 1 for a capture.
class Checkers {
public:
    static constexpr GameKind kKind = GameKind::Checkers;
    static constexpr bool kChessLike = false;
    static constexpr int kNoProgressLimit = 80;

    // Board values: 0 empty, +1 red man, +2 red king, -1 white man, -2 white king.
    Checkers();

    int toMove() const { return m_toMove; }
    int piece(int square) const { return m_board[square]; }
    static int ownerOf(int piece) { return piece > 0 ? 0 : (piece < 0 ? 1 : -1); }
    static bool isKing(int piece) { return piece == 2 || piece == -2; }
    int continuationSquare() const { return m_continueFrom; }
    int pieceCount(int player) const;
    static bool isDark(int square) { return ((square / 8) + (square % 8)) % 2 == 1; }
    static int squareNumber(int square); // 1..32 standard numbering, 0 if light square

    void generate(MoveList& out) const;
    void generateSearch(MoveList& out) const { generate(out); }
    void play(const Move& m);

    Status status() const { return m_status; }
    int winner() const { return m_winner; }
    QString endReason() const;
    QString notation(const Move& m) const;
    int score(int player) const { return pieceCount(player); }

    int evaluate(int player) const;
    int orderScore(const Move& m) const;
    bool isNoisy(const Move& m) const { return m.flag == 1; }
    uint64_t hash() const;

    static Move think(const Checkers& s, const AiParams& params, const std::atomic<bool>* stop);

private:
    bool addCaptures(int square, MoveList* out) const; // returns true if any capture exists
    void addSteps(int square, MoveList& out) const;
    bool hasAnyMove() const;

    std::array<int8_t, 64> m_board {};
    int8_t m_toMove = 0;
    int8_t m_continueFrom = -1;
    int8_t m_winner = -1;
    int16_t m_noProgress = 0;
    Status m_status = Status::Ongoing;
    bool m_lastWasCapture = false;
};

} // namespace plota
