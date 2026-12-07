#pragma once

#include <QColor>
#include <QPainterPath>
#include <QPixmap>
#include <QRectF>

class QPainter;

namespace plota::cardart {

// Vector suit symbol (0 clubs, 1 diamonds, 2 hearts, 3 spades) fitted into `box`.
QPainterPath suitPath(int suit, const QRectF& box);
QColor suitColor(int suit); // ink colour on a white card face

// Draws a playing card directly (crisp at any size).
void paintFace(QPainter& p, const QRectF& rect, int card);
void paintBack(QPainter& p, const QRectF& rect);

// Cached renderings for animated tables; `size` is in device-independent pixels.
QPixmap facePixmap(int card, const QSize& size, qreal dpr);
QPixmap backPixmap(const QSize& size, qreal dpr);

// Card outline radius used by both the face and the back.
qreal cornerRadius(const QRectF& rect);

} // namespace plota::cardart
