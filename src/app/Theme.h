#pragma once

#include "GameTypes.h"

#include <QColor>
#include <QFont>
#include <QLinearGradient>
#include <QRectF>
#include <QString>

class QPainter;
class QWidget;

namespace plota::theme {

// Palette ---------------------------------------------------------------
inline const QColor kBg0 { 0x08, 0x0C, 0x18 };
inline const QColor kBg1 { 0x0D, 0x13, 0x24 };
inline const QColor kSurface { 0x15, 0x1C, 0x33 };
inline const QColor kSurfaceHi { 0x1D, 0x26, 0x44 };
inline const QColor kBorder { 255, 255, 255, 24 };
inline const QColor kText { 0xE7, 0xEC, 0xF5 };
inline const QColor kTextDim { 0x9A, 0xA5, 0xBD };
inline const QColor kTextMuted { 0x66, 0x71, 0x8C };
inline const QColor kAccent { 0x22, 0xD3, 0xEE };
inline const QColor kAccent2 { 0xA7, 0x8B, 0xFA };
inline const QColor kSuccess { 0x34, 0xD3, 0x99 };
inline const QColor kDanger { 0xF8, 0x71, 0x71 };
inline const QColor kWarning { 0xFB, 0xBF, 0x24 };

QColor seatColor(GameKind kind, int seat);   // colour that represents a side in UI chrome
QColor gameColor(GameKind kind);             // accent hue of each game
QColor levelColor(int level);                // computer levels, from friendly green to violet
QColor withAlpha(const QColor& c, int alpha);
QColor mix(const QColor& a, const QColor& b, qreal t);

QLinearGradient accentGradient(const QRectF& r);

QString styleSheet();
QFont font(qreal pointSize, int weight = QFont::Normal);
QFont symbolFont(qreal pixelSize); // font with chess glyphs

// Soft drop shadow made of stacked translucent rounded rectangles (cheap, no QGraphicsEffect).
void paintShadow(QPainter& p, const QRectF& r, qreal radius, int spread = 14, int alpha = 70);
void paintCard(QPainter& p, const QRectF& r, qreal radius, const QColor& fill, const QColor& border = kBorder);

// Background used behind every page: gradient, soft colour glows and a hint of stars. `style` is the
// player's choice (0..kBackdrops-1); `tint` is the mood of the current screen.
constexpr int kBackdrops = 6;
void paintBackdrop(QPainter& p, const QRectF& r, int style = 0, const QColor& tint = {});
void paintBackdropGlow(QPainter& p, const QRectF& r, int style); // stronger colours for a small swatch
QString backdropName(int style);

// Application logo (rounded gradient tile with a stylised "P" made of game pieces).
void paintLogo(QPainter& p, const QRectF& r);

// Format a clock value, e.g. 4:05 or 0:09.7 when under ten seconds.
QString formatClock(qint64 ms);

// Mark a widget with a QSS role/variant property and refresh its style.
void setRole(QWidget* w, const char* property, const QString& value);

} // namespace plota::theme
