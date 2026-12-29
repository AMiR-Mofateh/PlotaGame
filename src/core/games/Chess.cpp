#include "Chess.h"

#include "Search.h"

#include <QCoreApplication>
#include <QHash>
#include <QStringList>

#include <cmath>
#include <cstdlib>

namespace plota {

namespace {

using P = ChessPosition;

constexpr uint64_t bitOf(int sq) { return uint64_t(1) << sq; }
constexpr uint64_t kFileA = 0x0101010101010101ULL;
constexpr uint64_t kFileH = kFileA << 7;
constexpr uint64_t kRank1 = 0xFFULL;

inline uint64_t byteSwap(uint64_t x)
{
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_bswap64(x);
#else
    x = ((x & 0x00FF00FF00FF00FFULL) << 8) | ((x >> 8) & 0x00FF00FF00FF00FFULL);
    x = ((x & 0x0000FFFF0000FFFFULL) << 16) | ((x >> 16) & 0x0000FFFF0000FFFFULL);
    return (x << 32) | (x >> 32);
#endif
}

inline int pieceIndex(int p) { return p > 0 ? p - 1 : 5 - p; }
inline int popLowest(uint64_t& b)
{
    const int sq = lowestBit(b);
    b &= b - 1;
    return sq;
}

// Tapered piece-square tables (PeSTO, Ronald Friederich), rank 8 first, White's point of view.
constexpr int kMgValue[7] = { 0, 82, 337, 365, 477, 1025, 0 };
constexpr int kEgValue[7] = { 0, 94, 281, 297, 512, 936, 0 };
constexpr int kPhase[7] = { 0, 0, 1, 1, 2, 4, 0 };

constexpr int16_t kMg[7][64] = {
    {},
    { 0, 0, 0, 0, 0, 0, 0, 0, 98, 134, 61, 95, 68, 126, 34, -11, -6, 7, 26, 31, 65, 56, 25, -20, -14, 13, 6, 21, 23, 12, 17, -23,
      -27, -2, -5, 12, 17, 6, 10, -25, -26, -4, -4, -10, 3, 3, 33, -12, -35, -1, -20, -23, -15, 24, 38, -22, 0, 0, 0, 0, 0, 0, 0, 0 },
    { -167, -89, -34, -49, 61, -97, -15, -107, -73, -41, 72, 36, 23, 62, 7, -17, -47, 60, 37, 65, 84, 129, 73, 44,
      -9, 17, 19, 53, 37, 69, 18, 22, -13, 4, 16, 13, 28, 19, 21, -8, -23, -9, 12, 10, 19, 17, 25, -16,
      -29, -53, -12, -3, -1, 18, -14, -19, -105, -21, -58, -33, -17, -28, -19, -23 },
    { -29, 4, -82, -37, -25, -42, 7, -8, -26, 16, -18, -13, 30, 59, 18, -47, -16, 37, 43, 40, 35, 50, 37, -2,
      -4, 5, 19, 50, 37, 37, 7, -2, -6, 13, 13, 26, 34, 12, 10, 4, 0, 15, 15, 15, 14, 27, 18, 10,
      4, 15, 16, 0, 7, 21, 33, 1, -33, -3, -14, -21, -13, -12, -39, -21 },
    { 32, 42, 32, 51, 63, 9, 31, 43, 27, 32, 58, 62, 80, 67, 26, 44, -5, 19, 26, 36, 17, 45, 61, 16,
      -24, -11, 7, 26, 24, 35, -8, -20, -36, -26, -12, -1, 9, -7, 6, -23, -45, -25, -16, -17, 3, 0, -5, -33,
      -44, -16, -20, -9, -1, 11, -6, -71, -19, -13, 1, 17, 16, 7, -37, -26 },
    { -28, 0, 29, 12, 59, 44, 43, 45, -24, -39, -5, 1, -16, 57, 28, 54, -13, -17, 7, 8, 29, 56, 47, 57,
      -27, -27, -16, -16, -1, 17, -2, 1, -9, -26, -9, -10, -2, -4, 3, -3, -14, 2, -11, -2, -5, 2, 14, 5,
      -35, -8, 11, 2, 8, 15, -3, 1, -1, -18, -9, 10, -15, -25, -31, -50 },
    { -65, 23, 16, -15, -56, -34, 2, 13, 29, -1, -20, -7, -8, -4, -38, -29, -9, 24, 2, -16, -20, 6, 22, -22,
      -17, -20, -12, -27, -30, -25, -14, -36, -49, -1, -27, -39, -46, -44, -33, -51, -14, -14, -22, -46, -44, -30, -15, -27,
      1, 7, -8, -64, -43, -16, 9, 8, -15, 36, 12, -54, 8, -28, 24, 14 },
};

constexpr int16_t kEg[7][64] = {
    {},
    { 0, 0, 0, 0, 0, 0, 0, 0, 178, 173, 158, 134, 147, 132, 165, 187, 94, 100, 85, 67, 56, 53, 82, 84, 32, 24, 13, 5, -2, 4, 17, 17,
      13, 9, -3, -7, -7, -8, 3, -1, 4, 7, -6, 1, 0, -5, -1, -8, 13, 8, 8, 10, 13, 0, 2, -7, 0, 0, 0, 0, 0, 0, 0, 0 },
    { -58, -38, -13, -28, -31, -27, -63, -99, -25, -8, -25, -2, -9, -25, -24, -52, -24, -20, 10, 9, -1, -9, -19, -41,
      -17, 3, 22, 22, 22, 11, 8, -18, -18, -6, 16, 25, 16, 17, 4, -18, -23, -3, -1, 15, 10, -3, -20, -22,
      -42, -20, -10, -5, -2, -20, -23, -44, -29, -51, -23, -15, -22, -18, -50, -64 },
    { -14, -21, -11, -8, -7, -9, -17, -24, -8, -4, 7, -12, -3, -13, -4, -14, 2, -8, 0, -1, -2, 6, 0, 4,
      -3, 9, 12, 9, 14, 10, 3, 2, -6, 3, 13, 19, 7, 10, -3, -9, -12, -3, 8, 10, 13, 3, -7, -15,
      -14, -18, -7, -1, 4, -9, -15, -27, -23, -9, -23, -5, -9, -16, -5, -17 },
    { 13, 10, 18, 15, 12, 12, 8, 5, 11, 13, 13, 11, -3, 3, 8, 3, 7, 7, 7, 5, 4, -3, -5, -3,
      4, 3, 13, 1, 2, 1, -1, 2, 3, 5, 8, 4, -5, -6, -8, -11, -4, 0, -5, -1, -7, -12, -8, -16,
      -6, -6, 0, 2, -9, -9, -11, -3, -9, 2, 3, -1, -5, -13, 4, -20 },
    { -9, 22, 22, 27, 27, 19, 10, 20, -17, 20, 32, 41, 58, 25, 30, 0, -20, 6, 9, 49, 47, 35, 19, 9,
      3, 22, 24, 45, 57, 40, 57, 36, -18, 28, 19, 47, 31, 34, 39, 23, -16, -27, 15, 6, 9, 17, 10, 5,
      -22, -23, -30, -16, -16, -23, -36, -32, -33, -28, -22, -43, -5, -32, -20, -41 },
    { -74, -35, -18, -18, -11, 15, 4, -17, -12, 17, 14, 17, 17, 38, 23, 11, 10, 17, 23, 15, 20, 45, 44, 13,
      -8, 22, 24, 27, 26, 33, 26, 3, -18, -4, 21, 24, 27, 23, 9, -11, -19, -3, 11, 21, 23, 16, 7, -9,
      -27, -11, 4, 13, 14, 4, -5, -17, -53, -34, -21, -11, -28, -14, -24, -43 },
};

struct Tables {
    std::array<uint64_t, 64> knight {};
    std::array<uint64_t, 64> king {};
    std::array<std::array<uint64_t, 64>, 2> pawn {}; // squares attacked by a pawn of that colour
    std::array<uint64_t, 64> fileOf {};              // the rest of the file, diagonal and
    std::array<uint64_t, 64> diagonal {};            // anti-diagonal through a square
    std::array<uint64_t, 64> antiDiagonal {};
    std::array<std::array<uint8_t, 8>, 64> firstRank {}; // rook attacks along a rank [inner occupancy][file]
    std::array<std::array<uint64_t, 64>, 2> passed {};   // squares in front, own and neighbouring files
    std::array<uint64_t, 8> neighbourFiles {};
    std::array<std::array<uint64_t, 64>, 2> kingZone {};
    std::array<std::array<std::array<int16_t, 64>, 7>, 2> mg {};
    std::array<std::array<std::array<int16_t, 64>, 7>, 2> eg {};
    std::array<std::array<uint64_t, 64>, 12> zPiece {};
    std::array<uint64_t, 16> zCastle {};
    std::array<uint64_t, 8> zEp {};
    uint64_t zSide = 0;
    std::array<int8_t, 64> castleMask {};

