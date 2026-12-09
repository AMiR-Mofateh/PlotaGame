#pragma once

#include <QColor>
#include <QPainterPath>
#include <QPixmap>
#include <QRectF>
#include <QString>

class QPainter;

namespace plota::cardart {

// Visual styles of the standard 52-card deck (faces and backs).
enum Theme : int { Classic = 0, Royal = 1, Midnight = 2, FourColor = 3 };
constexpr int kThemeCount = 4;
void setTheme(int theme); // changes every card drawn from now on (the caches are keyed by theme)
int theme();
QString themeName(int theme);

// Vector suit symbol (0 clubs, 1 diamonds, 2 hearts, 3 spades) fitted into `box`.
QPainterPath suitPath(int suit, const QRectF& box);
QColor suitColor(int suit); // ink colour of a suit in the current theme

// Draws a playing card directly (crisp at any size); `themeOverride` >= 0 draws another theme.
void paintFace(QPainter& p, const QRectF& rect, int card, int themeOverride = -1);
void paintBack(QPainter& p, const QRectF& rect, int themeOverride = -1);

// Cached renderings for animated tables; `size` is in device-independent pixels.
QPixmap facePixmap(int card, const QSize& size, qreal dpr);
QPixmap backPixmap(const QSize& size, qreal dpr);

// Card outline radius used by both the face and the back.
qreal cornerRadius(const QRectF& rect);

} // namespace plota::cardart
