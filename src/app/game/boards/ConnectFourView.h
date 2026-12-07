#pragma once

#include "game/BoardView.h"

namespace plota {

class ConnectFourView : public BoardView {
    Q_OBJECT

public:
    explicit ConnectFourView(QWidget* parent = nullptr);
    QPointF pointForMove(const Move& m, bool origin) const override;

protected:
    void onMove(const Move& m, int seat, const IGame& before) override;
    void onReset() override;
    Sfx moveSound(const Move& m, const IGame& before) const override;
    void paintStatic(QPainter& p, const QRectF& board) override;
    void paintBoard(QPainter& p) override;
    void resizeEvent(QResizeEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;

private:
    qreal cell() const;
    QRectF frame() const;
    QPointF holeCenter(int row, int col) const;
    int columnAt(const QPointF& pos) const;
    void updateAmbient(bool on);

    QPixmap m_overlay;
    int m_hoverCol = -1;
    int m_animRow = -1;
    int m_animCol = -1;
    bool m_ambientOn = false;
};

} // namespace plota
