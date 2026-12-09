#pragma once

#include "games/Uno.h"
#include "net/GameClient.h"

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include <vector>

namespace plota {

class UnoDirector;

struct UnoSeatInfo {
    QString name;
    QColor color;
    bool bot = false;
    int level = 1;
    bool you = false;
};

// What the UNO table and page talk to. The offline game and the online game implement it,
// so the same screen plays both. Everything is seen from the local player's seat.
class UnoController : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    virtual const uno::PlayerView& view() const = 0;
    virtual const QList<UnoSeatInfo>& seats() const = 0;
    virtual bool isOnline() const = 0;
    virtual int thinkingSeat() const = 0;    // computer player about to move (-1 none)
    virtual qint64 turnTimeLeftMs() const = 0; // online turn limit for the local player, -1 none
    virtual bool isReady() const { return true; }

    virtual void play(int handIndex, int color, bool callUno) = 0;
    virtual void draw() = 0;
    virtual void pass() = 0;
    virtual void callUno() = 0;
    virtual void catchPlayer(int seat) = 0;
    virtual void nextRound() = 0; // offline only; online rounds advance on the server

signals:
    // view() changed; `events` says what happened (already filtered for this seat).
    void updated(const std::vector<plota::uno::Event>& events);
    void seatsChanged();
    void chatReceived(const QString& from, const QString& text);
    void connectionLost(const QString& reason);
};

// Offline game: you against computer players, driven by an UnoDirector.
class LocalUnoSession : public UnoController {
    Q_OBJECT

public:
    LocalUnoSession(const QList<UnoSeatInfo>& seats, const uno::Rules& rules, uint64_t seed, QObject* parent = nullptr);
    ~LocalUnoSession() override;

    void start();
    void setPace(double factor);
    const uno::Game& game() const;
    UnoDirector* director() const { return m_director; }

    const uno::PlayerView& view() const override { return m_view; }
    const QList<UnoSeatInfo>& seats() const override { return m_seats; }
    bool isOnline() const override { return false; }
    int thinkingSeat() const override;
    qint64 turnTimeLeftMs() const override { return -1; }

    void play(int handIndex, int color, bool callUno) override;
    void draw() override;
    void pass() override;
    void callUno() override;
    void catchPlayer(int seat) override;
    void nextRound() override;

private:
    void onChanged(const std::vector<uno::Event>& events);

    QList<UnoSeatInfo> m_seats;
    UnoDirector* m_director = nullptr;
    uno::PlayerView m_view;
};

// Online game: the server runs the table; this mirrors our seat's view.
class NetUnoSession : public UnoController {
    Q_OBJECT

public:
    NetUnoSession(GameClient* client, const QJsonObject& start, QObject* parent = nullptr);

    const uno::PlayerView& view() const override { return m_view; }
    const QList<UnoSeatInfo>& seats() const override { return m_seats; }
    bool isOnline() const override { return true; }
    bool isReady() const override { return m_ready; }
    int thinkingSeat() const override { return m_thinking; }
    qint64 turnTimeLeftMs() const override;
    int roomId() const { return m_room; }
    GameClient* client() const { return m_client; }

    void play(int handIndex, int color, bool callUno) override;
    void draw() override;
    void pass() override;
    void callUno() override;
    void catchPlayer(int seat) override;
    void nextRound() override {}
    void sendChat(const QString& text);
    void leave();

private:
    void onUpdate(const QJsonObject& m);
    void onTable(const QJsonObject& m);

    QPointer<GameClient> m_client;
    QList<UnoSeatInfo> m_seats;
    uno::PlayerView m_view;
    int m_room = 0;
    int m_thinking = -1;
    bool m_ready = false;
    qint64 m_timeLeft = -1;
    qint64 m_timeStamp = 0;
};

} // namespace plota
