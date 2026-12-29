#pragma once

#include "game/BoardView.h"

namespace plota {

// Ultimate Tic-Tac-Toe: nine small boards. The boards the player may use glow, finished boards
// are covered by a large mark, and hovering a cell shows which board it sends the opponent to.
class UltimateView : public BoardView {
    Q_OBJECT

public:
    explicit UltimateView(QWidget* parent = nullptr);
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
    QRectF boardFrame(int board) const;
    QRectF cellRect(int index) const;
    int cellAt(const QPointF& pos) const;

    int m_hover = -1;
    int m_animCell = -1;
    int m_animBoard = -1; // small board decided by the last move
};

} // namespace plota
