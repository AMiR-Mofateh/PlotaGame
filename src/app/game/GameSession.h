#pragma once

#include "GameInfo.h"
#include "IGame.h"
#include "accounts/UserStore.h"

#include <QColor>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QStringList>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <random>

class QTimer;

namespace plota {

enum class SeatKind { Human, Ai, Remote };

struct SeatConfig {
    SeatKind kind = SeatKind::Human;
    QString name;
    int aiLevel = 1;
    int rating = 1200;
    QColor color;
};

struct SessionConfig {
    GameKind kind = GameKind::TicTacToe;
    MatchMode mode = MatchMode::Ai;
    std::array<SeatConfig, 2> seats;
    qint64 baseMs = 0;
    qint64 incMs = 0;
    int userSeat = 0;   // seat of the signed-in user, -1 when they are not a player
    bool replay = false;
    bool coach = false; // games against the computer: warn before blunders (then unrated)
};

// Drives one match: owns the rules object, the move history, the clocks and the
// AI workers. The UI (board views, panels) only observes it through signals.
class GameSession : public QObject {
    Q_OBJECT

public:
    explicit GameSession(SessionConfig config, QObject* parent = nullptr);
    ~GameSession() override;

    const SessionConfig& config() const { return m_cfg; }
    GameKind kind() const { return m_cfg.kind; }
    const IGame& game() const { return *m_game; }
    const QList<Move>& moves() const { return m_moves; }
    const QList<int>& movers() const { return m_movers; }
    const QStringList& notations() const { return m_notations; }
    QStringList encodedMoves() const;

    bool isOver() const { return m_over; }
    Status resultStatus() const { return m_status; }
    int resultWinner() const { return m_winner; }
    QString resultReason() const { return m_reason; }

    bool isHumanSeat(int seat) const;
    bool isLocalHumanTurn() const;
    bool isThinking() const { return m_thinking; }
    bool hasClock() const { return m_cfg.baseMs > 0 && !m_cfg.replay; }
    qint64 clockMs(int seat) const;
    int durationSec() const;
    bool assisted() const { return m_assisted; }
    bool canUndo() const;
    bool canHint() const;

    void start();
    bool submitHumanMove(const Move& m);
    // Asked before a move of a local player is made; `false` holds it back (the coach has doubts).
    void setMoveGuard(std::function<bool(const Move&)> guard) { m_guard = std::move(guard); }
    bool applyRemoteMove(const QString& encoded, int ply, qint64 clock0, qint64 clock1);
    void setClocks(qint64 clock0, qint64 clock1);
    void undo();
    void requestHint();
    void resign(int seat);
    void finish(Status status, int winner, const QString& reason);
    void loadMoves(const QList<Move>& moves); // jump to a position without animation (replays)
    bool stepForward(const Move& m);          // replays: play one move with animation

signals:
    void movePlayed(const plota::Move& move, int seat, std::shared_ptr<const plota::IGame> before);
    void moveHeldBack(const plota::Move& move);
    void positionReset();
    void turnChanged(int seat);
    void thinkingChanged(bool thinking);
    void clockTick();
    void hintReady(const plota::Move& move);
    void finished(plota::Status status, int winner, const QString& reason);
    void localMoveMade(const QString& encoded, int ply);

private:
    void applyMove(const Move& m);
    void scheduleAi();
    void cancelAi();
    void onTick();
    void onAiFinished(quint64 token, Move move, qint64 elapsedMs, int minDelayMs);

    SessionConfig m_cfg;
    std::unique_ptr<IGame> m_game;
    QList<Move> m_moves;
    QList<int> m_movers;
    QStringList m_notations;
    bool m_started = false;
    bool m_over = false;
    Status m_status = Status::Ongoing;
    int m_winner = -1;
    QString m_reason;
    bool m_thinking = false;
    bool m_assisted = false;
    std::function<bool(const Move&)> m_guard;
    quint64 m_aiToken = 0;
    quint64 m_hintToken = 0;
    std::shared_ptr<std::atomic<bool>> m_stop;
    QTimer* m_tick = nullptr;
    std::array<qint64, 2> m_clock { 0, 0 };
    QElapsedTimer m_turnTimer;
    QElapsedTimer m_gameTimer;
    int m_durationSec = 0;
    qint64 m_lastTickSecond = -1;
    std::mt19937 m_rng;
};

} // namespace plota
