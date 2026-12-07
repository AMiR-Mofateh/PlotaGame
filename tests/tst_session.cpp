// Tests of the match controller used by the desktop UI: turns, AI scheduling,
// undo, hints, clocks and replays.
#include "AppContext.h"
#include "game/GameSession.h"
#include "games/TicTacToe.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace plota;

namespace {

SessionConfig config(GameKind kind, SeatKind first, SeatKind second, qint64 baseMs = 0)
{
    SessionConfig cfg;
    cfg.kind = kind;
    cfg.mode = (first == SeatKind::Ai || second == SeatKind::Ai) ? MatchMode::Ai : MatchMode::Local;
    cfg.baseMs = baseMs;
    cfg.seats[0].kind = first;
    cfg.seats[0].name = QStringLiteral("One");
    cfg.seats[1].kind = second;
    cfg.seats[1].name = QStringLiteral("Two");
    cfg.seats[0].aiLevel = cfg.seats[1].aiLevel = 0;
    cfg.userSeat = first == SeatKind::Human ? 0 : 1;
    return cfg;
}

} // namespace

class SessionTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        app().initialize(m_dir.path());
        app().setOffline(true);
        app().setSoundEnabled(false);
        app().setAnimationSpeed(0); // no artificial AI delays
    }

    void localGameDetectsWinner()
    {
        GameSession s(config(GameKind::TicTacToe, SeatKind::Human, SeatKind::Human));
        QSignalSpy finished(&s, &GameSession::finished);
        QSignalSpy played(&s, &GameSession::movePlayed);
        s.start();
        for (int cell : { 0, 3, 1, 4 })
            QVERIFY(s.submitHumanMove(Move(-1, cell)));
        QVERIFY(!s.submitHumanMove(Move(-1, 0))); // occupied
        QVERIFY(s.submitHumanMove(Move(-1, 2)));
        QCOMPARE(played.count(), 5);
        QCOMPARE(finished.count(), 1);
        QVERIFY(s.isOver());
        QCOMPARE(s.resultWinner(), 0);
        QCOMPARE(s.resultReason(), QStringLiteral("three_in_row"));
        QVERIFY(!s.submitHumanMove(Move(-1, 8)));
        QCOMPARE(s.notations().size(), 5);
    }

    void aiRepliesAndUndoReturnsToHuman()
    {
        GameSession s(config(GameKind::ConnectFour, SeatKind::Human, SeatKind::Ai));
        s.start();
        QVERIFY(s.isLocalHumanTurn());
        QVERIFY(s.submitHumanMove(Move(-1, 3)));
        QVERIFY(!s.isLocalHumanTurn());
        QTRY_COMPARE_WITH_TIMEOUT(s.moves().size(), 2, 5000); // the AI answered
        QVERIFY(s.isLocalHumanTurn());
        QVERIFY(s.canUndo());
        s.undo();
        QCOMPARE(s.moves().size(), 0); // both the AI reply and the human move are taken back
        QVERIFY(s.isLocalHumanTurn());
        QVERIFY(s.assisted());
    }

    void aiMovesFirstWhenHumanIsSecond()
    {
        GameSession s(config(GameKind::Othello, SeatKind::Ai, SeatKind::Human));
        s.start();
        QTRY_COMPARE_WITH_TIMEOUT(s.moves().size(), 1, 5000);
        QCOMPARE(s.game().toMove(), 1);
        QVERIFY(s.isLocalHumanTurn());
    }

    void hintIsLegal()
    {
        GameSession s(config(GameKind::Chess, SeatKind::Human, SeatKind::Ai));
        QSignalSpy hint(&s, &GameSession::hintReady);
        s.start();
        s.requestHint();
        QTRY_COMPARE_WITH_TIMEOUT(hint.count(), 1, 5000);
        const Move m = hint.first().first().value<Move>();
        QVERIFY(s.game().isLegal(m));
    }

    void clockTimeoutEndsGame()
    {
        GameSession s(config(GameKind::Gomoku, SeatKind::Human, SeatKind::Human, 300));
        QSignalSpy finished(&s, &GameSession::finished);
        s.start();
        QVERIFY(s.hasClock());
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 3000);
        QCOMPARE(s.resultReason(), QStringLiteral("timeout"));
        QCOMPARE(s.resultWinner(), 1);
        QCOMPARE(s.clockMs(0), 0);
    }

    void resignationAndExternalFinish()
    {
        GameSession s(config(GameKind::Checkers, SeatKind::Human, SeatKind::Human));
        QSignalSpy finished(&s, &GameSession::finished);
        s.start();
        s.resign(1);
        QCOMPARE(finished.count(), 1);
        QCOMPARE(s.resultWinner(), 0);
        s.finish(Status::Draw, -1, QStringLiteral("agreement")); // ignored: already over
        QCOMPARE(finished.count(), 1);
    }

    void replayStepsThroughMoves()
    {
        SessionConfig cfg = config(GameKind::TicTacToe, SeatKind::Human, SeatKind::Human);
        cfg.replay = true;
        GameSession s(cfg);
        const QList<Move> moves = { Move(-1, 4), Move(-1, 0), Move(-1, 8) };
        s.loadMoves(moves);
        QCOMPARE(s.moves().size(), 3);
        QVERIFY(!s.isLocalHumanTurn()); // replays are read-only
        s.loadMoves(moves.mid(0, 1));
        QCOMPARE(stateOf<TicTacToe>(s.game()).cell(4), 0);
        QCOMPARE(stateOf<TicTacToe>(s.game()).cell(0), -1);
        QVERIFY(s.stepForward(moves[1]));
        QCOMPARE(stateOf<TicTacToe>(s.game()).cell(0), 1);
    }

    void onlineEchoesAreNotAppliedTwice()
    {
        SessionConfig cfg = config(GameKind::TicTacToe, SeatKind::Human, SeatKind::Remote);
        cfg.mode = MatchMode::Online;
        GameSession s(cfg);
        QSignalSpy outgoing(&s, &GameSession::localMoveMade);
        s.start();
        QVERIFY(s.submitHumanMove(Move(-1, 4)));
        QCOMPARE(outgoing.count(), 1);
        QCOMPARE(outgoing.first().at(0).toString(), QStringLiteral("-1:4:0"));
        // The server echoes our own move, then sends the opponent's reply.
        QVERIFY(s.applyRemoteMove(QStringLiteral("-1:4:0"), 0, 1000, 1000));
        QCOMPARE(s.moves().size(), 1);
        QVERIFY(s.applyRemoteMove(QStringLiteral("-1:0:0"), 1, 1000, 1000));
        QCOMPARE(s.moves().size(), 2);
        QVERIFY(!s.applyRemoteMove(QStringLiteral("-1:0:0"), 2, 1000, 1000)); // illegal: occupied
        QVERIFY(s.isLocalHumanTurn());
    }
};

QTEST_GUILESS_MAIN(SessionTest)
#include "tst_session.moc"