    Tables()
    {
        auto inside = [](int r, int f) { return r >= 0 && r < 8 && f >= 0 && f < 8; };
        const int knightD[8][2] = { { 1, 2 }, { 2, 1 }, { 2, -1 }, { 1, -2 }, { -1, -2 }, { -2, -1 }, { -2, 1 }, { -1, 2 } };
        for (int sq = 0; sq < 64; ++sq) {
            const int r = sq / 8;
            const int f = sq % 8;
            for (const auto& d : knightD)
                if (inside(r + d[0], f + d[1]))
                    knight[size_t(sq)] |= bitOf((r + d[0]) * 8 + f + d[1]);
            for (int dr = -1; dr <= 1; ++dr)
                for (int df = -1; df <= 1; ++df)
                    if ((dr || df) && inside(r + dr, f + df))
                        king[size_t(sq)] |= bitOf((r + dr) * 8 + f + df);
            for (int df = -1; df <= 1; df += 2) {
                if (inside(r + 1, f + df))
                    pawn[0][size_t(sq)] |= bitOf((r + 1) * 8 + f + df);
                if (inside(r - 1, f + df))
                    pawn[1][size_t(sq)] |= bitOf((r - 1) * 8 + f + df);
            }
            for (int i = 0; i < 64; ++i) {
                if (i == sq)
                    continue;
                if (i % 8 == f)
                    fileOf[size_t(sq)] |= bitOf(i);
                if (i / 8 - i % 8 == r - f)
                    diagonal[size_t(sq)] |= bitOf(i);
                if (i / 8 + i % 8 == r + f)
                    antiDiagonal[size_t(sq)] |= bitOf(i);
                if (std::abs(i % 8 - f) <= 1) {
                    if (i / 8 > r)
                        passed[0][size_t(sq)] |= bitOf(i);
                    if (i / 8 < r)
                        passed[1][size_t(sq)] |= bitOf(i);
                }
            }
            for (int c = 0; c < 2; ++c) {
                uint64_t zone = king[size_t(sq)] | bitOf(sq);
                zone |= c == 0 ? zone << 8 : zone >> 8;
                kingZone[size_t(c)][size_t(sq)] = zone;
            }
            for (int type = P::Pawn; type <= P::King; ++type) {
                for (int c = 0; c < 2; ++c) {
                    const int idx = c == 0 ? sq ^ 56 : sq;
                    mg[size_t(c)][size_t(type)][size_t(sq)] = int16_t(kMgValue[type] + kMg[type][idx]);
                    eg[size_t(c)][size_t(type)][size_t(sq)] = int16_t(kEgValue[type] + kEg[type][idx]);
                }
            }
        }
        for (int f = 0; f < 8; ++f) {
            if (f > 0)
                neighbourFiles[size_t(f)] |= kFileA << (f - 1);
            if (f < 7)
                neighbourFiles[size_t(f)] |= kFileA << (f + 1);
        }
        for (int occ = 0; occ < 64; ++occ) {
            const int row = occ << 1;
            for (int f = 0; f < 8; ++f) {
                int attacks = 0;
                for (int i = f + 1; i < 8; ++i) {
                    attacks |= 1 << i;
                    if (row & (1 << i))
                        break;
                }
                for (int i = f - 1; i >= 0; --i) {
                    attacks |= 1 << i;
                    if (row & (1 << i))
                        break;
                }
                firstRank[size_t(occ)][size_t(f)] = uint8_t(attacks);
            }
        }
        SplitMix64 rng(0xC0FFEE1234ULL);
        for (auto& row : zPiece)
            for (auto& v : row)
                v = rng.next();
        for (auto& v : zCastle)
            v = rng.next();
        for (auto& v : zEp)
            v = rng.next();
        zSide = rng.next();

        castleMask.fill(15);
        castleMask[0] = int8_t(15 & ~P::WhiteQueenSide);
        castleMask[7] = int8_t(15 & ~P::WhiteKingSide);
        castleMask[4] = int8_t(15 & ~(P::WhiteKingSide | P::WhiteQueenSide));
        castleMask[56] = int8_t(15 & ~P::BlackQueenSide);
        castleMask[63] = int8_t(15 & ~P::BlackKingSide);
        castleMask[60] = int8_t(15 & ~(P::BlackKingSide | P::BlackQueenSide));
    }
};

const Tables T;

// Sliding attacks along one line (hyperbola quintessence).
inline uint64_t lineAttacks(uint64_t occupied, int sq, uint64_t mask)
{
    uint64_t forward = occupied & mask;
    uint64_t reverse = byteSwap(forward);
    forward -= bitOf(sq);
    reverse -= byteSwap(bitOf(sq));
    return (forward ^ byteSwap(reverse)) & mask;
}

inline uint64_t bishopAttacks(int sq, uint64_t occupied)
{
    return lineAttacks(occupied, sq, T.diagonal[size_t(sq)]) | lineAttacks(occupied, sq, T.antiDiagonal[size_t(sq)]);
}

inline uint64_t rookAttacks(int sq, uint64_t occupied)
{
    const int shift = sq & 56;
    const uint64_t rank = uint64_t(T.firstRank[size_t((occupied >> (shift + 1)) & 63)][size_t(sq & 7)]) << shift;
    return rank | lineAttacks(occupied, sq, T.fileOf[size_t(sq)]);
}

inline uint64_t pieceAttacks(int type, int sq, uint64_t occupied)
{
    switch (type) {
    case P::Knight: return T.knight[size_t(sq)];
    case P::Bishop: return bishopAttacks(sq, occupied);
    case P::Rook: return rookAttacks(sq, occupied);
    case P::Queen: return bishopAttacks(sq, occupied) | rookAttacks(sq, occupied);
    case P::King: return T.king[size_t(sq)];
    default: return 0;
    }
}

int centerDistance(int sq)
{
    const int r = sq / 8;
    const int f = sq % 8;
    return std::max(3 - f, f - 4) + std::max(3 - r, r - 4);
}

int kingDistance(int a, int b)
{
    return std::max(std::abs(a / 8 - b / 8), std::abs(a % 8 - b % 8));
}

} // namespace

// ---------------------------------------------------------------------------

ChessPosition::ChessPosition()
{
    setFen(QString::fromLatin1(kStartFen));
}

int ChessPosition::pieceValue(int type)
{
    static constexpr int kValues[7] = { 0, 100, 320, 330, 500, 900, 20000 };
    return kValues[std::clamp(type, 0, 6)];
}

QChar ChessPosition::pieceLetter(int type)
{
    static constexpr char kLetters[7] = { ' ', 'P', 'N', 'B', 'R', 'Q', 'K' };
    return QLatin1Char(kLetters[std::clamp(type, 0, 6)]);
}

QString ChessPosition::squareName(int square)
{
    return QStringLiteral("%1%2").arg(QChar(u'a' + square % 8)).arg(square / 8 + 1);
}

bool ChessPosition::setFen(const QString& fen)
{
    const QStringList parts = fen.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.size() < 4)
        return false;

