#include "EvalWidgets.h"

#include "AppContext.h"
#include "Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>

#include <algorithm>
#include <cmath>

namespace plota {

// ------------------------------------------------------------------ EvalBar

EvalBar::EvalBar(QWidget* parent)
    : QWidget(parent)
    , m_bottom(theme::kAccent)
    , m_top(theme::kTextDim)
    , m_anim(new QVariantAnimation(this))
{
    setFixedWidth(26);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    m_anim->setEasingCurve(QEasingCurve::InOutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_shown = v.toReal();
        update();
    });
}

void EvalBar::setSides(const QColor& bottom, const QColor& top)
{
    m_bottom = bottom;
    m_top = top;
    update();
}

void EvalBar::setChance(double chance)
{
    m_chance = std::clamp(chance, 0.0, 1.0);
    setToolTip(tr("Your winning chances: %1%").arg(int(std::lround(100 * m_chance))));
    m_anim->stop();
    const qreal speed = isVisible() ? app().animationFactor() : 0.0;
    if (speed <= 0) {
        m_shown = m_chance;
        update();
        return;
    }
    m_anim->setDuration(int(500 * speed));
    m_anim->setStartValue(m_shown);
    m_anim->setEndValue(m_chance);
    m_anim->start();
}

void EvalBar::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF bar(width() / 2.0 - 7, 10, 14, height() - 20);
    QPainterPath outline;
    outline.addRoundedRect(bar, 7, 7);
    p.save();
    p.setClipPath(outline);
    p.fillRect(bar, theme::mix(m_top, QColor(0x10, 0x16, 0x2A), 0.45));
    const qreal split = bar.bottom() - bar.height() * std::clamp(m_shown, 0.02, 0.98);
    QLinearGradient g(QPointF(0, split), bar.bottomLeft());
    g.setColorAt(0, m_bottom.lighter(112));
    g.setColorAt(1, m_bottom);
    p.fillRect(QRectF(bar.left(), split, bar.width(), bar.bottom() - split), g);
    p.restore();
    p.setPen(QPen(QColor(255, 255, 255, 60), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(outline);
    // The middle: an even game.
    p.setPen(QPen(QColor(255, 255, 255, 150), 1.4));
    p.drawLine(QPointF(bar.left() - 3, bar.center().y()), QPointF(bar.right() + 3, bar.center().y()));
}

// ------------------------------------------------------------------ EvalGraph

EvalGraph::EvalGraph(QWidget* parent)
    : QWidget(parent)
    , m_color(theme::kAccent)
{
    setFixedHeight(92);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
}

void EvalGraph::setReview(const GameReview* review, int bottomSeat)
{
    m_review = review;
    m_seat = bottomSeat;
    update();
}

void EvalGraph::setCurrent(int ply)
{
    if (ply == m_current)
        return;
    m_current = ply;
    update();
}

QRectF EvalGraph::plot() const
{
    return QRectF(rect()).adjusted(14, 10, -14, -10);
}

int EvalGraph::plyAt(qreal x) const
{
    if (!m_review || m_review->items().empty())
        return 0;
    const QRectF r = plot();
    const int last = int(m_review->items().size());
    return std::clamp(int(std::lround((x - r.left()) / r.width() * last)), 0, last);
}

void EvalGraph::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(255, 255, 255, 18), 1));
    p.setBrush(QColor(8, 12, 24, 110));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
    if (!m_review || m_review->items().empty())
        return;
    const QRectF r = plot();
    const int last = int(m_review->items().size());
    const auto x = [&](int ply) { return r.left() + r.width() * ply / std::max(1, last); };
    const auto y = [&](double chance) { return r.bottom() - r.height() * (m_seat == 0 ? chance : 1.0 - chance); };

    p.setPen(QPen(QColor(255, 255, 255, 34), 1, Qt::DashLine));
    p.drawLine(QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()));

    // The curve joins the positions that have been looked at so far.
    QPolygonF line;
    for (int i = 0; i <= last; ++i)
        if (m_review->chanceAt(i) >= 0.0)
            line << QPointF(x(i), y(m_review->chanceAt(i)));
    if (line.size() >= 2) {
        QPainterPath area(QPointF(line.first().x(), r.bottom()));
        for (const QPointF& pt : line)
            area.lineTo(pt);
        area.lineTo(QPointF(line.last().x(), r.bottom()));
        area.closeSubpath();
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, theme::withAlpha(m_color, 120));
        g.setColorAt(1, theme::withAlpha(m_color, 24));
        p.fillPath(area, g);
        p.setPen(QPen(m_color.lighter(115), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(line);
    }
    for (int i = 0; i < last; ++i) {
        const GameReview::Item& item = m_review->items()[size_t(i)];
        const double known = m_review->chanceAt(i + 1);
        const double after = known >= 0.0 ? known : (item.seat == 0 ? item.after : 1.0 - item.after);
        if (item.grade != MoveGrade::Mistake && item.grade != MoveGrade::Blunder)
            continue;
        p.setPen(QPen(QColor(8, 12, 24), 1.4));
        p.setBrush(gradeColor(item.grade));
        p.drawEllipse(QPointF(x(i + 1), y(after)), 4.2, 4.2);
    }
    // Where the board stands now.
    const int current = std::clamp(m_current, 0, last);
    p.setPen(QPen(QColor(255, 255, 255, 170), 1.4));
    p.drawLine(QPointF(x(current), r.top() - 3), QPointF(x(current), r.bottom() + 3));

    if (!m_review->isFinished()) {
        p.setFont(theme::font(9, QFont::DemiBold));
        p.setPen(theme::kTextDim);
        p.drawText(r, Qt::AlignCenter, tr("Looking through the game... %1%").arg(int(100 * m_review->progress())));
    }
}

void EvalGraph::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
        emit plyChosen(plyAt(event->position().x()));
}

void EvalGraph::mouseMoveEvent(QMouseEvent* event)
{
    if (event->buttons() & Qt::LeftButton) {
        const int ply = plyAt(event->position().x());
        if (ply != m_current)
            emit plyChosen(ply);
    }
}

} // namespace plota
