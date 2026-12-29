#include "TileGrid.h"

#include "AppContext.h"
#include "Theme.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>

namespace plota {

TileGrid::TileGrid(int columns, int tileHeight, int spacing, QWidget* parent)
    : QWidget(parent)
    , m_columns(std::max(1, columns))
    , m_tileHeight(tileHeight)
    , m_spacing(spacing)
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void TileGrid::setCount(int count)
{
    if (count == m_count)
        return;
    m_count = count;
    m_hover = -1;
    m_pressed = -1;
    updateGeometry();
    update();
}

void TileGrid::setCurrent(int index)
{
    if (index == m_current)
        return;
    m_current = index;
    update();
}

QSize TileGrid::sizeHint() const
{
    const int rows = (m_count + m_columns - 1) / m_columns;
    return { m_columns * 48, std::max(0, rows * (m_tileHeight + m_spacing) - m_spacing) };
}

QSize TileGrid::minimumSizeHint() const
{
    return { m_columns * 30, sizeHint().height() };
}

QRectF TileGrid::tileRect(int index) const
{
    const qreal w = (width() - qreal(m_spacing) * (m_columns - 1)) / m_columns;
    int column = index % m_columns;
    if (isRightToLeft())
        column = m_columns - 1 - column;
    return QRectF(column * (w + m_spacing), (index / m_columns) * (m_tileHeight + m_spacing), w, m_tileHeight);
}

int TileGrid::indexAt(const QPointF& pos) const
{
    for (int i = 0; i < m_count; ++i)
        if (tileRect(i).contains(pos))
            return i;
    return -1;
}

void TileGrid::paintBase(QPainter& p, const Tile& tile, const QColor& accent, qreal radius)
{
    const QRectF r = tile.rect.adjusted(0.75, 0.75, -0.75, -0.75);
    if (tile.current) {
        p.setPen(QPen(theme::withAlpha(accent, 220), 1.5));
        p.setBrush(theme::withAlpha(accent, 44));
    } else {
        p.setPen(QPen(QColor(255, 255, 255, tile.hovered ? 46 : 18), 1));
        p.setBrush(QColor(255, 255, 255, tile.enabled ? (tile.hovered ? 24 : 11) : 5));
    }
    p.drawRoundedRect(r, radius, radius);
}

bool TileGrid::event(QEvent* event)
{
    if (event->type() == QEvent::ToolTip && m_toolTip) {
        auto* help = static_cast<QHelpEvent*>(event);
        const int index = indexAt(help->pos());
        const QString text = index >= 0 ? m_toolTip(index) : QString();
        if (text.isEmpty())
            QToolTip::hideText();
        else
            QToolTip::showText(help->globalPos(), text, this, tileRect(index).toAlignedRect());
        return true;
    }
    return QWidget::event(event);
}

void TileGrid::paintEvent(QPaintEvent* event)
{
    if (!m_painter)
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < m_count; ++i) {
        const QRectF r = tileRect(i);
        if (!r.toAlignedRect().adjusted(-1, -1, 1, 1).intersects(event->rect()))
            continue;
        p.save();
        m_painter(p, Tile { i, r, i == m_current, i == m_hover && isTileEnabled(i), isTileEnabled(i) });
        p.restore();
    }
}

void TileGrid::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
        m_pressed = indexAt(event->position());
}

void TileGrid::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const int index = indexAt(event->position());
    const bool click = index >= 0 && index == m_pressed && isTileEnabled(index);
    m_pressed = -1;
    if (click) {
        app().play(Sfx::Click);
        emit chosen(index);
    }
}

void TileGrid::mouseMoveEvent(QMouseEvent* event)
{
    const int index = indexAt(event->position());
    if (index == m_hover)
        return;
    m_hover = index;
    setCursor(index >= 0 && isTileEnabled(index) ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void TileGrid::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

} // namespace plota
