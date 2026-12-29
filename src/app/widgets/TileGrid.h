#pragma once

#include <QWidget>

#include <functional>

namespace plota {

// A row, column or grid of clickable tiles: levels, stages, days, colour themes. What a tile looks
// like is up to the page; the grid takes care of layout, mirroring, hovering and clicks.
class TileGrid : public QWidget {
    Q_OBJECT

public:
    struct Tile {
        int index = 0;
        QRectF rect;
        bool current = false;
        bool hovered = false;
        bool enabled = true;
    };

    TileGrid(int columns, int tileHeight, int spacing, QWidget* parent = nullptr);

    void setCount(int count);
    int count() const { return m_count; }
    void setCurrent(int index); // -1 = none
    int current() const { return m_current; }
    void setPainter(std::function<void(QPainter&, const Tile&)> painter) { m_painter = std::move(painter); }
    void setEnabledTest(std::function<bool(int)> test) { m_enabled = std::move(test); }
    void setToolTips(std::function<QString(int)> text) { m_toolTip = std::move(text); }
    QRectF tileRect(int index) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    // The usual look of a tile: a rounded card that reacts to the mouse and marks the current one.
    static void paintBase(QPainter& p, const Tile& tile, const QColor& accent, qreal radius = 11);

signals:
    void chosen(int index);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    int indexAt(const QPointF& pos) const;
    bool isTileEnabled(int index) const { return !m_enabled || m_enabled(index); }

    int m_columns;
    int m_tileHeight;
    int m_spacing;
    int m_count = 0;
    int m_current = -1;
    int m_hover = -1;
    int m_pressed = -1;
    std::function<void(QPainter&, const Tile&)> m_painter;
    std::function<bool(int)> m_enabled;
    std::function<QString(int)> m_toolTip;
};

} // namespace plota
