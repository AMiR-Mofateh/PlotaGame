// End-to-end tests of the authoritative server and the client protocol over real TCP sockets.
#include "net/GameClient.h"
#include "net/GameServer.h"
#include "games/Uno.h"

#include <QSignalSpy>
#include <QTcpSocket>
#include <QtTest>

using namespace plota;

namespace {
QString move(int cell) { return QStringLiteral("-1:%1:0").arg(cell); }
}

// Drives one human seat of an UNO table: reads every update, checks that nothing hidden leaks,
// and answers with a legal action when it is this player's turn.
struct UnoSeatDriver {
    GameClient* client = nullptr;
    QSignalSpy* updates = nullptr;
    int read = 0;
    int actedOn = -1;
    uno::PlayerView view;
    bool ready = false;

    bool consume(QString* problem)
    {
        while (read < updates->count()) {
            const QJsonObject m = updates->at(read++).first().toJsonObject();
            uno::PlayerView v;
            if (!uno::viewFromJson(m.value(QStringLiteral("view")).toObject(), v)) {
                *problem = QStringLiteral("invalid view");
                return false;
            }
            if (int(v.hand.size()) != v.handCounts[size_t(v.seat)]) {
                *problem = QStringLiteral("hand and count disagree");
                return false;
            }
            for (const QJsonValue& ev : m.value(QStringLiteral("ev")).toArray()) {
                const uno::Event e = uno::eventFromJson(ev.toObject());
                const int drawer = e.type == uno::Event::Draw ? e.player : e.target;
                if (!e.drawn.empty() && drawer != v.seat) {
                    *problem = QStringLiteral("saw another player's drawn cards");
                    return false;
                }
            }
            view = v;
            ready = true;
        }
        return true;
    }

    void act()
    {
        if (!ready || !view.myTurn() || actedOn == read)
            return;
        actedOn = read;
        const auto options = view.playable();
        QJsonObject a;
        if (!options.empty()) {
            a = QJsonObject { { QStringLiteral("op"), QStringLiteral("play") },
                              { QStringLiteral("i"), options.front() },
                              { QStringLiteral("col"), int(uno::Red) },
                              { QStringLiteral("call"), view.hand.size() == 2 } };
        } else if (view.phase == uno::Phase::Drawn) {
            a = QJsonObject { { QStringLiteral("op"), QStringLiteral("pass") } };
        } else {
            a = QJsonObject { { QStringLiteral("op"), QStringLiteral("draw") } };
        }
        client->unoAction(a);
    }
};


