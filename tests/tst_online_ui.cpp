// End-to-end test of the desktop UI wiring for online play: the real MainWindow,
// OnlinePage and GamePage talk to a real GameServer while a second, scripted
// client plays the other side.
#include "AppContext.h"
#include "MainWindow.h"
#include "net/GameClient.h"
#include "net/GameServer.h"
#include "pages/GamePage.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace plota;

class OnlineUiTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        UserStore::s_iterations = 1000;
        app().initialize(m_dir.path());
        app().setOffline(true);
        app().setSoundEnabled(false);
        app().setAnimationSpeed(0);
        QString error;
        QVERIFY(!app().users().registerUser(QStringLiteral("alice"), QStringLiteral("Alice"), {}, {},
                                            QStringLiteral("password123"), &error).isEmpty());
        app().signIn(app().users().find(QStringLiteral("alice")), false);
    }

    void playsAFullOnlineMatchThroughTheUi()
    {
        GameServer server;
        QVERIFY(server.start(0, QStringLiteral("UI test"), false, nullptr, QHostAddress::LocalHost));

        MainWindow window;
        window.resize(1280, 800);
        window.show();
        window.navigate(MainWindow::Page::Online);

        GameClient* alice = window.client();
        QSignalSpy aliceUp(alice, &GameClient::connected);
        alice->connectToServer(QStringLiteral("127.0.0.1"), server.port(), QStringLiteral("Alice"), 1200, QStringLiteral("#22d3ee"));
        QTRY_COMPARE(aliceUp.count(), 1);

        GameClient bob;
        QSignalSpy bobUp(&bob, &GameClient::connected);
        bob.connectToServer(QStringLiteral("127.0.0.1"), server.port(), QStringLiteral("Bob"), 1300, QStringLiteral("#f472b6"));
        QTRY_COMPARE(bobUp.count(), 1);

        QSignalSpy aliceRoom(alice, &GameClient::roomWaiting);
        alice->createRoom(QStringLiteral("tictactoe"), 0, 0, 0);
        QTRY_COMPARE(aliceRoom.count(), 1);
        const int roomId = aliceRoom.first().first().toJsonObject().value(QStringLiteral("room")).toInt();

        QSignalSpy bobStart(&bob, &GameClient::gameStarted);
        bob.joinRoom(roomId);
        QTRY_COMPARE(bobStart.count(), 1);
        QTRY_COMPARE(window.currentPage(), MainWindow::Page::Game);
        QTRY_VERIFY(window.gamePage()->session() != nullptr);
        GameSession* session = window.gamePage()->session();
        QCOMPARE(session->config().mode, MatchMode::Online);
        QCOMPARE(session->config().userSeat, 0);
        QCOMPARE(session->config().seats[1].name, QStringLiteral("Bob"));

        QSignalSpy bobMoves(&bob, &GameClient::moveReceived);
        QSignalSpy bobOver(&bob, &GameClient::gameOver);

        auto aliceMove = [&](int cell) {
            QVERIFY(session->submitHumanMove(Move(-1, cell)));
        };
        auto bobMove = [&](int cell, int ply) {
            bob.sendMove(QStringLiteral("-1:%1:0").arg(cell), ply);
            QTRY_COMPARE(session->moves().size(), ply + 1);
        };

        aliceMove(0);
        QTRY_COMPARE(bobMoves.count(), 1);
        QVERIFY(!session->isLocalHumanTurn());
        bobMove(3, 1);
        QVERIFY(session->isLocalHumanTurn());
        aliceMove(1);
        QTRY_COMPARE(bobMoves.count(), 3);
        bobMove(4, 3);
        aliceMove(2); // three in a row
        QTRY_COMPARE(bobOver.count(), 1);
        QTRY_VERIFY(session->isOver());
        QCOMPARE(session->resultWinner(), 0);

        // The result is recorded in Alice's profile as a rated online win.
        UserProfile* user = app().currentUser();
        QVERIFY(user);
        QTRY_COMPARE(user->stats.value(QStringLiteral("tictactoe")).wins, 1);
        QCOMPARE(user->history.first().mode, MatchMode::Online);
        QVERIFY(user->history.first().rated);
        QCOMPARE(user->history.first().moves.size(), 5);

        // Bob leaves: Alice is told and can go back to the lobby.
        QSignalSpy left(alice, &GameClient::opponentLeft);
        bob.leaveRoom();
        QTRY_COMPARE(left.count(), 1);
        QTRY_COMPARE(server.roomCount(), 0);
        alice->disconnectFromServer();
    }
};

QTEST_MAIN(OnlineUiTest)
#include "tst_online_ui.moc"
