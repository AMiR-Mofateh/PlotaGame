#include "UnoController.h"

#include "games/UnoDirector.h"
#include "net/GameClient.h"

#include <QElapsedTimer>
#include <QJsonArray>

namespace plota {

using namespace uno;

namespace {

qint64 monotonicMs()
{
    static QElapsedTimer clock = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return clock.elapsed();
}

} // namespace

// --- offline -------------------------------------------------------------------------------------

LocalUnoSession::LocalUnoSession(const QList<UnoSeatInfo>& seats, const Rules& rules, uint64_t seed, QObject* parent)
    : UnoController(parent)
    , m_seats(seats)
{
    std::vector<UnoDirector::Seat> directorSeats;
    for (const UnoSeatInfo& s : m_seats)
        directorSeats.push_back(UnoDirector::Seat { !s.you, s.level });
    m_director = new UnoDirector(directorSeats, rules, seed, this);
    connect(m_director, &UnoDirector::changed, this, &LocalUnoSession::onChanged);
    m_view = m_director->game().view(0);
}

LocalUnoSession::~LocalUnoSession()
{
    m_director->stop();
}

void LocalUnoSession::start()
{
    m_director->start();
}

void LocalUnoSession::setPace(double factor)
{
    m_director->setPace(factor);
}

const Game& LocalUnoSession::game() const
{
    return m_director->game();
}

int LocalUnoSession::thinkingSeat() const
{
    return m_director->thinkingSeat();
}

void LocalUnoSession::onChanged(const std::vector<Event>& events)
{
    m_view = m_director->game().view(0);
    std::vector<Event> mine;
    mine.reserve(events.size());
    for (const Event& e : events)
        mine.push_back(visibleTo(e, 0));
    emit updated(mine);
}

void LocalUnoSession::play(int handIndex, int color, bool callUno)
{
    m_director->play(0, handIndex, color, callUno);
}

void LocalUnoSession::draw()
{
    m_director->draw(0);
}

void LocalUnoSession::pass()
{
    m_director->pass(0);
}

void LocalUnoSession::callUno()
{
    m_director->callUno(0);
}

void LocalUnoSession::catchPlayer(int seat)
{
    m_director->catchUno(0, seat);
}

void LocalUnoSession::nextRound()
{
    m_director->nextRound();
}

// --- online --------------------------------------------------------------------------------------

NetUnoSession::NetUnoSession(GameClient* client, const QJsonObject& start, QObject* parent)
    : UnoController(parent)
    , m_client(client)
{
    m_room = start.value(QStringLiteral("room")).toInt();
    const int seat = start.value(QStringLiteral("seat")).toInt();
    const QJsonArray players = start.value(QStringLiteral("players")).toArray();
    for (int i = 0; i < players.size(); ++i) {
        const QJsonObject o = players.at(i).toObject();
        UnoSeatInfo s;
        s.name = o.value(QStringLiteral("name")).toString();
        s.color = QColor(o.value(QStringLiteral("color")).toString());
        s.bot = o.value(QStringLiteral("bot")).toBool();
        s.level = o.value(QStringLiteral("level")).toInt(1);
        s.you = i == seat;
        m_seats.append(s);
    }
    m_view.seat = seat;
    m_view.players = int(players.size());
    m_view.rules = rulesFromJson(start.value(QStringLiteral("rules")).toObject());
    m_view.handCounts.assign(size_t(m_view.players), 0);
    m_view.scores.assign(size_t(m_view.players), 0);
    m_view.roundPoints.assign(size_t(m_view.players), 0);
    m_view.unoCalled.assign(size_t(m_view.players), 0);
    m_view.lacks.assign(size_t(m_view.players), 0);
    if (m_client) {
        connect(m_client, &GameClient::unoUpdate, this, &NetUnoSession::onUpdate);
        connect(m_client, &GameClient::tableUpdated, this, &NetUnoSession::onTable);
        connect(m_client, &GameClient::chatReceived, this, [this](const QString& from, const QString& text, bool room) {
            if (room)
                emit chatReceived(from, text);
        });
        connect(m_client, &GameClient::disconnected, this, [this](const QString& reason) { emit connectionLost(reason); });
    }
}

qint64 NetUnoSession::turnTimeLeftMs() const
{
    if (m_timeLeft < 0)
        return -1;
    return std::max<qint64>(0, m_timeLeft - (monotonicMs() - m_timeStamp));
}

void NetUnoSession::onUpdate(const QJsonObject& m)
{
    PlayerView v;
    if (!viewFromJson(m.value(QStringLiteral("view")).toObject(), v) || v.players != int(m_seats.size()))
        return;
    std::vector<Event> events;
    for (const QJsonValue& e : m.value(QStringLiteral("ev")).toArray())
        events.push_back(eventFromJson(e.toObject()));
    m_view = std::move(v);
    m_thinking = m.value(QStringLiteral("thinking")).toInt(-1);
    m_timeLeft = qint64(m.value(QStringLiteral("left")).toDouble(-1));
    m_timeStamp = monotonicMs();
    m_ready = true;
    emit updated(events);
}

void NetUnoSession::onTable(const QJsonObject& m)
{
    if (m.value(QStringLiteral("room")).toInt() != m_room)
        return;
    const QJsonArray seats = m.value(QStringLiteral("seats")).toArray();
    if (seats.size() != m_seats.size())
        return; // the table changed for the next game; this one keeps its seats
    for (int i = 0; i < seats.size(); ++i) {
        const QJsonObject o = seats.at(i).toObject();
        m_seats[i].name = o.value(QStringLiteral("name")).toString();
        m_seats[i].bot = o.value(QStringLiteral("bot")).toBool();
    }
    emit seatsChanged();
}

void NetUnoSession::play(int handIndex, int color, bool callUno)
{
    if (m_client)
        m_client->unoAction(QJsonObject {
            { QStringLiteral("op"), QStringLiteral("play") },
            { QStringLiteral("i"), handIndex },
            { QStringLiteral("col"), color },
            { QStringLiteral("call"), callUno },
        });
}

void NetUnoSession::draw()
{
    if (m_client)
        m_client->unoAction(QJsonObject { { QStringLiteral("op"), QStringLiteral("draw") } });
}

void NetUnoSession::pass()
{
    if (m_client)
        m_client->unoAction(QJsonObject { { QStringLiteral("op"), QStringLiteral("pass") } });
}

void NetUnoSession::callUno()
{
    if (m_client)
        m_client->unoAction(QJsonObject { { QStringLiteral("op"), QStringLiteral("uno") } });
}

void NetUnoSession::catchPlayer(int seat)
{
    if (m_client)
        m_client->unoAction(QJsonObject { { QStringLiteral("op"), QStringLiteral("catch") }, { QStringLiteral("tg"), seat } });
}

void NetUnoSession::sendChat(const QString& text)
{
    if (m_client)
        m_client->sendChat(text);
}

void NetUnoSession::leave()
{
    if (m_client)
        m_client->leaveRoom();
}

} // namespace plota
