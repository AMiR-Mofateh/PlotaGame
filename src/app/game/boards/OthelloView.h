#pragma once

#include "game/BoardView.h"

#include <array>

namespace plota {

class OthelloView : public BoardView {
    Q_OBJECT

public:
    explicit OthelloView(QWidget* parent = nullptr);
    QPointF pointForMove(const Move& m, bool origin) const override;

protected:
    void onMove(const Move& m, int seat, const IGame& before) override;
    void onReset() override;
    Sfx moveSound(const Move& m, const IGame& before) const override;
    void paintStatic(QPainter& p, const QRectF& board) override;
    void paintBoard(QPainter& p) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;

private:
    QRectF grid() const;
    QPointF center(int sq) const;
    int squareAt(const QPointF& pos) const;

    int m_hover = -1;
    int m_placed = -1;
    std::array<qreal, 64> m_flipDelay {}; // < 0 = not flipping
};

} // namespace plota
