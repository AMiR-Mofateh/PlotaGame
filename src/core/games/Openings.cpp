#include "Chess.h"

#include <QCoreApplication>
#include <QHash>
#include <QStringList>

#include <algorithm>
#include <vector>

namespace plota::openings {

namespace {

struct Line {
    const char* name; // names the position reached at the end of the line
    const char* moves;
};

// Main lines in coordinate notation. Every line feeds the book; the last position carries the name.
const Line kLines[] = {
    { QT_TRANSLATE_NOOP("plota::Openings", "King's Pawn Opening"), "e2e4" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Open Game"), "e2e4 e7e5" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Italian Game"), "e2e4 e7e5 g1f3 b8c6 f1c4" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Giuoco Piano"), "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5" },
    { nullptr, "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d3 d7d6 e1g1 a7a6 f1e1 c5a7 h2h3 h7h6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Two Knights Defence"), "e2e4 e7e5 g1f3 b8c6 f1c4 g8f6" },
    { nullptr, "e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 d2d3 f8e7 e1g1 e8g8 f1e1 d7d6 c2c3" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Ruy Lopez"), "e2e4 e7e5 g1f3 b8c6 f1b5" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Ruy Lopez, Closed"), "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7" },
    { nullptr, "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 d7d6 c2c3 e8g8 h2h3 c6a5 b3c2 c7c5 d2d4 d8c7" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Berlin Defence"), "e2e4 e7e5 g1f3 b8c6 f1b5 g8f6" },
    { nullptr, "e2e4 e7e5 g1f3 b8c6 f1b5 g8f6 e1g1 f6e4 d2d4 e4d6 b5c6 d7c6 d4e5 d6f5 d1d8 e8d8" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Scotch Game"), "e2e4 e7e5 g1f3 b8c6 d2d4" },
    { nullptr, "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4 g8f6 d4c6 b7c6 e4e5 d8e7 d1e2 f6d5 c2c4 c8a6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Petrov's Defence"), "e2e4 e7e5 g1f3 g8f6" },
    { nullptr, "e2e4 e7e5 g1f3 g8f6 f3e5 d7d6 e5f3 f6e4 d2d4 d6d5 f1d3 b8c6 e1g1 f8e7" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Vienna Game"), "e2e4 e7e5 b1c3" },
    { nullptr, "e2e4 e7e5 b1c3 g8f6 g2g3 d7d5 e4d5 f6d5 f1g2 d5c3 b2c3 f8d6 g1f3 e8g8" },
    { QT_TRANSLATE_NOOP("plota::Openings", "King's Gambit"), "e2e4 e7e5 f2f4" },
    { nullptr, "e2e4 e7e5 f2f4 e5f4 g1f3 d7d5 e4d5 g8f6 f1b5 c7c6 d5c6 b7c6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Sicilian Defence"), "e2e4 c7c5" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Sicilian, Najdorf"), "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6" },
    { nullptr, "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1e3 e7e5 d4b3 c8e6 f2f3 f8e7 d1d2 e8g8" },
    { nullptr, "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 f1e2 e7e5 d4b3 f8e7 e1g1 e8g8" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Sicilian, Dragon"), "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 g7g6" },
    { nullptr, "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 g7g6 c1e3 f8g7 f2f3 e8g8 d1d2 b8c6 f1c4 c8d7" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Sicilian, Sveshnikov"), "e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e5" },
    { nullptr, "e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e5 d4b5 d7d6 c1g5 a7a6 b5a3 b7b5 g5f6 g7f6 c3d5 f6f5" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Sicilian, Taimanov"), "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 b8c6" },
    { nullptr, "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 b8c6 b1c3 d8c7 c1e3 a7a6 f1d3 g8f6 e1g1" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Sicilian, Alapin"), "e2e4 c7c5 c2c3" },
    { nullptr, "e2e4 c7c5 c2c3 g8f6 e4e5 f6d5 d2d4 c5d4 g1f3 b8c6 c3d4 d7d6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "French Defence"), "e2e4 e7e6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "French, Advance"), "e2e4 e7e6 d2d4 d7d5 e4e5" },
    { nullptr, "e2e4 e7e6 d2d4 d7d5 e4e5 c7c5 c2c3 b8c6 g1f3 d8b6 a2a3 c5c4" },
    { QT_TRANSLATE_NOOP("plota::Openings", "French, Winawer"), "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4" },
    { nullptr, "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 e4e5 c7c5 a2a3 b4c3 b2c3 g8e7 g1f3 b8c6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "French, Tarrasch"), "e2e4 e7e6 d2d4 d7d5 b1d2" },
    { nullptr, "e2e4 e7e6 d2d4 d7d5 b1d2 g8f6 e4e5 f6d7 f1d3 c7c5 c2c3 b8c6 g1e2 c5d4 c3d4 f7f6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Caro-Kann Defence"), "e2e4 c7c6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Caro-Kann, Classical"), "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5" },
    { nullptr, "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5 e4g3 f5g6 h2h4 h7h6 g1f3 b8d7 h4h5 g6h7 f1d3 h7d3 d1d3 e7e6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Caro-Kann, Advance"), "e2e4 c7c6 d2d4 d7d5 e4e5" },
    { nullptr, "e2e4 c7c6 d2d4 d7d5 e4e5 c8f5 g1f3 e7e6 f1e2 b8d7 e1g1 g8e7" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Scandinavian Defence"), "e2e4 d7d5" },
    { nullptr, "e2e4 d7d5 e4d5 d8d5 b1c3 d5a5 d2d4 g8f6 g1f3 c7c6 f1c4 c8f5 c1d2 e7e6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Pirc Defence"), "e2e4 d7d6 d2d4 g8f6 b1c3 g7g6" },
    { nullptr, "e2e4 d7d6 d2d4 g8f6 b1c3 g7g6 g1f3 f8g7 f1e2 e8g8 e1g1 c7c6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Alekhine's Defence"), "e2e4 g8f6" },
    { nullptr, "e2e4 g8f6 e4e5 f6d5 d2d4 d7d6 g1f3 c8g4 f1e2 e7e6 e1g1 f8e7" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Modern Defence"), "e2e4 g7g6" },
    { nullptr, "e2e4 g7g6 d2d4 f8g7 b1c3 d7d6 c1e3 a7a6 d1d2 b7b5" },

    { QT_TRANSLATE_NOOP("plota::Openings", "Queen's Pawn Opening"), "d2d4" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Queen's Gambit"), "d2d4 d7d5 c2c4" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Queen's Gambit Declined"), "d2d4 d7d5 c2c4 e7e6" },
    { nullptr, "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c1g5 f8e7 e2e3 e8g8 g1f3 h7h6 g5h4 b7b6 f1e2 c8b7" },
    { nullptr, "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c4d5 e6d5 c1g5 f8e7 e2e3 c7c6 f1d3 b8d7" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Queen's Gambit Accepted"), "d2d4 d7d5 c2c4 d5c4" },
    { nullptr, "d2d4 d7d5 c2c4 d5c4 g1f3 g8f6 e2e3 e7e6 f1c4 c7c5 e1g1 a7a6 a2a4 b8c6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Slav Defence"), "d2d4 d7d5 c2c4 c7c6" },
    { nullptr, "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 d5c4 a2a4 c8f5 e2e3 e7e6 f1c4 f8b4 e1g1 e8g8" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Semi-Slav Defence"), "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 e7e6" },
    { nullptr, "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 e7e6 e2e3 b8d7 f1d3 d5c4 d3c4 b7b5 c4d3 c8b7" },
    { QT_TRANSLATE_NOOP("plota::Openings", "London System"), "d2d4 d7d5 c1f4" },
    { nullptr, "d2d4 d7d5 c1f4 g8f6 e2e3 c7c5 c2c3 b8c6 b1d2 e7e6 g1f3 f8d6 f4g3 e8g8 f1d3" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Indian Defence"), "d2d4 g8f6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "King's Indian Defence"), "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7" },
    { nullptr, "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3 e8g8 f1e2 e7e5 e1g1 b8c6 d4d5 c6e7" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Grunfeld Defence"), "d2d4 g8f6 c2c4 g7g6 b1c3 d7d5" },
    { nullptr, "d2d4 g8f6 c2c4 g7g6 b1c3 d7d5 c4d5 f6d5 e2e4 d5c3 b2c3 f8g7 g1f3 c7c5 a1b1 e8g8" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Nimzo-Indian Defence"), "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4" },
    { nullptr, "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 e8g8 f1d3 d7d5 g1f3 c7c5 e1g1 b8c6" },
    { nullptr, "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 d1c2 e8g8 a2a3 b4c3 c2c3 d7d5" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Queen's Indian Defence"), "d2d4 g8f6 c2c4 e7e6 g1f3 b7b6" },
    { nullptr, "d2d4 g8f6 c2c4 e7e6 g1f3 b7b6 g2g3 c8b7 f1g2 f8e7 e1g1 e8g8 b1c3 f6e4" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Catalan Opening"), "d2d4 g8f6 c2c4 e7e6 g2g3" },
    { nullptr, "d2d4 g8f6 c2c4 e7e6 g2g3 d7d5 f1g2 f8e7 g1f3 e8g8 e1g1 d5c4 d1c2 a7a6" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Benoni Defence"), "d2d4 g8f6 c2c4 c7c5 d4d5" },
    { nullptr, "d2d4 g8f6 c2c4 c7c5 d4d5 e7e6 b1c3 e6d5 c4d5 d7d6 e2e4 g7g6 g1f3 f8g7 f1e2 e8g8" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Dutch Defence"), "d2d4 f7f5" },
    { nullptr, "d2d4 f7f5 g2g3 g8f6 f1g2 g7g6 g1f3 f8g7 e1g1 e8g8 c2c4 d7d6 b1c3 d8e8" },

    { QT_TRANSLATE_NOOP("plota::Openings", "English Opening"), "c2c4" },
    { nullptr, "c2c4 e7e5 b1c3 g8f6 g1f3 b8c6 g2g3 d7d5 c4d5 f6d5 f1g2 d5b6 e1g1 f8e7" },
    { nullptr, "c2c4 c7c5 g1f3 g8f6 b1c3 b8c6 g2g3 d7d5 c4d5 f6d5 f1g2 d5c7" },
    { QT_TRANSLATE_NOOP("plota::Openings", "Reti Opening"), "g1f3" },
    { nullptr, "g1f3 d7d5 g2g3 g8f6 f1g2 e7e6 e1g1 f8e7 d2d3 e8g8 b1d2 c7c5" },
    { nullptr, "g1f3 g8f6 c2c4 g7g6 b1c3 f8g7 d2d4 e8g8 e2e4 d7d6" },
};
constexpr int kLineCount = int(sizeof(kLines) / sizeof(kLines[0]));

Move parse(const ChessPosition& position, const QString& text)
{
    if (text.size() != 4)
        return Move();
    auto square = [&](int i) { return (text[i + 1].toLatin1() - '1') * 8 + (text[i].toLatin1() - 'a'); };
    const int from = square(0);
    const int to = square(2);
    MoveList legal;
    position.generate(legal);
    for (const Move& m : legal)
        if (m.from == from && m.to == to && m.flag == 0)
            return m;
    return Move();
}

struct Book {
    struct Reply {
        Move move;
        int weight;
    };
    QHash<quint64, std::vector<Reply>> replies;
    QHash<quint64, const char*> names;

    Book()
    {
        for (const Line& line : kLines) {
            ChessPosition position;
            for (const QString& text : QString::fromLatin1(line.moves).split(QLatin1Char(' '))) {
                const Move m = parse(position, text);
                if (!m.isValid())
                    break; // covered by a unit test
                std::vector<Reply>& list = replies[position.hash()];
                bool known = false;
                for (Reply& r : list) {
                    if (r.move == m) {
                        ++r.weight;
                        known = true;
                    }
                }
                if (!known)
                    list.push_back({ m, 1 });
                position.play(m);
            }
            if (line.name)
                names.insert(position.hash(), line.name);
        }
    }
};

const Book& book()
{
    static const Book b;
    return b;
}

} // namespace

Move bookMove(const ChessPosition& position, uint32_t seed)
{
    const auto it = book().replies.constFind(position.hash());
    if (it == book().replies.constEnd())
        return Move();
    int total = 0;
    for (const auto& r : *it)
        total += r.weight;
    int pick = int(mix64(seed) % uint64_t(total));
    for (const auto& r : *it) {
        pick -= r.weight;
        if (pick < 0)
            return r.move;
    }
    return it->front().move;
}

bool isBookMove(const ChessPosition& position, const Move& move)
{
    const auto it = book().replies.constFind(position.hash());
    return it != book().replies.constEnd() && std::any_of(it->begin(), it->end(), [&](const Book::Reply& r) { return r.move == move; });
}

QString nameOf(const ChessPosition& position)
{
    const char* name = book().names.value(position.hash(), nullptr);
    return name ? QCoreApplication::translate("plota::Openings", name) : QString();
}

int lineCount()
{
    return kLineCount;
}

QString lineMoves(int index)
{
    return index >= 0 && index < kLineCount ? QString::fromLatin1(kLines[index].moves) : QString();
}

} // namespace plota::openings
