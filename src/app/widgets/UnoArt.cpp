#include "UnoArt.h"

#include "Theme.h"

#include <QCoreApplication>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>

namespace plota::unoart {

using namespace uno;

namespace {

QString tr(const char* text)
{
    return QCoreApplication::translate("plota::unoart", text); // context name lupdate derives from the namespace
}

const QColor kInk(0x14, 0x14, 0x1A);

// Text drawn as a path with a dark outline (crisp on any colour).
void outlinedText(QPainter& p, const QString& text, const QPointF& centre, qreal pixelSize, const QColor& fill,
                  const QColor& stroke, qreal strokeWidth, bool underline = false)
{
    QFont f = theme::font(10, QFont::Black);
    f.setPixelSize(std::max(5, int(pixelSize)));
    f.setItalic(true);
    QPainterPath path;
    path.addText(0, 0, f, text);
    const QRectF br = path.boundingRect();
    path.translate(centre.x() - br.center().x(), centre.y() - br.center().y());
    if (underline) {
        const QRectF b = path.boundingRect();
        path.addRect(QRectF(b.left() + b.width() * 0.05, b.bottom() + pixelSize * 0.06, b.width() * 0.9, pixelSize * 0.08));
    }
    p.setPen(QPen(stroke, strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawPath(path);
}

void skipSymbol(QPainter& p, const QPointF& c, qreal r, const QColor& fill, const QColor& stroke)
{
    QPainterPath ring;
    ring.addEllipse(c, r, r);
    ring.addEllipse(c, r * 0.64, r * 0.64);
    QPainterPath bar;
    const qreal a = M_PI / 4;
    const QPointF d(std::cos(a) * r * 0.82, -std::sin(a) * r * 0.82);
    QPainterPathStroker stroker;
    stroker.setWidth(r * 0.36);
    stroker.setCapStyle(Qt::FlatCap);
    QPainterPath line;
    line.moveTo(c - d);
    line.lineTo(c + d);
    QPainterPath shape = ring.united(stroker.createStroke(line));
    shape.setFillRule(Qt::OddEvenFill);
    p.setPen(QPen(stroke, r * 0.12, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(fill);
    p.drawPath(shape.simplified());
}

void reverseSymbol(QPainter& p, const QPointF& c, qreal r, const QColor& fill, const QColor& stroke)
{
    // Two curved arrows chasing each other.
    QPainterPath arrows;
    for (int k = 0; k < 2; ++k) {
        QPainterPath arc;
        const qreal start = k * 180 + 200;
        QRectF box(c.x() - r * 0.7, c.y() - r * 0.7, r * 1.4, r * 1.4);
        arc.arcMoveTo(box, start);
        arc.arcTo(box, start, 110);
        QPainterPathStroker stroker;
        stroker.setWidth(r * 0.3);
        stroker.setCapStyle(Qt::FlatCap);
        QPainterPath body = stroker.createStroke(arc);
        // Arrow head at the end of the arc.
        const qreal endAngle = qDegreesToRadians(start + 110);
        const QPointF tip(c.x() + std::cos(endAngle) * r * 0.7, c.y() - std::sin(endAngle) * r * 0.7);
        const QPointF tangent(-std::sin(endAngle), -std::cos(endAngle)); // direction of travel
        const QPointF normal(std::cos(endAngle), -std::sin(endAngle));
        QPolygonF head;
        head << tip + tangent * r * 0.42 << tip + normal * r * 0.36 << tip - normal * r * 0.36;
        QPainterPath headPath;
        headPath.addPolygon(head);
        headPath.closeSubpath();
        arrows = arrows.united(body.united(headPath));
    }
    p.setPen(QPen(stroke, r * 0.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(fill);
    p.drawPath(arrows.simplified());
}

void miniCard(QPainter& p, const QPointF& c, qreal w, qreal angle, const QColor& fill)
{
    p.save();
    p.translate(c);
    p.rotate(angle);
    const QRectF r(-w / 2, -w * 0.72, w, w * 1.44);
    p.setPen(QPen(kInk, w * 0.08));
    p.setBrush(QColor(0xFA, 0xFA, 0xFA));
    p.drawRoundedRect(r, w * 0.14, w * 0.14);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(r.adjusted(w * 0.12, w * 0.12, -w * 0.12, -w * 0.12), w * 0.1, w * 0.1);
    p.restore();
}

QPainterPath ovalPath(const QPointF& c, qreal rx, qreal ry, qreal angle)
{
    QPainterPath oval;
    oval.addEllipse(QPointF(0, 0), rx, ry);
    QTransform t;
    t.translate(c.x(), c.y());
    t.rotate(angle);
    return t.map(oval);
}

// Corner index: a small version of the card's symbol.
void cornerIndex(QPainter& p, const QPointF& c, qreal size, const Card& card)
{
    const QColor fill(0xFF, 0xFF, 0xFF);
    switch (card.value) {
    case Skip: skipSymbol(p, c, size * 0.42, fill, kInk); break;
    case Reverse: reverseSymbol(p, c, size * 0.5, fill, kInk); break;
    case DrawTwo: outlinedText(p, QStringLiteral("+2"), c, size * 0.78, fill, kInk, size * 0.12); break;
    case WildDrawFour: outlinedText(p, QStringLiteral("+4"), c, size * 0.78, fill, kInk, size * 0.12); break;
    case Wild: paintColorWheel(p, c, size * 0.42); break;
    default:
        outlinedText(p, QString::number(card.value), c, size * 0.95, fill, kInk, size * 0.12, card.value == 6 || card.value == 9);
        break;
    }
}

} // namespace

QColor color(int c)
{
    switch (c) {
    case Red: return QColor(0xE5, 0x38, 0x3B);
    case Yellow: return QColor(0xF4, 0xC2, 0x0D);
    case Green: return QColor(0x2E, 0xAA, 0x4A);
    case Blue: return QColor(0x1F, 0x7A, 0xE0);
    default: return QColor(0x17, 0x17, 0x1F);
    }
}

QColor lightColor(int c)
{
    switch (c) {
    case Red: return QColor(0xFF, 0x6B, 0x6E);
    case Yellow: return QColor(0xFF, 0xDF, 0x4D);
    case Green: return QColor(0x5E, 0xE0, 0x7E);
    case Blue: return QColor(0x5B, 0xA8, 0xFF);
    default: return QColor(0xE2, 0xE8, 0xF0);
    }
}

QString colorName(int c)
{
    switch (c) {
    case Red: return tr("Red");
    case Yellow: return tr("Yellow");
    case Green: return tr("Green");
    case Blue: return tr("Blue");
    default: return tr("Any colour");
    }
}

QString cardName(const Card& card)
{
    switch (card.value) {
    case Wild: return tr("Wild");
    case WildDrawFour: return tr("Wild Draw Four");
    case Skip: return tr("%1 Skip").arg(colorName(card.color));
    case Reverse: return tr("%1 Reverse").arg(colorName(card.color));
    case DrawTwo: return tr("%1 Draw Two").arg(colorName(card.color));
    default: return tr("%1 %2").arg(colorName(card.color)).arg(card.value);
    }
}

QString valueName(const Card& card)
{
    switch (card.value) {
    case Wild: return tr("Wild");
    case WildDrawFour: return tr("Wild Draw Four");
    case Skip: return tr("Skip");
    case Reverse: return tr("Reverse");
    case DrawTwo: return tr("Draw Two");
    default: return QString::number(card.value);
    }
}

QString cardHelp(const Card& card)
{
    switch (card.value) {
    case Skip: return tr("The next player loses their turn.");
    case Reverse: return tr("Reverses the direction of play (with two players it works like a Skip).");
    case DrawTwo: return tr("The next player draws two cards and loses their turn.");
    case Wild: return tr("Play it on anything and choose the colour to continue.");
    case WildDrawFour:
        return tr("Choose the colour; the next player draws four and loses their turn. Only allowed when you hold no "
                  "card of the current colour.");
    default: return tr("Play it on the same colour or the same number.");
    }
}

qreal cornerRadius(const QRectF& rect)
{
    return std::max(2.0, rect.width() * 0.1);
}

void paintColorWheel(QPainter& p, const QPointF& centre, qreal radius, int highlight)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    static const int kOrder[4] = { Red, Blue, Green, Yellow }; // clockwise from the top-left
    for (int i = 0; i < 4; ++i) {
        const int c = kOrder[i];
        const qreal r = c == highlight ? radius * 1.12 : radius;
        QPainterPath slice;
        slice.moveTo(centre);
        slice.arcTo(QRectF(centre.x() - r, centre.y() - r, 2 * r, 2 * r), 180 - i * 90, -90);
        slice.closeSubpath();
        p.setPen(QPen(kInk, std::max(0.6, radius * 0.08)));
        p.setBrush(color(c));
        p.drawPath(slice);
    }
    p.restore();
}

void paintFace(QPainter& p, const QRectF& rect, const Card& card)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = rect.width();
    const qreal h = rect.height();
    const qreal radius = cornerRadius(rect);
    // White rim and the coloured field.
    p.setPen(QPen(QColor(0xC9, 0xCE, 0xD8), std::max(0.8, w * 0.012)));
    p.setBrush(QColor(0xFB, 0xFB, 0xFD));
    p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    const QRectF field = rect.adjusted(w * 0.065, w * 0.065, -w * 0.065, -w * 0.065);
    const QColor base = color(card.isWild() ? int(NoColor) : int(card.color));
    QLinearGradient fill(field.topLeft(), field.bottomRight());
    fill.setColorAt(0, base.lighter(118));
    fill.setColorAt(1, base.darker(112));
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(field, radius * 0.75, radius * 0.75);

    // The tilted oval in the middle.
    const QPointF c = rect.center();
    const QPainterPath oval = ovalPath(c, w * 0.28, h * 0.43, 30);
    if (card.isWild()) {
        p.save();
        p.setClipPath(oval);
        paintColorWheel(p, c, h * 0.5);
        p.restore();
        p.setPen(QPen(QColor(0xFB, 0xFB, 0xFD), w * 0.035));
        p.setBrush(Qt::NoBrush);
        p.drawPath(oval);
    } else {
        p.setBrush(QColor(0xFB, 0xFB, 0xFD));
        p.drawPath(oval);
    }

    // Centre symbol.
    const QColor ink = base;
    switch (card.value) {
    case Skip:
        skipSymbol(p, c, w * 0.24, ink, kInk);
        break;
    case Reverse:
        reverseSymbol(p, c, w * 0.3, ink, kInk);
        break;
    case DrawTwo:
        miniCard(p, c + QPointF(-w * 0.07, w * 0.05), w * 0.2, -12, ink);
        miniCard(p, c + QPointF(w * 0.07, -w * 0.05), w * 0.2, -12, ink);
        break;
    case Wild:
        break;
    case WildDrawFour: {
        static const int kFan[4] = { Blue, Green, Red, Yellow };
        for (int i = 0; i < 4; ++i)
            miniCard(p, c + QPointF((i - 1.5) * w * 0.075, (i % 2 ? -1 : 1) * w * 0.035), w * 0.17, -10 + i * 7, color(kFan[i]));
        break;
    }
    default:
        outlinedText(p, QString::number(card.value), c, w * 0.66, ink, kInk, w * 0.05, card.value == 6 || card.value == 9);
        break;
    }

    // Corner indices.
    for (int corner = 0; corner < 2; ++corner) {
        p.save();
        if (corner == 1) {
            p.translate(c);
            p.rotate(180);
            p.translate(-c);
        }
        cornerIndex(p, QPointF(field.left() + w * 0.13, field.top() + w * 0.15), w * 0.24, card);
        p.restore();
    }
    p.restore();
}

void paintBack(QPainter& p, const QRectF& rect)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = rect.width();
    const qreal h = rect.height();
    const qreal radius = cornerRadius(rect);
    p.setPen(QPen(QColor(0xC9, 0xCE, 0xD8), std::max(0.8, w * 0.012)));
    p.setBrush(QColor(0xFB, 0xFB, 0xFD));
    p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    const QRectF field = rect.adjusted(w * 0.065, w * 0.065, -w * 0.065, -w * 0.065);
    QRadialGradient bg(field.center(), h * 0.6);
    bg.setColorAt(0, QColor(0x2B, 0x2B, 0x36));
    bg.setColorAt(1, QColor(0x0F, 0x0F, 0x14));
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(field, radius * 0.75, radius * 0.75);
    // Four colour arcs around the centre.
    const QPointF c = rect.center();
    const qreal r = w * 0.32;
    static const int kOrder[4] = { Red, Yellow, Green, Blue };
    for (int i = 0; i < 4; ++i) {
        p.setPen(QPen(color(kOrder[i]), w * 0.07, Qt::SolidLine, Qt::FlatCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), (45 + i * 90 + 6) * 16, 78 * 16);
    }
    p.save();
    p.translate(c);
    p.rotate(-18);
    outlinedText(p, QStringLiteral("UNO"), QPointF(0, 0), w * 0.3, color(Yellow), QColor(0xB9, 0x1C, 0x1C), w * 0.05);
    p.restore();
    p.restore();
}

namespace {

QPixmap render(const QSize& size, qreal dpr, int code)
{
    QPixmap pm(QSize(std::max(1, int(std::ceil(size.width() * dpr))), std::max(1, int(std::ceil(size.height() * dpr)))));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    const QRectF r(0, 0, size.width(), size.height());
    if (code < 0)
        paintBack(p, r);
    else
        paintFace(p, r, Card::fromCode(code));
    return pm;
}

QPixmap cached(int code, const QSize& size, qreal dpr)
{
    static QHash<qint64, QPixmap> cache;
    const qint64 key = (qint64(code + 2) << 48) ^ (qint64(size.width()) << 32) ^ (qint64(size.height()) << 16) ^ qint64(dpr * 100);
    auto it = cache.find(key);
    if (it != cache.end())
        return it.value();
    if (cache.size() > 500)
        cache.clear();
    const QPixmap pm = render(size, dpr, code);
    cache.insert(key, pm);
    return pm;
}

} // namespace

QPixmap facePixmap(const Card& card, const QSize& size, qreal dpr)
{
    return cached(card.code(), size, dpr);
}

QPixmap backPixmap(const QSize& size, qreal dpr)
{
    return cached(-1, size, dpr);
}

} // namespace plota::unoart
