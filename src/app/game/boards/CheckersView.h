#pragma once

#include "game/BoardView.h"

namespace plota {

class CheckersView : public BoardView {
    Q_OBJECT

public:
    explicit CheckersView(QWidget* parent = nullptr);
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
    QRectF squareRect(int sq) const;
    int squareAt(const QPointF& pos) const;
    void paintPiece(QPainter& p, const QPointF& c, qreal r, int piece, qreal alpha = 1.0) const;

    int m_selected = -1;
    int m_hover = -1;
    int m_capturedSq = -1;
    int m_capturedPiece = 0;
};

} // namespace plota
