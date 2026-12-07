#pragma once

#include "game/BoardView.h"

namespace plota {

class GomokuView : public BoardView {
    Q_OBJECT

public:
    explicit GomokuView(QWidget* parent = nullptr);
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
    qreal step() const;
    QPointF origin() const;
    QPointF point(int cell) const;
    int cellAt(const QPointF& pos) const;
    void updateAmbient(bool on);

    int m_hover = -1;
    int m_animCell = -1;
    bool m_ambientOn = false;
};

} // namespace plota
