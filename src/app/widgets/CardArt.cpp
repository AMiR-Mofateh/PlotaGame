#include "CardArt.h"

#include "Theme.h"
#include "games/Spades.h"

#include <QCoreApplication>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPolygonF>
#include <QRadialGradient>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <vector>

namespace plota::cardart {

namespace {

int g_theme = Classic;

struct Palette {
    QColor faceTop, faceBottom, border;
    QColor ink[4]; // clubs, diamonds, hearts, spades
    QColor courtBg, gold, robeKing, robeQueen, skin, hair;
    QColor backA, backB, backLine, backEmblem, backRim, backGlow;
    int backStyle; // 0 lattice, 1 damask, 2 neon, 3 stripes
    bool darkFace;
};

const Palette& palette(int theme)
{
    static const Palette kPalettes[kThemeCount] = {
        // Classic: white faces, red and black ink, blue lattice back.
        { QColor(0xFF, 0xFF, 0xFF), QColor(0xEE, 0xF1, 0xF6), QColor(0xC8, 0xCE, 0xD9),
          { QColor(0x16, 0x1B, 0x2E), QColor(0xDC, 0x26, 0x40), QColor(0xDC, 0x26, 0x40), QColor(0x16, 0x1B, 0x2E) },
          QColor(0xFF, 0xF6, 0xE0), QColor(0xE8, 0xB3, 0x3A), QColor(0xC8, 0x28, 0x3C), QColor(0x2D, 0x5B, 0xA8),
          QColor(0xF6, 0xD5, 0xB0), QColor(0x4A, 0x2E, 0x1E),
          QColor(0x1E, 0x3A, 0x8A), QColor(0x5B, 0x21, 0xB6), QColor(255, 255, 255, 38), QColor(255, 255, 255, 215),
          QColor(255, 255, 255, 230), QColor(0x22, 0xD3, 0xEE, 120), 0, false },
        // Royal: ivory faces with gold, burgundy damask back.
        { QColor(0xFF, 0xFB, 0xEE), QColor(0xF3, 0xE5, 0xC2), QColor(0xC9, 0xA8, 0x5A),
          { QColor(0x1A, 0x17, 0x14), QColor(0xA3, 0x18, 0x2B), QColor(0xA3, 0x18, 0x2B), QColor(0x1A, 0x17, 0x14) },
          QColor(0xFB, 0xF0, 0xD2), QColor(0xD4, 0xA0, 0x17), QColor(0x9E, 0x1B, 0x32), QColor(0x1F, 0x3F, 0x7A),
          QColor(0xF2, 0xCF, 0xA5), QColor(0x5B, 0x3A, 0x1A),
          QColor(0x5A, 0x0F, 0x1F), QColor(0x8B, 0x1A, 0x2B), QColor(0xE6, 0xC0, 0x6A, 80), QColor(0xF1, 0xD2, 0x7B),
          QColor(0xE6, 0xC0, 0x6A), QColor(0xF1, 0xD2, 0x7B, 90), 1, false },
        // Midnight: dark faces with glowing ink, neon back.
        { QColor(0x24, 0x2D, 0x4A), QColor(0x13, 0x19, 0x2D), QColor(0x4C, 0x5C, 0x8C),
          { QColor(0xE2, 0xE8, 0xF0), QColor(0xFB, 0x71, 0x85), QColor(0xFB, 0x71, 0x85), QColor(0xE2, 0xE8, 0xF0) },
          QColor(0x1C, 0x24, 0x40), QColor(0xFB, 0xBF, 0x24), QColor(0xF4, 0x72, 0xB6), QColor(0x38, 0xBD, 0xF8),
          QColor(0xFC, 0xD9, 0xB8), QColor(0x3B, 0x2A, 0x50),
          QColor(0x0B, 0x10, 0x20), QColor(0x1E, 0x1B, 0x4B), QColor(0x22, 0xD3, 0xEE, 60), QColor(0xA7, 0xF3, 0xFF),
          QColor(0x22, 0xD3, 0xEE), QColor(0x22, 0xD3, 0xEE, 150), 2, true },
        // Four colour: each suit its own colour, green back.
        { QColor(0xFF, 0xFF, 0xFF), QColor(0xEE, 0xF3, 0xF0), QColor(0xC4, 0xCF, 0xCA),
          { QColor(0x15, 0x80, 0x3D), QColor(0x1D, 0x6F, 0xE0), QColor(0xDC, 0x26, 0x40), QColor(0x16, 0x1B, 0x2E) },
          QColor(0xF3, 0xFA, 0xF5), QColor(0xE8, 0xB3, 0x3A), QColor(0xC8, 0x28, 0x3C), QColor(0x1D, 0x6F, 0xE0),
          QColor(0xF6, 0xD5, 0xB0), QColor(0x3F, 0x2A, 0x1C),
          QColor(0x06, 0x5F, 0x46), QColor(0x0F, 0x76, 0x6E), QColor(255, 255, 255, 34), QColor(255, 255, 255, 215),
          QColor(255, 255, 255, 230), QColor(0x6E, 0xE7, 0xB7, 110), 3, false },
    };
    return kPalettes[std::clamp(theme, 0, kThemeCount - 1)];
}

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

QColor alpha(QColor c, int a)
{
    c.setAlpha(a);
    return c;
}

// Standard pip positions: x 0 = left column, 0.5 = centre, 1 = right; y from top (0) to bottom (1).
struct Pip {
    qreal x;
    qreal y;
};

const std::vector<Pip>& pipLayout(int count)
{
    static const std::vector<Pip> kLayouts[11] = {
        {},
        {},
        { { 0.5, 0 }, { 0.5, 1 } },
        { { 0.5, 0 }, { 0.5, 0.5 }, { 0.5, 1 } },
        { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } },
        { { 0, 0 }, { 1, 0 }, { 0.5, 0.5 }, { 0, 1 }, { 1, 1 } },
        { { 0, 0 }, { 1, 0 }, { 0, 0.5 }, { 1, 0.5 }, { 0, 1 }, { 1, 1 } },
        { { 0, 0 }, { 1, 0 }, { 0.5, 0.25 }, { 0, 0.5 }, { 1, 0.5 }, { 0, 1 }, { 1, 1 } },
        { { 0, 0 }, { 1, 0 }, { 0.5, 0.25 }, { 0, 0.5 }, { 1, 0.5 }, { 0.5, 0.75 }, { 0, 1 }, { 1, 1 } },
        { { 0, 0 }, { 1, 0 }, { 0, 1.0 / 3 }, { 1, 1.0 / 3 }, { 0.5, 0.5 }, { 0, 2.0 / 3 }, { 1, 2.0 / 3 }, { 0, 1 }, { 1, 1 } },
        { { 0, 0 }, { 1, 0 }, { 0.5, 1.0 / 6 }, { 0, 1.0 / 3 }, { 1, 1.0 / 3 }, { 0, 2.0 / 3 }, { 1, 2.0 / 3 }, { 0.5, 5.0 / 6 },
          { 0, 1 }, { 1, 1 } },
    };
    return kLayouts[std::clamp(count, 0, 10)];
}

void paintPips(QPainter& p, const QRectF& rect, int suit, int count, const QColor& ink)
{
    const qreal w = rect.width();
    const qreal h = rect.height();
    const QRectF area(rect.left() + w * 0.32, rect.top() + h * 0.2, w * 0.36, h * 0.6);
    const qreal size = w * (count >= 9 ? 0.165 : 0.18);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    for (const Pip& pip : pipLayout(count)) {
        const QPointF c(area.left() + pip.x * area.width(), area.top() + pip.y * area.height());
        QPainterPath path = suitPath(suit, QRectF(c.x() - size / 2, c.y() - size / 2, size, size));
        if (pip.y > 0.5 + 1e-6) { // pips in the lower half face the other way, as on real cards
            QTransform t;
            t.translate(c.x(), c.y());
            t.rotate(180);
            t.translate(-c.x(), -c.y());
            path = t.map(path);
        }
        p.drawPath(path);
    }
}

// Half of a court card: the figure from the waist up, head at the top of `r`.
void paintFigure(QPainter& p, const QRectF& r, int rank, int suit, const Palette& pal, const QColor& ink)
{
    const qreal W = r.width();
    const qreal H = r.height();
    auto X = [&](qreal f) { return r.left() + f * W; };
    auto Y = [&](qreal f) { return r.top() + f * H; };
    auto P = [&](qreal fx, qreal fy) { return QPointF(X(fx), Y(fy)); };
    const qreal line = std::max(0.6, W * 0.012);
    const QPen outline(alpha(ink, 200), line, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const bool king = rank == 11;
    const bool queen = rank == 10;
    const QColor robe = king ? pal.robeKing : (queen ? pal.robeQueen : pal.gold);
    const QColor trim = king || queen ? pal.gold : pal.robeKing;

    // Long hair of the queen falls behind the shoulders.
    if (queen) {
        p.setPen(outline);
        p.setBrush(pal.hair.lighter(160));
        QPainterPath hair;
        hair.moveTo(P(0.34, 0.30));
        hair.cubicTo(P(0.28, 0.48), P(0.30, 0.66), P(0.26, 0.78));
        hair.lineTo(P(0.74, 0.78));
        hair.cubicTo(P(0.70, 0.66), P(0.72, 0.48), P(0.66, 0.30));
        hair.closeSubpath();
        p.drawPath(hair);
    }

    // Shoulders and robe.
    QPainterPath shoulders;
    shoulders.moveTo(P(0.04, 1.02));
    shoulders.cubicTo(P(0.04, 0.72), P(0.24, 0.60), P(0.5, 0.60));
    shoulders.cubicTo(P(0.76, 0.60), P(0.96, 0.72), P(0.96, 1.02));
    shoulders.closeSubpath();
    QLinearGradient robeFill(P(0, 0.6), P(1, 1));
    robeFill.setColorAt(0, robe.lighter(118));
    robeFill.setColorAt(1, robe.darker(112));
    p.setPen(outline);
    p.setBrush(robeFill);
    p.drawPath(shoulders);
    // Embroidered band down the middle with suit symbols.
    p.setBrush(trim);
    p.drawRect(QRectF(P(0.43, 0.63), P(0.57, 1.02)));
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    for (qreal fy : { 0.74, 0.90 })
        p.drawPath(suitPath(suit, QRectF(X(0.5) - W * 0.045, Y(fy) - W * 0.045, W * 0.09, W * 0.09)));
    // Pattern of dots on the robe.
    p.setBrush(alpha(trim, 220));
    for (int i = 0; i < 3; ++i) {
        p.drawEllipse(P(0.22 + i * 0.05, 0.80 + i * 0.06), W * 0.018, W * 0.018);
        p.drawEllipse(P(0.78 - i * 0.05, 0.80 + i * 0.06), W * 0.018, W * 0.018);
    }
    // Collar (a ruff).
    p.setPen(outline);
    p.setBrush(QColor(0xFF, 0xFF, 0xFF));
    p.drawEllipse(P(0.5, 0.605), W * 0.17, H * 0.055);
    // Neck and head.
    p.setBrush(pal.skin);
    p.drawRect(QRectF(P(0.46, 0.48), P(0.54, 0.585)));
    p.drawEllipse(P(0.5, 0.36), W * 0.125, H * 0.15);
    // Hair and beard.
    p.setBrush(pal.hair);
    if (king) {
        QPainterPath beard;
        beard.moveTo(P(0.375, 0.37));
        beard.cubicTo(P(0.38, 0.50), P(0.44, 0.57), P(0.5, 0.58));
        beard.cubicTo(P(0.56, 0.57), P(0.62, 0.50), P(0.625, 0.37));
        beard.cubicTo(P(0.58, 0.44), P(0.42, 0.44), P(0.375, 0.37));
        p.drawPath(beard);
    } else {
        QPainterPath fringe;
        fringe.moveTo(P(0.375, 0.36));
        fringe.cubicTo(P(0.37, 0.22), P(0.63, 0.22), P(0.625, 0.36));
        fringe.cubicTo(P(0.60, 0.28), P(0.40, 0.28), P(0.375, 0.36));
        p.drawPath(fringe);
    }
    // Eyes and mouth.
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawEllipse(P(0.455, 0.35), W * 0.013, W * 0.013);
    p.drawEllipse(P(0.545, 0.35), W * 0.013, W * 0.013);
    p.setPen(QPen(king ? pal.skin : alpha(pal.robeKing, 220), line));
    p.drawLine(P(0.475, 0.43), P(0.525, 0.43));

    // Headwear.
    p.setPen(outline);
    if (king) {
        QPolygonF crown;
        crown << P(0.35, 0.215) << P(0.37, 0.06) << P(0.435, 0.15) << P(0.5, 0.03) << P(0.565, 0.15) << P(0.63, 0.06)
              << P(0.65, 0.215);
        p.setBrush(pal.gold);
        p.drawPolygon(crown);
        p.setPen(Qt::NoPen);
        p.setBrush(pal.robeKing);
        p.drawEllipse(P(0.5, 0.18), W * 0.028, W * 0.028);
        p.setBrush(pal.robeQueen);
        p.drawEllipse(P(0.42, 0.185), W * 0.02, W * 0.02);
        p.drawEllipse(P(0.58, 0.185), W * 0.02, W * 0.02);
    } else if (queen) {
        QPolygonF tiara;
        tiara << P(0.38, 0.225) << P(0.42, 0.12) << P(0.465, 0.18) << P(0.5, 0.08) << P(0.535, 0.18) << P(0.58, 0.12)
              << P(0.62, 0.225);
        p.setBrush(pal.gold);
        p.drawPolygon(tiara);
        p.setPen(Qt::NoPen);
        p.setBrush(pal.robeKing);
        p.drawEllipse(P(0.5, 0.19), W * 0.025, W * 0.025);
    } else {
        // Jack: a feathered cap.
        p.setBrush(pal.robeKing);
        p.drawEllipse(P(0.5, 0.215), W * 0.19, H * 0.07);
        p.setBrush(pal.gold);
        QPainterPath feather;
        feather.moveTo(P(0.6, 0.2));
        feather.cubicTo(P(0.7, 0.06), P(0.82, 0.02), P(0.9, 0.0));
        feather.cubicTo(P(0.84, 0.08), P(0.74, 0.16), P(0.64, 0.23));
        feather.closeSubpath();
        p.drawPath(feather);
    }

    // What each figure holds.
    p.setPen(outline);
    if (king) {
        // A sword.
        p.setBrush(QColor(0xCB, 0xD5, 0xE1));
        p.drawRect(QRectF(P(0.785, 0.42), P(0.815, 1.02)));
        p.setBrush(pal.gold);
        p.drawRect(QRectF(P(0.73, 0.66), P(0.87, 0.69)));
    } else if (queen) {
        // A flower.
        p.setPen(QPen(QColor(0x15, 0x80, 0x3D), line * 1.4));
        p.drawLine(P(0.2, 1.0), P(0.25, 0.7));
        p.setPen(outline);
        p.setBrush(pal.robeKing.lighter(120));
        for (int i = 0; i < 5; ++i) {
            const qreal a = i * 2 * M_PI / 5;
            p.drawEllipse(P(0.25, 0.66) + QPointF(std::cos(a), std::sin(a)) * W * 0.035, W * 0.03, W * 0.03);
        }
        p.setBrush(pal.gold);
        p.drawEllipse(P(0.25, 0.66), W * 0.025, W * 0.025);
    } else {
        // A halberd.
        p.setBrush(QColor(0x8B, 0x5A, 0x2B));
        p.drawRect(QRectF(P(0.775, 0.42), P(0.805, 1.02)));
        p.setBrush(QColor(0xCB, 0xD5, 0xE1));
        QPolygonF blade;
        blade << P(0.79, 0.34) << P(0.86, 0.44) << P(0.79, 0.5) << P(0.72, 0.44);
        p.drawPolygon(blade);
    }
    // Suit beside the head, as on traditional court cards.
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawPath(suitPath(suit, QRectF(X(0.06), Y(0.05), W * 0.17, W * 0.17)));
}

void paintCourt(QPainter& p, const QRectF& frame, int rank, int suit, const Palette& pal, const QColor& ink)
{
    const qreal w = frame.width();
    p.setPen(QPen(alpha(ink, 170), std::max(0.8, w * 0.02)));
    p.setBrush(pal.courtBg);
    p.drawRoundedRect(frame, w * 0.04, w * 0.04);
    const QRectF top(frame.left(), frame.top(), frame.width(), frame.height() / 2);
    for (int half = 0; half < 2; ++half) {
        p.save();
        if (half == 1) {
            p.translate(frame.center());
            p.rotate(180);
            p.translate(-frame.center());
        }
        p.setClipRect(top.adjusted(1, 1, -1, 0));
        paintFigure(p, top, rank, suit, pal, ink);
        p.restore();
    }
    p.setPen(QPen(alpha(ink, 140), std::max(0.8, w * 0.016)));
    p.drawLine(QPointF(frame.left(), frame.center().y()), QPointF(frame.right(), frame.center().y()));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(frame, w * 0.04, w * 0.04);
}

void paintAce(QPainter& p, const QRectF& rect, int suit, const Palette& pal, const QColor& ink)
{
    const qreal w = rect.width();
    const QPointF c = rect.center();
    const qreal s = w * (suit == cards::kSpades ? 0.56 : 0.46);
    // Ornament: rings and small flourishes around the big pip.
    const QColor ornament = suit == cards::kSpades ? pal.gold : alpha(ink, 90);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(alpha(ornament, suit == cards::kSpades ? 200 : 110), std::max(0.8, w * 0.016)));
    p.drawEllipse(c, s * 0.68, s * 0.68);
    p.setPen(QPen(alpha(ornament, 90), std::max(0.6, w * 0.008)));
    p.drawEllipse(c, s * 0.76, s * 0.76);
    p.setPen(Qt::NoPen);
    p.setBrush(alpha(ornament, 150));
    for (int i = 0; i < 8; ++i) {
        const qreal a = i * M_PI / 4 + M_PI / 8;
        p.drawEllipse(c + QPointF(std::cos(a), std::sin(a)) * s * 0.72, w * 0.012, w * 0.012);
    }
    if (pal.darkFace) {
        QRadialGradient glow(c, s * 0.6);
        glow.setColorAt(0, alpha(ink, 70));
        glow.setColorAt(1, alpha(ink, 0));
        p.setBrush(glow);
        p.drawEllipse(c, s * 0.6, s * 0.6);
    }
    p.setBrush(ink);
    p.drawPath(suitPath(suit, QRectF(c.x() - s / 2, c.y() - s / 2, s, s)));
    if (suit == cards::kSpades) {
        p.setBrush(alpha(pal.courtBg, 230));
        p.drawPath(suitPath(cards::kSpades, QRectF(c.x() - s * 0.13, c.y() - s * 0.16, s * 0.26, s * 0.26)));
    }
}

} // namespace