    std::array<int8_t, 64> board {};
    int rank = 7;
    int file = 0;
    for (QChar ch : parts[0]) {
        if (ch == QLatin1Char('/')) {
            --rank;
            file = 0;
            if (rank < 0)
                return false;
            continue;
        }
        if (ch.isDigit()) {
            file += ch.digitValue();
            continue;
        }
        if (file > 7)
            return false;
        int type = 0;
        switch (ch.toLower().toLatin1()) {
        case 'p': type = Pawn; break;
        case 'n': type = Knight; break;
        case 'b': type = Bishop; break;
        case 'r': type = Rook; break;
        case 'q': type = Queen; break;
        case 'k': type = King; break;
        default: return false;
        }
        board[size_t(rank * 8 + file)] = int8_t(ch.isUpper() ? type : -type);
        ++file;
    }

    std::array<int8_t, 2> kings { -1, -1 };
    for (int sq = 0; sq < 64; ++sq) {
        if (board[size_t(sq)] == King)
            kings[0] = int8_t(sq);
        else if (board[size_t(sq)] == -King)
            kings[1] = int8_t(sq);
    }
    if (kings[0] < 0 || kings[1] < 0)
        return false;

    m_board = board;
    m_king = kings;
    m_side = parts[1] == QLatin1String("b") ? 1 : 0;
    m_castle = 0;
    for (QChar ch : parts[2]) {
        if (ch == QLatin1Char('K'))
            m_castle |= WhiteKingSide;
        else if (ch == QLatin1Char('Q'))
            m_castle |= WhiteQueenSide;
        else if (ch == QLatin1Char('k'))
            m_castle |= BlackKingSide;
        else if (ch == QLatin1Char('q'))
            m_castle |= BlackQueenSide;
    }
    m_ep = -1;
    if (parts[3] != QLatin1String("-") && parts[3].size() == 2) {
        const int f = parts[3][0].toLatin1() - 'a';
        const int r = parts[3][1].toLatin1() - '1';
        if (f >= 0 && f < 8 && r >= 0 && r < 8)
            m_ep = int8_t(r * 8 + f);
    }
    m_halfmove = parts.size() > 4 ? int16_t(parts[4].toInt()) : 0;
    m_fullmove = parts.size() > 5 ? int16_t(std::max(1, parts[5].toInt())) : 1;
    rebuild();
    return true;
}

