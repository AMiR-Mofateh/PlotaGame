#include "SpadesSession.h"

#include "AppContext.h"
#include "GameTypes.h"

#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>
#include <bit>
#include <utility>

namespace plota {

namespace {

constexpr int kDealMs = 950;
constexpr int kAiBidMs = 700;
constexpr int kAfterBidMs = 260;
constexpr int kAiCardMs = 520;
constexpr int kAfterCardMs = 170;
constexpr int kTrickPauseMs = 950;
constexpr int kCollectMs = 480;

SpadesRules rulesFor(const SpadesConfig& cfg)
{
    SpadesRules r;
    r.targetScore = cfg.targetScore;
    r.allowNil = cfg.allowNil;
    r.mercyRule = true;
    return r;
}

} // namespace

SpadesSession::SpadesSession(const SpadesConfig& config, uint64_t seed, QObject* parent)
    : QObject(parent)
    , m_cfg(config)
    , m_game(rulesFor(config), seed)
    , m_seed(seed)
    , m_stop(std::make_shared<std::atomic<bool>>(false))
{
    qRegisterMetaType<plota::SpadesHandSummary>();
}

SpadesSession::~SpadesSession()
{
    m_stop->store(true);
    ++m_generation;
}

int SpadesSession::delay(int baseMs) const
{
    qreal f = m_pace;
    if (f < 0) {
        f = app().animationFactor();
        if (f <= 0)
            f = 0.3; // animations off: keep a short, readable pace
    }
    return std::max(0, int(baseMs * f));
}

void SpadesSession::schedule(int baseMs, std::function<void()> step)
{
    m_busy = true;
    const quint64 generation = m_generation;
    QTimer::singleShot(delay(baseMs), this, [this, generation, step = std::move(step)] {
        if (generation == m_generation && !m_finished)
            step();
    });
}

void SpadesSession::start()
{
    m_clock.start();
    emit dealt(m_game.handNumber());
    schedule(kDealMs, [this] { advance(); });
}

int SpadesSession::durationSec() const
{
    return m_clock.isValid() ? int(m_clock.elapsed() / 1000) : 0;
}

bool SpadesSession::userToBid() const
{
    return !m_finished && !m_busy && !m_autoPlay && m_game.phase() == Spades::Phase::Bidding && m_game.toAct() == m_cfg.userSeat;
}

bool SpadesSession::userToPlay() const
{
    return !m_finished && !m_busy && !m_autoPlay && m_game.phase() == Spades::Phase::Playing && m_game.toAct() == m_cfg.userSeat;
}

void SpadesSession::advance()
{
    if (m_finished)
        return;
    switch (m_game.phase()) {
    case Spades::Phase::HandOver:
        m_busy = false;
        emit handFinished(m_game.history().back());
        if (m_autoPlay)
            schedule(300, [this] { continueAfterHand(); });
        return;
    case Spades::Phase::GameOver:
        m_busy = false;
        m_finished = true;
        emit handFinished(m_game.history().back());
        emit gameFinished(m_game.winningTeam());
        return;
    case Spades::Phase::Bidding: {
        const int p = m_game.toAct();
        if (!autoPlays(p)) {
            m_busy = false; // before announcing the turn, so listeners see the human may act
            emit turnChanged(p);
            return;
        }
        emit turnChanged(p);
        const int level = p == m_cfg.userSeat ? 2 : m_cfg.seats[size_t(p)].aiLevel;
        const int bid = Spades::chooseBid(m_game, p, level, m_seed ^ (++m_step * 0x9E3779B97F4A7C15ULL));
        m_thinking = p;
        emit thinkingChanged(p);
        schedule(kAiBidMs, [this, bid] {
            m_thinking = -1;
            emit thinkingChanged(-1);
            applyBid(bid);
        });
        return;
    }
    case Spades::Phase::Playing: {
        const int p = m_game.toAct();
        if (!autoPlays(p)) {
            m_busy = false;
            emit turnChanged(p);
            return;
        }
        emit turnChanged(p);
        startAiCard(p);
        return;
    }
    }
}

void SpadesSession::startAiCard(int player)
{
    m_busy = true;
    m_thinking = player;
    emit thinkingChanged(player);
    const Spades snapshot = m_game;
    const int level = player == m_cfg.userSeat ? 2 : m_cfg.seats[size_t(player)].aiLevel;
    const uint64_t seed = m_seed ^ (++m_step * 0xD1B54A32D192ED03ULL);
    const int minDelay = delay(kAiCardMs);
    const quint64 generation = m_generation;
    auto stop = m_stop;
    QPointer<SpadesSession> self(this);
    QThreadPool::globalInstance()->start([self, snapshot, player, level, seed, stop, minDelay, generation] {
        QElapsedTimer timer;
        timer.start();
        const int card = Spades::chooseCard(snapshot, player, level, seed, stop.get());
        const int remaining = std::max(0, minDelay - int(timer.elapsed()));
        QMetaObject::invokeMethod(qApp, [self, card, remaining, generation] {
            if (!self || generation != self->m_generation)
                return;
            QTimer::singleShot(remaining, self.data(), [self, card, generation] {
                if (!self || generation != self->m_generation || self->m_finished)
                    return;
                self->m_thinking = -1;
                emit self->thinkingChanged(-1);
                self->applyCard(card);
            });
        });
    });
}

void SpadesSession::applyBid(int bid)
{
    const int p = m_game.toAct();
    if (!m_game.placeBid(bid)) {
        bid = 1;
        if (!m_game.placeBid(bid))
            return;
    }
    emit bidPlaced(p, bid);
    schedule(kAfterBidMs, [this] { advance(); });
}

void SpadesSession::applyCard(int card)
{
    const int p = m_game.toAct();
    if (!m_game.playCard(card)) {
        card = std::countr_zero(m_game.legalCards());
        if (!m_game.playCard(card))
            return;
    }
    emit cardPlayed(p, card);
    if (m_game.trickSize() == 0) {
        const int winner = m_game.lastTrickWinner();
        schedule(kTrickPauseMs, [this, winner] {
            emit trickCompleted(winner);
            schedule(kCollectMs, [this] { advance(); });
        });
    } else {
        schedule(kAfterCardMs, [this] { advance(); });
    }
}

bool SpadesSession::submitBid(int bid)
{
    if (!userToBid() || !m_game.canBid(bid))
        return false;
    applyBid(bid);
    return true;
}

bool SpadesSession::submitCard(int card)
{
    if (!userToPlay() || !m_game.isLegal(card))
        return false;
    m_busy = true;
    applyCard(card);
    return true;
}

void SpadesSession::continueAfterHand()
{
    if (m_finished || m_game.phase() != Spades::Phase::HandOver)
        return;
    m_game.nextHand();
    emit dealt(m_game.handNumber());
    schedule(kDealMs, [this] { advance(); });
}

void SpadesSession::requestHint()
{
    if (userToBid()) {
        emit hintReady(Spades::chooseBid(m_game, m_cfg.userSeat, kAiLevelCount - 1, m_seed ^ 0x51ED27ULL), true);
        return;
    }
    if (!userToPlay())
        return;
    const Spades snapshot = m_game;
    const int player = m_cfg.userSeat;
    const uint64_t seed = m_seed ^ (m_game.played() * 31 + 7);
    const quint64 generation = m_generation;
    const uint64_t position = m_game.played();
    auto stop = m_stop;
    QPointer<SpadesSession> self(this);
    QThreadPool::globalInstance()->start([self, snapshot, player, seed, stop, generation, position] {
        const int card = Spades::chooseCard(snapshot, player, kAiLevelCount - 1, seed, stop.get());
        QMetaObject::invokeMethod(qApp, [self, card, generation, position] {
            if (!self || generation != self->m_generation || self->m_game.played() != position || !self->userToPlay())
                return;
            emit self->hintReady(card, false);
        });
    });
}

void SpadesSession::resign()
{
    if (m_finished)
        return;
    m_finished = true;
    m_resigned = true;
    m_busy = false;
    ++m_generation;
    m_stop->store(true);
    m_thinking = -1;
    emit gameFinished(userTeam() ^ 1);
}

} // namespace plota
