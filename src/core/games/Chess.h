#pragma once

#include "GameTypes.h"
#include "IGame.h"

#include <QString>

#include <array>
#include <atomic>
#include <vector>

namespace plota {

// Full chess rules: castling, en passant, promotion, check, checkmate, stalemate,
// fifty-move rule, insufficient material and (in ChessGame) threefold repetition.
// Square index = rank * 8 + file, a1 = 0, h1 = 7, a8 = 56, h8 = 63.
// Board values: +type for White (player 0), -type for Black (player 1).
// Move: from, to, flag = promotion piece type (Knight..Queen) or 0.
class ChessPosition {
public:
    static constexpr GameKind kKind = GameKind::Chess;
    static constexpr bool kChessLike = true;

    enum PieceType : int { None = 0, Pawn = 1, Knight = 2, Bishop = 3, Rook = 4, Queen = 5, King = 6 };
    enum CastleRight : int { WhiteKingSide = 1, WhiteQueenSide = 2, BlackKingSide = 4, BlackQueenSide = 8 };

    static constexpr const char* kStartFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

    ChessPosition();
    bool setFen(const QString& fen);
    QString fen() const;

    int toMove() const { return m_side; }
    int pieceAt(int square) const { return m_board[square]; }
    int kingSquare(int side) const { return m_king[side]; }
    int castlingRights() const { return m_castle; }
    int epSquare() const { return m_ep; }
    int halfmoveClock() const { return m_halfmove; }
    int fullmoveNumber() const { return m_fullmove; }

    void generate(MoveList& out) const;       // legal moves
    void generateSearch(MoveList& out) const; // pseudo-legal moves
    void generateNoisy(MoveList& out) const;  // pseudo-legal captures and promotions
    void play(const Move& m);
    bool wasLegal() const;                    // after play(): mover's king is not attacked
    bool inCheck() const;
    bool isAttacked(int square, int bySide) const;
    bool insufficientMaterial() const;

    Status status() const; // only the cheap draw rules; mates are found by the search / ChessGame
    int winner() const { return -1; }
    QString endReason() const;
    QString notation(const Move& m) const; // Standard Algebraic Notation
    int score(int) const { return -1; }

    int evaluate(int player) const;
    int orderScore(const Move& m) const;
    bool isNoisy(const Move& m) const;
    bool isCapture(const Move& m) const;
    uint64_t hash() const { return m_hash; }

    uint64_t perft(int depth) const;
    int materialBalance(int side) const; // sum of piece values for UI captured-material display

    static Move think(const ChessPosition& s, const AiParams& params, const std::atomic<bool>* stop);
    static QString squareName(int square);
    static int pieceValue(int type);
    static QChar pieceLetter(int type);

private:
    void genPseudo(MoveList& out, bool noisyOnly) const;
    void addPawnMoves(int square, MoveList& out, bool noisyOnly) const;
    void computeHash();

    std::array<int8_t, 64> m_board {};
    std::array<int8_t, 2> m_king { 4, 60 };
    int8_t m_side = 0;
    int8_t m_castle = 15;
    int8_t m_ep = -1;
    int16_t m_halfmove = 0;
    int16_t m_fullmove = 1;
    uint64_t m_hash = 0;
};

// IGame wrapper that adds checkmate / stalemate detection and threefold repetition.
class ChessGame : public GameAdapter<ChessPosition> {
public:
    ChessGame();
    explicit ChessGame(const ChessPosition& start);

    std::unique_ptr<IGame> clone() const override;
    void play(const Move& m) override;
    Status status() const override { return m_status; }
    int winner() const override { return m_winner; }
    QString endReason() const override { return m_reason; }

private:
    void updateStatus();

    std::vector<uint64_t> m_history;
    Status m_status = Status::Ongoing;
    int m_winner = -1;
    QString m_reason;
};

} // namespace plota
