#include "CardArt.h"

#include "Theme.h"
#include "games/Spades.h"

#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>
#include <QTransform>

#include <algorithm>
#include <cmath>

namespace plota::cardart {

namespace {

QPainterPath unitSuit(int suit)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    switch (suit) {
    case cards::kDiamonds:
        path.moveTo(0.5, 0.0);
        path.quadTo(0.64, 0.30, 0.92, 0.5);
        path.quadTo(0.64, 0.70, 0.5, 1.0);
        path.quadTo(0.36, 0.70, 0.08, 0.5);
        path.quadTo(0.36, 0.30, 0.5, 0.0);
        break;
    case cards::kHearts:
        path.moveTo(0.5, 0.97);
        path.cubicTo(0.18, 0.72, 0.0, 0.52, 0.0, 0.30);
        path.cubicTo(0.0, 0.12, 0.14, 0.02, 0.28, 0.02);
        path.cubicTo(0.40, 0.02, 0.47, 0.10, 0.5, 0.21);
        path.cubicTo(0.53, 0.10, 0.60, 0.02, 0.72, 0.02);
        path.cubicTo(0.86, 0.02, 1.0, 0.12, 1.0, 0.30);
        path.cubicTo(1.0, 0.52, 0.82, 0.72, 0.5, 0.97);
        break;
    case cards::kSpades:
        path.moveTo(0.5, 0.0);
        path.cubicTo(0.80, 0.26, 1.0, 0.42, 1.0, 0.60);
        path.cubicTo(1.0, 0.76, 0.88, 0.85, 0.74, 0.85);
        path.cubicTo(0.64, 0.85, 0.57, 0.80, 0.53, 0.73);
        path.cubicTo(0.55, 0.86, 0.60, 0.94, 0.70, 1.0);
        path.lineTo(0.30, 1.0);
        path.cubicTo(0.40, 0.94, 0.45, 0.86, 0.47, 0.73);
        path.cubicTo(0.43, 0.80, 0.36, 0.85, 0.26, 0.85);
        path.cubicTo(0.12, 0.85, 0.0, 0.76, 0.0, 0.60);
        path.cubicTo(0.0, 0.42, 0.20, 0.26, 0.5, 0.0);
        break;
    default: // clubs
        path.addEllipse(QPointF(0.5, 0.26), 0.225, 0.225);
        path.addEllipse(QPointF(0.255, 0.585), 0.225, 0.225);
        path.addEllipse(QPointF(0.745, 0.585), 0.225, 0.225);
        path.addEllipse(QPointF(0.5, 0.52), 0.14, 0.14);
        path.moveTo(0.47, 0.58);
        path.cubicTo(0.46, 0.82, 0.40, 0.94, 0.30, 1.0);
        path.lineTo(0.70, 1.0);
        path.cubicTo(0.60, 0.94, 0.54, 0.82, 0.53, 0.58);
        path.closeSubpath();
        break;
    }
    return path;
}

QFont indexFont(qreal height, int weight)
{
    QFont f = theme::font(10, weight);
    f.setPixelSize(std::max(6, int(height)));
    return f;
}

} // namespace

qreal cornerRadius(const QRectF& rect)
{
    return std::max(2.0, rect.width() * 0.085);
}

QPainterPath suitPath(int suit, const QRectF& box)
{
    const qreal side = std::min(box.width(), box.height());
    QTransform t;
    t.translate(box.center().x() - side / 2, box.center().y() - side / 2);
    t.scale(side, side);
    return t.map(unitSuit(suit));
}

QColor suitColor(int suit)
{
    return (suit == cards::kHearts || suit == cards::kDiamonds) ? QColor(0xDC, 0x26, 0x40) : QColor(0x16, 0x1B, 0x2E);
}

