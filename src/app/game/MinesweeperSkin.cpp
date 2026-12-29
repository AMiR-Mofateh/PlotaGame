#include "MinesweeperSkin.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace plota {

const MinesweeperSkin& minesweeperSkin(int id)
{
    static const MinesweeperSkin kSkins[kMinesweeperSkins] = {
        // Midnight
        { { QColor(0x3A, 0x48, 0x75), QColor(0x36, 0x44, 0x6F) }, { QColor(0x2A, 0x35, 0x5A), QColor(0x27, 0x32, 0x55) },
          QColor(255, 255, 255, 46), { QColor(0x10, 0x17, 0x2B), QColor(0x13, 0x1B, 0x31) }, QColor(0x0B, 0x11, 0x22),
          { QColor(0xF4, 0x3F, 0x5E), QColor(0xFB, 0x71, 0x85) }, QColor(0xE2, 0xE8, 0xF0), QColor(0x8F, 0xA2, 0xDC), QColor(0x8F, 0xA2, 0xDC), false },
        // Meadow
        { { QColor(0x86, 0xC5, 0x4E), QColor(0x7A, 0xBA, 0x44) }, { QColor(0x5F, 0xA0, 0x36), QColor(0x56, 0x95, 0x30) },
          QColor(255, 255, 255, 70), { QColor(0xE6, 0xD3, 0xA9), QColor(0xDC, 0xC6, 0x98) }, QColor(0x2B, 0x44, 0x1F),
          { QColor(0xE1, 0x1D, 0x48), QColor(0xF4, 0x5B, 0x76) }, QColor(0x3F, 0x2A, 0x14), QColor(0xA9, 0xDD, 0x72), QColor(0x8B, 0xC9, 0x53), true },
        // Dunes
        { { QColor(0xE8, 0xBC, 0x70), QColor(0xDF, 0xB0, 0x62) }, { QColor(0xC0, 0x8B, 0x3E), QColor(0xB5, 0x80, 0x36) },
          QColor(255, 255, 255, 80), { QColor(0x4A, 0x32, 0x1D), QColor(0x52, 0x39, 0x22) }, QColor(0x33, 0x21, 0x12),
          { QColor(0xDC, 0x26, 0x26), QColor(0xF8, 0x71, 0x71) }, QColor(0x45, 0x2C, 0x12), QColor(0xF5, 0xD5, 0x9A), QColor(0xE5, 0xB5, 0x63), false },
        // Arctic
        { { QColor(0xCB, 0xE9, 0xF8), QColor(0xBC, 0xE0, 0xF3) }, { QColor(0x8D, 0xC2, 0xE0), QColor(0x80, 0xB7, 0xD8) },
          QColor(255, 255, 255, 150), { QColor(0x16, 0x31, 0x48), QColor(0x1B, 0x39, 0x53) }, QColor(0x0D, 0x21, 0x33),
          { QColor(0xE1, 0x1D, 0x48), QColor(0xFB, 0x71, 0x85) }, QColor(0x2B, 0x47, 0x5C), QColor(0xEE, 0xF9, 0xFF), QColor(0x7C, 0xC4, 0xEC), false },
        // Ocean
        { { QColor(0x24, 0xA8, 0xAE), QColor(0x1F, 0x9C, 0xA4) }, { QColor(0x12, 0x71, 0x84), QColor(0x0F, 0x67, 0x7A) },
          QColor(255, 255, 255, 70), { QColor(0x06, 0x26, 0x38), QColor(0x08, 0x2E, 0x43) }, QColor(0x04, 0x19, 0x27),
          { QColor(0xFB, 0x71, 0x4A), QColor(0xFD, 0xA3, 0x7F) }, QColor(0xF0, 0xFA, 0xFA), QColor(0x7D, 0xE8, 0xE6), QColor(0x2D, 0xC4, 0xC0), false },
        // Volcano
        { { QColor(0x5E, 0x4C, 0x4D), QColor(0x56, 0x44, 0x46) }, { QColor(0x3A, 0x2C, 0x2F), QColor(0x34, 0x27, 0x2A) },
          QColor(255, 210, 180, 45), { QColor(0x24, 0x0E, 0x0B), QColor(0x2C, 0x12, 0x0E) }, QColor(0x17, 0x08, 0x07),
          { QColor(0x22, 0xD3, 0xEE), QColor(0x8B, 0xEC, 0xFA) }, QColor(0xF5, 0xE6, 0xDC), QColor(0xFB, 0x92, 0x3C), QColor(0xFB, 0x92, 0x3C), false },
    };
    return kSkins[std::clamp(id, 0, kMinesweeperSkins - 1)];
}

