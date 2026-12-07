#pragma once

#include "game/BoardView.h"

#include <QPainterPath>

namespace plota {

class ChessView : public BoardView {
    Q_OBJECT

public:
    explicit ChessView(QWidget* parent = nullptr);
    QPointF pointForMove(const Move& m, bool origin) const override;

    // Draws a chess piece glyph (type 1..6, white/black) centred at c, fitting a square of size s.
    static void paintPiece(QPainter& p, const QPointF& c, qreal s, int type, bool white, qreal alpha = 1.0);

protected:
    void onMove(const Move& m, int seat, const IGame& before) override;
    void onReset() override;
    Sfx moveSound(const Move& m, const IGame& before) const override;
    void paintStatic(QPainter& p, const QRectF& board) override;
    void paintBoard(QPainter& p) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;

private:
    QRectF grid() const;
    QRectF squareRect(int sq) const;
    int squareAt(const QPointF& pos) const;
    bool isOwnPiece(int sq) const;
    bool tryMove(int from, int to);
    QRectF promoRect(int index) const;

    int m_selected = -1;
    int m_hover = -1;
    bool m_pressed = false;
    bool m_dragging = false;
    QPointF m_pressPos;
    QPointF m_dragPos;
    int m_promoFrom = -1;
    int m_promoTo = -1;

    int m_animFrom = -1, m_animTo = -1, m_animPiece = 0;
    int m_capSq = -1, m_capPiece = 0;
    int m_rookFrom = -1, m_rookTo = -1, m_rookPiece = 0;
};

} // namespace plota
