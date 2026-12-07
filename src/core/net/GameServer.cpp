#include "GameServer.h"

#include "GameInfo.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include <utility>
#include <vector>

namespace plota {

using namespace net;

namespace {

QString key(const char* k) { return QString::fromLatin1(k); }

QString statusText(Status s)
{
    return s == Status::Draw ? QStringLiteral("draw") : QStringLiteral("win");
}

} // namespace

GameServer::GameServer(QObject* parent)
    : QObject(parent)
    , m_server(new QTcpServer(this))
    , m_udp(new QUdpSocket(this))
    , m_clockTimer(new QTimer(this))
    , m_announceTimer(new QTimer(this))
{
    connect(m_server, &QTcpServer::newConnection, this, &GameServer::onNewConnection);
    m_clockTimer->setInterval(200);
    connect(m_clockTimer, &QTimer::timeout, this, &GameServer::tickClocks);
    m_announceTimer->setInterval(1500);
    connect(m_announceTimer, &QTimer::timeout, this, &GameServer::announce);
}

GameServer::~GameServer()
{
    stop();
}

bool GameServer::start(quint16 port, const QString& serverName, bool announceOnLan, QString* error,
                       const QHostAddress& bindAddress)
{
    stop();
    m_name = sanitizeName(serverName);
    if (m_name.isEmpty())
        m_name = QStringLiteral("Plota Server");
    if (!m_server->listen(bindAddress, port)) {
        if (error)
            *error = m_server->errorString();
        log(QStringLiteral("Could not listen on port %1: %2").arg(port).arg(m_server->errorString()));
        return false;
    }
    m_announce = announceOnLan;
    m_clockTimer->start();
    if (m_announce) {
        m_announceTimer->start();
        announce();
    }
    log(QStringLiteral("Server \"%1\" listening on port %2").arg(m_name).arg(m_server->serverPort()));
    emit statsChanged();
    return true;
}

void GameServer::stop()
{
    m_clockTimer->stop();
    m_announceTimer->stop();
    for (auto& [id, c] : m_clients) {
        if (c->socket) {
            c->socket->disconnect(this);
            c->socket->abort();
            c->socket->deleteLater();
        }
    }
    m_clients.clear();
    m_rooms.clear();
    if (m_server->isListening()) {
        m_server->close();
        log(QStringLiteral("Server stopped"));
    }
    emit statsChanged();
}

bool GameServer::isRunning() const
{
    return m_server->isListening();
}

quint16 GameServer::port() const
{
    return m_server->serverPort();
}

int GameServer::clientCount() const
{
    int n = 0;
    for (const auto& [id, c] : m_clients)
        if (c->greeted)
            ++n;
    return n;
}

void GameServer::log(const QString& line)
{
    emit logMessage(line);
}

GameServer::Client* GameServer::client(int id)
{
    auto it = m_clients.find(id);
    return it == m_clients.end() ? nullptr : it->second.get();
}

GameServer::Room* GameServer::room(int id)
{
    auto it = m_rooms.find(id);
    return it == m_rooms.end() ? nullptr : it->second.get();
}

int GameServer::seatOf(const Room& r, int clientId) const
{
    if (r.seats[0] == clientId)
        return 0;
    if (r.seats[1] == clientId)
        return 1;
    return -1;
}

void GameServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket* socket = m_server->nextPendingConnection();
        if (m_clients.size() >= 256) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        auto c = std::make_unique<Client>();
        c->id = m_nextClientId++;
        c->socket = socket;
        const int id = c->id;
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        connect(socket, &QTcpSocket::readyRead, this, [this, id] { onReadyRead(id); });
        connect(socket, &QTcpSocket::disconnected, this, [this, id] { onDisconnected(id); });
        log(QStringLiteral("Connection #%1 from %2").arg(id).arg(socket->peerAddress().toString()));
        m_clients.emplace(id, std::move(c));
    }
}

void GameServer::onReadyRead(int clientId)
{
    Client* c = client(clientId);
    if (!c)
        return;
    bool overflow = false;
    const QList<QJsonObject> messages = c->reader.feed(c->socket->readAll(), &overflow);
    if (overflow) {
        log(QStringLiteral("Client #%1 sent an oversized message, disconnecting").arg(clientId));
        c->socket->abort();
        return;
    }
    for (const QJsonObject& m : messages) {
        handle(*c, m);
        c = client(clientId); // the handler may have removed the client
        if (!c)
            return;
    }
}