void setTheme(int theme)
{
    g_theme = std::clamp(theme, 0, kThemeCount - 1);
}

int theme()
{
    return g_theme;
}

QString themeName(int theme)
{
    switch (theme) {
    case Royal: return QCoreApplication::translate("plota::CardArt", "Royal");
    case Midnight: return QCoreApplication::translate("plota::CardArt", "Midnight");
    case FourColor: return QCoreApplication::translate("plota::CardArt", "Four colour");
    default: return QCoreApplication::translate("plota::CardArt", "Classic");
    }
}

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
    return palette(g_theme).ink[std::clamp(suit, 0, 3)];
}

void paintFace(QPainter& p, const QRectF& rect, int card, int themeOverride)
{
    using namespace cards;
    const Palette& pal = palette(themeOverride >= 0 ? themeOverride : g_theme);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = rect.width();
    const qreal h = rect.height();
    const qreal radius = cornerRadius(rect);
    QLinearGradient bg(rect.topLeft(), rect.bottomLeft());
    bg.setColorAt(0, pal.faceTop);
    bg.setColorAt(1, pal.faceBottom);
    p.setPen(QPen(pal.border, std::max(1.0, w * 0.012)));
    p.setBrush(bg);
    p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    if (pal.backStyle == 1 || pal.darkFace) {
        // A thin inner frame (gold on Royal, a soft glow line on Midnight).
        p.setPen(QPen(alpha(pal.border, pal.darkFace ? 120 : 160), std::max(0.6, w * 0.008)));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(rect.adjusted(w * 0.035, w * 0.035, -w * 0.035, -w * 0.035), radius * 0.7, radius * 0.7);
    }

    const int suit = suitOf(card);
    const int rank = rankOf(card);
    const QColor ink = pal.ink[suit];
    const QString label = rankName(rank);

    // Corner indices (top-left and, rotated, bottom-right).
    for (int corner = 0; corner < 2; ++corner) {
        p.save();
        if (corner == 1) {
            p.translate(rect.center());
            p.rotate(180);
            p.translate(-rect.center());
        }
        const QRectF textBox(rect.left() + w * 0.035, rect.top() + h * 0.035, w * 0.2, h * 0.15);
        p.setPen(ink);
        p.setFont(indexFont(h * (label.size() > 1 ? 0.12 : 0.14), QFont::Black));
        p.drawText(textBox, Qt::AlignHCenter | Qt::AlignTop, label);
        const qreal s = w * 0.12;
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawPath(suitPath(suit, QRectF(textBox.center().x() - s / 2, rect.top() + h * 0.19, s, s)));
        p.restore();
    }

    if (rank <= 8) {
        paintPips(p, rect, suit, rank + 2, ink);
    } else if (rank <= 11) {
        paintCourt(p, QRectF(rect.left() + w * 0.25, rect.top() + h * 0.09, w * 0.5, h * 0.82), rank, suit, pal, ink);
    } else {
        paintAce(p, rect, suit, pal, ink);
    }
    p.restore();
}

