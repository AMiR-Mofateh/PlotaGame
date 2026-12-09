#pragma once

#include "GameTypes.h"
#include "IGame.h"
#include "games/Uno.h"
#include "games/UnoDirector.h"
#include "net/Protocol.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include <array>
#include <map>
#include <memory>

class QTcpServer;
class QTcpSocket;
class QTimer;
class QUdpSocket;

namespace plota {

// Authoritative multiplayer server: lobby, rooms, move validation, clocks, chat,
// draw offers, rematches and LAN announcements. Runs inside the desktop app
// ("Host a server") or headless in the plota-server executable.
class GameServer : public QObject {
    Q_OBJECT

public:
    explicit GameServer(QObject* parent = nullptr);
    ~GameServer() override;

    bool start(quint16 port, const QString& serverName, bool announceOnLan, QString* error = nullptr,
               const QHostAddress& bindAddress = QHostAddress::Any);
    void stop();

    bool isRunning() const;
    quint16 port() const;
    QString serverName() const { return m_name; }
    int clientCount() const;
    int roomCount() const { return int(m_rooms.size()); }
    void setUnoPace(double factor) { m_unoPace = factor; } // speed of computer players (tests)

signals:
    void logMessage(const QString& line);
    void statsChanged();

private:
    struct Client {
        int id = 0;
        QTcpSocket* socket = nullptr;
        QString name;
        int rating = 1200;
        QString color;
        int roomId = 0;
        bool greeted = false;
        net::LineReader reader;
    };

    struct UnoSeat {
        int clientId = 0; // 0 = computer player
        bool bot = false;
        int level = 1;
        QString name;
        QString color;
    };

    struct Room {
        ~Room()
        {
            if (director) {
                director->stop();
                director->deleteLater();
            }
        }
        int id = 0;
        GameKind kind = GameKind::TicTacToe;
        qint64 baseMs = 0;
        qint64 incMs = 0;
        std::array<int, 2> seats { 0, 0 }; // client ids, 0 = free
        std::unique_ptr<IGame> game;
        QStringList moves;
        bool started = false;
        bool over = false;
        std::array<qint64, 2> clock { 0, 0 };
        QElapsedTimer turnTimer;
        int drawOfferSeat = -1;
        std::array<bool, 2> rematch { false, false };
        int gamesPlayed = 0;
        // UNO tables: any number of seats, a host, computer players and a server-side director.
        int maxSeats = 2;
        int hostId = 0;
        uno::Rules unoRules;
        std::vector<UnoSeat> table;
        UnoDirector* director = nullptr;
    };

    void onNewConnection();
    void onReadyRead(int clientId);
    void onDisconnected(int clientId);
    void handle(Client& c, const QJsonObject& m);
    void handleHello(Client& c, const QJsonObject& m);
    void handleCreate(Client& c, const QJsonObject& m);
    void handleJoin(Client& c, const QJsonObject& m);
    void handleMove(Client& c, const QJsonObject& m);
    void handleChat(Client& c, const QJsonObject& m);
    void handleDraw(Client& c, const QJsonObject& m);
    void handleRematch(Client& c);
    void createUnoRoom(Client& c, const QJsonObject& m);
    void joinUnoRoom(Client& c, Room& r);
    void handleBot(Client& c, const QJsonObject& m);
    void handleBegin(Client& c);
    void handleUno(Client& c, const QJsonObject& m);
    void leaveUnoRoom(Client& c, Room& r, bool disconnected);
    void sendTable(Room& r);
    void sendUnoState(Room& r, const std::vector<uno::Event>& events);
    int unoSeatOf(const Room& r, int clientId) const;
    std::vector<int> roomClients(const Room& r) const;

    void send(Client& c, const QJsonObject& m);
    void sendError(Client& c, const QString& message);
    void sendToRoom(Room& r, const QJsonObject& m);
    void broadcastLobby();
    QJsonObject lobbySnapshot() const;
    QJsonObject playerInfo(int clientId) const;
    QJsonArray clockArray(const Room& r) const;

    void startRoomGame(Room& r);
    void finishRoom(Room& r, Status status, int winner, const QString& reason);
    void leaveRoom(Client& c, bool disconnected);
    void tickClocks();
    void announce();
    int seatOf(const Room& r, int clientId) const;

    Client* client(int id);
    Room* room(int id);
    void log(const QString& line);

    QTcpServer* m_server = nullptr;
    QUdpSocket* m_udp = nullptr;
    QTimer* m_clockTimer = nullptr;
    QTimer* m_announceTimer = nullptr;
    std::map<int, std::unique_ptr<Client>> m_clients;
    std::map<int, std::unique_ptr<Room>> m_rooms;
    int m_nextClientId = 1;
    int m_nextRoomId = 1;
    QString m_name;
    bool m_announce = false;
    double m_unoPace = 1.0;
};

} // namespace plota
