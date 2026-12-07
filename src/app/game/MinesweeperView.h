#pragma once

#include <QElapsedTimer>
#include <QPixmap>
#include <QWidget>

#include <vector>

class QTimer;

namespace plota {

class Minesweeper;

// Animated Minesweeper field. Emits requests; the page applies them to the game and then
// tells the view what changed so it can animate (reveal ripple, flags, explosions).
class MinesweeperView : public QWidget {
    Q_OBJECT

public:
    explicit MinesweeperView(QWidget* parent = nullptr);

    void setGame(const Minesweeper* game); // not owned; resets animations
    void setFlagMode(bool on) { m_flagMode = on; }
    bool flagMode() const { return m_flagMode; }
    void setInteractive(bool on) { m_interactive = on; }

    void animateReveal(const std::vector<int>& cells, int origin);
    void animateFlag(int cell);
    void animateLoss();
    void animateWin();
    void showHint(int cell, int kind); // kind: 0 safe, 1 mine, 2 wrong flag, 3 best guess
    void clearHint();

    QPointF pointForCell(int cell) const; // widget coordinates of a cell centre (tests, demos)
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return { 260, 220 }; }

    static void paintMine(QPainter& p, const QPointF& c, qreal r, qreal alpha = 1.0);
    static void paintFlag(QPainter& p, const QRectF& cell, qreal scale = 1.0);
    static QColor numberColor(int n);

signals:
    void revealRequested(int cell);
    void flagRequested(int cell);
    void chordRequested(int cell);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    qreal cellSize() const;
    QRectF boardRect() const;
    QRectF cellRect(int cell) const;
    int cellAt(const QPointF& pos) const;
    qint64 now() const { return m_clock.elapsed(); }
    void kick(int durationMs); // keep animating for at least this long
    void rebuildTiles();
    void updateCell(int cell);

    const Minesweeper* m_game = nullptr;
    std::vector<qint64> m_revealAt; // animation start per cell, -1 = none
    std::vector<qint64> m_flagAt;
    std::vector<qint64> m_mineAt;   // loss cascade start per mine
    qint64 m_lossAt = -1;
    qint64 m_winAt = -1;
    qint64 m_animateUntil = 0;
    int m_hover = -1;
    int m_pressed = -1;
    bool m_chordPress = false;
    bool m_flagMode = false;
    bool m_interactive = true;
    bool m_longPressFired = false;
    int m_hintCell = -1;
    int m_hintKind = 0;
    qint64 m_hintAt = 0;
    QTimer* m_timer = nullptr;
    QTimer* m_longPress = nullptr;
    QElapsedTimer m_clock;
    QPixmap m_tile;
    QPixmap m_tileHover;
    QPixmap m_tilePressed;
    qreal m_tileSize = 0;
};

} // namespace plota
