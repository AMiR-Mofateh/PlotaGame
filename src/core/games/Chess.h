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
// Bitboards per piece type and colour, and an incrementally updated material and piece-square
// score, keep the AI fast.
class ChessPosition {
public:
    static constexpr GameKind kKind = GameKind::Chess;
    static constexpr bool kChessLike = true;
    static constexpr bool kReduce = true;
    static constexpr int kOrderScale = 1;
    static constexpr double kEvalScale = 210.0;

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
    void playNull();                          // pass the turn (null move pruning)
    bool wasLegal() const;                    // after play(): mover's king is not attacked
    bool inCheck() const;
    bool isAttacked(int square, int bySide) const;
    bool insufficientMaterial() const;
    bool hasPieces(int side) const;           // anything besides king and pawns

    Status status() const; // only the cheap draw rules; mates are found by the search / ChessGame
    int winner() const { return -1; }
    QString endReason() const;
    QString notation(const Move& m) const; // Standard Algebraic Notation
    int score(int) const { return -1; }

    int evaluate(int player) const;
    int orderScore(const Move& m) const; // > 0 good capture, < 0 losing capture, 0 quiet
    bool isNoisy(const Move& m) const;
    bool isCapture(const Move& m) const;
    int gain(const Move& m) const;       // material won by the move itself
    int see(const Move& m) const;        // static exchange evaluation on the target square
    uint64_t hash() const { return m_hash; }

    uint64_t perft(int depth) const;
    int materialBalance(int side) const; // sum of piece values for UI captured-material display

    static Move think(const ChessPosition& s, const AiParams& params, const std::atomic<bool>* stop,
                      const std::vector<uint64_t>& history = {});
    static Analysis analyze(const ChessPosition& s, int timeMs, const std::atomic<bool>* stop,
                            const std::vector<uint64_t>& history = {});
    static QString squareName(int square);
    static int pieceValue(int type);
    static QChar pieceLetter(int type);

private:
    void genPseudo(MoveList& out, bool noisyOnly) const;
    void addPawnMoves(MoveList& out, bool noisyOnly) const;
    void put(int square, int piece);
    void remove(int square);
    void rebuild(); // bitboards, scores and hash from m_board
    uint64_t attackersTo(int square, uint64_t occupied) const;

    std::array<int8_t, 64> m_board {};
    std::array<uint64_t, 7> m_type {};  // pieces of one type, both colours
    std::array<uint64_t, 2> m_color {};
    uint64_t m_hash = 0;
    int32_t m_mg = 0; // material + piece-square score, White minus Black: middlegame ...
    int32_t m_eg = 0; // ... and endgame
    std::array<int8_t, 2> m_king { 4, 60 };
    int8_t m_phase = 0; // 24 = all pieces on the board, 0 = kings and pawns
    int8_t m_side = 0;
    int8_t m_castle = 15;
    int8_t m_ep = -1;
    int16_t m_halfmove = 0;
    int16_t m_fullmove = 1;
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
    Move think(const AiParams& params, const std::atomic<bool>* stop) const override;
    Analysis analyze(int timeMs, const std::atomic<bool>* stop) const override;

private:
    void updateStatus();
    std::vector<uint64_t> earlierPositions() const; // since the last irreversible move

    std::vector<uint64_t> m_history;
    Status m_status = Status::Ongoing;
    int m_winner = -1;
    QString m_reason;
};

// A small opening book: main lines with their names.
namespace openings {
// A book reply for the position, or an invalid move. Different seeds give different openings.
Move bookMove(const ChessPosition& position, uint32_t seed);
// True when the book knows `move` here.
bool isBookMove(const ChessPosition& position, const Move& move);
// Name of the opening defined by exactly this position ("Sicilian Defence"), empty when unnamed.
QString nameOf(const ChessPosition& position);
int lineCount();
// The coordinate moves of a line, e.g. "e2e4 e7e5" (tests).
QString lineMoves(int index);
} // namespace openings

} // namespace plota
