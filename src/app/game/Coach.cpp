#include "Coach.h"

#include "Theme.h"
#include "games/Chess.h"

#include <QCoreApplication>
#include <QPointer>
#include <QSemaphore>
#include <QThread>

#include <algorithm>
#include <cmath>

namespace plota {

MoveGrade gradeForLoss(double loss)
{
    if (loss < 0.02)
        return MoveGrade::Best;
    if (loss < 0.06)
        return MoveGrade::Good;
    if (loss < 0.12)
        return MoveGrade::Inaccuracy;
    if (loss < 0.22)
        return MoveGrade::Mistake;
    return MoveGrade::Blunder;
}

QString gradeMark(MoveGrade grade)
{
    switch (grade) {
    case MoveGrade::Inaccuracy: return QStringLiteral("?!");
    case MoveGrade::Mistake: return QStringLiteral("?");
    case MoveGrade::Blunder: return QStringLiteral("??");
    default: return {};
    }
}

QString inlineNotation(const QString& notation)
{
    return QChar(0x200E) + notation + QChar(0x200E);
}

QColor gradeColor(MoveGrade grade)
{
    switch (grade) {
    case MoveGrade::Best: return theme::kSuccess;
    case MoveGrade::Good: return QColor(0x86, 0xEF, 0xAC);
    case MoveGrade::Book: return QColor(0xD6, 0xB4, 0x8A);
    case MoveGrade::Inaccuracy: return QColor(0xFD, 0xE0, 0x47);
    case MoveGrade::Mistake: return QColor(0xFB, 0x92, 0x3C);
    case MoveGrade::Blunder: return theme::kDanger;
    default: return theme::kTextDim;
    }
}

namespace {

constexpr int kWatchMs = 900;     // how long the coach looks at a position
constexpr int kMinimumMs = 220;   // the least it needs before it can judge
constexpr double kOnlyMoveGap = 0.16;

double resultFor(const IGame& game, int seat)
{
    return game.status() == Status::Draw ? 0.5 : (game.winner() == seat ? 1.0 : 0.0);
}

// Chances of the player to move after playing `m`. A move the analysis did not consider worth a
// look is judged by the position it leads to.
double chanceAfter(const IGame& position, const Analysis& analysis, const Move& m, int timeMs, const std::atomic<bool>* stop)
{
    if (const ScoredMove* found = analysis.find(m))
        return position.winChance(found->score);
    const int seat = position.toMove();
    std::unique_ptr<IGame> next = position.clone();
    next->play(m);
    if (next->isOver())
        return resultFor(*next, seat);
    const Analysis reply = next->analyze(timeMs, stop);
    if (!reply.isValid())
        return -1.0;
    const double chance = next->winChance(reply.moves.front().score);
    return next->toMove() == seat ? chance : 1.0 - chance;
}

} // namespace

// ------------------------------------------------------------------ Coach

struct CoachJob {
    std::shared_ptr<const IGame> position;
    std::atomic<bool> stop { false };
    QSemaphore done;
    Analysis result; // valid once `done` has been released
    bool finished = false; // GUI thread only
    QElapsedTimer age;
};

Coach::Coach(GameSession* session, int seat, QObject* parent)
    : QObject(parent)
    , m_session(session)
    , m_seat(seat)
{
    connect(session, &GameSession::turnChanged, this, &Coach::follow);
    connect(session, &GameSession::positionReset, this, &Coach::follow);
    connect(session, &GameSession::finished, this, &Coach::follow);
}

Coach::~Coach()
{
    dropJob();
}

void Coach::dropJob()
{
    if (m_job)
        m_job->stop = true; // the worker keeps the job alive until it is done with it
    m_job.reset();
}

void Coach::setChance(double chance)
{
    if (std::abs(chance - m_chance) < 0.002)
        return;
    m_chance = chance;
    emit chanceChanged(chance);
}

void Coach::follow()
{
    dropJob();
    if (m_session->isOver()) {
        const int winner = m_session->resultWinner();
        setChance(m_session->resultStatus() == Status::Draw ? 0.5 : (winner == m_seat ? 1.0 : 0.0));
        return;
    }
    if (m_session->game().toMove() != m_seat)
        return; // the computer needs the processor now
    m_job = std::make_shared<CoachJob>();
    m_job->position = std::shared_ptr<const IGame>(m_session->game().clone());
    m_job->age.start();
    QPointer<Coach> self(this);
    QThreadPool::globalInstance()->start([self, job = m_job] {
        job->result = job->position->analyze(kWatchMs, &job->stop);
        job->done.release();
        QMetaObject::invokeMethod(qApp, [self, job] {
            if (!self || self->m_job != job)
                return;
            job->finished = true;
            if (job->result.isValid())
                self->setChance(job->position->winChance(job->result.moves.front().score));
        }, Qt::QueuedConnection);
    });
}

Coach::Verdict Coach::judge(const Move& m)
{
    Verdict v;
    if (!m_job || m_session->isOver() || m_session->game().toMove() != m_seat)
        return v;
    const std::shared_ptr<CoachJob> job = m_job;
    if (!job->finished) {
        // A very quick move: give the analysis its minimum, then take what it has.
        const int missing = kMinimumMs - int(job->age.elapsed());
        if (!(missing > 0 && job->done.tryAcquire(1, missing))) {
            job->stop = true;
            if (!job->done.tryAcquire(1, 500))
                return v;
        }
        job->done.release(); // it may be asked again
    }
    const Analysis& a = job->result;
    if (!a.isValid())
        return v;
    std::atomic<bool> stop { false };
    v.after = chanceAfter(*job->position, a, m, 200, &stop);
    if (v.after < 0.0)
        return v;
    v.known = true;
    v.best = a.moves.front().move;
    v.bestNotation = job->position->notation(v.best);
    v.before = job->position->winChance(a.moves.front().score);
    if (a.moves.size() > 1)
        v.onlyMove = v.before - job->position->winChance(a.moves[1].score) >= kOnlyMoveGap;
    return v;
}

QString Coach::replyTo(const Move& m) const
{
    std::unique_ptr<IGame> next = m_session->game().clone();
    if (!next->isLegal(m))
        return {};
    next->play(m);
    if (next->isOver() || next->toMove() == m_seat)
        return {};
    std::atomic<bool> stop { false };
    const Analysis a = next->analyze(160, &stop);
    return a.isValid() ? next->notation(a.moves.front().move) : QString();
}

// ------------------------------------------------------------------ GameReview

GameReview::GameReview(GameKind kind, const QList<Move>& moves, QObject* parent)
    : QObject(parent)
    , m_kind(kind)
    , m_stop(std::make_shared<std::atomic<bool>>(false))
{
    std::unique_ptr<IGame> game = createGame(kind);
    for (const Move& m : moves) {
        if (!game || game->isOver() || !game->isLegal(m))
            break;
        Item item;
        item.seat = game->toMove();
        item.move = m;
        item.notation = game->notation(m);
        m_items.push_back(item);
        m_positions.push_back(std::shared_ptr<IGame>(game->clone()));
        game->play(m);
    }
    m_curve.assign(m_items.size() + 1, -1.0);
    if (game && game->isOver())
        m_curve.back() = resultFor(*game, 0);
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() / 2, 1, 8));
}

