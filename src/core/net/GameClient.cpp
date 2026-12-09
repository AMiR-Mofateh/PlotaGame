#include "GameClient.h"

#include <QCoreApplication>
#include <QTcpSocket>
#include <QTimer>

namespace plota {

using namespace net;

namespace {
QString key(const char* k) { return QString::fromLatin1(k); }
}

GameClient::GameClient(QObject* parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
    , m_connectTimeout(new QTimer(this))
{
    m_connectTimeout->setSingleShot(true);
    m_connectTimeout->setInterval(6000);
    connect(m_connectTimeout, &QTimer::timeout, this, [this] {
        if (m_greeted)
            return;
        m_closing = true;
        m_socket->abort();
        m_closing = false;
        reportDown(tr("The server did not respond in time."));
    });
    connect(m_socket, &QTcpSocket::connected, this, [this] {
        m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        send(QJsonObject {
            { key("t"), QStringLiteral("hello") },
            { key("v"), kProtocolVersion },
            { key("name"), m_name },
            { key("rating"), m_rating },
            { key("color"), m_color },
        });
    });
    connect(m_socket, &QTcpSocket::readyRead, this, &GameClient::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, [this] {
        const bool was = m_greeted;
        m_greeted = false;
        m_connectTimeout->stop();
        if (!m_closing)
            reportDown(was ? tr("Connection to the server was lost.") : tr("Could not join the server."));
    });
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (m_closing || m_greeted)
            return;
        m_connectTimeout->stop();
        reportDown(tr("Could not connect: %1").arg(m_socket->errorString()));
    });
}

GameClient::~GameClient()
{
    m_closing = true;
    m_socket->abort();
}

void GameClient::reportDown(const QString& reason)
{
    if (m_downReported)
        return;
    m_downReported = true;
    emit disconnected(reason);
}

void GameClient::connectToServer(const QString& host, quint16 port, const QString& name, int rating,
                                 const QString& color)
{
    disconnectFromServer();
    m_name = sanitizeName(name);
    m_rating = rating;
    m_color = color;
    m_host = host;
    m_port = port;
    m_reader.clear();
    m_downReported = false;
    m_connectTimeout->start();
    m_socket->connectToHost(host, port);
}

void GameClient::disconnectFromServer()
{
    m_closing = true;
    m_greeted = false;
    m_downReported = true;
    m_connectTimeout->stop();
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
        if (m_socket->state() != QAbstractSocket::UnconnectedState)
            m_socket->abort();
    }
    m_closing = false;
}

void GameClient::send(const QJsonObject& m)
{
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        m_socket->write(encodeMessage(m));
}

void GameClient::onReadyRead()
{
    bool overflow = false;
    const QList<QJsonObject> messages = m_reader.feed(m_socket->readAll(), &overflow);
    for (const QJsonObject& m : messages)
        handle(m);
    if (overflow)
        disconnectFromServer();
}

static qint64 clockAt(const QJsonObject& m, int index)
{
    return qint64(m.value(QStringLiteral("clock")).toArray().at(index).toDouble());
}

void GameClient::handle(const QJsonObject& m)
{
    const QString type = m.value(key("t")).toString();
    if (type == QLatin1String("welcome")) {
        m_greeted = true;
        m_connectTimeout->stop();
        m_serverName = m.value(key("server")).toString();
        m_name = m.value(key("name")).toString(m_name);
        emit connected(m_serverName);
    } else if (type == QLatin1String("lobby")) {
        emit lobbyUpdated(m.value(key("rooms")).toArray(), m.value(key("players")).toArray());
    } else if (type == QLatin1String("room")) {
        emit roomWaiting(m);
    } else if (type == QLatin1String("start")) {
        if (m.value(key("game")).toString() == QLatin1String("uno"))
            emit unoStarted(m);
        else
            emit gameStarted(m);
    } else if (type == QLatin1String("table")) {
        emit tableUpdated(m);
    } else if (type == QLatin1String("uno")) {
        emit unoUpdate(m);
    } else if (type == QLatin1String("moved")) {
        emit moveReceived(m.value(key("m")).toString(), m.value(key("ply")).toInt(), clockAt(m, 0), clockAt(m, 1));
    } else if (type == QLatin1String("over")) {
        emit gameOver(m);
    } else if (type == QLatin1String("chat")) {
        emit chatReceived(m.value(key("from")).toString(), m.value(key("text")).toString(),
                          m.value(key("scope")).toString() == QLatin1String("room"));
    } else if (type == QLatin1String("draw")) {
        if (m.value(key("op")).toString() == QLatin1String("offer"))
            emit drawOffered(m.value(key("from")).toString());
        else
            emit drawDeclined();
    } else if (type == QLatin1String("rematch")) {
        emit rematchOffered(m.value(key("from")).toString());
    } else if (type == QLatin1String("opponent_left")) {
        emit opponentLeft();
    } else if (type == QLatin1String("error")) {
        emit serverError(m.value(key("msg")).toString());
    }
}

void GameClient::createRoom(const QString& gameId, qint64 baseMs, qint64 incMs, int side)
{
    send(QJsonObject {
        { key("t"), QStringLiteral("create") },
        { key("game"), gameId },
        { key("base"), double(baseMs) },
        { key("inc"), double(incMs) },
        { key("side"), side },
    });
}

void GameClient::createUnoRoom(int seats, int targetScore, bool stacking)
{
    send(QJsonObject {
        { key("t"), QStringLiteral("create") },
        { key("game"), QStringLiteral("uno") },
        { key("seats"), seats },
        { key("target"), targetScore },
        { key("stack"), stacking },
    });
}

void GameClient::addBot(int level)
{
    send(QJsonObject { { key("t"), QStringLiteral("bot") }, { key("op"), QStringLiteral("add") }, { key("level"), level } });
}

void GameClient::removeBot()
{
    send(QJsonObject { { key("t"), QStringLiteral("bot") }, { key("op"), QStringLiteral("remove") } });
}

void GameClient::beginGame()
{
    send(QJsonObject { { key("t"), QStringLiteral("begin") } });
}

void GameClient::unoAction(const QJsonObject& action)
{
    QJsonObject m = action;
    m.insert(key("t"), QStringLiteral("uno"));
    send(m);
}

void GameClient::joinRoom(int roomId)
{
    send(QJsonObject { { key("t"), QStringLiteral("join") }, { key("room"), roomId } });
}

void GameClient::leaveRoom()
{
    send(QJsonObject { { key("t"), QStringLiteral("leave") } });
}

void GameClient::sendMove(const QString& move, int ply)
{
    send(QJsonObject { { key("t"), QStringLiteral("move") }, { key("m"), move }, { key("ply"), ply } });
}

void GameClient::sendChat(const QString& text)
{
    const QString clean = sanitizeChat(text);
    if (!clean.isEmpty())
        send(QJsonObject { { key("t"), QStringLiteral("chat") }, { key("text"), clean } });
}

void GameClient::resign()
{
    send(QJsonObject { { key("t"), QStringLiteral("resign") } });
}

void GameClient::offerDraw()
{
    send(QJsonObject { { key("t"), QStringLiteral("draw") }, { key("op"), QStringLiteral("offer") } });
}

void GameClient::answerDraw(bool accept)
{
    send(QJsonObject { { key("t"), QStringLiteral("draw") },
                       { key("op"), accept ? QStringLiteral("accept") : QStringLiteral("decline") } });
}

void GameClient::requestRematch()
{
    send(QJsonObject { { key("t"), QStringLiteral("rematch") } });
}

} // namespace plota
