#pragma once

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
    QString leaveText;     // "Back to games" / "Back to lobby"
    QList<GameOverStat> stats; // replaces the default moves / duration / rating tiles when set
    bool showReview = true;
};

class GameOverOverlay : public Overlay {
    Q_OBJECT

public:
    GameOverOverlay(QWidget* host, const GameOverInfo& info);

signals:
    void playAgain();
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
