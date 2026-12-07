#pragma once

#include "games/Spades.h"

#include <QColor>
#include <QElapsedTimer>
#include <QObject>
#include <QString>

#include <array>
#include <atomic>
#include <functional>
#include <memory>

namespace plota {

struct SpadesSeat {
    QString name;
    QColor color;
    bool human = false;
    int aiLevel = 1;
};

struct SpadesConfig {
    int level = 1;        // AI level of the three computer players
    int targetScore = 500;
    bool allowNil = true;
    int userSeat = 0;     // South
    std::array<SpadesSeat, 4> seats;
};

// Drives a Spades match for the UI: applies the human's actions, runs the computer players
// off the UI thread and paces everything so the table can animate each step.
class SpadesSession : public QObject {
    Q_OBJECT

public:
    explicit SpadesSession(const SpadesConfig& config, uint64_t seed, QObject* parent = nullptr);
    ~SpadesSession() override;

    const SpadesConfig& config() const { return m_cfg; }
    const Spades& game() const { return m_game; }
    int userSeat() const { return m_cfg.userSeat; }
    int userTeam() const { return Spades::teamOf(m_cfg.userSeat); }

    void start();
    bool isBusy() const { return m_busy; }
    bool isFinished() const { return m_finished; }
    bool resigned() const { return m_resigned; }
    bool userToBid() const;
    bool userToPlay() const;
    int thinkingPlayer() const { return m_thinking; }
    int durationSec() const;

    bool submitBid(int bid);
    bool submitCard(int card);
    void continueAfterHand(); // deal the next hand after a HandOver
    void requestHint();
    void resign();

    void setAutoPlay(bool on) { m_autoPlay = on; } // computer plays for the human too (tests, demos)
    bool autoPlay() const { return m_autoPlay; }
    void setPace(qreal factor) { m_pace = factor; } // multiplies every delay; < 0 = follow the settings

signals:
    void dealt(int handNumber);
    void bidPlaced(int player, int bid);
    void cardPlayed(int player, int card);
    void trickCompleted(int winner);
    void turnChanged(int player);
    void thinkingChanged(int player);
    void handFinished(const plota::SpadesHandSummary& summary);
    void gameFinished(int winningTeam);
    void hintReady(int value, bool isBid);

private:
    int delay(int baseMs) const;
    void schedule(int baseMs, std::function<void()> step);
    void advance();
    void applyBid(int bid);
    void applyCard(int card);
    void startAiCard(int player);
    bool autoPlays(int player) const { return player != m_cfg.userSeat || m_autoPlay; }

    SpadesConfig m_cfg;
    Spades m_game;
    uint64_t m_seed;
    uint64_t m_step = 0;
    quint64 m_generation = 0; // invalidates pending steps
    std::shared_ptr<std::atomic<bool>> m_stop;
    bool m_busy = false;
    bool m_finished = false;
    bool m_resigned = false;
    bool m_autoPlay = false;
    int m_thinking = -1;
    qreal m_pace = -1.0;
    QElapsedTimer m_clock;
};

} // namespace plota

Q_DECLARE_METATYPE(plota::SpadesHandSummary)
