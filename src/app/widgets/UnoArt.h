#pragma once

#include "games/Uno.h"

#include <QColor>
#include <QPixmap>
#include <QRectF>
#include <QString>

class QPainter;

namespace plota::unoart {

QColor color(int unoColor);      // card colour (NoColor = the black of wild cards)
QColor lightColor(int unoColor); // a brighter tone for glows
QString colorName(int unoColor);
QString cardName(const uno::Card& card); // "Red 7", "Blue Skip", "Wild Draw Four"...
QString valueName(const uno::Card& card); // "7", "Skip", "Draw Two", "Wild"...
QString cardHelp(const uno::Card& card); // one-line explanation of what the card does

void paintFace(QPainter& p, const QRectF& rect, const uno::Card& card);
void paintBack(QPainter& p, const QRectF& rect);
// The four-colour wheel used on wild cards and the colour picker; `highlight` enlarges one colour.
void paintColorWheel(QPainter& p, const QPointF& centre, qreal radius, int highlight = -1);

QPixmap facePixmap(const uno::Card& card, const QSize& size, qreal dpr);
QPixmap backPixmap(const QSize& size, qreal dpr);
qreal cornerRadius(const QRectF& rect);

} // namespace plota::unoart
