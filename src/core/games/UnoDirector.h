#pragma once

#include "games/Uno.h"

#include <QElapsedTimer>
#include <QObject>

#include <memory>
#include <vector>

class QTimer;

namespace plota {

// Runs an UNO table: applies actions, moves the computer players with natural pauses,
// lets them catch missed UNO calls, enforces turn time limits (online) and deals the next
// round. Used by the offline game and by the server, so both behave the same way.
class UnoDirector : public QObject {
    Q_OBJECT

public:
    struct Seat {
        bool bot = false;
        int level = 1;
    };

    UnoDirector(std::vector<Seat> seats, const uno::Rules& rules, uint64_t seed, QObject* parent = nullptr);
    ~UnoDirector() override;

    const uno::Game& game() const { return *m_game; }
    const std::vector<Seat>& seats() const { return m_seats; }
    void setPace(double factor) { m_pace = factor < 0 ? 0 : factor; } // 0 = instant (tests)
    void setTurnTimeout(int ms) { m_turnTimeoutMs = ms; }              // 0 = no limit
    void setAutoNextRound(int ms) { m_autoNextMs = ms; }               // 0 = wait for nextRound()
    void setBot(int seat, bool bot, int level = 1);
    void start(); // emits the opening deal and lets the first computer player move

    // Human actions; false when not allowed (nothing changes).
    bool play(int seat, int handIndex, int color, bool callUno);
    bool draw(int seat);
    bool pass(int seat);
    bool callUno(int seat);
    bool catchUno(int seat, int target);
    bool nextRound();

    int thinkingSeat() const { return m_thinking; }
    qint64 turnTimeLeftMs() const; // -1 when there is no limit for the current turn
    void stop();                   // no more scheduled actions (the table is closing)

signals:
    void changed(const std::vector<plota::uno::Event>& events);

private:
    void publish();
    void schedule();
    void act();
    void botMove(int seat);
    void applyDecision(int seat, const uno::Decision& decision);
    void timeout(int seat);
    int delay(int baseMs, int spreadMs);

    std::unique_ptr<uno::Game> m_game;
    std::vector<Seat> m_seats;
    double m_pace = 1.0;
    int m_turnTimeoutMs = 0;
    int m_autoNextMs = 0;
    int m_thinking = -1;
    quint64 m_generation = 0;
    uint64_t m_rng;
    bool m_stopped = false;
    QTimer* m_timer = nullptr;
    QElapsedTimer m_turnClock;
    int m_turnLimit = 0; // limit of the turn being timed
};

} // namespace plota
