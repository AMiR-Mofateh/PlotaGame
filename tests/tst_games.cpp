// Rules and AI tests for every game in the Plota core library.
#include "GameInfo.h"
#include "IGame.h"
#include "games/Checkers.h"
#include "games/Chess.h"
#include "games/ConnectFour.h"
#include "games/DotsAndBoxes.h"
#include "games/Gomoku.h"
#include "games/Mancala.h"
#include "games/Othello.h"
#include "games/TicTacToe.h"
#include "games/UltimateTicTacToe.h"

#include <QElapsedTimer>
#include <QSet>
#include <QtTest>

#include <cmath>
#include <functional>
#include <random>
#include <utility>

using namespace plota;

namespace {

Move findMove(const IGame& game, int from, int to, int flag = 0)
{
    MoveList moves;
    game.legalMoves(moves);
    for (const Move& m : moves)
        if (m.from == from && m.to == to && m.flag == flag)
            return m;
    return Move();
}

int sq(const char* name) { return (name[1] - '1') * 8 + (name[0] - 'a'); }

Move chessMove(const IGame& game, const char* from, const char* to, int promo = 0)
{
    return findMove(game, sq(from), sq(to), promo);
}

} // namespace

class GamesTest : public QObject {
    Q_OBJECT

private slots:
    // ---------------------------------------------------------------- chess
    void chessPerft_data()
    {
        QTest::addColumn<QString>("fen");
        QTest::addColumn<int>("depth");
        QTest::addColumn<qulonglong>("nodes");
        QTest::newRow("start d1") << QString::fromLatin1(ChessPosition::kStartFen) << 1 << 20ULL;
        QTest::newRow("start d3") << QString::fromLatin1(ChessPosition::kStartFen) << 3 << 8902ULL;
        QTest::newRow("start d4") << QString::fromLatin1(ChessPosition::kStartFen) << 4 << 197281ULL;
        QTest::newRow("kiwipete d3") << QStringLiteral("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1") << 3 << 97862ULL;
        QTest::newRow("pos3 d4") << QStringLiteral("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1") << 4 << 43238ULL;
        QTest::newRow("pos4 d3") << QStringLiteral("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1") << 3 << 9467ULL;
        QTest::newRow("pos5 d3") << QStringLiteral("rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8") << 3 << 62379ULL;
    }

    void chessPerft()
    {
        QFETCH(QString, fen);
        QFETCH(int, depth);
        QFETCH(qulonglong, nodes);
        ChessPosition pos;
        QVERIFY(pos.setFen(fen));
        QCOMPARE(pos.perft(depth), quint64(nodes));
    }