class NetworkTest : public QObject {
    Q_OBJECT

private slots:
    void fullMatchFlow()
    {
        GameServer server;
        QVERIFY(server.start(0, QStringLiteral("Test server"), false, nullptr, QHostAddress::LocalHost));
        const quint16 port = server.port();
        QVERIFY(port > 0);

        GameClient alice, bob;
        QSignalSpy aliceUp(&alice, &GameClient::connected);
        QSignalSpy bobUp(&bob, &GameClient::connected);
        alice.connectToServer(QStringLiteral("127.0.0.1"), port, QStringLiteral("Alice"), 1300, QStringLiteral("#22d3ee"));
        bob.connectToServer(QStringLiteral("127.0.0.1"), port, QStringLiteral("Bob"), 1250, QStringLiteral("#f472b6"));
        QVERIFY(aliceUp.wait(3000) || aliceUp.count() == 1);
        QTRY_COMPARE(bobUp.count(), 1);
        QCOMPARE(aliceUp.first().first().toString(), QStringLiteral("Test server"));

        // Alice creates a Tic-Tac-Toe room and takes the first seat.
        QSignalSpy bobLobby(&bob, &GameClient::lobbyUpdated);
        QSignalSpy aliceWaiting(&alice, &GameClient::roomWaiting);
        alice.createRoom(QStringLiteral("tictactoe"), 60000, 0, 0);
        QTRY_COMPARE(aliceWaiting.count(), 1);
        int roomId = 0;
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            for (const auto& args : bobLobby) {
                const QJsonArray rooms = args.at(0).toJsonArray();
                if (!rooms.isEmpty())
                    roomId = rooms.first().toObject().value(QStringLiteral("id")).toInt();
            }
            return roomId > 0;
        }()), 3000);

        QSignalSpy aliceStart(&alice, &GameClient::gameStarted);
        QSignalSpy bobStart(&bob, &GameClient::gameStarted);
        bob.joinRoom(roomId);
        QTRY_COMPARE(aliceStart.count(), 1);
        QTRY_COMPARE(bobStart.count(), 1);
        QCOMPARE(aliceStart.first().first().toJsonObject().value(QStringLiteral("seat")).toInt(), 0);
        QCOMPARE(bobStart.first().first().toJsonObject().value(QStringLiteral("seat")).toInt(), 1);

        QSignalSpy aliceMoves(&alice, &GameClient::moveReceived);
        QSignalSpy bobMoves(&bob, &GameClient::moveReceived);
        QSignalSpy bobErrors(&bob, &GameClient::serverError);

        // Bob tries to move out of turn -> rejected.
        bob.sendMove(move(4), 0);
        QTRY_COMPARE(bobErrors.count(), 1);

        alice.sendMove(move(0), 0);
        QTRY_COMPARE(bobMoves.count(), 1);
        QCOMPARE(bobMoves.first().at(0).toString(), move(0));

        // Bob tries to play on an occupied cell -> rejected by the rules engine on the server.
        bob.sendMove(move(0), 1);
        QTRY_COMPARE(bobErrors.count(), 2);

        // Chat inside the room.
        QSignalSpy bobChat(&bob, &GameClient::chatReceived);
        alice.sendChat(QStringLiteral("good luck!"));
        QTRY_COMPARE(bobChat.count(), 1);
        QCOMPARE(bobChat.first().at(1).toString(), QStringLiteral("good luck!"));
        QVERIFY(bobChat.first().at(2).toBool());

        QSignalSpy aliceOver(&alice, &GameClient::gameOver);
        QSignalSpy bobOver(&bob, &GameClient::gameOver);
        bob.sendMove(move(3), 1);
        QTRY_COMPARE(aliceMoves.count(), 2);
        alice.sendMove(move(1), 2);
        QTRY_COMPARE(bobMoves.count(), 3);
        bob.sendMove(move(4), 3);
        QTRY_COMPARE(aliceMoves.count(), 4);
        alice.sendMove(move(2), 4); // top row complete
        QTRY_COMPARE(aliceOver.count(), 1);
        QTRY_COMPARE(bobOver.count(), 1);
        const QJsonObject over = bobOver.first().first().toJsonObject();
        QCOMPARE(over.value(QStringLiteral("result")).toString(), QStringLiteral("win"));
        QCOMPARE(over.value(QStringLiteral("winner")).toInt(), 0);
        QCOMPARE(over.value(QStringLiteral("reason")).toString(), QStringLiteral("three_in_row"));

        // Rematch with swapped seats.
        QSignalSpy bobRematchOffer(&bob, &GameClient::rematchOffered);
        alice.requestRematch();
        QTRY_COMPARE(bobRematchOffer.count(), 1);
        bob.requestRematch();
        QTRY_COMPARE(aliceStart.count(), 2);
        QTRY_COMPARE(bobStart.count(), 2);
        QCOMPARE(aliceStart.last().first().toJsonObject().value(QStringLiteral("seat")).toInt(), 1);

        // Draw offer / accept.
        QSignalSpy aliceDrawOffer(&alice, &GameClient::drawOffered);
        bob.offerDraw();
        QTRY_COMPARE(aliceDrawOffer.count(), 1);
        alice.answerDraw(true);
        QTRY_COMPARE(bobOver.count(), 2);
        QCOMPARE(bobOver.last().first().toJsonObject().value(QStringLiteral("reason")).toString(), QStringLiteral("agreement"));

        // Third game: Bob disconnects mid-game -> Alice wins and returns to the lobby.
        alice.requestRematch();
        bob.requestRematch();
        QTRY_COMPARE(aliceStart.count(), 3);
        QSignalSpy aliceLeft(&alice, &GameClient::opponentLeft);
        bob.disconnectFromServer();
        QTRY_COMPARE(aliceOver.count(), 3);
        QCOMPARE(aliceOver.last().first().toJsonObject().value(QStringLiteral("reason")).toString(), QStringLiteral("disconnect"));
        QTRY_COMPARE(aliceLeft.count(), 1);
        QTRY_COMPARE(server.roomCount(), 0);
    }

    void unoTableOverTheNetwork()
    {
        GameServer server;
        server.setUnoPace(0.02);
        QVERIFY(server.start(0, QStringLiteral("UNO server"), false, nullptr, QHostAddress::LocalHost));
        GameClient alice, bob;
        QSignalSpy aliceUp(&alice, &GameClient::connected);
        QSignalSpy bobUp(&bob, &GameClient::connected);
        alice.connectToServer(QStringLiteral("127.0.0.1"), server.port(), QStringLiteral("Alice"), 1300, QStringLiteral("#22d3ee"));
        bob.connectToServer(QStringLiteral("127.0.0.1"), server.port(), QStringLiteral("Bob"), 1250, QStringLiteral("#f472b6"));
        QTRY_COMPARE(aliceUp.count(), 1);
        QTRY_COMPARE(bobUp.count(), 1);

        // Alice opens a three-seat table for a single round; Bob joins.
        QSignalSpy aliceTable(&alice, &GameClient::tableUpdated);
        QSignalSpy bobTable(&bob, &GameClient::tableUpdated);
        alice.createUnoRoom(3, 0, false);
        QTRY_VERIFY(aliceTable.count() >= 1);
        const int room = aliceTable.last().first().toJsonObject().value(QStringLiteral("room")).toInt();
        QVERIFY(room > 0);
        bob.joinRoom(room);
        QTRY_VERIFY(bobTable.count() >= 1);
        QTRY_COMPARE(aliceTable.last().first().toJsonObject().value(QStringLiteral("seats")).toArray().size(), 2);

        // Only the host may add computer players or start.
        bob.addBot(1);
        bob.beginGame();
        QTest::qWait(200);
        QCOMPARE(aliceTable.last().first().toJsonObject().value(QStringLiteral("seats")).toArray().size(), 2);
        alice.addBot(2);
        QTRY_COMPARE(bobTable.last().first().toJsonObject().value(QStringLiteral("seats")).toArray().size(), 3);
        QVERIFY(bobTable.last().first().toJsonObject().value(QStringLiteral("seats")).toArray().at(2).toObject().value(QStringLiteral("bot")).toBool());

        QSignalSpy aliceStart(&alice, &GameClient::unoStarted);
        QSignalSpy bobStart(&bob, &GameClient::unoStarted);
        QSignalSpy aliceState(&alice, &GameClient::unoUpdate);
        QSignalSpy bobState(&bob, &GameClient::unoUpdate);
        alice.beginGame();
        QTRY_COMPARE(aliceStart.count(), 1);
        QTRY_COMPARE(bobStart.count(), 1);
        QCOMPARE(aliceStart.first().first().toJsonObject().value(QStringLiteral("seat")).toInt(), 0);
        QCOMPARE(bobStart.first().first().toJsonObject().value(QStringLiteral("seat")).toInt(), 1);

        UnoSeatDriver a;
        a.client = &alice;
        a.updates = &aliceState;
        UnoSeatDriver b;
        b.client = &bob;
        b.updates = &bobState;
        QElapsedTimer timer;
        timer.start();
        QString problem;
        while (timer.elapsed() < 60000) {
            QTest::qWait(5);
            QVERIFY2(a.consume(&problem), qPrintable(problem));
            QVERIFY2(b.consume(&problem), qPrintable(problem));
            if (a.ready && a.view.phase == uno::Phase::GameOver && b.ready && b.view.phase == uno::Phase::GameOver)
                break;
            a.act();
            b.act();
        }
        qInfo("first game finished after %lld ms", timer.elapsed());
        QCOMPARE(a.view.phase, uno::Phase::GameOver);
        QCOMPARE(a.view.gameWinner, b.view.gameWinner);
        QCOMPARE(a.view.scores, b.view.scores);

        // The table returns to the waiting room; a second game, and Bob leaves half way:
        // a computer player takes his seat and the game still finishes.
        QTRY_COMPARE_WITH_TIMEOUT(aliceTable.last().first().toJsonObject().value(QStringLiteral("state")).toString(), QStringLiteral("waiting"), 5000);
        const int startsBefore = aliceStart.count();
        UnoSeatDriver again;
        again.client = &alice;
        again.updates = &aliceState;
        again.read = int(aliceState.count()); // only the new game's updates
        alice.beginGame();
        QTRY_COMPARE(aliceStart.count(), startsBefore + 1);
        QTest::qWait(100);
        bob.leaveRoom();
        QTRY_VERIFY(aliceTable.last().first().toJsonObject().value(QStringLiteral("seats")).toArray().at(1).toObject().value(QStringLiteral("bot")).toBool());
        timer.restart();
        while (timer.elapsed() < 60000) {
            QTest::qWait(5);
            QVERIFY2(again.consume(&problem), qPrintable(problem));
            if (again.ready && again.view.phase == uno::Phase::GameOver)
                break;
            again.act();
        }
        qInfo("second game finished after %lld ms", timer.elapsed());
        QCOMPARE(again.view.phase, uno::Phase::GameOver);
    }

    void timeoutIsEnforcedByServer()
    {
        GameServer server;
        QVERIFY(server.start(0, QStringLiteral("Clock"), false, nullptr, QHostAddress::LocalHost));
        GameClient a, b;
        QSignalSpy aUp(&a, &GameClient::connected);
        QSignalSpy bUp(&b, &GameClient::connected);
        a.connectToServer(QStringLiteral("127.0.0.1"), server.port(), QStringLiteral("A"), 1200, QStringLiteral("#ffffff"));
        b.connectToServer(QStringLiteral("127.0.0.1"), server.port(), QStringLiteral("B"), 1200, QStringLiteral("#000000"));
        QTRY_COMPARE(aUp.count(), 1);
        QTRY_COMPARE(bUp.count(), 1);
        QSignalSpy aWaiting(&a, &GameClient::roomWaiting);
        a.createRoom(QStringLiteral("connect4"), 400, 0, 0); // 0.4 seconds each
        QTRY_COMPARE(aWaiting.count(), 1);
        const int roomId = aWaiting.first().first().toJsonObject().value(QStringLiteral("room")).toInt();
        QSignalSpy aOver(&a, &GameClient::gameOver);
        b.joinRoom(roomId);
        QTRY_COMPARE_WITH_TIMEOUT(aOver.count(), 1, 3000);
        const QJsonObject over = aOver.first().first().toJsonObject();
        QCOMPARE(over.value(QStringLiteral("reason")).toString(), QStringLiteral("timeout"));
        QCOMPARE(over.value(QStringLiteral("winner")).toInt(), 1);
    }

    void rejectsWrongProtocolVersion()
    {
        GameServer server;
        QVERIFY(server.start(0, QStringLiteral("Strict"), false, nullptr, QHostAddress::LocalHost));
        QTcpSocket raw;
        raw.connectToHost(QStringLiteral("127.0.0.1"), server.port());
        QVERIFY(raw.waitForConnected(2000));
        raw.write("{\"t\":\"hello\",\"v\":1,\"name\":\"old\"}\n");
        QTRY_VERIFY_WITH_TIMEOUT(raw.state() == QAbstractSocket::UnconnectedState || raw.bytesAvailable() > 0, 3000);
        QCOMPARE(server.clientCount(), 0);
    }
};

QTEST_GUILESS_MAIN(NetworkTest)
#include "tst_network.moc"
