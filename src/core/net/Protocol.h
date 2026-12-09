#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>

// Plota network protocol (version 2)
// ---------------------------------
// TCP, UTF-8 JSON objects, one per line ('\n' terminated). Every message has a
// "t" (type) field. The server is authoritative: it validates every move with
// the same rules engine the client uses, keeps the clocks and decides results.
//
// client -> server: hello, create, join, leave, move, chat, resign, draw, rematch, ping,
//                   bot, begin, uno (UNO tables)
// server -> client: welcome, lobby, room, start, moved, over, chat, draw, rematch,
//                   opponent_left, error, pong, table, uno
// UNO tables are server-authoritative with hidden hands: every player receives only their
// own view (uno::PlayerView) and the events they are allowed to see.
// LAN discovery: the server broadcasts a small JSON datagram on UDP kDiscoveryPort.

namespace plota::net {

constexpr quint16 kDefaultPort = 45454;
constexpr quint16 kDiscoveryPort = 45455;
constexpr int kProtocolVersion = 3; // 3: UNO tables (2.2)
constexpr int kMaxLineBytes = 64 * 1024;
constexpr int kMaxChatLength = 300;
constexpr int kMaxNameLength = 24;

QByteArray encodeMessage(const QJsonObject& message);

// Splits a TCP byte stream into JSON messages.
class LineReader {
public:
    QList<QJsonObject> feed(const QByteArray& data, bool* overflow = nullptr);
    void clear() { m_buffer.clear(); }

private:
    QByteArray m_buffer;
};

QString sanitizeName(const QString& name);
QString sanitizeChat(const QString& text);

} // namespace plota::net
