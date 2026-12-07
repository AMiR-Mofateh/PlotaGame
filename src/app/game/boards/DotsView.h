#pragma once

#include "game/BoardView.h"

#include <array>

namespace plota {

class DotsView : public BoardView {
    Q_OBJECT

public:
    explicit DotsView(QWidget* parent = nullptr);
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
    qreal step() const;
    QPointF dot(int row, int col) const;
    void edgeEnds(int edge, QPointF& a, QPointF& b) const;
    int edgeAt(const QPointF& pos) const;
    void rebuildOwners();

    std::array<int8_t, 60> m_edgeOwner {};
    std::array<bool, 25> m_newBox {};
    int m_hover = -1;
};

} // namespace plota