QString ChessPosition::fen() const
{
    QString out;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const int p = m_board[rank * 8 + file];
            if (p == 0) {
                ++empty;
                continue;
            }
            if (empty) {
                out += QString::number(empty);
                empty = 0;
            }
            const QChar letter = pieceLetter(std::abs(p));
            out += p > 0 ? letter : letter.toLower();
        }
        if (empty)
            out += QString::number(empty);
        if (rank > 0)
            out += QLatin1Char('/');
    }
    out += m_side == 0 ? QStringLiteral(" w ") : QStringLiteral(" b ");
    QString castle;
    if (m_castle & WhiteKingSide)
        castle += QLatin1Char('K');
    if (m_castle & WhiteQueenSide)
        castle += QLatin1Char('Q');
    if (m_castle & BlackKingSide)
        castle += QLatin1Char('k');
    if (m_castle & BlackQueenSide)
        castle += QLatin1Char('q');
    out += castle.isEmpty() ? QStringLiteral("-") : castle;
    out += QLatin1Char(' ');
    out += m_ep >= 0 ? squareName(m_ep) : QStringLiteral("-");
    out += QStringLiteral(" %1 %2").arg(m_halfmove).arg(m_fullmove);
    return out;
}

void ChessPosition::rebuild()
{
    const std::array<int8_t, 64> board = m_board;
    m_type = {};
    m_color = {};
    m_mg = 0;
    m_eg = 0;
    m_phase = 0;
    m_hash = T.zCastle[size_t(m_castle)];
    if (m_ep >= 0)
        m_hash ^= T.zEp[size_t(m_ep % 8)];
    if (m_side == 1)
        m_hash ^= T.zSide;
    m_board = {};
    for (int sq = 0; sq < 64; ++sq)
        if (board[size_t(sq)] != 0)
            put(sq, board[size_t(sq)]);
}

void ChessPosition::put(int square, int piece)
{
    const int color = piece > 0 ? 0 : 1;
    const int type = std::abs(piece);
    m_board[size_t(square)] = int8_t(piece);
    m_type[size_t(type)] |= bitOf(square);
    m_color[size_t(color)] |= bitOf(square);
    m_hash ^= T.zPiece[size_t(pieceIndex(piece))][size_t(square)];
    m_mg += color == 0 ? T.mg[0][size_t(type)][size_t(square)] : -T.mg[1][size_t(type)][size_t(square)];
    m_eg += color == 0 ? T.eg[0][size_t(type)][size_t(square)] : -T.eg[1][size_t(type)][size_t(square)];
    m_phase = int8_t(m_phase + kPhase[type]);
}

void ChessPosition::remove(int square)
{
    const int piece = m_board[size_t(square)];
    const int color = piece > 0 ? 0 : 1;
    const int type = std::abs(piece);
    m_board[size_t(square)] = 0;
    m_type[size_t(type)] &= ~bitOf(square);
    m_color[size_t(color)] &= ~bitOf(square);
    m_hash ^= T.zPiece[size_t(pieceIndex(piece))][size_t(square)];
    m_mg -= color == 0 ? T.mg[0][size_t(type)][size_t(square)] : -T.mg[1][size_t(type)][size_t(square)];
    m_eg -= color == 0 ? T.eg[0][size_t(type)][size_t(square)] : -T.eg[1][size_t(type)][size_t(square)];
    m_phase = int8_t(m_phase - kPhase[type]);
}

uint64_t ChessPosition::attackersTo(int square, uint64_t occupied) const
{
    const size_t sq = size_t(square);
    return (T.pawn[1][sq] & m_type[Pawn] & m_color[0]) | (T.pawn[0][sq] & m_type[Pawn] & m_color[1]) |
           (T.knight[sq] & m_type[Knight]) | (T.king[sq] & m_type[King]) |
           (bishopAttacks(square, occupied) & (m_type[Bishop] | m_type[Queen])) |
           (rookAttacks(square, occupied) & (m_type[Rook] | m_type[Queen]));
}

bool ChessPosition::isAttacked(int square, int bySide) const
{
    const size_t sq = size_t(square);
    const uint64_t them = m_color[size_t(bySide)];
    if (T.pawn[size_t(bySide ^ 1)][sq] & m_type[Pawn] & them)
        return true;
    if (T.knight[sq] & m_type[Knight] & them)
        return true;
    if (T.king[sq] & m_type[King] & them)
        return true;
    const uint64_t occupied = m_color[0] | m_color[1];
    const uint64_t diagonal = (m_type[Bishop] | m_type[Queen]) & them;
    if (diagonal && (bishopAttacks(square, occupied) & diagonal))
        return true;
    const uint64_t straight = (m_type[Rook] | m_type[Queen]) & them;
    return straight && (rookAttacks(square, occupied) & straight);
}

