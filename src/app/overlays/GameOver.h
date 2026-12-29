#pragma once

#include "Icons.h"
#include "widgets/Effects.h"

namespace plota {

class GameSession;

struct GameOverStat {
    QString caption;
    QString value;
    QColor color;
};

struct GameOverInfo {
    QString title;
    QString subtitle;
    QColor accent;
    bool celebrate = false;
    int moves = 0;
    int durationSec = 0;
    int ratingDelta = 0;
    bool rated = false;
    QString primaryText;   // "Play again" / "Rematch"
    icons::Icon primaryIcon = icons::Icon::Restart;
    QString extraText;     // a second suggestion ("Second chance", "One level up"), empty = none
    icons::Icon extraIcon = icons::Icon::Spark;
    QString reviewText;    // "Review game" unless set
    icons::Icon reviewIcon = icons::Icon::Play;
    QString leaveText;     // "Back to games" / "Back to lobby"
    QString note;          // a line of explanation or advice under the subtitle
    int stars = -1;        // 0..3 collected stars, -1 = no stars here
    QList<GameOverStat> stats; // replaces the default moves / duration / rating tiles when set
    bool showReview = true;
};

// After a game against the computer: a word about a level that was beaten for the first time and,
// after a clear run, the suggestion to try another one. Returns that level, or -1.
int addLevelAdvice(GameOverInfo& info, const QString& game, int level, bool newBadge);

class GameOverOverlay : public Overlay {
    Q_OBJECT

public:
    GameOverOverlay(QWidget* host, const GameOverInfo& info);

signals:
    void playAgain();
    void extra();
    void review();
    void leave();
};

// Falling confetti particles drawn over the whole host for a few seconds.
class Confetti : public QWidget {
    Q_OBJECT

public:
    static void burst(QWidget* host);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    explicit Confetti(QWidget* host);
    struct Particle {
        QPointF pos;
        QPointF vel;
        qreal angle;
        qreal spin;
        QColor color;
        qreal size;
    };
    QList<Particle> m_particles;
    qreal m_age = 0;
};

} // namespace plota
