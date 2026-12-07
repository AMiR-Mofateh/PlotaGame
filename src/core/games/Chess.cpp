#include "Chess.h"

#include "Search.h"

#include <QStringList>

#include <cstdlib>
#include <cmath>

namespace plota {

namespace {

using P = ChessPosition;

struct Tables {
    std::array<std::array<int8_t, 8>, 64> knight {};
    std::array<int8_t, 64> knightCount {};
    std::array<std::array<int8_t, 8>, 64> king {};
    std::array<int8_t, 64> kingCount {};
    // rays[square][dir]: 0..3 orthogonal (N, S, E, W), 4..7 diagonal (NE, NW, SE, SW)
    std::array<std::array<std::array<int8_t, 7>, 8>, 64> rays {};
    std::array<std::array<int8_t, 8>, 64> rayLen {};
    std::array<std::array<uint64_t, 64>, 12> zPiece {};
    std::array<uint64_t, 16> zCastle {};
    std::array<uint64_t, 8> zEp {};
    uint64_t zSide = 0;
    std::array<int8_t, 64> castleMask {};

    Tables()
    {
        const int knightD[8][2] = { { 1, 2 }, { 2, 1 }, { 2, -1 }, { 1, -2 }, { -1, -2 }, { -2, -1 }, { -2, 1 }, { -1, 2 } };
        const int kingD[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
        const int rayD[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
        for (int sq = 0; sq < 64; ++sq) {
            const int r = sq / 8;
            const int f = sq % 8;
            for (const auto& d : knightD) {
                const int rr = r + d[0], ff = f + d[1];
                if (rr >= 0 && rr < 8 && ff >= 0 && ff < 8)
                    knight[sq][knightCount[sq]++] = int8_t(rr * 8 + ff);
            }
            for (const auto& d : kingD) {
                const int rr = r + d[0], ff = f + d[1];
                if (rr >= 0 && rr < 8 && ff >= 0 && ff < 8)
                    king[sq][kingCount[sq]++] = int8_t(rr * 8 + ff);
            }
            for (int dir = 0; dir < 8; ++dir) {
                int rr = r + rayD[dir][0], ff = f + rayD[dir][1];
                while (rr >= 0 && rr < 8 && ff >= 0 && ff < 8) {
                    rays[sq][dir][rayLen[sq][dir]++] = int8_t(rr * 8 + ff);
                    rr += rayD[dir][0];
                    ff += rayD[dir][1];
                }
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

const Tables& tables()
{
    static const Tables t;
    return t;
}

inline int pieceIndex(int p) { return p > 0 ? p - 1 : 5 - p; }
inline bool isWhite(int p) { return p > 0; }

// Simplified evaluation function piece-square tables (Tomasz Michniewski),
// written from White's point of view with rank 8 first.
constexpr int kPawnPst[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
    5, 5, 10, 25, 25, 10, 5, 5,
    0, 0, 0, 20, 20, 0, 0, 0,
    5, -5, -10, 0, 0, -10, -5, 5,
    5, 10, 10, -20, -20, 10, 10, 5,
    0, 0, 0, 0, 0, 0, 0, 0,
};
constexpr int kKnightPst[64] = {
    -50, -40, -30, -30, -30, -30, -40, -50,
    -40, -20, 0, 0, 0, 0, -20, -40,
    -30, 0, 10, 15, 15, 10, 0, -30,
    -30, 5, 15, 20, 20, 15, 5, -30,
    -30, 0, 15, 20, 20, 15, 0, -30,
    -30, 5, 10, 15, 15, 10, 5, -30,
    -40, -20, 0, 5, 5, 0, -20, -40,
    -50, -40, -30, -30, -30, -30, -40, -50,
};
constexpr int kBishopPst[64] = {
    -20, -10, -10, -10, -10, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 10, 10, 5, 0, -10,
    -10, 5, 5, 10, 10, 5, 5, -10,
    -10, 0, 10, 10, 10, 10, 0, -10,
    -10, 10, 10, 10, 10, 10, 10, -10,
    -10, 5, 0, 0, 0, 0, 5, -10,
    -20, -10, -10, -10, -10, -10, -10, -20,
};
constexpr int kRookPst[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    5, 10, 10, 10, 10, 10, 10, 5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    0, 0, 0, 5, 5, 0, 0, 0,
};
constexpr int kQueenPst[64] = {
    -20, -10, -10, -5, -5, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 5, 5, 5, 0, -10,
    -5, 0, 5, 5, 5, 5, 0, -5,
    0, 0, 5, 5, 5, 5, 0, -5,
    -10, 5, 5, 5, 5, 5, 0, -10,
    -10, 0, 5, 0, 0, 0, 0, -10,
    -20, -10, -10, -5, -5, -10, -10, -20,
};
constexpr int kKingMgPst[64] = {
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -20, -30, -30, -40, -40, -30, -30, -20,
    -10, -20, -20, -20, -20, -20, -20, -10,
    20, 20, 0, 0, 0, 0, 20, 20,
    20, 30, 10, 0, 0, 10, 30, 20,
};
constexpr int kKingEgPst[64] = {
    -50, -40, -30, -20, -20, -30, -40, -50,
    -30, -20, -10, 0, 0, -10, -20, -30,
    -30, -10, 20, 30, 30, 20, -10, -30,
    -30, -10, 30, 40, 40, 30, -10, -30,
    -30, -10, 30, 40, 40, 30, -10, -30,
    -30, -10, 20, 30, 30, 20, -10, -30,
    -30, -30, 0, 0, 0, 0, -30, -30,
    -50, -30, -30, -30, -30, -30, -30, -50,
};

int centerDistance(int sq)
{
    const int r = sq / 8;
    const int f = sq % 8;
    return std::max(3 - f, f - 4) + std::max(3 - r, r - 4);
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
        board[rank * 8 + file] = int8_t(ch.isUpper() ? type : -type);
        ++file;
    }

    m_board = board;
    m_king = { -1, -1 };
    for (int sq = 0; sq < 64; ++sq) {
        if (m_board[sq] == King)
            m_king[0] = int8_t(sq);
        else if (m_board[sq] == -King)
            m_king[1] = int8_t(sq);
    }
    if (m_king[0] < 0 || m_king[1] < 0)
        return false;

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
    computeHash();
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

void ChessPosition::computeHash()
{
    const Tables& t = tables();
    uint64_t h = 0;
    for (int sq = 0; sq < 64; ++sq)
        if (m_board[sq] != 0)
            h ^= t.zPiece[pieceIndex(m_board[sq])][sq];
    h ^= t.zCastle[m_castle];
    if (m_ep >= 0)
        h ^= t.zEp[m_ep % 8];
    if (m_side == 1)
        h ^= t.zSide;
    m_hash = h;
}

bool ChessPosition::isAttacked(int square, int bySide) const
{
    const Tables& t = tables();
    const int r = square / 8;
    const int f = square % 8;
    const int sign = bySide == 0 ? 1 : -1;

    if (bySide == 0) {
        if (r > 0) {
            if (f > 0 && m_board[square - 9] == Pawn)
                return true;
            if (f < 7 && m_board[square - 7] == Pawn)
                return true;
        }
    } else {
        if (r < 7) {
            if (f > 0 && m_board[square + 7] == -Pawn)
                return true;
            if (f < 7 && m_board[square + 9] == -Pawn)
                return true;
        }
    }
    for (int i = 0; i < t.knightCount[square]; ++i)
        if (m_board[t.knight[square][i]] == sign * Knight)
            return true;
    for (int i = 0; i < t.kingCount[square]; ++i)
        if (m_board[t.king[square][i]] == sign * King)
            return true;
    for (int dir = 0; dir < 8; ++dir) {
        const bool diagonal = dir >= 4;
        for (int i = 0; i < t.rayLen[square][dir]; ++i) {
            const int p = m_board[t.rays[square][dir][i]];
            if (p == 0)
                continue;
            if (p == sign * Queen || p == sign * (diagonal ? Bishop : Rook))
                return true;
            break;
        }
    }
    return false;
}

bool ChessPosition::inCheck() const
{
    return isAttacked(m_king[m_side], m_side ^ 1);
}

bool ChessPosition::wasLegal() const
{
    return !isAttacked(m_king[m_side ^ 1], m_side);
}

void ChessPosition::addPawnMoves(int square, MoveList& out, bool noisyOnly) const
{
    const int us = m_side;
    const int f = square % 8;
    const int r = square / 8;
    const int dir = us == 0 ? 8 : -8;
    const int startRank = us == 0 ? 1 : 6;
    const int promoRank = us == 0 ? 7 : 0;
    const int one = square + dir;

    auto pushPromotions = [&](int to, bool queenOnly) {
        out.push(Move(square, to, Queen));
        if (!queenOnly) {
            out.push(Move(square, to, Rook));
            out.push(Move(square, to, Bishop));
            out.push(Move(square, to, Knight));
        }
    };

    if (m_board[one] == 0) {
        if (one / 8 == promoRank) {
            pushPromotions(one, noisyOnly);
        } else if (!noisyOnly) {
            out.push(Move(square, one));
            if (r == startRank && m_board[one + dir] == 0)
                out.push(Move(square, one + dir));
        }
    }
    for (int df = -1; df <= 1; df += 2) {
        if (f + df < 0 || f + df > 7)
            continue;
        const int to = one + df;
        const int target = m_board[to];
        if (target != 0 && isWhite(target) != (us == 0)) {
            if (to / 8 == promoRank)
                pushPromotions(to, false);
            else
                out.push(Move(square, to));
        } else if (target == 0 && to == m_ep) {
            out.push(Move(square, to));
        }
    }
}

void ChessPosition::genPseudo(MoveList& out, bool noisyOnly) const
{
    const Tables& t = tables();
    const int us = m_side;
    for (int sq = 0; sq < 64; ++sq) {
        const int p = m_board[sq];
        if (p == 0 || isWhite(p) != (us == 0))
            continue;
        const int type = std::abs(p);
        switch (type) {
        case Pawn:
            addPawnMoves(sq, out, noisyOnly);
            break;
        case Knight:
        case King: {
            const auto& targets = type == Knight ? t.knight[sq] : t.king[sq];
            const int count = type == Knight ? t.knightCount[sq] : t.kingCount[sq];
            for (int i = 0; i < count; ++i) {
                const int to = targets[i];
                const int target = m_board[to];
                if (target == 0) {
                    if (!noisyOnly)
                        out.push(Move(sq, to));
                } else if (isWhite(target) != (us == 0)) {
                    out.push(Move(sq, to));
                }
            }
            break;
        }
        default: {
            const int firstDir = type == Bishop ? 4 : 0;
            const int lastDir = type == Rook ? 4 : 8;
            for (int dir = firstDir; dir < lastDir; ++dir) {
                for (int i = 0; i < t.rayLen[sq][dir]; ++i) {
                    const int to = t.rays[sq][dir][i];
                    const int target = m_board[to];
                    if (target == 0) {
                        if (!noisyOnly)
                            out.push(Move(sq, to));
                        continue;
                    }
                    if (isWhite(target) != (us == 0))
                        out.push(Move(sq, to));
                    break;
                }
            }
            break;
        }
        }
    }

    if (noisyOnly)
        return;
    // Castling (the destination square is verified by wasLegal()).
    if (us == 0) {
        if ((m_castle & WhiteKingSide) && m_board[4] == King && m_board[7] == Rook && m_board[5] == 0
            && m_board[6] == 0 && !isAttacked(4, 1) && !isAttacked(5, 1))
            out.push(Move(4, 6));
        if ((m_castle & WhiteQueenSide) && m_board[4] == King && m_board[0] == Rook && m_board[1] == 0
            && m_board[2] == 0 && m_board[3] == 0 && !isAttacked(4, 1) && !isAttacked(3, 1))
            out.push(Move(4, 2));
    } else {
        if ((m_castle & BlackKingSide) && m_board[60] == -King && m_board[63] == -Rook && m_board[61] == 0
            && m_board[62] == 0 && !isAttacked(60, 0) && !isAttacked(61, 0))
            out.push(Move(60, 62));
        if ((m_castle & BlackQueenSide) && m_board[60] == -King && m_board[56] == -Rook && m_board[57] == 0
            && m_board[58] == 0 && m_board[59] == 0 && !isAttacked(60, 0) && !isAttacked(59, 0))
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
    const Tables& t = tables();
    const int from = m.from;
    const int to = m.to;
    const int us = m_side;
    const int piece = m_board[from];
    const int type = std::abs(piece);
    const int captured = m_board[to];

    if (m_ep >= 0)
        m_hash ^= t.zEp[m_ep % 8];
    m_hash ^= t.zCastle[m_castle];
    ++m_halfmove;

    if (type == Pawn && to == m_ep && captured == 0) {
        const int capSq = to + (us == 0 ? -8 : 8);
        m_hash ^= t.zPiece[pieceIndex(m_board[capSq])][capSq];
        m_board[capSq] = 0;
    }
    if (captured != 0) {
        m_hash ^= t.zPiece[pieceIndex(captured)][to];
        m_halfmove = 0;
    }

    m_hash ^= t.zPiece[pieceIndex(piece)][from];
    m_board[from] = 0;
    int placed = piece;
    if (type == Pawn) {
        m_halfmove = 0;
        if (m.flag >= Knight && m.flag <= Queen)
            placed = us == 0 ? m.flag : -m.flag;
    }
    m_board[to] = int8_t(placed);
    m_hash ^= t.zPiece[pieceIndex(placed)][to];

    if (type == King) {
        m_king[us] = int8_t(to);
        if (to - from == 2 || from - to == 2) {
            const int rookFrom = to > from ? from + 3 : from - 4;
            const int rookTo = to > from ? from + 1 : from - 1;
            const int rook = m_board[rookFrom];
            m_hash ^= t.zPiece[pieceIndex(rook)][rookFrom];
            m_board[rookFrom] = 0;
            m_board[rookTo] = int8_t(rook);
            m_hash ^= t.zPiece[pieceIndex(rook)][rookTo];
        }
    }

    m_ep = -1;
    if (type == Pawn && (to - from == 16 || from - to == 16)) {
        const int f = to % 8;
        const int enemyPawn = us == 0 ? -Pawn : Pawn;
        if ((f > 0 && m_board[to - 1] == enemyPawn) || (f < 7 && m_board[to + 1] == enemyPawn))
            m_ep = int8_t((from + to) / 2);
    }

    m_castle = int8_t(m_castle & t.castleMask[from] & t.castleMask[to]);
    m_hash ^= t.zCastle[m_castle];
    if (m_ep >= 0)
        m_hash ^= t.zEp[m_ep % 8];
    if (us == 1)
        ++m_fullmove;
    m_side = int8_t(us ^ 1);
    m_hash ^= t.zSide;
}

bool ChessPosition::insufficientMaterial() const
{
    int knights = 0;
    int bishops = 0;
    int bishopColors = 0; // bit 0: light-squared bishop seen, bit 1: dark-squared
    for (int sq = 0; sq < 64; ++sq) {
        const int type = std::abs(m_board[sq]);
        switch (type) {
        case Pawn:
        case Rook:
        case Queen:
            return false;
        case Knight:
            ++knights;
            break;
        case Bishop:
            ++bishops;
            bishopColors |= ((sq / 8 + sq % 8) % 2 == 0) ? 2 : 1;
            break;
        default:
            break;
        }
    }
    if (knights + bishops <= 1)
        return true;
    // Only bishops, all on the same colour: no mate possible.
    return knights == 0 && (bishopColors == 1 || bishopColors == 2);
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
    return m_board[m.to] != 0 || (std::abs(m_board[m.from]) == Pawn && m.to == m_ep);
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
    for (int8_t p : m_board) {
        if (p == 0 || std::abs(p) == King)
            continue;
        if ((p > 0) == (side == 0))
            total += pieceValue(std::abs(p));
    }
    return total;
}

int ChessPosition::evaluate(int player) const
{
    int score = 0;
    int phase = 0;
    int material[2] = { 0, 0 };
    int bishops[2] = { 0, 0 };
    int kingMg[2] = { 0, 0 };
    int kingEg[2] = { 0, 0 };
    for (int sq = 0; sq < 64; ++sq) {
        const int p = m_board[sq];
        if (p == 0)
            continue;
        const int side = p > 0 ? 0 : 1;
        const int type = std::abs(p);
        const int idx = side == 0 ? (7 - sq / 8) * 8 + sq % 8 : sq;
        int v = 0;
        switch (type) {
        case Pawn: v = 100 + kPawnPst[idx]; break;
        case Knight: v = 320 + kKnightPst[idx]; phase += 1; break;
        case Bishop: v = 330 + kBishopPst[idx]; phase += 1; ++bishops[side]; break;
        case Rook: v = 500 + kRookPst[idx]; phase += 2; break;
        case Queen: v = 900 + kQueenPst[idx]; phase += 4; break;
        case King:
            kingMg[side] = kKingMgPst[idx];
            kingEg[side] = kKingEgPst[idx];
            break;
        default: break;
        }
        if (type != King)
            material[side] += pieceValue(type);
        score += side == 0 ? v : -v;
    }
    phase = std::min(phase, 24);
    score += ((kingMg[0] - kingMg[1]) * phase + (kingEg[0] - kingEg[1]) * (24 - phase)) / 24;
    if (bishops[0] >= 2)
        score += 30;
    if (bishops[1] >= 2)
        score -= 30;

    // Mop-up: help the stronger side drive the lone king to the edge and finish the game.
    const int diff = material[0] - material[1];
    if (phase <= 8 && std::abs(diff) >= 300) {
        const int strong = diff > 0 ? 0 : 1;
        const int weakKing = m_king[strong ^ 1];
        const int strongKing = m_king[strong];
        const int kingDist = std::abs(weakKing / 8 - strongKing / 8) + std::abs(weakKing % 8 - strongKing % 8);
        const int bonus = 10 * centerDistance(weakKing) + 4 * (14 - kingDist);
        score += strong == 0 ? bonus : -bonus;
    }
    return player == 0 ? score : -score;
}

int ChessPosition::orderScore(const Move& m) const
{
    int s = 0;
    const int target = m_board[m.to];
    const int mover = std::abs(m_board[m.from]);
    if (target != 0)
        s = 10000 + 10 * pieceValue(std::abs(target)) - pieceValue(mover) / 10;
    else if (mover == Pawn && m.to == m_ep)
        s = 10000 + 1000 - 10;
    if (m.flag)
        s += 9000 + pieceValue(m.flag);
    return s;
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

Move ChessPosition::think(const ChessPosition& s, const AiParams& params, const std::atomic<bool>* stop)
{
    static constexpr SearchParams kLevels[4] = {
        { 1, 600, 240, 10, 1, 16 },
        { 2, 900, 70, 2, 1, 18 },
        { 6, 1600, 0, 0, 1, 20 },
        { 64, 3200, 0, 0, 1, 21 },
    };
    Searcher<ChessPosition> searcher(makeParams(kLevels[clampLevel(params.level)], params), stop);
    return searcher.run(s);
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
