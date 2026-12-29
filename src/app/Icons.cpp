#include "Icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <cmath>

namespace plota::icons {

namespace {

QPainterPath polyline(std::initializer_list<QPointF> pts, bool closed = false)
{
    QPainterPath path;
    bool first = true;
    for (const QPointF& pt : pts) {
        if (first)
            path.moveTo(pt);
        else
            path.lineTo(pt);
        first = false;
    }
    if (closed)
        path.closeSubpath();
    return path;
}

void arrowHead(QPainterPath& path, QPointF tip, qreal angleDeg, qreal size = 4.0)
{
    const qreal a = qDegreesToRadians(angleDeg);
    const QPointF left(tip.x() - size * std::cos(a - 0.6), tip.y() - size * std::sin(a - 0.6));
    const QPointF right(tip.x() - size * std::cos(a + 0.6), tip.y() - size * std::sin(a + 0.6));
    path.moveTo(left);
    path.lineTo(tip);
    path.lineTo(right);
}

void person(QPainterPath& path, qreal cx, qreal headY, qreal scale)
{
    path.addEllipse(QPointF(cx, headY), 4 * scale, 4 * scale);
    const qreal top = headY + 5.5 * scale;
    path.moveTo(cx - 8 * scale, top + 7 * scale);
    path.cubicTo(cx - 8 * scale, top + 1 * scale, cx - 4.5 * scale, top, cx, top);
    path.cubicTo(cx + 4.5 * scale, top, cx + 8 * scale, top + 1 * scale, cx + 8 * scale, top + 7 * scale);
}

} // namespace

void paint(QPainter& p, Icon id, const QRectF& rect, const QColor& color, qreal strokeScale)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(rect.topLeft());
    p.scale(rect.width() / 24.0, rect.height() / 24.0);
    QPen pen(color, 2.0 * strokeScale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    QPainterPath path;
    bool fill = false;
    switch (id) {
    case Icon::Home:
        path = polyline({ { 3, 11 }, { 12, 3.5 }, { 21, 11 } });
        path.addPath(polyline({ { 5.5, 9.5 }, { 5.5, 20.5 }, { 18.5, 20.5 }, { 18.5, 9.5 } }));
        path.addPath(polyline({ { 10, 20.5 }, { 10, 15 }, { 14, 15 }, { 14, 20.5 } }));
        break;
    case Icon::Games:
        path.addRoundedRect(QRectF(4, 4, 7, 7), 2, 2);
        path.addRoundedRect(QRectF(13, 4, 7, 7), 2, 2);
        path.addRoundedRect(QRectF(4, 13, 7, 7), 2, 2);
        path.addEllipse(QPointF(16.5, 16.5), 3.6, 3.6);
        break;
    case Icon::Online:
        path.addEllipse(QPointF(12, 12), 9, 9);
        path.addEllipse(QPointF(12, 12), 4, 9);
        path.moveTo(3, 12);
        path.lineTo(21, 12);
        break;
    case Icon::Profile:
        person(path, 12, 8, 1.0);
        break;
    case Icon::Users:
        person(path, 9, 8, 0.9);
        path.addEllipse(QPointF(17, 9), 2.8, 2.8);
        path.moveTo(16, 14);
        path.cubicTo(19, 14, 21.5, 15.5, 21.5, 19.5);
        break;
    case Icon::Trophy:
        path = polyline({ { 7, 4 }, { 17, 4 }, { 17, 9 } });
        path.cubicTo(17, 13, 14.5, 15, 12, 15);
        path.cubicTo(9.5, 15, 7, 13, 7, 9);
        path.closeSubpath();
        path.moveTo(7, 6);
        path.cubicTo(3, 6, 3, 11.5, 7.6, 11.8);
        path.moveTo(17, 6);
        path.cubicTo(21, 6, 21, 11.5, 16.4, 11.8);
        path.moveTo(12, 15);
        path.lineTo(12, 18.5);
        path.addPath(polyline({ { 8, 20.5 }, { 16, 20.5 } }));
        path.addPath(polyline({ { 9.5, 18.5 }, { 14.5, 18.5 } }));
        break;
    case Icon::Settings:
        path.addEllipse(QPointF(12, 12), 3, 3);
        path.addEllipse(QPointF(12, 12), 6.6, 6.6);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * M_PI / 4;
            path.moveTo(12 + 6.6 * std::cos(a), 12 + 6.6 * std::sin(a));
            path.lineTo(12 + 9.4 * std::cos(a), 12 + 9.4 * std::sin(a));
        }
        break;
    case Icon::Logout:
        path = polyline({ { 13, 4 }, { 5, 4 }, { 5, 20 }, { 13, 20 } });
        path.moveTo(10, 12);
        path.lineTo(21, 12);
        arrowHead(path, QPointF(21, 12), 0, 4.5);
        break;
    case Icon::Back:
        path = polyline({ { 15, 5 }, { 8, 12 }, { 15, 19 } });
        break;
    case Icon::Undo:
        path.moveTo(5, 9);
        path.lineTo(14.5, 9);
        path.cubicTo(18, 9, 20, 11.5, 20, 14.5);
        path.cubicTo(20, 17.5, 17.5, 20, 14.5, 20);
        path.lineTo(9, 20);
        path.addPath(polyline({ { 9, 5 }, { 5, 9 }, { 9, 13 } }));
        break;
    case Icon::Hint:
        path.moveTo(9, 16);
        path.cubicTo(9, 13, 6, 12, 6, 9);
        path.cubicTo(6, 5.6, 8.7, 3, 12, 3);
        path.cubicTo(15.3, 3, 18, 5.6, 18, 9);
        path.cubicTo(18, 12, 15, 13, 15, 16);
        path.closeSubpath();
        path.addPath(polyline({ { 9.5, 19 }, { 14.5, 19 } }));
        path.addPath(polyline({ { 10.5, 21.5 }, { 13.5, 21.5 } }));
        break;
    case Icon::Flag:
        path = polyline({ { 6, 21 }, { 6, 3.5 } });
        path.addPath(polyline({ { 6, 4 }, { 18.5, 4 }, { 15.5, 8.5 }, { 18.5, 13 }, { 6, 13 } }));
        break;
    case Icon::Half: {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        QFont f = theme::font(1);
        f.setPixelSize(15);
        f.setWeight(QFont::Black);
        QPainterPath text;
        text.addText(0, 0, f, QStringLiteral("\u00BD"));
        const QRectF br = text.boundingRect();
        p.translate(12 - br.center().x(), 12 - br.center().y());
        p.drawPath(text);
        p.restore();
        return;
    }
    case Icon::Restart:
        path.arcMoveTo(QRectF(4, 4, 16, 16), 60);
        path.arcTo(QRectF(4, 4, 16, 16), 60, 290);
        arrowHead(path, QPointF(16.2, 5.2), -30, 4.2);
        break;
    case Icon::SoundOn:
    case Icon::SoundOff:
        path = polyline({ { 4, 9 }, { 8, 9 }, { 13, 5 }, { 13, 19 }, { 8, 15 }, { 4, 15 } }, true);
        if (id == Icon::SoundOn) {
            path.arcMoveTo(QRectF(10, 8, 8, 8), -50);
            path.arcTo(QRectF(10, 8, 8, 8), -50, 100);
            path.arcMoveTo(QRectF(8, 5, 14, 14), -50);
            path.arcTo(QRectF(8, 5, 14, 14), -50, 100);
        } else {
            path.addPath(polyline({ { 16.5, 9.5 }, { 21, 14.5 } }));
            path.addPath(polyline({ { 21, 9.5 }, { 16.5, 14.5 } }));
        }
        break;
    case Icon::Rules:
    case Icon::Info: {
        path.addEllipse(QPointF(12, 12), 9, 9);
        p.drawPath(path);
        QFont f = theme::font(1);
        f.setPixelSize(13);
        f.setWeight(QFont::Black);
        QPainterPath text;
        text.addText(0, 0, f, id == Icon::Rules ? QStringLiteral("?") : QStringLiteral("i"));
        const QRectF br = text.boundingRect();
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.translate(12 - br.center().x(), 12.3 - br.center().y());
        p.drawPath(text);
        p.restore();
        return;
    }
    case Icon::Music:
    case Icon::MusicOff: {
        // Two beamed eighth notes; "off" dims them and strikes them through.
        const bool off = id == Icon::MusicOff;
        QColor notes = color;
        if (off)
            notes.setAlphaF(color.alphaF() * 0.55);
        p.setPen(QPen(notes, 1.9 * strokeScale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(9.6, 17.2), QPointF(9.6, 6.2));
        p.drawLine(QPointF(19.4, 15.2), QPointF(19.4, 4.2));
        p.setPen(Qt::NoPen);
        p.setBrush(notes);
        p.drawPolygon(QPolygonF({ QPointF(8.65, 5.4), QPointF(20.35, 3.0), QPointF(20.35, 6.6), QPointF(8.65, 9.0) }));
        p.save();
        p.translate(6.9, 17.6);
        p.rotate(-22);
        p.drawEllipse(QPointF(0, 0), 3.2, 2.4);
        p.restore();
        p.save();
        p.translate(16.7, 15.6);
        p.rotate(-22);
        p.drawEllipse(QPointF(0, 0), 3.2, 2.4);
        p.restore();
        if (off) {
            p.setPen(QPen(color, 2.0 * strokeScale, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(3.5, 3.5), QPointF(20.5, 20.5));
        }
        p.restore();
        return;
    }
    case Icon::Chat:
        path.addRoundedRect(QRectF(3, 4, 18, 13), 4, 4);
        path.addPath(polyline({ { 8, 17 }, { 7, 21 }, { 12.5, 17 } }));
        break;
    case Icon::Send:
        path = polyline({ { 3, 11 }, { 21, 3 }, { 14, 21 }, { 11, 13 } }, true);
        path.addPath(polyline({ { 11, 13 }, { 21, 3 } }));
        break;
    case Icon::Play:
        path = polyline({ { 7.5, 4.5 }, { 19, 12 }, { 7.5, 19.5 } }, true);
        fill = true;
        break;
    case Icon::Pause:
        path.addRoundedRect(QRectF(6.5, 5, 3.5, 14), 1, 1);
        path.addRoundedRect(QRectF(14, 5, 3.5, 14), 1, 1);
        fill = true;
        break;
    case Icon::Server:
        path.addRoundedRect(QRectF(4, 4, 16, 7), 2, 2);
        path.addRoundedRect(QRectF(4, 13, 16, 7), 2, 2);
        path.addEllipse(QPointF(8, 7.5), 0.8, 0.8);
        path.addEllipse(QPointF(8, 16.5), 0.8, 0.8);
        break;
    case Icon::Plus:
        path = polyline({ { 12, 5 }, { 12, 19 } });
        path.addPath(polyline({ { 5, 12 }, { 19, 12 } }));
        break;
    case Icon::Close:
        path = polyline({ { 6, 6 }, { 18, 18 } });
        path.addPath(polyline({ { 18, 6 }, { 6, 18 } }));
        break;
    case Icon::Copy:
        path.addRoundedRect(QRectF(8.5, 8.5, 11.5, 11.5), 2.5, 2.5);
        path.addPath(polyline({ { 15.5, 6 }, { 15.5, 4 }, { 4, 4 }, { 4, 15.5 }, { 6, 15.5 } }));
        break;
    case Icon::Edit:
        path = polyline({ { 4, 20 }, { 5, 15 }, { 16, 4 }, { 20, 8 }, { 9, 19 } }, true);
        path.addPath(polyline({ { 13.5, 6.5 }, { 17.5, 10.5 } }));
        break;
    case Icon::Clock:
        path.addEllipse(QPointF(12, 12), 9, 9);
        path.addPath(polyline({ { 12, 7 }, { 12, 12 }, { 15.5, 14 } }));
        break;
    case Icon::Robot:
        path.addRoundedRect(QRectF(5, 8, 14, 11), 3, 3);
        path.addPath(polyline({ { 12, 8 }, { 12, 4.5 } }));
        path.addEllipse(QPointF(12, 3.6), 1.1, 1.1);
        path.addEllipse(QPointF(9.5, 13.5), 1.2, 1.2);
        path.addEllipse(QPointF(14.5, 13.5), 1.2, 1.2);
        path.addPath(polyline({ { 3, 12 }, { 3, 15 } }));
        path.addPath(polyline({ { 21, 12 }, { 21, 15 } }));
        break;
    case Icon::Lan:
        path.addRoundedRect(QRectF(9, 3, 6, 5), 1.2, 1.2);
        path.addRoundedRect(QRectF(3, 16, 6, 5), 1.2, 1.2);
        path.addRoundedRect(QRectF(15, 16, 6, 5), 1.2, 1.2);
        path.addPath(polyline({ { 12, 8 }, { 12, 12 } }));
        path.addPath(polyline({ { 6, 16 }, { 6, 12 }, { 18, 12 }, { 18, 16 } }));
        break;
    case Icon::Crown:
        path = polyline({ { 4.5, 17 }, { 3.5, 7.5 }, { 8.5, 11 }, { 12, 5 }, { 15.5, 11 }, { 20.5, 7.5 }, { 19.5, 17 } }, true);
        path.addPath(polyline({ { 5, 20.5 }, { 19, 20.5 } }));
        break;
    case Icon::Eye:
    case Icon::EyeOff:
        path.moveTo(2.5, 12);
        path.cubicTo(5.5, 6.5, 18.5, 6.5, 21.5, 12);
        path.cubicTo(18.5, 17.5, 5.5, 17.5, 2.5, 12);
        path.addEllipse(QPointF(12, 12), 3, 3);
        if (id == Icon::EyeOff)
            path.addPath(polyline({ { 4, 4 }, { 20, 20 } }));
        break;
    case Icon::First:
        path = polyline({ { 6, 5 }, { 6, 19 } });
        path.addPath(polyline({ { 18, 5 }, { 9.5, 12 }, { 18, 19 } }, true));
        break;
    case Icon::Prev:
        path = polyline({ { 16, 5 }, { 7.5, 12 }, { 16, 19 } }, true);
        break;
    case Icon::Next:
        path = polyline({ { 8, 5 }, { 16.5, 12 }, { 8, 19 } }, true);
        break;
    case Icon::Last:
        path = polyline({ { 6, 5 }, { 14.5, 12 }, { 6, 19 } }, true);
        path.addPath(polyline({ { 18, 5 }, { 18, 19 } }));
        break;
    case Icon::Check:
        path = polyline({ { 5, 12.5 }, { 10, 17.5 }, { 19, 7 } });
        break;
    case Icon::Folder:
        path = polyline({ { 3, 6 }, { 9, 6 }, { 11, 8.5 }, { 21, 8.5 }, { 21, 19 }, { 3, 19 } }, true);
        break;
    case Icon::Code:
        path = polyline({ { 8, 7 }, { 3, 12 }, { 8, 17 } });
        path.addPath(polyline({ { 16, 7 }, { 21, 12 }, { 16, 17 } }));
        path.addPath(polyline({ { 14, 5 }, { 10, 19 } }));
        break;
    case Icon::Star: {
        QPolygonF star;
        for (int i = 0; i < 10; ++i) {
            const qreal r = i % 2 == 0 ? 9.5 : 4.2;
            const qreal a = -M_PI / 2 + i * M_PI / 5;
            star << QPointF(12 + r * std::cos(a), 12.5 + r * std::sin(a));
        }
        path.addPolygon(star);
        path.closeSubpath();
        fill = true;
        break;
    }
    case Icon::Heart:
        path.moveTo(12, 20.5);
        path.cubicTo(5, 15.5, 2.5, 12, 2.5, 8.6);
        path.cubicTo(2.5, 5.6, 4.8, 3.6, 7.4, 3.6);
        path.cubicTo(9.4, 3.6, 11.1, 4.7, 12, 6.6);
        path.cubicTo(12.9, 4.7, 14.6, 3.6, 16.6, 3.6);
        path.cubicTo(19.2, 3.6, 21.5, 5.6, 21.5, 8.6);
        path.cubicTo(21.5, 12, 19, 15.5, 12, 20.5);
        fill = true;
        break;
    case Icon::Lock:
        path.addRoundedRect(QRectF(5, 10.5, 14, 10), 2.4, 2.4);
        path.moveTo(8, 10.5);
        path.lineTo(8, 8);
        path.cubicTo(8, 2.8, 16, 2.8, 16, 8);
        path.lineTo(16, 10.5);
        break;
    case Icon::Calendar:
        path.addRoundedRect(QRectF(3.5, 5, 17, 15.5), 2.6, 2.6);
        path.addPath(polyline({ { 3.5, 10 }, { 20.5, 10 } }));
        path.addPath(polyline({ { 8, 3 }, { 8, 6.5 } }));
        path.addPath(polyline({ { 16, 3 }, { 16, 6.5 } }));
        path.addPath(polyline({ { 8.5, 15.2 }, { 11, 17.4 }, { 15.8, 13 } }));
        break;
    case Icon::Percent:
        path.addEllipse(QPointF(7, 7), 3, 3);
        path.addEllipse(QPointF(17, 17), 3, 3);
        path.addPath(polyline({ { 19, 5 }, { 5, 19 } }));
        break;
    case Icon::Expand:
        path = polyline({ { 4, 9.5 }, { 4, 4 }, { 9.5, 4 } });
        path.addPath(polyline({ { 14.5, 4 }, { 20, 4 }, { 20, 9.5 } }));
        path.addPath(polyline({ { 20, 14.5 }, { 20, 20 }, { 14.5, 20 } }));
        path.addPath(polyline({ { 9.5, 20 }, { 4, 20 }, { 4, 14.5 } }));
        break;
    case Icon::Collapse:
        path = polyline({ { 9.5, 4 }, { 9.5, 9.5 }, { 4, 9.5 } });
        path.addPath(polyline({ { 20, 9.5 }, { 14.5, 9.5 }, { 14.5, 4 } }));
        path.addPath(polyline({ { 14.5, 20 }, { 14.5, 14.5 }, { 20, 14.5 } }));
        path.addPath(polyline({ { 4, 14.5 }, { 9.5, 14.5 }, { 9.5, 20 } }));
        break;
    case Icon::Panel:
        path.addRoundedRect(QRectF(3, 4.5, 18, 15), 2.6, 2.6);
        path.addPath(polyline({ { 14.5, 4.5 }, { 14.5, 19.5 } }));
        break;
    case Icon::Coach:
        // A graduation cap.
        path = polyline({ { 12, 4.5 }, { 22, 9.2 }, { 12, 14 }, { 2, 9.2 } }, true);
        path.moveTo(6.2, 11.4);
        path.lineTo(6.2, 16);
        path.cubicTo(8, 19.4, 16, 19.4, 17.8, 16);
        path.lineTo(17.8, 11.4);
        path.addPath(polyline({ { 22, 9.2 }, { 22, 15 } }));
        break;
    case Icon::Chart:
        path = polyline({ { 4, 4 }, { 4, 20 }, { 20, 20 } });
        path.addPath(polyline({ { 7.5, 15.5 }, { 11, 10.5 }, { 14, 13 }, { 19, 6.5 } }));
        break;
    case Icon::Spark:
        path.moveTo(12, 3);
        path.cubicTo(12.8, 9, 15, 11.2, 21, 12);
        path.cubicTo(15, 12.8, 12.8, 15, 12, 21);
        path.cubicTo(11.2, 15, 9, 12.8, 3, 12);
        path.cubicTo(9, 11.2, 11.2, 9, 12, 3);
        fill = true;
        break;
    }
    if (fill) {
        p.setBrush(color);
        pen.setWidthF(1.2 * strokeScale);
        p.setPen(pen);
    }
    p.drawPath(path);
    p.restore();
}

QIcon icon(Icon id, const QColor& color)
{
    QIcon result;
    for (int size : { 24, 48, 72 }) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(p, id, QRectF(0, 0, size, size), color, size <= 24 ? 1.0 : 0.95);
        p.end();
        result.addPixmap(pm, QIcon::Normal);
        QPixmap disabled(size, size);
        disabled.fill(Qt::transparent);
        QPainter pd(&disabled);
        paint(pd, id, QRectF(0, 0, size, size), theme::withAlpha(color, 90));
        pd.end();
        result.addPixmap(disabled, QIcon::Disabled);
    }
    return result;
}

} // namespace plota::icons