bool ChessPosition::inCheck() const
{
    return isAttacked(m_king[size_t(m_side)], m_side ^ 1);
}

bool ChessPosition::wasLegal() const
{
    return !isAttacked(m_king[size_t(m_side ^ 1)], m_side);
}

bool ChessPosition::hasPieces(int side) const
{
    return (m_color[size_t(side)] & ~(m_type[Pawn] | m_type[King])) != 0;
}

void ChessPosition::addPawnMoves(MoveList& out, bool noisyOnly) const
{
    const int us = m_side;
    const uint64_t empty = ~(m_color[0] | m_color[1]);
    const uint64_t enemies = m_color[size_t(us ^ 1)];
    const int forward = us == 0 ? 8 : -8;
    const int startRank = us == 0 ? 1 : 6;
    const int promoRank = us == 0 ? 7 : 0;
    uint64_t pawns = m_type[Pawn] & m_color[size_t(us)];
    auto promote = [&](int from, int to, bool queenOnly) {
        out.push(Move(from, to, Queen));
        if (!queenOnly) {
            out.push(Move(from, to, Rook));
            out.push(Move(from, to, Bishop));
            out.push(Move(from, to, Knight));
        }
    };
    while (pawns) {
        const int sq = popLowest(pawns);
        const int one = sq + forward;
        if (empty & bitOf(one)) {
            if (one / 8 == promoRank) {
                promote(sq, one, noisyOnly);
            } else if (!noisyOnly) {
                out.push(Move(sq, one));
                if (sq / 8 == startRank && (empty & bitOf(one + forward)))
                    out.push(Move(sq, one + forward));
            }
        }
        uint64_t targets = T.pawn[size_t(us)][size_t(sq)] & (enemies | (m_ep >= 0 ? bitOf(m_ep) & empty : 0));
        while (targets) {
            const int to = popLowest(targets);
            if (to / 8 == promoRank)
                promote(sq, to, false);
            else
                out.push(Move(sq, to));
        }
    }
}

void ChessPosition::genPseudo(MoveList& out, bool noisyOnly) const
{
    const int us = m_side;
    const uint64_t own = m_color[size_t(us)];
    const uint64_t occupied = m_color[0] | m_color[1];
    const uint64_t allowed = noisyOnly ? m_color[size_t(us ^ 1)] : ~own;
    addPawnMoves(out, noisyOnly);
    for (int type = Knight; type <= King; ++type) {
        uint64_t pieces = m_type[size_t(type)] & own;
        while (pieces) {
            const int sq = popLowest(pieces);
            uint64_t targets = pieceAttacks(type, sq, occupied) & allowed;
            while (targets)
                out.push(Move(sq, popLowest(targets)));
        }
    }
    if (noisyOnly || !(m_castle & (us == 0 ? 3 : 12)))
        return;
    // Castling (the destination square is verified by wasLegal()).
    if (us == 0) {
        if ((m_castle & WhiteKingSide) && m_board[4] == King && m_board[7] == Rook && !(occupied & 0x60ULL) && !isAttacked(4, 1) &&
            !isAttacked(5, 1))
            out.push(Move(4, 6));
        if ((m_castle & WhiteQueenSide) && m_board[4] == King && m_board[0] == Rook && !(occupied & 0x0EULL) && !isAttacked(4, 1) &&
            !isAttacked(3, 1))
            out.push(Move(4, 2));
    } else {
        if ((m_castle & BlackKingSide) && m_board[60] == -King && m_board[63] == -Rook && !(occupied & (0x60ULL << 56)) &&
            !isAttacked(60, 0) && !isAttacked(61, 0))
            out.push(Move(60, 62));
        if ((m_castle & BlackQueenSide) && m_board[60] == -King && m_board[56] == -Rook && !(occupied & (0x0EULL << 56)) &&
            !isAttacked(60, 0) && !isAttacked(59, 0))
            out.push(Move(60, 58));
    }
}

void ChessPosition::generateSearch(MoveList& out) const
{
    genPseudo(out, false);
}

void ChessPosition::generateNoisy(MoveList& out) const
{
    genPseudo(out, true);
}

void ChessPosition::generate(MoveList& out) const
{
    MoveList pseudo;
    genPseudo(pseudo, false);
    for (const Move& m : pseudo) {
        ChessPosition next = *this;
        next.play(m);
        if (next.wasLegal())
            out.push(m);
    }
}