void paintBack(QPainter& p, const QRectF& rect, int themeOverride)
{
    const Palette& pal = palette(themeOverride >= 0 ? themeOverride : g_theme);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = rect.width();
    const qreal radius = cornerRadius(rect);
    p.setPen(QPen(pal.backRim, std::max(1.0, w * 0.035)));
    QLinearGradient bg(rect.topLeft(), rect.bottomRight());
    bg.setColorAt(0, pal.backA);
    bg.setColorAt(1, pal.backB);
    p.setBrush(bg);
    p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    const QRectF inner = rect.adjusted(w * 0.1, w * 0.1, -w * 0.1, -w * 0.1);
    p.save();
    p.setClipRect(inner);
    switch (pal.backStyle) {
    case 1: { // damask: a grid of small rosettes
        p.setPen(Qt::NoPen);
        const qreal step = w * 0.17;
        int row = 0;
        for (qreal y = inner.top(); y < inner.bottom() + step; y += step * 0.8, ++row) {
            for (qreal x = inner.left() + (row % 2 ? step / 2 : 0); x < inner.right() + step; x += step) {
                p.setBrush(pal.backLine);
                for (int k = 0; k < 4; ++k) {
                    const qreal a = k * M_PI / 2;
                    p.drawEllipse(QPointF(x, y) + QPointF(std::cos(a), std::sin(a)) * step * 0.14, step * 0.09, step * 0.09);
                }
                p.setBrush(alpha(pal.backEmblem, 120));
                p.drawEllipse(QPointF(x, y), step * 0.05, step * 0.05);
            }
        }
        break;
    }
    case 2: { // neon: nested glowing frames
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 6; ++i) {
            const qreal inset = i * w * 0.06;
            p.setPen(QPen(alpha(pal.backRim, 90 - i * 12), std::max(0.8, w * 0.012)));
            p.drawRoundedRect(inner.adjusted(inset, inset, -inset, -inset), radius * 0.6, radius * 0.6);
        }
        break;
    }
    case 3: { // stripes
        p.setPen(QPen(pal.backLine, std::max(1.0, w * 0.03)));
        const qreal step = w * 0.11;
        for (qreal x = inner.left() - inner.height(); x < inner.right(); x += step)
            p.drawLine(QPointF(x, inner.bottom()), QPointF(x + inner.height(), inner.top()));
        break;
    }
    default: { // lattice
        p.setPen(QPen(pal.backLine, std::max(1.0, w * 0.015)));
        const qreal step = w * 0.16;
        for (qreal x = inner.left() - inner.height(); x < inner.right(); x += step) {
            p.drawLine(QPointF(x, inner.top()), QPointF(x + inner.height(), inner.bottom()));
            p.drawLine(QPointF(x + inner.height(), inner.top()), QPointF(x, inner.bottom()));
        }
        break;
    }
    }
    p.restore();
    p.setPen(QPen(alpha(pal.backRim, 110), std::max(1.0, w * 0.012)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(inner, radius * 0.6, radius * 0.6);
    // Central emblem.
    const qreal s = w * 0.34;
    QRadialGradient glow(rect.center(), s);
    glow.setColorAt(0, pal.backGlow);
    glow.setColorAt(1, alpha(pal.backGlow, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(rect.center(), s, s);
    if (pal.backStyle == 1) {
        p.setPen(QPen(pal.backEmblem, std::max(0.8, w * 0.018)));
        p.setBrush(alpha(pal.backA, 230));
        p.drawEllipse(rect.center(), s * 0.62, s * 0.62);
        p.setPen(Qt::NoPen);
    }
    p.setBrush(pal.backEmblem);
    const int emblem = pal.backStyle == 3 ? cards::kClubs : cards::kSpades;
    const qreal e = pal.backStyle == 1 ? s * 0.7 : s;
    p.drawPath(suitPath(emblem, QRectF(rect.center().x() - e / 2, rect.center().y() - e / 2, e, e)));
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
    const qint64 key = (qint64(g_theme) << 58) ^ (qint64(card + 2) << 48) ^ (qint64(size.width()) << 32) ^
                       (qint64(size.height()) << 16) ^ qint64(dpr * 100);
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