void GameServer::onDisconnected(int clientId)
{
    Client* c = client(clientId);
    if (!c)
        return;
    leaveRoom(*c, true);
    log(QStringLiteral("%1 disconnected").arg(c->name.isEmpty() ? QStringLiteral("#%1").arg(clientId) : c->name));
    c->socket->deleteLater();
    const bool wasGreeted = c->greeted;
    m_clients.erase(clientId);
    if (wasGreeted)
        broadcastLobby();
    emit statsChanged();
}

void GameServer::send(Client& c, const QJsonObject& m)
{
    if (c.socket && c.socket->state() == QAbstractSocket::ConnectedState)
        c.socket->write(encodeMessage(m));
}

void GameServer::sendError(Client& c, const QString& message)
{
    send(c, QJsonObject { { key("t"), QStringLiteral("error") }, { key("msg"), message } });
}

void GameServer::sendToRoom(Room& r, const QJsonObject& m)
{
    for (int id : r.seats)
        if (Client* c = client(id))
            send(*c, m);
}

void GameServer::handle(Client& c, const QJsonObject& m)
{
    const QString type = m.value(key("t")).toString();
    if (type == QLatin1String("hello")) {
        handleHello(c, m);
        return;
    }
    if (!c.greeted) {
        sendError(c, QStringLiteral("Say hello first"));
        return;
    }
    if (type == QLatin1String("create"))
        handleCreate(c, m);
    else if (type == QLatin1String("join"))
        handleJoin(c, m);
    else if (type == QLatin1String("leave"))
        leaveRoom(c, false);
    else if (type == QLatin1String("move"))
        handleMove(c, m);
    else if (type == QLatin1String("chat"))
        handleChat(c, m);
    else if (type == QLatin1String("resign")) {
        Room* r = room(c.roomId);
        const int seat = r ? seatOf(*r, c.id) : -1;
        if (r && seat >= 0 && r->started && !r->over)
            finishRoom(*r, Status::Win, seat ^ 1, QStringLiteral("resign"));
    } else if (type == QLatin1String("draw"))
        handleDraw(c, m);
    else if (type == QLatin1String("rematch"))
        handleRematch(c);
    else if (type == QLatin1String("ping"))
        send(c, QJsonObject { { key("t"), QStringLiteral("pong") }, { key("ts"), m.value(key("ts")) } });
    else
        sendError(c, QStringLiteral("Unknown message type"));
}

