#include "Protocol.h"

#include <QJsonDocument>
#include <QJsonParseError>

namespace plota::net {

QByteArray encodeMessage(const QJsonObject& message)
{
    QByteArray data = QJsonDocument(message).toJson(QJsonDocument::Compact);
    data.append('\n');
    return data;
}

QList<QJsonObject> LineReader::feed(const QByteArray& data, bool* overflow)
{
    QList<QJsonObject> messages;
    if (overflow)
        *overflow = false;
    m_buffer.append(data);
    for (;;) {
        const qsizetype newline = m_buffer.indexOf('\n');
        if (newline < 0)
            break;
        const QByteArray line = m_buffer.left(newline).trimmed();
        m_buffer.remove(0, newline + 1);
        if (line.isEmpty())
            continue;
        QJsonParseError error;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &error);
        if (error.error == QJsonParseError::NoError && doc.isObject())
            messages.append(doc.object());
    }
    if (m_buffer.size() > kMaxLineBytes) {
        m_buffer.clear();
        if (overflow)
            *overflow = true;
    }
    return messages;
}

QString sanitizeName(const QString& name)
{
    QString out;
    for (QChar ch : name.trimmed()) {
        if (ch.isPrint() && ch != QLatin1Char('\n') && ch != QLatin1Char('\r'))
            out += ch;
    }
    return out.simplified().left(kMaxNameLength);
}

QString sanitizeChat(const QString& text)
{
    QString out;
    for (QChar ch : text) {
        if (ch.isPrint() || ch == QLatin1Char(' '))
            out += ch;
    }
    return out.simplified().left(kMaxChatLength);
}

} // namespace plota::net
