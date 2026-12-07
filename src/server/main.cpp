// plota-server: headless dedicated server for Plota LAN / internet matches.
#include "net/GameServer.h"
#include "net/Protocol.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QHostInfo>
#include <QNetworkInterface>
#include <QTextStream>

#include <cstdio>

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("plota-server"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PLOTA_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Dedicated server for Plota board game matches."));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption portOption({ QStringLiteral("p"), QStringLiteral("port") },
                                  QStringLiteral("TCP port to listen on (default %1).").arg(plota::net::kDefaultPort),
                                  QStringLiteral("port"), QString::number(plota::net::kDefaultPort));
    QCommandLineOption nameOption({ QStringLiteral("n"), QStringLiteral("name") },
                                  QStringLiteral("Server name shown to players."), QStringLiteral("name"),
                                  QStringLiteral("%1's Plota server").arg(QHostInfo::localHostName()));
    QCommandLineOption noLanOption(QStringLiteral("no-lan"), QStringLiteral("Do not announce the server on the LAN."));
    parser.addOption(portOption);
    parser.addOption(nameOption);
    parser.addOption(noLanOption);
    parser.process(app);

    bool ok = false;
    const int port = parser.value(portOption).toInt(&ok);
    if (!ok || port <= 0 || port > 65535) {
        std::fprintf(stderr, "Invalid port: %s\n", qPrintable(parser.value(portOption)));
        return 2;
    }

    QTextStream out(stdout);
    plota::GameServer server;
    QObject::connect(&server, &plota::GameServer::logMessage, &app, [&out](const QString& line) {
        out << QDateTime::currentDateTime().toString(QStringLiteral("[HH:mm:ss] ")) << line << Qt::endl;
    });

    QString error;
    if (!server.start(quint16(port), parser.value(nameOption), !parser.isSet(noLanOption), &error)) {
        std::fprintf(stderr, "Failed to start: %s\n", qPrintable(error));
        return 1;
    }
    out << "Plota server " << PLOTA_VERSION << " - players can connect to:" << Qt::endl;
    for (const QHostAddress& address : QNetworkInterface::allAddresses()) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback())
            out << "  " << address.toString() << ":" << port << Qt::endl;
    }
    out << "Press Ctrl+C to stop." << Qt::endl;
    return app.exec();
}
