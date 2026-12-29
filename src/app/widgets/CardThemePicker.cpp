#include "CardThemePicker.h"

#include "Theme.h"
#include "games/Spades.h"
#include "widgets/CardArt.h"

#include <QMouseEvent>
#include <QPainter>

#include <algorithm>

namespace plota {

namespace {

constexpr qreal kSlotWidth = 128;
constexpr qreal kSlotHeight = 118;
constexpr qreal kGap = 10;

} // namespace

CardThemePicker::CardThemePicker(QWidget* parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    m_theme = cardart::theme();
}

QSize CardThemePicker::sizeHint() const
{
    return QSize(int(cardart::kThemeCount * (kSlotWidth + kGap) - kGap), int(kSlotHeight));
}

void CardThemePicker::setTheme(int theme)
{
    m_theme = std::clamp(theme, 0, cardart::kThemeCount - 1);
    update();
}

QRectF CardThemePicker::slot(int theme) const
{
    // The slots shrink a little when the dialog is narrower than all of them side by side.
    const qreal width = std::min(kSlotWidth, (this->width() - (cardart::kThemeCount - 1) * kGap) / cardart::kThemeCount);
    const int position = layoutDirection() == Qt::RightToLeft ? cardart::kThemeCount - 1 - theme : theme;
    return QRectF(position * (width + kGap), 0, width, kSlotHeight);
}

int CardThemePicker::themeAt(const QPointF& pos) const
{
    for (int t = 0; t < cardart::kThemeCount; ++t)
        if (slot(t).contains(pos))
            return t;
    return -1;
}

void CardThemePicker::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    for (int t = 0; t < cardart::kThemeCount; ++t) {
        const QRectF r = slot(t);
        const bool selected = t == m_theme;
        p.setPen(QPen(selected ? theme::kAccent : QColor(255, 255, 255, t == m_hover ? 60 : 22), selected ? 2.0 : 1.0));
        p.setBrush(selected ? theme::withAlpha(theme::kAccent, 26) : QColor(255, 255, 255, t == m_hover ? 14 : 6));
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 12, 12);
        // A small fan: back, king and ace.
        const qreal h = 62;
        const qreal w = h / 1.42;
        const QPointF base(r.center().x(), r.top() + 44);
        const struct {
            int card;
            qreal angle;
            qreal dx;
        } fan[] = { { -1, -14, -w * 0.62 }, { cards::cardOf(cards::kHearts, 11), 0, 0 }, { cards::cardOf(cards::kSpades, 12), 14, w * 0.62 } };
        for (const auto& c : fan) {
            p.save();
            p.translate(base + QPointF(c.dx, 0));
            p.rotate(c.angle);
            const QRectF card(-w / 2, -h / 2, w, h);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 70));
            p.drawRoundedRect(card.translated(1, 2), cardart::cornerRadius(card), cardart::cornerRadius(card));
            if (c.card < 0)
                cardart::paintBack(p, card, t);
            else
                cardart::paintFace(p, card, c.card, t);
            p.restore();
        }
        p.setPen(selected ? theme::kAccent : theme::kTextDim);
        p.setFont(theme::font(9, selected ? QFont::Bold : QFont::Medium));
        p.drawText(QRectF(r.left(), r.bottom() - 26, r.width(), 22), Qt::AlignCenter, cardart::themeName(t));
    }
}

void CardThemePicker::mouseMoveEvent(QMouseEvent* event)
{
    const int hover = themeAt(event->position());
    if (hover != m_hover) {
        m_hover = hover;
        update();
    }
}

void CardThemePicker::mousePressEvent(QMouseEvent* event)
{
    const int t = themeAt(event->position());
    if (t < 0 || event->button() != Qt::LeftButton)
        return;
    m_theme = t;
    update();
    emit themeChosen(t);
}

void CardThemePicker::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    m_hover = -1;
    update();
}

} // namespace plota