QString minesweeperSkinName(int id)
{
    switch (id) {
    case MinesweeperSkin::Meadow: return QCoreApplication::translate("plota::MinesweeperSkin", "Meadow");
    case MinesweeperSkin::Dunes: return QCoreApplication::translate("plota::MinesweeperSkin", "Dunes");
    case MinesweeperSkin::Arctic: return QCoreApplication::translate("plota::MinesweeperSkin", "Arctic");
    case MinesweeperSkin::Ocean: return QCoreApplication::translate("plota::MinesweeperSkin", "Ocean");
    case MinesweeperSkin::Volcano: return QCoreApplication::translate("plota::MinesweeperSkin", "Volcano");
    default: return QCoreApplication::translate("plota::MinesweeperSkin", "Midnight");
    }
}

QColor minesweeperNumberColor(int n, int skin)
{
    static const QColor kLight[9] = {
        QColor(0, 0, 0, 0), QColor(0x60, 0xA5, 0xFA), QColor(0x34, 0xD3, 0x99), QColor(0xF8, 0x71, 0x71), QColor(0xA7, 0x8B, 0xFA),
        QColor(0xFB, 0x92, 0x3C), QColor(0x22, 0xD3, 0xEE), QColor(0xF4, 0x72, 0xB6), QColor(0xCB, 0xD5, 0xE1),
    };
    static const QColor kDark[9] = {
        QColor(0, 0, 0, 0), QColor(0x1D, 0x4E, 0xD8), QColor(0x15, 0x80, 0x3D), QColor(0xDC, 0x26, 0x26), QColor(0x6D, 0x28, 0xD9),
        QColor(0xB4, 0x53, 0x09), QColor(0x0E, 0x74, 0x90), QColor(0xBE, 0x18, 0x5D), QColor(0x33, 0x41, 0x55),
    };
    n = std::clamp(n, 0, 8);
    return minesweeperSkin(skin).lightGround ? kDark[n] : kLight[n];
}