    void chessFenRoundTrip()
    {
        const QString fen = QStringLiteral("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
        ChessPosition pos;
        QVERIFY(pos.setFen(fen));
        QCOMPARE(pos.fen(), fen);
    }

    void chessFoolsMate()
    {
        ChessGame game;
        const char* moves[][2] = { { "f2", "f3" }, { "e7", "e5" }, { "g2", "g4" }, { "d8", "h4" } };
        for (const auto& mv : moves) {
            const Move m = chessMove(game, mv[0], mv[1]);
            QVERIFY(m.isValid());
            game.play(m);
        }
        QCOMPARE(game.status(), Status::Win);
        QCOMPARE(game.winner(), 1);
        QCOMPARE(game.endReason(), QStringLiteral("checkmate"));
    }

    void chessStalemate()
    {
        ChessPosition pos;
        QVERIFY(pos.setFen(QStringLiteral("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1")));
        ChessGame game(pos);
        QCOMPARE(game.status(), Status::Draw);
        QCOMPARE(game.endReason(), QStringLiteral("stalemate"));
    }

    void chessThreefoldRepetition()
    {
        ChessGame game;
        const char* cycle[][2] = { { "g1", "f3" }, { "g8", "f6" }, { "f3", "g1" }, { "f6", "g8" } };
        for (int rep = 0; rep < 2; ++rep) {
            for (const auto& mv : cycle) {
                QCOMPARE(game.status(), Status::Ongoing);
                game.play(chessMove(game, mv[0], mv[1]));
            }
        }
        QCOMPARE(game.status(), Status::Draw);
        QCOMPARE(game.endReason(), QStringLiteral("threefold_repetition"));
    }

    void chessInsufficientMaterial()
    {
        ChessPosition pos;
        QVERIFY(pos.setFen(QStringLiteral("8/8/4k3/8/8/2B5/4K3/8 w - - 0 1")));
        ChessGame game(pos);
        QCOMPARE(game.status(), Status::Draw);
        QCOMPARE(game.endReason(), QStringLiteral("insufficient_material"));
    }

    void chessSan()
    {
        ChessGame game;
        QCOMPARE(game.notation(chessMove(game, "e2", "e4")), QStringLiteral("e4"));
        QCOMPARE(game.notation(chessMove(game, "g1", "f3")), QStringLiteral("Nf3"));

        ChessPosition castle;
        QVERIFY(castle.setFen(QStringLiteral("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1")));
        ChessGame c(castle);
        QCOMPARE(c.notation(chessMove(c, "e1", "g1")), QStringLiteral("O-O"));
        QCOMPARE(c.notation(chessMove(c, "e1", "c1")), QStringLiteral("O-O-O"));
        QCOMPARE(c.notation(chessMove(c, "a1", "a8")), QStringLiteral("Rxa8+"));

        ChessPosition promo;
        QVERIFY(promo.setFen(QStringLiteral("4k3/P7/8/8/8/8/8/4K3 w - - 0 1")));
        ChessGame p(promo);
        QCOMPARE(p.notation(chessMove(p, "a7", "a8", ChessPosition::Queen)), QStringLiteral("a8=Q+"));

        ChessPosition knights;
        QVERIFY(knights.setFen(QStringLiteral("4k3/8/8/8/8/8/8/1N2KN2 w - - 0 1")));
        ChessGame n(knights);
        QCOMPARE(n.notation(chessMove(n, "b1", "d2")), QStringLiteral("Nbd2"));
    }

    void chessEnPassantAndCastlingRights()
    {
        ChessGame game;
        for (const auto& mv : { std::pair { "e2", "e4" }, std::pair { "a7", "a6" }, std::pair { "e4", "e5" }, std::pair { "d7", "d5" } })
            game.play(chessMove(game, mv.first, mv.second));
        const Move ep = chessMove(game, "e5", "d6");
        QVERIFY(ep.isValid());
        QCOMPARE(game.notation(ep), QStringLiteral("exd6"));
        game.play(ep);
        QCOMPARE(stateOf<ChessPosition>(game).pieceAt(sq("d5")), 0);
    }

    void chessAiFindsMate()
    {
        ChessPosition pos;
        QVERIFY(pos.setFen(QStringLiteral("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1")));
        std::atomic<bool> stop(false);
        for (int level = 2; level <= 3; ++level) {
            const Move m = ChessPosition::think(pos, AiParams { level, 7u, 1500 }, &stop);
            QCOMPARE(m.from, sq("d1"));
            QCOMPARE(m.to, sq("d8"));
        }
    }

    void chessAiAvoidsHangingQueen()
    {
        // White to move: the queen on d4 is attacked by the e5 pawn and must not stay en prise.
        ChessPosition pos;
        QVERIFY(pos.setFen(QStringLiteral("rnb1kbnr/pppp1ppp/8/4p3/3Q4/8/PPP1PPPP/RNB1KBNR w KQkq - 0 3")));
        std::atomic<bool> stop(false);
        const Move m = ChessPosition::think(pos, AiParams { 2, 3u, 1200 }, &stop);
        QCOMPARE(m.from, sq("d4"));
    }

    // ---------------------------------------------------------- connect four
    void connectFourWins()
    {
        auto game = createGame(GameKind::ConnectFour);
        for (int col : { 0, 1, 0, 1, 0, 1 })
            game->play(Move(-1, col));
        QCOMPARE(game->status(), Status::Ongoing);
        game->play(Move(-1, 0));
        QCOMPARE(game->status(), Status::Win);
        QCOMPARE(game->winner(), 0);
        QCOMPARE(int(stateOf<ConnectFour>(*game).winningCells().size()), 4);

        auto diag = createGame(GameKind::ConnectFour);
        for (int col : { 0, 1, 1, 2, 2, 3, 2, 3, 3, 6, 3 })
            diag->play(Move(-1, col));
        QCOMPARE(diag->status(), Status::Win);
        QCOMPARE(diag->winner(), 0);
    }

    void connectFourAiTakesWinAndBlocks()
    {
        std::atomic<bool> stop(false);
        ConnectFour win;
        for (int col : { 3, 0, 3, 0, 3, 6 })
            win.play(Move(-1, col));
        for (int level = 2; level <= 3; ++level)
            QCOMPARE(int(ConnectFour::think(win, AiParams { level, 11u, 800 }, &stop).to), 3);

        // Red has three in a row on the bottom with only column 5 open: yellow must block it.
        ConnectFour block;
        for (int col : { 2, 1, 3, 6, 4 })
            block.play(Move(-1, col));
        for (int level = 2; level <= 3; ++level)
            QCOMPARE(int(ConnectFour::think(block, AiParams { level, 5u, 800 }, &stop).to), 5);
    }

    // --------------------------------------------------------------- othello
    void othelloRules()
    {
        auto game = createGame(GameKind::Othello);
        MoveList moves;
        game->legalMoves(moves);
        QCOMPARE(moves.size(), 4);
        const Move d3(-1, 2 * 8 + 3);
        QVERIFY(game->isLegal(d3));
        QCOMPARE(game->notation(d3), QStringLiteral("d3"));
        game->play(d3);
        const Othello& o = stateOf<Othello>(*game);
        QCOMPARE(o.discs(0), 4);
        QCOMPARE(o.discs(1), 1);
        QCOMPARE(game->toMove(), 1);
    }

    void othelloPassAndEnd()
    {
        // Play a full game with the AI against itself and check basic invariants.
        auto game = createGame(GameKind::Othello);
        std::atomic<bool> stop(false);
        int safety = 0;
        while (!game->isOver() && safety++ < 120) {
            const Move m = game->think(AiParams { 1, uint32_t(safety), 200 }, &stop);
            QVERIFY(game->isLegal(m));
            game->play(m);
        }
        QVERIFY(game->isOver());
        const Othello& o = stateOf<Othello>(*game);
        if (game->status() == Status::Win)
            QCOMPARE(game->winner(), o.discs(0) > o.discs(1) ? 0 : 1);
    }

    // ----------------------------------------------------------- tic tac toe
    void ticTacToePerfectPlayDraws()
    {
        std::atomic<bool> stop(false);
        for (uint32_t seed = 1; seed <= 4; ++seed) {
            auto game = createGame(GameKind::TicTacToe);
            while (!game->isOver())
                game->play(game->think(AiParams { 3, seed * 17, 0 }, &stop));
            QCOMPARE(game->status(), Status::Draw);
        }
    }

    // ---------------------------------------------------------------- gomoku
    void gomokuFiveAndBlocks()
    {
        auto game = createGame(GameKind::Gomoku);
        auto at = [](int r, int c) { return Move(-1, r * Gomoku::kSize + c); };
        // Black builds an open four on row 7 while white plays elsewhere.
        const Move script[] = { at(7, 5), at(0, 0), at(7, 6), at(0, 14), at(7, 7), at(14, 0), at(7, 8) };
        for (const Move& m : script)
            game->play(m);
        // White to move must block, but an open four can't be stopped: AI blocks one end.
        std::atomic<bool> stop(false);
        const Move block = game->think(AiParams { 3, 9u, 1000 }, &stop);
        QVERIFY(block.to == 7 * 15 + 4 || block.to == 7 * 15 + 9);
        game->play(block);
        // Black completes five on the other end.
        const Move win = game->think(AiParams { 2, 9u, 1000 }, &stop);
        game->play(win);
        QCOMPARE(game->status(), Status::Win);
        QCOMPARE(game->winner(), 0);
        QCOMPARE(game->endReason(), QStringLiteral("five_in_row"));
    }

    // -------------------------------------------------------------- checkers
    void checkersMandatoryCaptureAndMultiJump()
    {
        auto game = createGame(GameKind::Checkers);
        auto move = [&](int fr, int fc, int tr, int tc) {
            return findMove(*game, fr * 8 + fc, tr * 8 + tc, std::abs(tr - fr) == 2 ? 1 : 0);
        };
        game->play(move(5, 0, 4, 1)); // red
        game->play(move(2, 3, 3, 2)); // white
        // Red must capture 4,1 x 3,2 -> 2,3
        MoveList moves;
        game->legalMoves(moves);
        QVERIFY(moves.size() >= 1);
        for (const Move& m : moves)
            QCOMPARE(int(m.flag), 1);
        game->play(moves[0]);
        QCOMPARE(stateOf<Checkers>(*game).pieceCount(1), 11);
    }

    void checkersCrowning()
    {
        auto game = createGame(GameKind::Checkers);
        std::atomic<bool> stop(false);
        int plies = 0;
        bool sawKing = false;
        while (!game->isOver() && plies++ < 400) {
            game->play(game->think(AiParams { 0, uint32_t(plies), 100 }, &stop));
            const Checkers& c = stateOf<Checkers>(*game);
            for (int s = 0; s < 64; ++s)
                if (Checkers::isKing(c.piece(s)))
                    sawKing = true;
        }
        QVERIFY(game->isOver());
        QVERIFY(sawKing);
    }

    // ---------------------------------------------------------- dots & boxes
    void dotsExtraTurn()
    {
        auto game = createGame(GameKind::DotsAndBoxes);
        const auto& e = DotsAndBoxes::boxEdges(0);
        game->play(Move(-1, e[0])); // p0
        game->play(Move(-1, e[1])); // p1
        game->play(Move(-1, e[2])); // p0
        QCOMPARE(game->toMove(), 1);
        game->play(Move(-1, e[3])); // p1 completes the box
        QCOMPARE(game->score(1), 1);
        QCOMPARE(game->toMove(), 1);
    }

    void dotsAiTakesFreeBoxes()
    {
        DotsAndBoxes s;
        const auto& e = DotsAndBoxes::boxEdges(12);
        s.play(Move(-1, e[0]));
        s.play(Move(-1, e[1]));
        s.play(Move(-1, e[2]));
        std::atomic<bool> stop(false);
        const Move m = DotsAndBoxes::think(s, AiParams { 2, 1u, 500 }, &stop);
        QCOMPARE(int(m.to), e[3]);
    }

    // --------------------------------------------------------------- mancala
    void mancalaRules()
    {
        auto game = createGame(GameKind::Mancala);
        game->play(Move(-1, 2)); // 4 seeds from pit 2 -> lands in store 6: extra turn
        QCOMPARE(game->toMove(), 0);
        QCOMPARE(game->score(0), 1);
        game->play(Move(-1, 5)); // sow 5 seeds: 6 (store), 7, 8, 9, 10
        QCOMPARE(game->toMove(), 1);
        QCOMPARE(game->score(0), 2);
    }

    void mancalaFullGame()
    {
        auto game = createGame(GameKind::Mancala);
        std::atomic<bool> stop(false);
        int plies = 0;
        while (!game->isOver() && plies++ < 300)
            game->play(game->think(AiParams { 1, uint32_t(plies), 100 }, &stop));
        QVERIFY(game->isOver());
        QCOMPARE(game->score(0) + game->score(1), 48);
    }

    // ------------------------------------------------------------- generic
    void randomPlayoutsAllGames()
    {
        std::mt19937 rng(1234);
        for (GameKind kind : boardGames()) {
            for (int round = 0; round < 30; ++round) {
                auto game = createGame(kind);
                int plies = 0;
                while (!game->isOver() && plies < 600) {
                    MoveList moves;
                    game->legalMoves(moves);
                    QVERIFY2(!moves.empty(), gameInfo(kind).id);
                    const Move m = moves[int(rng() % unsigned(moves.size()))];
                    // Encoding round-trip must reproduce exactly this legal move.
                    Move decoded;
                    QVERIFY(game->decodeMove(IGame::encodeMove(m), decoded));
                    QCOMPARE(decoded, m);
                    QVERIFY(!game->notation(m).isEmpty());
                    auto copy = game->clone();
                    game->play(m);
                    copy->play(m);
                    QCOMPARE(copy->hash(), game->hash());
                    ++plies;
                }
                QVERIFY2(game->isOver() || kind == GameKind::Checkers || kind == GameKind::Chess, gameInfo(kind).id);
            }
        }
    }

    void aiReturnsLegalMovesQuickly()
    {
        std::atomic<bool> stop(false);
        std::mt19937 rng(99);
        for (GameKind kind : boardGames()) {
            for (int level = 0; level < kAiLevels; ++level) {
                auto game = createGame(kind);
                // advance to a random middle game position
                const int randomPlies = 4 + int(rng() % 10);
                for (int i = 0; i < randomPlies && !game->isOver(); ++i) {
                    MoveList moves;
                    game->legalMoves(moves);
                    game->play(moves[int(rng() % unsigned(moves.size()))]);
                }
                if (game->isOver())
                    continue;
                QElapsedTimer timer;
                timer.start();
                const Move m = game->think(AiParams { level, uint32_t(level + 1), 700 }, &stop);
                QVERIFY2(game->isLegal(m), gameInfo(kind).id);
                QVERIFY2(timer.elapsed() < 3000, gameInfo(kind).id);
            }
        }
    }

    void aiStopFlagAbortsSearch()
    {
        std::atomic<bool> stop(true);
        ChessGame game;
        QElapsedTimer timer;
        timer.start();
        const Move m = game.think(AiParams { 3, 1u, 0 }, &stop);
        QVERIFY(game.isLegal(m));
        QVERIFY(timer.elapsed() < 1000);
    }

    void openingBookIsPlayable()
    {
        QVERIFY(openings::lineCount() > 60);
        int named = 0;
        for (int i = 0; i < openings::lineCount(); ++i) {
            ChessGame game;
            const QStringList moves = openings::lineMoves(i).split(QLatin1Char(' '));
            for (const QString& text : moves) {
                const QByteArray t = text.toLatin1();
                const Move m = chessMove(game, t.left(2).constData(), t.mid(2, 2).constData());
                QVERIFY2(m.isValid(), qPrintable(QStringLiteral("line %1: %2").arg(i).arg(text)));
                QVERIFY(openings::isBookMove(stateOf<ChessPosition>(game), m));
                game.play(m);
            }
            named += openings::nameOf(stateOf<ChessPosition>(game)).isEmpty() ? 0 : 1;
        }
        QVERIFY(named > 40);
        // The first answers come from the book, different seeds give different openings.
        QSet<int> first;
        for (uint32_t seed = 1; seed < 60; ++seed) {
            const Move m = openings::bookMove(ChessPosition(), seed);
            QVERIFY(m.isValid());
            first.insert(m.to);
        }
        QVERIFY(first.size() >= 3);
    }

    void connectFourBookNeverRunsDry()
    {
        // Whatever the opponent does, the book answers the first four moves of the first player and
        // the first three of the second; mirrored positions get mirrored replies.
        std::mt19937 rng(11);
        for (int game = 0; game < 400; ++game) {
            const int side = game % 2;
            ConnectFour a;
            ConnectFour mirrored;
            while (a.status() == Status::Ongoing && a.moveCount() <= 6) {
                int column = 0;
                if (a.toMove() == side) {
                    column = a.bookColumn();
                    QVERIFY(column >= 0);
                    const int other = mirrored.bookColumn();
                    QVERIFY(other >= 0);
                    if (column != other) // symmetric positions may keep the same side
                        QCOMPARE(other, 6 - column);
                    MoveList legal;
                    a.generate(legal);
                    QVERIFY(legal.contains(Move(-1, column)));
                } else {
                    MoveList legal;
                    a.generate(legal);
                    column = legal[int(rng() % uint32_t(legal.size()))].to;
                }
                a.play(Move(-1, column));
                mirrored.play(Move(-1, 6 - column));
            }
        }
    }

    void connectFourSolverMatchesBruteForce()
    {
        // Late positions are small enough to be played out completely.
        std::function<int(const ConnectFour&)> outcome = [&](const ConnectFour& s) -> int {
            if (s.status() == Status::Draw)
                return 0;
            if (s.status() == Status::Win)
                return s.winner() == s.toMove() ? 1 : -1;
            int best = -1;
            MoveList legal;
            s.generate(legal);
            for (const Move& m : legal) {
                ConnectFour next = s;
                next.play(m);
                const int value = next.toMove() == s.toMove() ? outcome(next) : -outcome(next);
                best = std::max(best, value);
                if (best == 1)
                    break;
            }
            return best;
        };
        std::mt19937 rng(3);
        int checked = 0;
        for (int tries = 0; tries < 4000 && checked < 25; ++tries) {
            ConnectFour s;
            while (s.status() == Status::Ongoing && s.moveCount() < 29) {
                MoveList legal;
                s.generate(legal);
                s.play(legal[int(rng() % uint32_t(legal.size()))]);
            }
            if (s.status() != Status::Ongoing)
                continue;
            std::atomic<bool> stop(false);
            const std::vector<ScoredMove> solved = s.solveExactly(4000, 1, &stop);
            QVERIFY(!solved.empty());
            const int value = solved.front().score > 0 ? 1 : (solved.front().score < 0 ? -1 : 0);
            QCOMPARE(value, outcome(s));
            ++checked;
        }
        QVERIFY(checked >= 20);
    }

    void connectFourMasterWinsMovingFirst()
    {
        // In theory the first player always wins; the Master knows how.
        std::mt19937 rng(21);
        ConnectFour s;
        std::atomic<bool> stop(false);
        while (s.status() == Status::Ongoing) {
            if (s.toMove() == 0) {
                s.play(ConnectFour::think(s, AiParams { 4, uint32_t(rng()), 0 }, &stop));
            } else {
                s.play(ConnectFour::think(s, AiParams { 1, uint32_t(rng()), 40 }, &stop));
            }
        }
        QCOMPARE(s.winner(), 0);
    }

    void othelloEndgameIsExact()
    {
        std::function<int(const Othello&)> margin = [&](const Othello& s) -> int {
            if (s.status() != Status::Ongoing)
                return s.score(s.toMove()) - s.score(s.toMove() ^ 1);
            int best = -100;
            MoveList legal;
            s.generate(legal);
            for (const Move& m : legal) {
                Othello next = s;
                next.play(m);
                best = std::max(best, next.toMove() == s.toMove() ? margin(next) : -margin(next));
            }
            return best;
        };
        std::mt19937 rng(8);
        int checked = 0;
        for (int tries = 0; tries < 200 && checked < 12; ++tries) {
            Othello s;
            while (s.status() == Status::Ongoing && s.score(0) + s.score(1) < 57) {
                MoveList legal;
                s.generate(legal);
                s.play(legal[int(rng() % uint32_t(legal.size()))]);
            }
            if (s.status() != Status::Ongoing)
                continue;
            std::atomic<bool> stop(false);
            const Move m = Othello::think(s, AiParams { 4, 1, 3000 }, &stop);
            const int player = s.toMove();
            Othello next = s;
            next.play(m);
            const int reached = next.toMove() == player ? margin(next) : -margin(next);
            const int best = margin(s);
            // The best result counts; the exact number of discs only breaks ties between wins.
            QCOMPARE(reached > 0 ? 1 : (reached < 0 ? -1 : 0), best > 0 ? 1 : (best < 0 ? -1 : 0));
            ++checked;
        }
        QVERIFY(checked >= 8);
    }

    void dotsAnalysisIsHonest()
    {
        // The final margin with perfect play from both sides, by brute force.
        std::function<int(const DotsAndBoxes&, int)> margin = [&](const DotsAndBoxes& s, int player) -> int {
            if (s.status() != Status::Ongoing)
                return s.score(player) - s.score(player ^ 1);
            const bool mine = s.toMove() == player;
            int best = mine ? -100 : 100;
            MoveList legal;
            s.generate(legal);
            for (const Move& m : legal) {
                DotsAndBoxes next = s;
                next.play(m);
                const int value = margin(next, player);
                best = mine ? std::max(best, value) : std::min(best, value);
            }
            return best;
        };
        std::mt19937 rng(17);
        std::atomic<bool> stop(false);
        int blamed = 0;
        for (int game = 0; game < 30; ++game) {
            DotsAndBoxes s;
            while (s.status() == Status::Ongoing && s.edgesDrawn() < 52) {
                MoveList legal;
                s.generate(legal);
                s.play(legal[int(rng() % uint32_t(legal.size()))]);
            }
            if (s.status() != Status::Ongoing)
                continue;
            const int player = s.toMove();
            const Analysis a = DotsAndBoxes::analyze(s, 400, &stop);
            const bool winning = margin(s, player) > 0;
            const auto chance = [](int score) { return scoreToChance(score, DotsAndBoxes::kEvalScale); };
            QCOMPARE(chance(a.moves.front().score) > 0.5, winning);
            for (const ScoredMove& move : a.moves) {
                DotsAndBoxes next = s;
                next.play(move.move);
                const bool keeps = margin(next, player) > 0;
                // Nobody is blamed in a lost position or for a move that still wins.
                if (!winning || keeps)
                    QVERIFY(chance(a.moves.front().score) - chance(move.score) < 0.1);
                else if (chance(a.moves.front().score) - chance(move.score) > 0.5)
                    ++blamed;
            }
        }
        QVERIFY(blamed > 20); // real mistakes are found
    }

    void ultimateRules()
    {
        UltimateTicTacToe s;
        MoveList legal;
        s.generate(legal);
        QCOMPARE(legal.size(), 81); // X starts anywhere
        s.play(Move(-1, 4 * 9 + 2)); // middle board, top right cell ...
        QCOMPARE(s.activeBoard(), 2); // ... sends O to the top right board
        legal.clear();
        s.generate(legal);
        QCOMPARE(legal.size(), 9);
        for (const Move& m : legal)
            QCOMPARE(m.to / 9, 2);

        // Win the top left board with X while O is sent around harmlessly.
        UltimateTicTacToe w;
        const int moves[] = { 0 * 9 + 1, 1 * 9 + 0, 0 * 9 + 2, 2 * 9 + 0, 0 * 9 + 0 };
        for (int to : moves) {
            MoveList now;
            w.generate(now);
            QVERIFY(now.contains(Move(-1, to)));
            w.play(Move(-1, to));
        }
        QCOMPARE(w.boardWinner(0), 0);
        QCOMPARE(w.score(0), 1);
        QCOMPARE(w.activeBoard(), -1); // sent to a finished board: play anywhere
        MoveList free;
        w.generate(free);
        for (const Move& m : free)
            QVERIFY(m.to / 9 != 0);
        QVERIFY(free.size() > 60);

        // Full games always end with a proper result.
        std::mt19937 rng(5);
        for (int game = 0; game < 200; ++game) {
            UltimateTicTacToe g;
            int plies = 0;
            while (g.status() == Status::Ongoing) {
                MoveList now;
                g.generate(now);
                QVERIFY(!now.empty());
                g.play(now[int(rng() % uint32_t(now.size()))]);
                QVERIFY(++plies <= 81);
            }
            if (g.status() == Status::Win && g.winLine()[0] >= 0)
                for (int board : g.winLine())
                    QCOMPARE(g.boardWinner(board), g.winner());
            else if (g.status() == Status::Win)
                QVERIFY(g.score(g.winner()) > g.score(g.winner() ^ 1));
            else
                QCOMPARE(g.score(0), g.score(1));
        }
    }

    void analysisRanksEveryMove()
    {
        for (GameKind kind : boardGames()) {
            auto game = createGame(kind);
            std::mt19937 rng(uint32_t(kind) + 40);
            std::atomic<bool> stop(false);
            for (int ply = 0; ply < 40 && !game->isOver(); ++ply) {
                MoveList legal;
                game->legalMoves(legal);
                if (ply % 9 == 4) {
                    const Analysis a = game->analyze(60, &stop);
                    QVERIFY2(a.isValid(), gameInfo(kind).id);
                    if (kind == GameKind::Gomoku) // only the moves near the action
                        QVERIFY(int(a.moves.size()) <= legal.size());
                    else
                        QCOMPARE(int(a.moves.size()), legal.size());
                    double last = 1.0;
                    for (const ScoredMove& s : a.moves) {
                        QVERIFY(legal.contains(s.move));
                        const double chance = game->winChance(s.score);
                        QVERIFY(chance >= 0.0 && chance <= last + 1e-9);
                        last = chance;
                    }
                }
                game->play(legal[int(rng() % uint32_t(legal.size()))]);
            }
        }
    }

    void everyLevelPlaysLegally()
    {
        for (GameKind kind : boardGames()) {
            for (int level = 0; level < kAiLevels; ++level) {
                QVERIFY(!aiLevelName(level).isEmpty());
                QVERIFY(!aiLevelDescription(level).isEmpty());
                auto game = createGame(kind);
                std::atomic<bool> stop(false);
                for (int ply = 0; ply < 8 && !game->isOver(); ++ply) {
                    const Move m = game->think(AiParams { level, uint32_t(ply + 1), 60 }, &stop);
                    QVERIFY2(game->isLegal(m), gameInfo(kind).id);
                    game->play(m);
                }
            }
            QVERIFY(gameInfo(kind).tips().size() >= 3);
        }
        for (int level = 1; level < kAiLevels; ++level)
            QVERIFY(aiRating(level) > aiRating(level - 1));
    }

    void strongerLevelsWinMoreOften()
    {
        // A quick sanity check of the ladder: Hard against Easy, both sides, a few games each.
        for (GameKind kind : { GameKind::Checkers, GameKind::Othello, GameKind::Gomoku, GameKind::UltimateTicTacToe }) {
            double points = 0;
            for (int g = 0; g < 6; ++g) {
                auto game = createGame(kind);
                std::atomic<bool> stop(false);
                const int hard = g % 2;
                for (int ply = 0; ply < 220 && !game->isOver(); ++ply)
                    game->play(game->think(AiParams { game->toMove() == hard ? 2 : 0, uint32_t(100 * g + ply + 1), 60 }, &stop));
                points += !game->isOver() || game->status() == Status::Draw ? 0.5 : (game->winner() == hard ? 1.0 : 0.0);
            }
            QVERIFY2(points >= 4.5, gameInfo(kind).id);
        }
    }

    void gameIdsRoundTrip()
    {
        for (GameKind kind : allGames()) {
            const auto parsed = gameKindFromId(QString::fromLatin1(gameInfo(kind).id));
            QVERIFY(parsed.has_value());
            QCOMPARE(int(*parsed), int(kind));
            QVERIFY(!gameInfo(kind).name().isEmpty());
            QVERIFY(!gameInfo(kind).rules().isEmpty());
        }
    }
};

QTEST_GUILESS_MAIN(GamesTest)
#include "tst_games.moc"