GameReview::~GameReview()
{
    m_stop->store(true);
    m_pool.clear();
    m_pool.waitForDone();
}

void GameReview::start()
{
    const int count = int(m_items.size());
    if (count == 0) {
        emit finished();
        return;
    }
    // The whole review should be over within a few seconds, however long the game was.
    const int ms = std::clamp(9000 * m_pool.maxThreadCount() / count, 90, m_kind == GameKind::Chess ? 420 : 300);
    QPointer<GameReview> self(this);
    for (int i = 0; i < count; ++i) {
        m_pool.start([self, i, ms, move = m_items[size_t(i)].move, position = m_positions[size_t(i)], stop = m_stop] {
            if (stop->load())
                return;
            Analysis a = position->analyze(ms, stop.get());
            const double after = a.isValid() ? chanceAfter(*position, a, move, ms, stop.get()) : -1.0;
            if (stop->load())
                return;
            QMetaObject::invokeMethod(qApp, [self, i, after, a = std::move(a)] {
                if (self)
                    self->accept(i, a, after);
            }, Qt::QueuedConnection);
        });
    }
}

void GameReview::accept(int index, const Analysis& a, double after)
{
    Item& item = m_items[size_t(index)];
    const IGame& position = *m_positions[size_t(index)];
    ++m_done;
    if (a.isValid()) {
        item.best = a.moves.front().move;
        item.bestNotation = position.notation(item.best);
        item.before = position.winChance(a.moves.front().score);
        item.after = after >= 0.0 ? after : item.before;
        if (index + 1 == int(m_items.size()) && m_curve.back() >= 0.0) // the last move decided the game
            item.after = std::max(item.after, item.seat == 0 ? m_curve.back() : 1.0 - m_curve.back());
        item.after = std::min(item.after, item.before);
        m_curve[size_t(index)] = item.seat == 0 ? item.before : 1.0 - item.before;
        if (a.moves.size() == 1)
            item.grade = MoveGrade::Forced;
        else if (item.move == item.best)
            item.grade = MoveGrade::Best;
        else
            item.grade = gradeForLoss(item.before - item.after);
        if (m_kind == GameKind::Chess && openings::isBookMove(stateOf<ChessPosition>(position), item.move))
            item.grade = MoveGrade::Book;
    } else {
        item.grade = MoveGrade::Good; // nothing to say
        m_curve[size_t(index)] = 0.5;
        item.after = 0.5;
    }
    // A game that was given up has no result on the board: its curve ends with the last move.
    if (index + 1 == int(m_items.size()) && m_curve.back() < 0.0)
        m_curve.back() = item.seat == 0 ? item.after : 1.0 - item.after;
    reconsider(index - 1);
    reconsider(index);
    emit advanced();
    if (isFinished())
        emit finished();
}

