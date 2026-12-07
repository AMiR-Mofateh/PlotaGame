#pragma once

#include "game/BoardView.h"
#include "games/Mancala.h"

#include <vector>

namespace plota {

class MancalaView : public BoardView {
    Q_OBJECT

public:
    explicit MancalaView(QWidget* parent = nullptr);
    QPointF pointForMove(const Move& m, bool origin) const override;

protected:
    qreal boardAspect() const override { return 2.3; }
    void onMove(const Move& m, int seat, const IGame& before) override;
    void onReset() override;
    Sfx moveSound(const Move& m, const IGame& before) const override;
    void paintStatic(QPainter& p, const QRectF& board) override;
    void paintBoard(QPainter& p) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;

private:
    QRectF pitRect(int pit) const;
    int pitAt(const QPointF& pos) const;
    void paintSeeds(QPainter& p, int pit, int count) const;
    QPointF seedPos(int pit, int index, int count) const;

    Mancala m_before;
    std::vector<int> m_path;
    int m_source = -1;
    int m_hover = -1;
};

} // namespace plota
