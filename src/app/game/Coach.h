#pragma once

#include "game/GameSession.h"

#include <QColor>
#include <QElapsedTimer>
#include <QObject>
#include <QThreadPool>

#include <memory>
#include <vector>

namespace plota {

// How good a move was, judged by the winning chances it cost.
enum class MoveGrade : uint8_t { None, Forced, Book, Best, Good, Inaccuracy, Mistake, Blunder };

MoveGrade gradeForLoss(double loss); // loss of winning chances, 0..1
QString gradeMark(MoveGrade grade);  // "??", "?", "?!", empty otherwise
QColor gradeColor(MoveGrade grade);
QString inlineNotation(const QString& notation); // keeps "Qh5+" in order inside a right-to-left sentence

struct CoachJob; // one position being analysed in the background

// Watches a game against the computer from the player's side: keeps an eye on the winning chances
// and can judge a move before it is played.
class Coach : public QObject {
    Q_OBJECT

public:
    struct Verdict {
        bool known = false;
        double before = 0.5;   // winning chances with the best move
        double after = 0.5;    // and with the move in question
        Move best;
        QString bestNotation;
        bool onlyMove = false; // every other move would have been clearly worse
        double loss() const { return std::max(0.0, before - after); }
    };

    Coach(GameSession* session, int seat, QObject* parent = nullptr);
    ~Coach() override;

    Verdict judge(const Move& m); // uses what the analysis of the position has found so far
    QString replyTo(const Move& m) const; // the answer to fear, in the notation of the game
    double chance() const { return m_chance; } // of the player's side, 0..1

signals:
    void chanceChanged(double chance);

private:
    void follow();
    void dropJob();
    void setChance(double chance);

    GameSession* m_session;
    int m_seat;
    double m_chance = 0.5;
    std::shared_ptr<CoachJob> m_job;
};

// Looks through a finished game in the background and grades every move.
class GameReview : public QObject {
    Q_OBJECT

public:
    struct Item {
        int seat = 0;
        Move move;
        Move best;
        QString notation;
        QString bestNotation;
        double before = 0.5; // chances of the player who moved, with the best move ...
        double after = 0.5;  // ... and after the move that was played
        MoveGrade grade = MoveGrade::None; // None = not looked at yet
    };

    GameReview(GameKind kind, const QList<Move>& moves, QObject* parent = nullptr);
    ~GameReview() override;

    void start();
    bool isFinished() const { return m_done == int(m_items.size()); }
    double progress() const { return m_items.empty() ? 1.0 : double(m_done) / double(m_items.size()); }
    const std::vector<Item>& items() const { return m_items; }
    // Winning chances of seat 0 before every move and at the end; -1 = not known yet.
    const std::vector<double>& curve() const { return m_curve; }
    double chanceAt(int ply) const; // the same for a display: without the flutter of whose turn it is
    double accuracy(int seat) const; // 0..100, -1 without any judged move
    int count(int seat, MoveGrade grade) const;
    int nextKeyMoment(int ply) const; // the next mistake or blunder after `ply` moves, -1 = none
    QString comment(int index) const;

signals:
    void advanced();
    void finished();

private:
    void accept(int index, const Analysis& analysis, double after);
    void reconsider(int index);

    GameKind m_kind;
    std::vector<Item> m_items;
    std::vector<double> m_curve;
    std::vector<std::shared_ptr<IGame>> m_positions;
    std::shared_ptr<std::atomic<bool>> m_stop;
    QThreadPool m_pool;
    int m_done = 0;
};

} // namespace plota
