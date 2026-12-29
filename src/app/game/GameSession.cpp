#include "GameSession.h"

#include "AppContext.h"

#include <QCoreApplication>
#include <QPointer>
#include <QRandomGenerator>
#include <QThreadPool>
#include <QTimer>
#include <utility>

namespace plota {

GameSession::GameSession(SessionConfig config, QObject* parent)
    : QObject(parent)
    , m_cfg(std::move(config))
    , m_game(createGame(m_cfg.kind))
    , m_stop(std::make_shared<std::atomic<bool>>(false))
    , m_tick(new QTimer(this))
    , m_rng(QRandomGenerator::global()->generate())
{
    m_clock = { m_cfg.baseMs, m_cfg.baseMs };
    m_tick->setInterval(100);
    connect(m_tick, &QTimer::timeout, this, &GameSession::onTick);
}

GameSession::~GameSession()
{
    // Stop any running search quietly: observers may already be half-destroyed.
    blockSignals(true);
    cancelAi();
}

QStringList GameSession::encodedMoves() const
{
    QStringList out;
    out.reserve(m_moves.size());
    for (const Move& m : m_moves)
        out << IGame::encodeMove(m);
    return out;
}

bool GameSession::isHumanSeat(int seat) const
{
    return seat >= 0 && seat < 2 && m_cfg.seats[seat].kind == SeatKind::Human;
}

bool GameSession::isLocalHumanTurn() const
{
    return m_started && !m_over && !m_cfg.replay && isHumanSeat(m_game->toMove());
}

qint64 GameSession::clockMs(int seat) const
{
    if (!hasClock())
        return 0;
    qint64 v = m_clock[seat];
    if (m_started && !m_over && seat == m_game->toMove())
        v -= m_turnTimer.elapsed();
    return std::max<qint64>(0, v);
}

int GameSession::durationSec() const
{
    if (m_over)
        return m_durationSec;
    return m_gameTimer.isValid() ? int(m_gameTimer.elapsed() / 1000) : 0;
}

bool GameSession::canUndo() const
{
    if (m_cfg.replay || m_cfg.mode == MatchMode::Online || hasClock() || m_moves.isEmpty())
        return false;
    for (int seat : m_movers)
        if (isHumanSeat(seat))
            return true;
    return false;
}

bool GameSession::canHint() const
{
    return isLocalHumanTurn() && m_cfg.mode != MatchMode::Online && !m_thinking;
}

void GameSession::start()
{
    if (m_started)
        return;
    m_started = true;
    if (m_cfg.coach)
        m_assisted = true; // advice makes a game unrated
    m_gameTimer.start();
    m_turnTimer.start();
    if (hasClock())
        m_tick->start();
    emit turnChanged(m_game->toMove());
    scheduleAi();
}

void GameSession::applyMove(const Move& m)
{
    const int seat = m_game->toMove();
    std::shared_ptr<const IGame> before(m_game->clone());
    const QString notation = m_game->notation(m);

    if (hasClock() && m_cfg.mode != MatchMode::Online) {
        m_clock[seat] -= m_turnTimer.elapsed();
        if (m_clock[seat] <= 0) {
            m_clock[seat] = 0;
            finish(Status::Win, seat ^ 1, QStringLiteral("timeout"));
            return;
        }
        m_clock[seat] += m_cfg.incMs;
    }
    m_turnTimer.restart();

    m_game->play(m);
    m_moves.append(m);
    m_movers.append(seat);
    m_notations.append(notation);
    emit movePlayed(m, seat, before);

    if (m_game->isOver()) {
        finish(m_game->status(), m_game->winner(), m_game->endReason());
        return;
    }
    emit turnChanged(m_game->toMove());
    scheduleAi();
}

bool GameSession::submitHumanMove(const Move& m)
{
    if (!isLocalHumanTurn() || !m_game->isLegal(m))
        return false;
    if (m_guard && !m_guard(m)) {
        emit moveHeldBack(m);
        return true; // legal, only not made yet
    }
    const int ply = int(m_moves.size());
    applyMove(m);
    if (m_cfg.mode == MatchMode::Online)
        emit localMoveMade(IGame::encodeMove(m), ply);
    return true;
}

void GameSession::setClocks(qint64 clock0, qint64 clock1)
{
    m_clock = { clock0, clock1 };
    m_turnTimer.restart();
}

bool GameSession::applyRemoteMove(const QString& encoded, int ply, qint64 clock0, qint64 clock1)
{
    if (ply < m_moves.size()) {
        // Echo of a move we already played locally: only the clocks need syncing.
        setClocks(clock0, clock1);
        return IGame::encodeMove(m_moves[ply]) == encoded;
    }
    if (ply != m_moves.size() || m_over)
        return false;
    Move m;
    if (!m_game->decodeMove(encoded, m))
        return false;
    setClocks(clock0, clock1);
    const int seat = m_game->toMove();
    std::shared_ptr<const IGame> before(m_game->clone());
    const QString notation = m_game->notation(m);
    m_game->play(m);
    m_moves.append(m);
    m_movers.append(seat);
    m_notations.append(notation);
    emit movePlayed(m, seat, before);
    if (m_game->isOver())
        finish(m_game->status(), m_game->winner(), m_game->endReason());
    else
        emit turnChanged(m_game->toMove());
    return true;
}

void GameSession::scheduleAi()
{
    if (!m_started || m_over || m_cfg.replay || m_thinking)
        return;
    const int seat = m_game->toMove();
    if (m_cfg.seats[seat].kind != SeatKind::Ai)
        return;

    m_thinking = true;
    emit thinkingChanged(true);
    const quint64 token = ++m_aiToken;
    m_stop = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<IGame> snapshot(m_game->clone());

    AiParams params;
    params.level = m_cfg.seats[seat].aiLevel;
    params.seed = m_rng();
    if (hasClock()) {
        const qint64 remaining = clockMs(seat);
        params.maxTimeMs = int(std::clamp<qint64>(remaining / 25 + m_cfg.incMs / 2, 80, 4000));
    }
    const bool chained = !m_movers.isEmpty() && m_movers.last() == seat;
    const qreal factor = std::max<qreal>(0.4, app().animationFactor());
    const int minDelay = int((chained ? 420 : 520 + int(m_rng() % 260)) * factor);

    QPointer<GameSession> self(this);
    auto stop = m_stop;
    QThreadPool::globalInstance()->start([self, snapshot, params, stop, token, minDelay] {
        QElapsedTimer timer;
        timer.start();
        const Move move = snapshot->think(params, stop.get());
        const qint64 elapsed = timer.elapsed();
        QMetaObject::invokeMethod(qApp, [self, token, move, elapsed, minDelay] {
            if (self)
                self->onAiFinished(token, move, elapsed, minDelay);
        }, Qt::QueuedConnection);
    });
}

void GameSession::onAiFinished(quint64 token, Move move, qint64 elapsedMs, int minDelayMs)
{
    if (token != m_aiToken || m_over)
        return;
    auto apply = [this, token, move] {
        if (token != m_aiToken || m_over)
            return;
        m_thinking = false;
        emit thinkingChanged(false);
        if (move.isValid() && m_game->isLegal(move)) {
            applyMove(move);
        } else {
            MoveList legal;
            m_game->legalMoves(legal);
            if (!legal.empty())
                applyMove(legal[0]);
        }
    };
    const qint64 wait = minDelayMs - elapsedMs;
    if (wait > 0)
        QTimer::singleShot(int(wait), this, apply);
    else
        apply();
}

void GameSession::cancelAi()
{
    ++m_aiToken;
    ++m_hintToken;
    if (m_stop)
        m_stop->store(true);
    if (m_thinking) {
        m_thinking = false;
        emit thinkingChanged(false);
    }
}

void GameSession::requestHint()
{
    if (!canHint())
        return;
    m_assisted = true;
    const quint64 token = ++m_hintToken;
    const int ply = int(m_moves.size());
    std::shared_ptr<IGame> snapshot(m_game->clone());
    if (m_stop->load())
        m_stop = std::make_shared<std::atomic<bool>>(false);
    auto stop = m_stop;
    QPointer<GameSession> self(this);
    AiParams params { kAiLevelCount - 1, uint32_t(m_rng()), 1200 }; // mt19937 yields 32-bit values
    QThreadPool::globalInstance()->start([self, snapshot, params, stop, token, ply] {
        const Move move = snapshot->think(params, stop.get());
        QMetaObject::invokeMethod(qApp, [self, token, ply, move] {
            if (self && token == self->m_hintToken && ply == self->m_moves.size() && !self->m_over)
                emit self->hintReady(move);
        }, Qt::QueuedConnection);
    });
}

void GameSession::undo()
{
    if (!canUndo())
        return;
    cancelAi();
    const bool vsAi = m_cfg.seats[0].kind == SeatKind::Ai || m_cfg.seats[1].kind == SeatKind::Ai;
    QList<Move> moves = m_moves;
    do {
        moves.removeLast();
        auto probe = createGame(m_cfg.kind);
        for (const Move& m : moves)
            probe->play(m);
        if (!vsAi || moves.isEmpty() || isHumanSeat(probe->toMove()))
            break;
    } while (true);
    loadMoves(moves);
    m_assisted = true;
    m_turnTimer.restart();
    if (!m_tick->isActive() && hasClock())
        m_tick->start();
    emit turnChanged(m_game->toMove());
    scheduleAi();
}

void GameSession::loadMoves(const QList<Move>& moves)
{
    m_game = createGame(m_cfg.kind);
    m_moves.clear();
    m_movers.clear();
    m_notations.clear();
    for (const Move& m : moves) {
        if (!m_game->isLegal(m))
            break;
        m_movers.append(m_game->toMove());
        m_notations.append(m_game->notation(m));
        m_game->play(m);
        m_moves.append(m);
    }
    m_over = false;
    m_status = Status::Ongoing;
    m_winner = -1;
    m_reason.clear();
    if (m_cfg.replay && m_game->isOver()) {
        m_over = true;
        m_status = m_game->status();
        m_winner = m_game->winner();
        m_reason = m_game->endReason();
    }
    emit positionReset();
}

bool GameSession::stepForward(const Move& m)
{
    if (!m_game->isLegal(m))
        return false;
    const int seat = m_game->toMove();
    std::shared_ptr<const IGame> before(m_game->clone());
    m_notations.append(m_game->notation(m));
    m_game->play(m);
    m_moves.append(m);
    m_movers.append(seat);
    emit movePlayed(m, seat, before);
    return true;
}

void GameSession::resign(int seat)
{
    if (!m_over && seat >= 0 && seat < 2)
        finish(Status::Win, seat ^ 1, QStringLiteral("resign"));
}

void GameSession::finish(Status status, int winner, const QString& reason)
{
    if (m_over)
        return;
    if (hasClock() && m_started) {
        const int seat = m_game->toMove();
        if (m_cfg.mode != MatchMode::Online || reason != QLatin1String("timeout"))
            m_clock[seat] = clockMs(seat);
        else
            m_clock[seat] = 0;
    }
    cancelAi();
    m_over = true;
    m_status = status;
    m_winner = winner;
    m_reason = reason;
    m_durationSec = m_gameTimer.isValid() ? int(m_gameTimer.elapsed() / 1000) : 0;
    m_tick->stop();
    emit clockTick();
    emit finished(status, winner, reason);
}

void GameSession::onTick()
{
    emit clockTick();
    if (!hasClock() || m_over || !m_started)
        return;
    const int seat = m_game->toMove();
    const qint64 left = clockMs(seat);
    if (isHumanSeat(seat) && left > 0 && left <= 10000) {
        const qint64 second = left / 1000;
        if (second != m_lastTickSecond) {
            m_lastTickSecond = second;
            app().play(Sfx::Tick);
        }
    }
    if (left <= 0 && m_cfg.mode != MatchMode::Online) {
        m_clock[seat] = 0;
        finish(Status::Win, seat ^ 1, QStringLiteral("timeout"));
    }
}

} // namespace plota
