#pragma once

#include "net/Protocol.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

class QTcpSocket;
class QTimer;

namespace plota {

// Client side of the Plota protocol. Wraps a TCP socket and turns server
// messages into Qt signals; all game logic stays in GameSession / GameServer.
class GameClient : public QObject {
    Q_OBJECT

public:
    explicit GameClient(QObject* parent = nullptr);
    ~GameClient() override;

    void connectToServer(const QString& host, quint16 port, const QString& name, int rating, const QString& color);
    void disconnectFromServer();
    bool isConnected() const { return m_greeted; }
    QString serverName() const { return m_serverName; }
    QString playerName() const { return m_name; }
    QString hostAddress() const { return m_host; }
    quint16 hostPort() const { return m_port; }

    void createRoom(const QString& gameId, qint64 baseMs, qint64 incMs, int side);
    void joinRoom(int roomId);
    void leaveRoom();
    void sendMove(const QString& move, int ply);
    void sendChat(const QString& text);
    void resign();
    void offerDraw();
    void answerDraw(bool accept);
    void requestRematch();

    // UNO tables (2-8 seats, the host adds computer players and starts the game).
    void createUnoRoom(int seats, int targetScore, bool stacking);
    void addBot(int level);
    void removeBot();
    void beginGame();
    void unoAction(const QJsonObject& action); // {op: play|draw|pass|uno|catch|next, ...}

signals:
    void connected(const QString& serverName);
    void disconnected(const QString& reason);
    void lobbyUpdated(const QJsonArray& rooms, const QJsonArray& players);
    void roomWaiting(const QJsonObject& info);
    void gameStarted(const QJsonObject& info);
    void moveReceived(const QString& move, int ply, qint64 clock0, qint64 clock1);
    void gameOver(const QJsonObject& info);
    void chatReceived(const QString& from, const QString& text, bool roomScope);
    void drawOffered(const QString& from);
    void drawDeclined();
    void rematchOffered(const QString& from);
    void opponentLeft();
    void serverError(const QString& message);
    void tableUpdated(const QJsonObject& info);  // UNO waiting room
    void unoStarted(const QJsonObject& info);
    void unoUpdate(const QJsonObject& info);    // personal view + what happened

private:
    void onReadyRead();
    void handle(const QJsonObject& m);
    void send(const QJsonObject& m);
    void reportDown(const QString& reason);

    QTcpSocket* m_socket = nullptr;
    QTimer* m_connectTimeout = nullptr;
    net::LineReader m_reader;
    QString m_name;
    QString m_host;
    quint16 m_port = 0;
    int m_rating = 1200;
    QString m_color;
    QString m_serverName;
    bool m_greeted = false;
    bool m_closing = false;
    bool m_downReported = true;
};

} // namespace plota