void GameServer::handleHello(Client& c, const QJsonObject& m)
{
    if (c.greeted)
        return;
    if (m.value(key("v")).toInt() != kProtocolVersion) {
        sendError(c, QStringLiteral("Incompatible Plota version"));
        c.socket->disconnectFromHost();
        return;
    }
    QString name = sanitizeName(m.value(key("name")).toString());
    if (name.isEmpty())
        name = QStringLiteral("Guest %1").arg(c.id);
    // Make names unique on this server.
    QString unique = name;
    int suffix = 2;
    auto taken = [this, &c](const QString& n) {
        for (const auto& [id, other] : m_clients)
            if (other.get() != &c && other->greeted && other->name.compare(n, Qt::CaseInsensitive) == 0)
                return true;
        return false;
    };
    while (taken(unique))
        unique = QStringLiteral("%1 (%2)").arg(name).arg(suffix++);
    c.name = unique;
    c.rating = std::clamp(m.value(key("rating")).toInt(1200), 100, 4000);
    static const QRegularExpression colorRe(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    const QString color = m.value(key("color")).toString();
    c.color = colorRe.match(color).hasMatch() ? color : QStringLiteral("#22d3ee");
    c.greeted = true;
    send(c, QJsonObject {
                { key("t"), QStringLiteral("welcome") },
                { key("id"), c.id },
                { key("name"), c.name },
                { key("server"), m_name },
                { key("v"), kProtocolVersion },
            });
    log(QStringLiteral("%1 joined the lobby").arg(c.name));
    broadcastLobby();
    emit statsChanged();
}

void GameServer::handleCreate(Client& c, const QJsonObject& m)
{
    const auto kind = gameKindFromId(m.value(key("game")).toString());
    if (!kind || !isBoardGame(*kind)) {
        sendError(c, QStringLiteral("Unknown game"));
        return;
    }
    if (c.roomId)
        leaveRoom(c, false);
    auto r = std::make_unique<Room>();
    r->id = m_nextRoomId++;
    r->kind = *kind;
    r->baseMs = std::clamp<qint64>(qint64(m.value(key("base")).toDouble()), 0, 3600000);
    r->incMs = std::clamp<qint64>(qint64(m.value(key("inc")).toDouble()), 0, 60000);
    int side = m.value(key("side")).toInt(-1);
    if (side != 0 && side != 1)
        side = int(QRandomGenerator::global()->bounded(2));
    r->seats[side] = c.id;
    c.roomId = r->id;
    send(c, QJsonObject {
                { key("t"), QStringLiteral("room") },
                { key("room"), r->id },
                { key("game"), QString::fromLatin1(gameInfo(r->kind).id) },
                { key("seat"), side },
                { key("base"), double(r->baseMs) },
                { key("inc"), double(r->incMs) },
            });
    log(QStringLiteral("%1 created room #%2 (%3)").arg(c.name).arg(r->id).arg(QString::fromLatin1(gameInfo(r->kind).id)));
    m_rooms.emplace(r->id, std::move(r));
    broadcastLobby();
    emit statsChanged();
}

void GameServer::handleJoin(Client& c, const QJsonObject& m)
{
    Room* r = room(m.value(key("room")).toInt());
    if (!r || r->started) {
        sendError(c, QStringLiteral("This room is no longer available"));
        return;
    }
    if (seatOf(*r, c.id) >= 0)
        return;
    const int free = r->seats[0] == 0 ? 0 : (r->seats[1] == 0 ? 1 : -1);
    if (free < 0) {
        sendError(c, QStringLiteral("This room is full"));
        return;
    }
    if (c.roomId)
        leaveRoom(c, false);
    r = room(m.value(key("room")).toInt()); // leaving may have changed rooms
    if (!r)
        return;
    r->seats[free] = c.id;
    c.roomId = r->id;
    startRoomGame(*r);
}

QJsonObject GameServer::playerInfo(int clientId) const
{
    auto it = m_clients.find(clientId);
    if (it == m_clients.end())
        return QJsonObject { { key("name"), QStringLiteral("?") }, { key("rating"), 1200 } };
    const Client& c = *it->second;
    return QJsonObject { { key("name"), c.name }, { key("rating"), c.rating }, { key("color"), c.color } };
}

QJsonArray GameServer::clockArray(const Room& r) const
{
    return QJsonArray { double(r.clock[0]), double(r.clock[1]) };
}

void GameServer::startRoomGame(Room& r)
{
    r.game = createGame(r.kind);
    r.moves.clear();
    r.started = true;
    r.over = false;
    r.clock = { r.baseMs, r.baseMs };
    r.turnTimer.start();
    r.drawOfferSeat = -1;
    r.rematch = { false, false };
    ++r.gamesPlayed;
    const QJsonArray players { playerInfo(r.seats[0]), playerInfo(r.seats[1]) };
    for (int seat = 0; seat < 2; ++seat) {
        if (Client* c = client(r.seats[seat])) {
            send(*c, QJsonObject {
                         { key("t"), QStringLiteral("start") },
                         { key("room"), r.id },
                         { key("game"), QString::fromLatin1(gameInfo(r.kind).id) },
                         { key("seat"), seat },
                         { key("players"), players },
                         { key("base"), double(r.baseMs) },
                         { key("inc"), double(r.incMs) },
                         { key("clock"), clockArray(r) },
                     });
        }
    }
    log(QStringLiteral("Room #%1: %2 vs %3 started")
            .arg(r.id)
            .arg(players[0].toObject().value(key("name")).toString(),
                 players[1].toObject().value(key("name")).toString()));
    broadcastLobby();
}

void GameServer::handleMove(Client& c, const QJsonObject& m)
{
    Room* r = room(c.roomId);
    if (!r || !r->started || r->over) {
        sendError(c, QStringLiteral("No game in progress"));
        return;
    }
    const int seat = seatOf(*r, c.id);
    if (seat < 0 || r->game->toMove() != seat) {
        sendError(c, QStringLiteral("It is not your turn"));
        return;
    }
    if (m.value(key("ply")).toInt(-1) != r->moves.size()) {
        sendError(c, QStringLiteral("Move is out of sync"));
        return;
    }
    const QString encoded = m.value(key("m")).toString();
    Move move;
    if (!r->game->decodeMove(encoded, move)) {
        sendError(c, QStringLiteral("Illegal move rejected by the server"));
        return;
    }
    if (r->baseMs > 0) {
        r->clock[seat] -= r->turnTimer.elapsed();
        if (r->clock[seat] <= 0) {
            r->clock[seat] = 0;
            finishRoom(*r, Status::Win, seat ^ 1, QStringLiteral("timeout"));
            return;
        }
        r->clock[seat] += r->incMs;
    }
    r->turnTimer.restart();
    const int ply = int(r->moves.size());
    r->game->play(move);
    r->moves << IGame::encodeMove(move);
    r->drawOfferSeat = -1;
    sendToRoom(*r, QJsonObject {
                       { key("t"), QStringLiteral("moved") },
                       { key("m"), IGame::encodeMove(move) },
                       { key("ply"), ply },
                       { key("clock"), clockArray(*r) },
                   });
    if (r->game->isOver())
        finishRoom(*r, r->game->status(), r->game->winner(), r->game->endReason());
}

void GameServer::handleChat(Client& c, const QJsonObject& m)
{
    const QString text = sanitizeChat(m.value(key("text")).toString());
    if (text.isEmpty())
        return;
    const QJsonObject out {
        { key("t"), QStringLiteral("chat") },
        { key("from"), c.name },
        { key("text"), text },
        { key("scope"), c.roomId ? QStringLiteral("room") : QStringLiteral("lobby") },
    };
    if (Room* r = room(c.roomId)) {
        sendToRoom(*r, out);
        return;
    }
    for (auto& [id, other] : m_clients)
        if (other->greeted && other->roomId == 0)
            send(*other, out);
}

void GameServer::handleDraw(Client& c, const QJsonObject& m)
{
    Room* r = room(c.roomId);
    const int seat = r ? seatOf(*r, c.id) : -1;
    if (!r || seat < 0 || !r->started || r->over)
        return;
    const QString op = m.value(key("op")).toString();
    Client* opponent = client(r->seats[seat ^ 1]);
    if (op == QLatin1String("offer")) {
        if (r->drawOfferSeat == seat)
            return;
        r->drawOfferSeat = seat;
        if (opponent)
            send(*opponent, QJsonObject { { key("t"), QStringLiteral("draw") }, { key("op"), QStringLiteral("offer") }, { key("from"), c.name } });
    } else if (op == QLatin1String("accept")) {
        if (r->drawOfferSeat == (seat ^ 1))
            finishRoom(*r, Status::Draw, -1, QStringLiteral("agreement"));
    } else if (op == QLatin1String("decline")) {
        if (r->drawOfferSeat == (seat ^ 1)) {
            r->drawOfferSeat = -1;
            if (opponent)
                send(*opponent, QJsonObject { { key("t"), QStringLiteral("draw") }, { key("op"), QStringLiteral("declined") } });
        }
    }
}

void GameServer::handleRematch(Client& c)
{
    Room* r = room(c.roomId);
    const int seat = r ? seatOf(*r, c.id) : -1;
    if (!r || seat < 0 || !r->over)
        return;
    r->rematch[seat] = true;
    if (r->rematch[0] && r->rematch[1]) {
        std::swap(r->seats[0], r->seats[1]); // colours alternate between games
        startRoomGame(*r);
        return;
    }
    if (Client* opponent = client(r->seats[seat ^ 1]))
        send(*opponent, QJsonObject { { key("t"), QStringLiteral("rematch") }, { key("from"), c.name } });
}

void GameServer::finishRoom(Room& r, Status status, int winner, const QString& reason)
{
    if (r.over)
        return;
    r.over = true;
    r.rematch = { false, false };
    sendToRoom(r, QJsonObject {
                      { key("t"), QStringLiteral("over") },
                      { key("result"), statusText(status) },
                      { key("winner"), winner },
                      { key("reason"), reason },
                      { key("clock"), clockArray(r) },
                  });
    log(QStringLiteral("Room #%1 finished: %2 (%3)").arg(r.id).arg(statusText(status), reason));
    broadcastLobby();
}

void GameServer::leaveRoom(Client& c, bool disconnected)
{
    Room* r = room(c.roomId);
    c.roomId = 0;
    if (!r)
        return;
    const int seat = seatOf(*r, c.id);
    if (seat < 0)
        return;
    if (r->started && !r->over)
        finishRoom(*r, Status::Win, seat ^ 1, disconnected ? QStringLiteral("disconnect") : QStringLiteral("resign"));
    r->seats[seat] = 0;
    // A room lives only as long as both players stay; the other player returns to the lobby.
    if (r->started) {
        if (Client* other = client(r->seats[seat ^ 1])) {
            send(*other, QJsonObject { { key("t"), QStringLiteral("opponent_left") } });
            other->roomId = 0;
        }
        r->seats = { 0, 0 };
    }
    if (r->seats[0] == 0 && r->seats[1] == 0)
        m_rooms.erase(r->id);
    if (!disconnected)
        broadcastLobby();
    emit statsChanged();
}

void GameServer::tickClocks()
{
    std::vector<int> expired;
    for (auto& [id, r] : m_rooms) {
        if (!r->started || r->over || r->baseMs <= 0)
            continue;
        const int seat = r->game->toMove();
        if (r->clock[seat] - r->turnTimer.elapsed() <= 0)
            expired.push_back(id);
    }
    for (int id : expired) {
        if (Room* r = room(id)) {
            const int seat = r->game->toMove();
            r->clock[seat] = 0;
            finishRoom(*r, Status::Win, seat ^ 1, QStringLiteral("timeout"));
        }
    }
}

QJsonObject GameServer::lobbySnapshot() const
{
    QJsonArray rooms;
    for (const auto& [id, r] : m_rooms) {
        QString host;
        int players = 0;
        for (int cid : r->seats) {
            if (!cid)
                continue;
            ++players;
            if (host.isEmpty()) {
                auto it = m_clients.find(cid);
                if (it != m_clients.end())
                    host = it->second->name;
            }
        }
        const QString state = !r->started ? QStringLiteral("waiting")
                            : (r->over ? QStringLiteral("finished") : QStringLiteral("playing"));
        rooms.append(QJsonObject {
            { key("id"), r->id },
            { key("game"), QString::fromLatin1(gameInfo(r->kind).id) },
            { key("host"), host },
            { key("players"), players },
            { key("base"), double(r->baseMs) },
            { key("inc"), double(r->incMs) },
            { key("state"), state },
        });
    }
    QJsonArray players;
    for (const auto& [id, c] : m_clients) {
        if (!c->greeted)
            continue;
        QString status = QStringLiteral("lobby");
        auto rit = m_rooms.find(c->roomId);
        if (rit != m_rooms.end())
            status = rit->second->started && !rit->second->over ? QStringLiteral("playing") : QStringLiteral("waiting");
        players.append(QJsonObject {
            { key("name"), c->name },
            { key("rating"), c->rating },
            { key("color"), c->color },
            { key("status"), status },
        });
    }
    return QJsonObject {
        { key("t"), QStringLiteral("lobby") },
        { key("rooms"), rooms },
        { key("players"), players },
        { key("server"), m_name },
    };
}

void GameServer::broadcastLobby()
{
    const QJsonObject snapshot = lobbySnapshot();
    for (auto& [id, c] : m_clients)
        if (c->greeted)
            send(*c, snapshot);
}

void GameServer::announce()
{
    if (!m_server->isListening())
        return;
    int open = 0;
    for (const auto& [id, r] : m_rooms)
        if (!r->started)
            ++open;
    const QByteArray datagram = QJsonDocument(QJsonObject {
                                                  { key("plota"), kProtocolVersion },
                                                  { key("name"), m_name },
                                                  { key("port"), int(m_server->serverPort()) },
                                                  { key("players"), clientCount() },
                                                  { key("open"), open },
                                              })
                                    .toJson(QJsonDocument::Compact);
    m_udp->writeDatagram(datagram, QHostAddress::Broadcast, kDiscoveryPort);
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        if (!(iface.flags() & QNetworkInterface::IsUp) || !(iface.flags() & QNetworkInterface::CanBroadcast))
            continue;
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol || entry.broadcast().isNull())
                continue;
            m_udp->writeDatagram(datagram, entry.broadcast(), kDiscoveryPort);
        }
    }
    // Same-machine discovery (useful when broadcasts are filtered).
    m_udp->writeDatagram(datagram, QHostAddress::LocalHost, kDiscoveryPort);
}

} // namespace plota
