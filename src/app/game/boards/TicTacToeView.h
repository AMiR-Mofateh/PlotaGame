#pragma once

#include "game/BoardView.h"

namespace plota {

class TicTacToeView : public BoardView {
    Q_OBJECT

public:
    explicit TicTacToeView(QWidget* parent = nullptr);
    QPointF pointForMove(const Move& m, bool origin) const override;

protected:
    void onMove(const Move& m, int seat, const IGame& before) override;
    void onReset() override;
    void paintStatic(QPainter& p, const QRectF& board) override;
    void paintBoard(QPainter& p) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;

private:
    QRectF cellRect(int cell) const;
    int cellAt(const QPointF& pos) const;
    void paintMark(QPainter& p, int cell, int owner, qreal progress, qreal alpha) const;

    int m_hover = -1;
    int m_animCell = -1;
    bool m_winPulse = false;
};

} // namespace plota