void ChessPosition::play(const Move& m)
{
    const int from = m.from;
    const int to = m.to;
    const int us = m_side;
    const int piece = m_board[size_t(from)];
    const int type = std::abs(piece);

    if (m_ep >= 0)
        m_hash ^= T.zEp[size_t(m_ep % 8)];
    m_hash ^= T.zCastle[size_t(m_castle)];
    ++m_halfmove;

    if (m_board[size_t(to)] != 0) {
        remove(to);
        m_halfmove = 0;
    } else if (type == Pawn && to == m_ep) {
        remove(to + (us == 0 ? -8 : 8));
    }
    remove(from);
    int placed = piece;
    if (type == Pawn) {
        m_halfmove = 0;
        if (m.flag >= Knight && m.flag <= Queen)
            placed = us == 0 ? m.flag : -m.flag;
    }
    put(to, placed);
    if (type == King) {
        m_king[size_t(us)] = int8_t(to);
        if (to - from == 2 || from - to == 2) {
            const int rookFrom = to > from ? from + 3 : from - 4;
            const int rookTo = to > from ? from + 1 : from - 1;
            const int rook = m_board[size_t(rookFrom)];
            remove(rookFrom);
            put(rookTo, rook);
        }
    }

    m_ep = -1;
    if (type == Pawn && (to - from == 16 || from - to == 16)) {
        // Only recorded when a capture is possible, so equal positions hash equally.
        const int middle = (from + to) / 2;
        if (T.pawn[size_t(us)][size_t(middle)] & m_type[Pawn] & m_color[size_t(us ^ 1)])
            m_ep = int8_t(middle);
    }

    m_castle = int8_t(m_castle & T.castleMask[size_t(from)] & T.castleMask[size_t(to)]);
    m_hash ^= T.zCastle[size_t(m_castle)];
    if (m_ep >= 0)
        m_hash ^= T.zEp[size_t(m_ep % 8)];
    if (us == 1)
        ++m_fullmove;
    m_side = int8_t(us ^ 1);
    m_hash ^= T.zSide;
}

void ChessPosition::playNull()
{
    if (m_ep >= 0)
        m_hash ^= T.zEp[size_t(m_ep % 8)];
    m_ep = -1;
    m_halfmove = 0; // nothing before the pass may count as a repetition
    m_side = int8_t(m_side ^ 1);
    m_hash ^= T.zSide;
}

bool ChessPosition::insufficientMaterial() const
{
    if (m_type[Pawn] | m_type[Rook] | m_type[Queen])
        return false;
    const int minors = popcount64(m_type[Knight] | m_type[Bishop]);
    if (minors <= 1)
        return true;
    // Only bishops, all on the same colour: no mate possible.
    constexpr uint64_t kDark = 0xAA55AA55AA55AA55ULL;
    return !m_type[Knight] && (!(m_type[Bishop] & kDark) || !(m_type[Bishop] & ~kDark));
}

Status ChessPosition::status() const
{
    if (m_halfmove >= 100 || insufficientMaterial())
        return Status::Draw;
    return Status::Ongoing;
}

QString ChessPosition::endReason() const
{
    if (m_halfmove >= 100)
        return QStringLiteral("fifty_moves");
    if (insufficientMaterial())
        return QStringLiteral("insufficient_material");
    return {};
}

bool ChessPosition::isCapture(const Move& m) const
{
    return m_board[size_t(m.to)] != 0 || (m.to == m_ep && std::abs(m_board[size_t(m.from)]) == Pawn);
}

bool ChessPosition::isNoisy(const Move& m) const
{
    return isCapture(m) || m.flag != 0;
}

QString ChessPosition::notation(const Move& m) const
{
    const int piece = m_board[m.from];
    const int type = std::abs(piece);
    QString san;
    if (type == King && std::abs(m.to - m.from) == 2) {
        san = m.to > m.from ? QStringLiteral("O-O") : QStringLiteral("O-O-O");
    } else {
        const bool capture = isCapture(m);
        if (type == Pawn) {
            if (capture) {
                san += QChar(u'a' + m.from % 8);
                san += QLatin1Char('x');
            }
            san += squareName(m.to);
            if (m.flag) {
                san += QLatin1Char('=');
                san += pieceLetter(m.flag);
            }
        } else {
            san += pieceLetter(type);
            MoveList legal;
            generate(legal);
            bool ambiguous = false, sameFile = false, sameRank = false;
            for (const Move& other : legal) {
                if (other.to != m.to || other.from == m.from || m_board[other.from] != piece)
                    continue;
                ambiguous = true;
                if (other.from % 8 == m.from % 8)
                    sameFile = true;
                if (other.from / 8 == m.from / 8)
                    sameRank = true;
            }
            if (ambiguous) {
                if (!sameFile)
                    san += QChar(u'a' + m.from % 8);
                else if (!sameRank)
                    san += QChar(u'1' + m.from / 8);
                else
                    san += squareName(m.from);
            }
            if (capture)
                san += QLatin1Char('x');
            san += squareName(m.to);
        }
    }
    ChessPosition next = *this;
    next.play(m);
    if (next.inCheck()) {
        MoveList replies;
        next.generate(replies);
        san += replies.empty() ? QLatin1Char('#') : QLatin1Char('+');
    }
    return san;
}

int ChessPosition::materialBalance(int side) const
{
    int total = 0;
    for (int type = Pawn; type <= Queen; ++type)
        total += popcount64(m_type[size_t(type)] & m_color[size_t(side)]) * pieceValue(type);
    return total;
}

