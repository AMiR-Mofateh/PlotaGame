#pragma once

#include <QColor>
#include <QWidget>

class QVariantAnimation;

namespace plota {

// The line above the field: mines left, lives, what to do next, the time to beat and the clock,
// with a progress bar underneath.
class MinesweeperHud : public QWidget {
    Q_OBJECT

public:
    struct State {
        int minesLeft = 0;
        int lives = 1; // hearts are only shown when there is more than one
        int livesLeft = 1;
        qreal progress = 0.0; // share of the safe tiles that are open
        QString status;
        QColor accent;
        QString time;
        QString par; // the time to beat, empty = none
        bool parMissed = false;
    };

    explicit MinesweeperHud(QWidget* parent = nullptr);
    void setState(const State& state);
    const State& state() const { return m_state; }

    QSize sizeHint() const override { return { 600, 54 }; }
    QSize minimumSizeHint() const override { return { 300, 54 }; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    State m_state;
    qreal m_shownProgress = 0.0;
    qreal m_heartFx = 1.0; // 0..1 while a lost heart breaks
    QVariantAnimation* m_progressAnim = nullptr;
    QVariantAnimation* m_heartAnim = nullptr;
};

} // namespace plota
