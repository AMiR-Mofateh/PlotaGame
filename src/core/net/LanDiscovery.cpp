#include "LanDiscovery.h"

#include "net/Protocol.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>
#include <QTimer>
#include <QUdpSocket>

namespace plota {

LanBrowser::LanBrowser(QObject* parent)
    : QObject(parent)
    , m_socket(new QUdpSocket(this))
    , m_pruneTimer(new QTimer(this))
{
    connect(m_socket, &QUdpSocket::readyRead, this, &LanBrowser::onReadyRead);
    m_pruneTimer->setInterval(1000);
    connect(m_pruneTimer, &QTimer::timeout, this, &LanBrowser::prune);
}

bool LanBrowser::start()
{
    if (isActive())
        return true;
    const bool ok = m_socket->bind(QHostAddress::AnyIPv4, net::kDiscoveryPort,
                                   QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    if (ok)
        m_pruneTimer->start();
    return ok;
}

void LanBrowser::stop()
{
    m_pruneTimer->stop();
    m_socket->close();
    if (!m_servers.isEmpty()) {
        m_servers.clear();
        emit serversChanged();
    }
}

bool LanBrowser::isActive() const
{
    return m_socket->state() == QAbstractSocket::BoundState;
}

QList<LanServer> LanBrowser::servers() const
{
    return m_servers.values();
}

void LanBrowser::onReadyRead()
{
    bool changed = false;
    while (m_socket->hasPendingDatagrams()) {
        const QNetworkDatagram datagram = m_socket->receiveDatagram(4096);
        const QJsonDocument doc = QJsonDocument::fromJson(datagram.data());
        if (!doc.isObject())
            continue;
        const QJsonObject o = doc.object();
        if (o.value(QStringLiteral("plota")).toInt() != net::kProtocolVersion)
            continue;
        LanServer s;
        s.address = datagram.senderAddress();
        if (s.address.protocol() == QAbstractSocket::IPv6Protocol) {
            bool ok = false;
            const quint32 v4 = s.address.toIPv4Address(&ok);
            if (ok)
                s.address = QHostAddress(v4);
        }
        s.name = net::sanitizeName(o.value(QStringLiteral("name")).toString());
        s.port = quint16(o.value(QStringLiteral("port")).toInt());
        s.players = o.value(QStringLiteral("players")).toInt();
        s.openRooms = o.value(QStringLiteral("open")).toInt();
        s.lastSeenMs = QDateTime::currentMSecsSinceEpoch();
        if (s.port == 0)
            continue;
        // A server on this machine is announced several times (broadcast + loopback); keep one entry.
        QString id = QStringLiteral("%1:%2").arg(s.name).arg(s.port);
        if (m_servers.contains(id) && !s.address.isLoopback())
            m_servers[id] = s;
        else if (!m_servers.contains(id))
            m_servers.insert(id, s);
        else
            m_servers[id].lastSeenMs = s.lastSeenMs;
        changed = true;
    }
    if (changed)
        emit serversChanged();
}

void LanBrowser::prune()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool changed = false;
    for (auto it = m_servers.begin(); it != m_servers.end();) {
        if (now - it->lastSeenMs > 5000) {
            it = m_servers.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    if (changed)
        emit serversChanged();
}

} // namespace plota