void paintTileDetail(QPainter& p, const QRectF& r, int skin, int variant)
{
    if (variant <= 0 || r.width() < 14)
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = r.width();
    const auto at = [&](qreal x, qreal y) { return QPointF(r.left() + x * s, r.top() + y * s); };
    const qreal thin = std::max(0.8, s * 0.035);
    switch (skin) {
    case MinesweeperSkin::Meadow: {
        // Tufts of grass, and now and then a flower.
        const qreal ox = variant == 1 ? 0.30 : (variant == 2 ? 0.66 : 0.52);
        const qreal oy = variant == 1 ? 0.70 : (variant == 2 ? 0.40 : 0.62);
        p.setPen(QPen(QColor(0x3E, 0x7A, 0x22, 170), thin, Qt::SolidLine, Qt::RoundCap));
        for (qreal lean : { -0.09, 0.0, 0.09 })
            p.drawLine(at(ox + lean * 0.4, oy), at(ox + lean, oy - 0.17));
        if (variant == 3) {
            p.setPen(Qt::NoPen);
            const QPointF c = at(0.28, 0.33);
            p.setBrush(QColor(255, 255, 255, 225));
            for (int i = 0; i < 5; ++i) {
                const qreal a = i * 2 * M_PI / 5;
                p.drawEllipse(c + QPointF(std::cos(a), std::sin(a)) * s * 0.062, s * 0.045, s * 0.045);
            }
            p.setBrush(QColor(0xFB, 0xBF, 0x24));
            p.drawEllipse(c, s * 0.04, s * 0.04);
        }
        break;
    }
    case MinesweeperSkin::Dunes: {
        // Ripples in the sand.
        p.setPen(QPen(QColor(0x9A, 0x6B, 0x2B, 120), thin, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < variant; ++i) {
            const qreal y = 0.36 + i * 0.2 + variant * 0.03;
            const qreal x = 0.18 + (i % 2) * 0.12;
            QPainterPath wave(at(x, y));
            wave.cubicTo(at(x + 0.14, y - 0.09), at(x + 0.24, y + 0.09), at(x + 0.42, y));
            p.drawPath(wave);
        }
        break;
    }
    case MinesweeperSkin::Arctic: {
        // Frost cracks and a sparkle.
        p.setPen(QPen(QColor(255, 255, 255, 190), thin, Qt::SolidLine, Qt::RoundCap));
        if (variant == 1) {
            p.drawLine(at(0.22, 0.70), at(0.40, 0.56));
            p.drawLine(at(0.40, 0.56), at(0.47, 0.66));
        } else if (variant == 2) {
            p.drawLine(at(0.60, 0.26), at(0.74, 0.40));
            p.drawLine(at(0.67, 0.33), at(0.60, 0.44));
        } else {
            const QPointF c = at(0.32, 0.34);
            const qreal k = s * 0.09;
            p.drawLine(c - QPointF(k, 0), c + QPointF(k, 0));
            p.drawLine(c - QPointF(0, k), c + QPointF(0, k));
        }
        break;
    }
    case MinesweeperSkin::Ocean: {
        // Little waves and bubbles.
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(200, 255, 250, 110), thin, Qt::SolidLine, Qt::RoundCap));
        if (variant < 3) {
            const qreal y = variant == 1 ? 0.62 : 0.40;
            QPainterPath wave(at(0.22, y));
            wave.quadTo(at(0.30, y - 0.10), at(0.38, y));
            wave.quadTo(at(0.46, y + 0.10), at(0.54, y));
            wave.quadTo(at(0.62, y - 0.10), at(0.70, y));
            p.drawPath(wave);
        } else {
            p.drawEllipse(at(0.36, 0.62), s * 0.06, s * 0.06);
            p.drawEllipse(at(0.52, 0.42), s * 0.04, s * 0.04);
        }
        break;
    }
    case MinesweeperSkin::Volcano: {
        // Glowing cracks in the rock.
        if (variant == 1)
            break;
        QPainterPath crack;
        if (variant == 2) {
            crack.moveTo(at(0.18, 0.62));
            crack.lineTo(at(0.36, 0.50));
            crack.lineTo(at(0.48, 0.60));
            crack.lineTo(at(0.70, 0.42));
        } else {
            crack.moveTo(at(0.62, 0.16));
            crack.lineTo(at(0.54, 0.36));
            crack.lineTo(at(0.66, 0.50));
            crack.lineTo(at(0.58, 0.74));
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0xF9, 0x73, 0x16, 70), thin * 3.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(crack);
        p.setPen(QPen(QColor(0xFD, 0xBA, 0x74, 220), thin * 1.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(crack);
        break;
    }
    default:
        break;
    }
    p.restore();
}

void paintSkinPreview(QPainter& p, const QRectF& rect, int id)
{
    const MinesweeperSkin& skin = minesweeperSkin(id);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(skin.panel);
    p.drawRoundedRect(rect, 7, 7);
    const QRectF inner = rect.adjusted(3, 3, -3, -3);
    const qreal s = std::min(inner.width() / 3, inner.height() / 2);
    const QPointF origin(inner.center().x() - 1.5 * s, inner.center().y() - s);
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 3; ++col) {
            const QRectF cell(origin.x() + col * s, origin.y() + row * s, s, s);
            const int parity = (row + col) & 1;
            const bool open = row == 1 && col >= 1;
            if (open) {
                p.fillRect(cell, skin.open[parity]);
                QFont f = p.font();
                f.setPixelSize(std::max(7, int(s * 0.66)));
                f.setBold(true);
                p.setFont(f);
                p.setPen(minesweeperNumberColor(col, id));
                p.drawText(cell, Qt::AlignCenter, QString::number(col));
                p.setPen(Qt::NoPen);
                continue;
            }
            const QRectF body = cell.adjusted(0.6, 0.6, -0.6, -0.6);
            QLinearGradient g(body.topLeft(), body.bottomLeft());
            g.setColorAt(0, skin.tileTop[parity]);
            g.setColorAt(1, skin.tileBottom[parity]);
            p.setBrush(g);
            p.drawRoundedRect(body, s * 0.16, s * 0.16);
            paintTileDetail(p, body, id, (row * 3 + col) % kTileVariants);
        }
    }
    p.restore();
}

} // namespace plota