// Looking one move further sometimes shows a forced win that the first look had missed.
void GameReview::reconsider(int index)
{
    if (index < 0 || index + 1 >= int(m_items.size()))
        return;
    Item& item = m_items[size_t(index)];
    if (item.grade == MoveGrade::None || item.grade == MoveGrade::Forced || item.grade == MoveGrade::Book ||
        m_items[size_t(index + 1)].grade == MoveGrade::None || item.move == item.best)
        return;
    const double next = item.seat == 0 ? m_curve[size_t(index + 1)] : 1.0 - m_curve[size_t(index + 1)];
    if (next < 0.07 && item.after > next + 0.25) {
        item.after = next;
        item.grade = gradeForLoss(item.before - item.after);
    }
}

double GameReview::chanceAt(int ply) const
{
    if (ply < 0 || ply >= int(m_curve.size()))
        return -1.0;
    const double here = m_curve[size_t(ply)];
    if (here < 0.0 || ply + 1 >= int(m_curve.size()))
        return here;
    const double next = m_curve[size_t(ply + 1)];
    // Being to move is worth a little in most games; real changes are larger than that.
    return next >= 0.0 && std::abs(next - here) < 0.2 ? (here + next) / 2.0 : here;
}

double GameReview::accuracy(int seat) const
{
    // The average over all moves of a curve that forgives small inaccuracies and punishes blunders.
    double sum = 0.0;
    int count = 0;
    for (const Item& item : m_items) {
        if (item.seat != seat || item.grade == MoveGrade::None || item.grade == MoveGrade::Forced)
            continue;
        const double loss = item.grade == MoveGrade::Book ? 0.0 : 100.0 * (item.before - item.after);
        sum += std::clamp(103.1668 * std::exp(-0.04354 * loss) - 3.1669, 0.0, 100.0);
        ++count;
    }
    return count > 0 ? sum / count : -1.0;
}

int GameReview::count(int seat, MoveGrade grade) const
{
    return int(std::count_if(m_items.begin(), m_items.end(), [&](const Item& i) { return i.seat == seat && i.grade == grade; }));
}

int GameReview::nextKeyMoment(int ply) const
{
    for (int i = std::max(0, ply); i < int(m_items.size()); ++i)
        if (m_items[size_t(i)].grade == MoveGrade::Mistake || m_items[size_t(i)].grade == MoveGrade::Blunder)
            return i + 1;
    return -1;
}

QString GameReview::comment(int index) const
{
    if (index < 0 || index >= int(m_items.size()))
        return {};
    const Item& item = m_items[size_t(index)];
    const QString played = inlineNotation(item.notation);
    const QString best = inlineNotation(item.bestNotation);
    const auto percent = [](double chance) { return int(std::lround(100.0 * chance)); };
    switch (item.grade) {
    case MoveGrade::None: return {};
    case MoveGrade::Forced: return QCoreApplication::translate("plota::GameReview", "%1: the only legal move.").arg(played);
    case MoveGrade::Book: return QCoreApplication::translate("plota::GameReview", "%1: a well-known opening move.").arg(played);
    case MoveGrade::Best: return QCoreApplication::translate("plota::GameReview", "%1: the best move.").arg(played);
    case MoveGrade::Good: return QCoreApplication::translate("plota::GameReview", "%1: a good move. %2 was just as fine.").arg(played, best);
    case MoveGrade::Inaccuracy: return QCoreApplication::translate("plota::GameReview", "%1: a small inaccuracy. %2 was a bit better.").arg(played, best);
    case MoveGrade::Mistake:
        return QCoreApplication::translate("plota::GameReview", "%1: a mistake. The chances drop from %3% to %4%. Better was %2.")
            .arg(played, best)
            .arg(percent(item.before))
            .arg(percent(item.after));
    case MoveGrade::Blunder:
        return QCoreApplication::translate("plota::GameReview", "%1: a blunder! The chances drop from %3% to %4%. Better was %2.")
            .arg(played, best)
            .arg(percent(item.before))
            .arg(percent(item.after));
    }
    return {};
}

} // namespace plota