int ChessPosition::evaluate(int player) const
{
    static constexpr int kPassedMg[8] = { 0, 2, 4, 8, 18, 38, 60, 0 };
    static constexpr int kPassedEg[8] = { 0, 6, 10, 22, 44, 72, 105, 0 };
    static constexpr int kMobilityBase[6] = { 0, 0, 4, 6, 7, 13 };
    static constexpr int kMobilityMg[6] = { 0, 0, 4, 4, 2, 1 };
    static constexpr int kMobilityEg[6] = { 0, 0, 4, 5, 4, 2 };
    static constexpr int kAttackWeight[6] = { 0, 0, 20, 20, 40, 75 };
    static constexpr int kAttackScale[8] = { 0, 0, 50, 75, 88, 94, 97, 99 };

    int mg = m_mg;
    int eg = m_eg;
    const uint64_t occupied = m_color[0] | m_color[1];
    const uint64_t pawns = m_type[Pawn];
    uint64_t pawnAttacks[2];
    const uint64_t wp = pawns & m_color[0];
    const uint64_t bp = pawns & m_color[1];
    pawnAttacks[0] = ((wp & ~kFileA) << 7) | ((wp & ~kFileH) << 9);
    pawnAttacks[1] = ((bp & ~kFileA) >> 9) | ((bp & ~kFileH) >> 7);

    for (int c = 0; c < 2; ++c) {
        const int sign = c == 0 ? 1 : -1;
        const size_t us = size_t(c);
        const size_t them = size_t(c ^ 1);
        const uint64_t own = m_color[us];
        const uint64_t ownPawns = pawns & own;
        const uint64_t enemyPawns = pawns & m_color[them];
        int smg = 0;
        int seg = 0;

        uint64_t list = ownPawns;
        while (list) {
            const int sq = popLowest(list);
            const int file = sq % 8;
            const int rank = c == 0 ? sq / 8 : 7 - sq / 8;
            const uint64_t ahead = T.passed[us][size_t(sq)] & (kFileA << file);
            if (!(ownPawns & T.neighbourFiles[size_t(file)])) {
                smg -= 10;
                seg -= 14;
            }
            if (ownPawns & ahead) {
                smg -= 7;
                seg -= 18;
            } else if (!(enemyPawns & T.passed[us][size_t(sq)])) {
                const int front = sq + (c == 0 ? 8 : -8);
                int bonus = kPassedEg[rank];
                if (occupied & bitOf(front))
                    bonus = bonus * 6 / 10; // blockaded
                if (pawnAttacks[us] & bitOf(sq))
                    bonus += 6 + 2 * rank;
                bonus += rank * (kingDistance(m_king[them], front) * 2 - kingDistance(m_king[us], front));
                smg += kPassedMg[rank];
                seg += bonus;
            }
        }

        const uint64_t zone = T.kingZone[them][size_t(m_king[them])];
        const uint64_t area = ~own & ~pawnAttacks[them];
        int attackers = 0;
        int pressure = 0;
        for (int type = Knight; type <= Queen; ++type) {
            uint64_t pieces = m_type[size_t(type)] & own;
            while (pieces) {
                const int sq = popLowest(pieces);
                const uint64_t attacks = pieceAttacks(type, sq, occupied);
                const int mobility = popcount64(attacks & area) - kMobilityBase[type];
                smg += mobility * kMobilityMg[type];
                seg += mobility * kMobilityEg[type];
                const int hits = popcount64(attacks & zone);
                if (hits) {
                    ++attackers;
                    pressure += hits * kAttackWeight[type];
                }
                if (type == Rook) {
                    const uint64_t file = kFileA << (sq % 8);
                    if (!(ownPawns & file)) {
                        const bool open = !(enemyPawns & file);
                        smg += open ? 26 : 12;
                        seg += open ? 12 : 8;
                    }
                } else if (type != Queen && (pawnAttacks[them] & bitOf(sq))) {
                    smg -= 24; // a pawn chases it away
                    seg -= 20;
                }
            }
        }
        if (m_type[Queen] & own)
            smg += pressure * kAttackScale[std::min(attackers, 7)] / 100;
        else
            smg += pressure * kAttackScale[std::min(attackers, 7)] / 260;
        if (popcount64(m_type[Bishop] & own) >= 2) {
            smg += 22;
            seg += 42;
        }

        // Pawn shield in front of the own king.
        const int kf = m_king[us] % 8;
        const int kr = c == 0 ? m_king[us] / 8 : 7 - m_king[us] / 8;
        if (kr <= 2) {
            for (int f = std::max(0, kf - 1); f <= std::min(7, kf + 1); ++f) {
                const uint64_t file = kFileA << f;
                const uint64_t shield = ownPawns & file & T.passed[us][size_t(m_king[us])];
                if (!shield) {
                    smg -= 16;
                    if (!(pawns & file))
                        smg -= 14;
                } else {
                    const int nearest = c == 0 ? lowestBit(shield) / 8 : 7 - (63 - std::countl_zero(shield)) / 8;
                    smg += nearest - kr <= 1 ? 9 : (nearest - kr == 2 ? 3 : -6);
                }
            }
        }
        mg += sign * smg;
        eg += sign * seg;
    }

    const int phase = std::min<int>(m_phase, 24);
    int score = (mg * phase + eg * (24 - phase)) / 24;

    const int material[2] = { materialBalance(0), materialBalance(1) };
    const int diff = material[0] - material[1];
    const int strong = score >= 0 ? 0 : 1;
    if (!(pawns & m_color[size_t(strong)]) && std::abs(diff) <= 330) {
        score /= 4; // a lone extra minor piece rarely wins
    } else if (phase <= 8 && std::abs(diff) >= 300) {
        // Mop-up: drive the lone king to the edge and finish the game.
        const int winner = diff > 0 ? 0 : 1;
        const int weakKing = m_king[size_t(winner ^ 1)];
        const int bonus = 10 * centerDistance(weakKing) + 5 * (7 - kingDistance(weakKing, m_king[size_t(winner)]));
        score += winner == 0 ? bonus : -bonus;
    }
    // Long shuffling is worth less and less.
    if (m_halfmove > 20)
        score = score * (120 - m_halfmove) / 100;
    score += m_side == 0 ? 12 : -12;
    return player == 0 ? score : -score;
}

int ChessPosition::gain(const Move& m) const
{
    int value = pieceValue(std::abs(m_board[size_t(m.to)]));
    if (value == 0 && m.to == m_ep && std::abs(m_board[size_t(m.from)]) == Pawn)
        value = pieceValue(Pawn);
    if (m.flag)
        value += pieceValue(m.flag) - pieceValue(Pawn);
    return value;
}

