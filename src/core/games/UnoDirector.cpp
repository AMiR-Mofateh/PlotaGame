#include "UnoDirector.h"

#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>

namespace plota {

using namespace uno;

namespace {

uint64_t mix(uint64_t& state)
{
    uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

} // namespace

UnoDirector::UnoDirector(std::vector<Seat> seats, const Rules& rules, uint64_t seed, QObject* parent)
    : QObject(parent)
    , m_seats(std::move(seats))
    , m_rng(seed ^ 0xA0761D6478BD642Full)
    , m_timer(new QTimer(this))
{
    if (m_seats.size() < size_t(kMinPlayers))
        m_seats.resize(size_t(kMinPlayers), Seat { true, 1 });
    if (m_seats.size() > size_t(kMaxPlayers))
        m_seats.resize(size_t(kMaxPlayers));
    const int dealer = int(mix(m_rng) % m_seats.size());
    m_game = std::make_unique<Game>(int(m_seats.size()), rules, seed, dealer);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &UnoDirector::act);
}

UnoDirector::~UnoDirector() = default;

void UnoDirector::start()
{
    m_stopped = false;
    publish();
}

void UnoDirector::stop()
{
    m_stopped = true;
    ++m_generation;
    m_timer->stop();
    m_thinking = -1;
}

void UnoDirector::setBot(int seat, bool bot, int level)
{
    if (seat < 0 || seat >= int(m_seats.size()))
        return;
    m_seats[size_t(seat)] = Seat { bot, std::clamp(level, 0, 4) };
    if (!m_stopped)
        schedule();
}

int UnoDirector::delay(int baseMs, int spreadMs)
{
    if (m_pace <= 0)
        return 0;
    const double r = double(mix(m_rng) >> 11) * (1.0 / 9007199254740992.0);
    return int((baseMs + r * spreadMs) * m_pace);
}

qint64 UnoDirector::turnTimeLeftMs() const
{
    if (m_turnLimit <= 0 || !m_turnClock.isValid())
        return -1;
    return std::max<qint64>(0, m_turnLimit - m_turnClock.elapsed());
}

void UnoDirector::publish()
{
    const std::vector<Event> events = m_game->takeEvents();
    ++m_generation;
    m_thinking = -1;
    m_turnLimit = 0;
    schedule();
    emit changed(events);
}

void UnoDirector::schedule()
{
    m_timer->stop();
    m_thinking = -1;
    m_turnLimit = 0;
    if (m_stopped)
        return;
    const Game& g = *m_game;
    if (g.phase() == Phase::GameOver)
        return;
    if (g.phase() == Phase::RoundOver) {
        if (m_autoNextMs > 0)
            m_timer->start(m_pace <= 0 ? 0 : m_autoNextMs);
        return;
    }
    const int current = g.current();
    if (m_seats[size_t(current)].bot) {
        m_thinking = current;
        m_timer->start(g.phase() == Phase::Drawn ? delay(450, 250) : delay(750, 650));
    } else if (m_turnTimeoutMs > 0) {
        m_turnLimit = m_turnTimeoutMs;
        m_turnClock.start();
        m_timer->start(m_turnTimeoutMs);
    }
    // Computer players may notice a missed UNO call.
    const int target = g.vulnerable();
    if (target < 0)
        return;
    const quint64 generation = m_generation;
    for (int s = 0; s < int(m_seats.size()); ++s) {
        if (s == target || !m_seats[size_t(s)].bot)
            continue;
        const double r = double(mix(m_rng) >> 11) * (1.0 / 9007199254740992.0);
        if (r >= catchChance(m_seats[size_t(s)].level))
            continue;
        QTimer::singleShot(delay(700, 1300), this, [this, generation, s, target] {
            if (m_stopped || generation != m_generation || m_game->vulnerable() != target)
                return;
            if (m_game->catchUno(s, target))
                publish();
        });
    }
}

void UnoDirector::act()
{
    if (m_stopped)
        return;
    const Game& g = *m_game;
    if (g.phase() == Phase::RoundOver) {
        m_game->nextRound();
        publish();
        return;
    }
    if (g.phase() == Phase::GameOver)
        return;
    const int current = g.current();
    if (m_seats[size_t(current)].bot)
        botMove(current);
    else
        timeout(current);
}

void UnoDirector::botMove(int seat)
{
    const PlayerView view = m_game->view(seat);
    const int level = m_seats[size_t(seat)].level;
    const uint64_t seed = mix(m_rng);
    if (level < kThinkingLevel) {
        applyDecision(seat, decide(view, level, seed));
        return;
    }
    // Expert and Master play the round out many times: do that away from the interface.
    const quint64 generation = m_generation;
    QPointer<UnoDirector> self(this);
    QThreadPool::globalInstance()->start([self, view, level, seed, seat, generation] {
        const Decision d = decide(view, level, seed);
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, seat, generation, d] {
            if (self && !self->m_stopped && self->m_generation == generation)
                self->applyDecision(seat, d);
        }, Qt::QueuedConnection);
    });
}

void UnoDirector::applyDecision(int seat, const Decision& d)
{
    bool ok = false;
    switch (d.kind) {
    case Decision::Play: ok = m_game->play(seat, d.index, d.color, d.callUno); break;
    case Decision::Draw: ok = m_game->draw(seat); break;
    case Decision::Pass: ok = m_game->pass(seat); break;
    }
    if (!ok) // never expected; keep the table moving regardless
        ok = m_game->phase() == Phase::Drawn ? m_game->pass(seat) : m_game->draw(seat);
    publish();
}

void UnoDirector::timeout(int seat)
{
    // A player who runs out of time draws (or keeps the card just drawn).
    const bool ok = m_game->phase() == Phase::Drawn ? m_game->pass(seat) : m_game->draw(seat);
    if (ok)
        publish();
    else
        schedule();
}

bool UnoDirector::play(int seat, int handIndex, int color, bool callUno)
{
    if (m_stopped || seat < 0 || seat >= int(m_seats.size()) || m_seats[size_t(seat)].bot)
        return false;
    if (!m_game->play(seat, handIndex, color, callUno))
        return false;
    publish();
    return true;
}

bool UnoDirector::draw(int seat)
{
    if (m_stopped || seat < 0 || seat >= int(m_seats.size()) || m_seats[size_t(seat)].bot)
        return false;
    if (!m_game->draw(seat))
        return false;
    publish();
    return true;
}

bool UnoDirector::pass(int seat)
{
    if (m_stopped || seat < 0 || seat >= int(m_seats.size()) || m_seats[size_t(seat)].bot)
        return false;
    if (!m_game->pass(seat))
        return false;
    publish();
    return true;
}

bool UnoDirector::callUno(int seat)
{
    if (m_stopped || !m_game->callUno(seat))
        return false;
    publish();
    return true;
}

bool UnoDirector::catchUno(int seat, int target)
{
    if (m_stopped || !m_game->catchUno(seat, target))
        return false;
    publish();
    return true;
}

bool UnoDirector::nextRound()
{
    if (m_stopped || !m_game->nextRound())
        return false;
    publish();
    return true;
}

} // namespace plota
