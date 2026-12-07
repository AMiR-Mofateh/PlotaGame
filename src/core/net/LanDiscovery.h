#pragma once

#include <QHostAddress>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>

class QTimer;
class QUdpSocket;

namespace plota {

struct LanServer {
    QString name;
    QHostAddress address;
    quint16 port = 0;
    int players = 0;
    int openRooms = 0;
    qint64 lastSeenMs = 0;
};

// Listens for the UDP announcements of Plota servers on the local network.
class LanBrowser : public QObject {
    Q_OBJECT

public:
    explicit LanBrowser(QObject* parent = nullptr);

    bool start();
    void stop();
    bool isActive() const;
    QList<LanServer> servers() const;

signals:
    void serversChanged();

private:
    void onReadyRead();
    void prune();

    QUdpSocket* m_socket = nullptr;
    QTimer* m_pruneTimer = nullptr;
    QMap<QString, LanServer> m_servers;
};

} // namespace plota