int ChessPosition::see(const Move& m) const
{
    int gains[32];
    int depth = 0;
    int attacker = m.flag ? int(m.flag) : std::abs(m_board[size_t(m.from)]);
    uint64_t occupied = (m_color[0] | m_color[1]) & ~bitOf(m.from);
    if (m.to == m_ep && std::abs(m_board[size_t(m.from)]) == Pawn)
        occupied &= ~bitOf(m.to + (m_side == 0 ? -8 : 8));
    gains[0] = gain(m);
    int side = m_side ^ 1;
    while (depth < 30) {
        const uint64_t attackers = attackersTo(m.to, occupied) & occupied & m_color[size_t(side)];
        if (!attackers)
            break;
        int type = Pawn;
        while (!(attackers & m_type[size_t(type)]))
            ++type;
        ++depth;
        gains[depth] = pieceValue(attacker) - gains[depth - 1];
        if (std::max(-gains[depth - 1], gains[depth]) < 0)
            break;
        // The king cannot recapture on a square that is still defended.
        if (type == King && (attackersTo(m.to, occupied) & occupied & m_color[size_t(side ^ 1)])) {
            --depth;
            break;
        }
        occupied &= ~bitOf(lowestBit(attackers & m_type[size_t(type)]));
        attacker = type;
        side ^= 1;
    }
    while (depth > 0) {
        gains[depth - 1] = -std::max(-gains[depth - 1], gains[depth]);
        --depth;
    }
    return gains[0];
}

int ChessPosition::orderScore(const Move& m) const
{
    const int won = gain(m);
    if (won == 0)
        return 0;
    const int mover = pieceValue(std::abs(m_board[size_t(m.from)]));
    if (mover > won) {
        const int exchange = see(m);
        if (exchange < 0)
            return exchange;
    }
    return 100 + 10 * won - mover / 10;
}

uint64_t ChessPosition::perft(int depth) const
{
    if (depth == 0)
        return 1;
    MoveList moves;
    genPseudo(moves, false);
    uint64_t nodes = 0;
    for (const Move& m : moves) {
        ChessPosition next = *this;
        next.play(m);
        if (!next.wasLegal())
            continue;
        nodes += depth == 1 ? 1 : next.perft(depth - 1);
    }
    return nodes;
}

namespace {

SearchParams levelParams(int level)
{
    // depth, ms, temperature, blunder %, seed, table bits, threads
    static constexpr SearchParams kLevels[kAiLevelCount] = {
        { 2, 500, 65, 9, 1, 16, 1 },
        { 4, 800, 16, 2, 1, 18, 1 },
        { 7, 1300, 0, 0, 1, 20, 1 },
        { 64, 2800, 0, 0, 1, 21, 2 },
        { 64, 5000, 0, 0, 1, 22, 8 },
    };
    return kLevels[level];
}

} // namespace

Move ChessPosition::think(const ChessPosition& s, const AiParams& params, const std::atomic<bool>* stop,
                          const std::vector<uint64_t>& history)
{
    const int level = clampLevel(params.level);
    // Everybody starts from known openings; stronger players remember them longer.
    static constexpr int kBookMoves[kAiLevelCount] = { 2, 4, 6, 10, 12 };
    if (s.fullmoveNumber() <= kBookMoves[level]) {
        const Move book = openings::bookMove(s, params.seed);
        if (book.isValid())
            return book;
    }
    Searcher<ChessPosition> searcher(makeParams(levelParams(level), params), stop);
    searcher.setHistory(history);
    return searcher.run(s);
}

Analysis ChessPosition::analyze(const ChessPosition& s, int timeMs, const std::atomic<bool>* stop, const std::vector<uint64_t>& history)
{
    return analyzeBySearch(s, 12, timeMs, 19, stop, history);
}

// ---------------------------------------------------------------------------

ChessGame::ChessGame()
{
    m_history.push_back(s.hash());
    updateStatus();
}

ChessGame::ChessGame(const ChessPosition& start)
    : GameAdapter<ChessPosition>(start)
{
    m_history.push_back(s.hash());
    updateStatus();
}

std::unique_ptr<IGame> ChessGame::clone() const
{
    return std::make_unique<ChessGame>(*this);
}

void ChessGame::play(const Move& m)
{
    s.play(m);
    ++m_ply;
    if (s.halfmoveClock() == 0)
        m_history.clear();
    m_history.push_back(s.hash());
    updateStatus();
}

std::vector<uint64_t> ChessGame::earlierPositions() const
{
    std::vector<uint64_t> hashes = m_history;
    if (!hashes.empty())
        hashes.pop_back(); // the current position is the root of the search
    return hashes;
}

Move ChessGame::think(const AiParams& params, const std::atomic<bool>* stop) const
{
    return ChessPosition::think(s, params, stop, earlierPositions());
}

Analysis ChessGame::analyze(int timeMs, const std::atomic<bool>* stop) const
{
    return ChessPosition::analyze(s, timeMs, stop, earlierPositions());
}

void ChessGame::updateStatus()
{
    MoveList legal;
    s.generate(legal);
    m_status = Status::Ongoing;
    m_winner = -1;
    m_reason.clear();
    if (legal.empty()) {
        if (s.inCheck()) {
            m_status = Status::Win;
            m_winner = s.toMove() ^ 1;
            m_reason = QStringLiteral("checkmate");
        } else {
            m_status = Status::Draw;
            m_reason = QStringLiteral("stalemate");
        }
    } else if (s.halfmoveClock() >= 100) {
        m_status = Status::Draw;
        m_reason = QStringLiteral("fifty_moves");
    } else if (s.insufficientMaterial()) {
        m_status = Status::Draw;
        m_reason = QStringLiteral("insufficient_material");
    } else if (std::count(m_history.begin(), m_history.end(), s.hash()) >= 3) {
        m_status = Status::Draw;
        m_reason = QStringLiteral("threefold_repetition");
    }
}

} // namespace plota
