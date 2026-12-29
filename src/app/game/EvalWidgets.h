#pragma once

#include "game/Coach.h"

#include <QWidget>

class QVariantAnimation;

namespace plota {

// A slim bar next to the board: whose colour fills more of it is ahead.
class EvalBar : public QWidget {
    Q_OBJECT

public:
    explicit EvalBar(QWidget* parent = nullptr);
    void setSides(const QColor& bottom, const QColor& top);
    void setChance(double chance); // of the side at the bottom, 0..1
    double chance() const { return m_chance; }

    QSize sizeHint() const override { return { 26, 300 }; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QColor m_bottom;
    QColor m_top;
    double m_chance = 0.5;
    qreal m_shown = 0.5;
    QVariantAnimation* m_anim = nullptr;
};

// The story of a finished game: winning chances over time, with a dot on every serious mistake.
// Click anywhere to jump to that moment.
class EvalGraph : public QWidget {
    Q_OBJECT

public:
    explicit EvalGraph(QWidget* parent = nullptr);
    void setReview(const GameReview* review, int bottomSeat); // not owned; call refresh() when it advances
    void refresh() { update(); }
    void setCurrent(int ply); // number of moves played
    void setColor(const QColor& color) { m_color = color; }

    QSize sizeHint() const override { return { 500, 92 }; }
    QSize minimumSizeHint() const override { return { 200, 92 }; }

signals:
    void plyChosen(int ply);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    QRectF plot() const;
    int plyAt(qreal x) const;

    const GameReview* m_review = nullptr;
    int m_seat = 0;
    int m_current = 0;
    QColor m_color;
};

} // namespace plota