void paintFace(QPainter& p, const QRectF& rect, int card)
{
    using namespace cards;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = rect.width();
    const qreal h = rect.height();
    const qreal radius = cornerRadius(rect);
    QLinearGradient bg(rect.topLeft(), rect.bottomLeft());
    bg.setColorAt(0, QColor(0xFF, 0xFF, 0xFF));
    bg.setColorAt(1, QColor(0xEE, 0xF1, 0xF6));
    p.setPen(QPen(QColor(0xC8, 0xCE, 0xD9), std::max(1.0, w * 0.012)));
    p.setBrush(bg);
    p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);

    const int suit = suitOf(card);
    const int rank = rankOf(card);
    const QColor ink = suitColor(suit);
    const QString label = rankName(rank);

    // Corner indices (top-left and, rotated, bottom-right).
    auto drawIndex = [&](bool flipped) {
        p.save();
        if (flipped) {
            p.translate(rect.center());
            p.rotate(180);
            p.translate(-rect.center());
        }
        const qreal ix = rect.left() + w * 0.07;
        const qreal iy = rect.top() + h * 0.045;
        const QRectF textBox(ix - w * 0.04, iy, w * 0.26, h * 0.17);
        p.setPen(ink);
        p.setFont(indexFont(h * (label.size() > 1 ? 0.135 : 0.15), QFont::Black));
        p.drawText(textBox, Qt::AlignHCenter | Qt::AlignTop, label);
        const qreal s = w * 0.15;
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawPath(suitPath(suit, QRectF(textBox.center().x() - s / 2, iy + h * 0.165, s, s)));
        p.restore();
    };
    drawIndex(false);
    drawIndex(true);

    // Centre artwork.
    const QRectF inner(rect.left() + w * 0.2, rect.top() + h * 0.2, w * 0.6, h * 0.6);
    p.setPen(Qt::NoPen);
    if (rank >= 9 && rank <= 11) {
        // Court cards: tinted panel with the letter and a crown of suit symbols.
        QColor tint = ink;
        tint.setAlpha(28);
        p.setBrush(tint);
        p.drawRoundedRect(inner, radius * 0.8, radius * 0.8);
        QColor frame = ink;
        frame.setAlpha(90);
        p.setPen(QPen(frame, std::max(1.0, w * 0.014)));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(inner.adjusted(w * 0.03, w * 0.03, -w * 0.03, -w * 0.03), radius * 0.6, radius * 0.6);
        p.setPen(ink);
        p.setFont(indexFont(h * 0.3, QFont::Black));
        p.drawText(inner.adjusted(0, h * 0.04, 0, 0), Qt::AlignCenter, label);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        const qreal s = w * 0.13;
        for (int i = -1; i <= 1; ++i)
            p.drawPath(suitPath(suit, QRectF(inner.center().x() - s / 2 + i * s * 1.15, inner.top() + h * 0.05, s, s)));
    } else if (rank == 12) {
        const qreal s = w * 0.56;
        if (suit == kSpades) {
            QColor ring = theme::kAccent2;
            ring.setAlpha(110);
            p.setPen(QPen(ring, std::max(1.0, w * 0.02)));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(rect.center(), s * 0.62, s * 0.62);
            p.setPen(Qt::NoPen);
        }
        p.setBrush(ink);
        p.drawPath(suitPath(suit, QRectF(rect.center().x() - s / 2, rect.center().y() - s / 2, s, s)));
    } else {
        const qreal s = w * 0.42;
        p.setBrush(ink);
        p.drawPath(suitPath(suit, QRectF(rect.center().x() - s / 2, rect.center().y() - s / 2, s, s)));
    }
    p.restore();
}

void paintBack(QPainter& p, const QRectF& rect)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = rect.width();
    const qreal radius = cornerRadius(rect);
    p.setPen(QPen(QColor(255, 255, 255, 230), std::max(1.0, w * 0.035)));
    QLinearGradient bg(rect.topLeft(), rect.bottomRight());
    bg.setColorAt(0, QColor(0x1E, 0x3A, 0x8A));
    bg.setColorAt(1, QColor(0x5B, 0x21, 0xB6));
    p.setBrush(bg);
    p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    const QRectF inner = rect.adjusted(w * 0.1, w * 0.1, -w * 0.1, -w * 0.1);
    p.setClipRect(inner);
    QPen lattice(QColor(255, 255, 255, 38), std::max(1.0, w * 0.015));
    p.setPen(lattice);
    const qreal step = w * 0.16;
    for (qreal x = inner.left() - inner.height(); x < inner.right(); x += step) {
        p.drawLine(QPointF(x, inner.top()), QPointF(x + inner.height(), inner.bottom()));
        p.drawLine(QPointF(x + inner.height(), inner.top()), QPointF(x, inner.bottom()));
    }
    p.setClipping(false);
    p.setPen(QPen(QColor(255, 255, 255, 70), std::max(1.0, w * 0.012)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(inner, radius * 0.6, radius * 0.6);
    const qreal s = w * 0.34;
    QRadialGradient glow(rect.center(), s);
    glow.setColorAt(0, QColor(0x22, 0xD3, 0xEE, 120));
    glow.setColorAt(1, QColor(0x22, 0xD3, 0xEE, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(rect.center(), s, s);
    p.setBrush(QColor(255, 255, 255, 215));
    p.drawPath(suitPath(cards::kSpades, QRectF(rect.center().x() - s / 2, rect.center().y() - s / 2, s, s)));
    p.restore();
}

namespace {

QPixmap render(const QSize& size, qreal dpr, int card)
{
    QPixmap pm(QSize(std::max(1, int(std::ceil(size.width() * dpr))), std::max(1, int(std::ceil(size.height() * dpr)))));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    const QRectF r(0, 0, size.width(), size.height());
    if (card < 0)
        paintBack(p, r);
    else
        paintFace(p, r, card);
    return pm;
}

QPixmap cached(int card, const QSize& size, qreal dpr)
{
    static QHash<qint64, QPixmap> cache;
    const qint64 key = (qint64(card + 2) << 48) ^ (qint64(size.width()) << 32) ^ (qint64(size.height()) << 16) ^ qint64(dpr * 100);
    auto it = cache.find(key);
    if (it != cache.end())
        return it.value();
    if (cache.size() > 400)
        cache.clear();
    const QPixmap pm = render(size, dpr, card);
    cache.insert(key, pm);
    return pm;
}

} // namespace

QPixmap facePixmap(int card, const QSize& size, qreal dpr)
{
    return cached(card, size, dpr);
}

QPixmap backPixmap(const QSize& size, qreal dpr)
{
    return cached(-1, size, dpr);
}

} // namespace plota::cardart
