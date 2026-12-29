#include "Theme.h"

#include <QCoreApplication>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QStyle>
#include <QWidget>

namespace plota::theme {

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

QColor mix(const QColor& a, const QColor& b, qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t), float(a.alphaF() + (b.alphaF() - a.alphaF()) * t));
}

QColor seatColor(GameKind kind, int seat)
{
    switch (kind) {
    case GameKind::TicTacToe: return seat == 0 ? QColor(0x22, 0xD3, 0xEE) : QColor(0xF4, 0x72, 0xB6);
    case GameKind::UltimateTicTacToe: return seat == 0 ? QColor(0x38, 0xBD, 0xF8) : QColor(0xFB, 0x92, 0x3C);
    case GameKind::ConnectFour: return seat == 0 ? QColor(0xF4, 0x3F, 0x5E) : QColor(0xFB, 0xBF, 0x24);
    case GameKind::Othello:
    case GameKind::Gomoku:
    case GameKind::Chess:
        if (kind == GameKind::Chess)
            seat ^= 1; // chess: seat 0 is white
        return seat == 0 ? QColor(0x94, 0xA3, 0xB8) : QColor(0xF8, 0xFA, 0xFC);
    case GameKind::Checkers: return seat == 0 ? QColor(0xEF, 0x44, 0x44) : QColor(0xF5, 0xF0, 0xE1);
    case GameKind::DotsAndBoxes: return seat == 0 ? QColor(0x38, 0xBD, 0xF8) : QColor(0xFB, 0x92, 0x3C);
    case GameKind::Mancala: return seat == 0 ? QColor(0x22, 0xD3, 0xEE) : QColor(0xF4, 0x72, 0xB6);
    case GameKind::Minesweeper: return QColor(0x94, 0xA3, 0xB8);
    case GameKind::Spades: return seat == 0 ? QColor(0x38, 0xBD, 0xF8) : QColor(0xFB, 0x71, 0x85);
    case GameKind::Uno: {
        static const QColor kSeats[8] = { QColor(0x22, 0xD3, 0xEE), QColor(0xF4, 0x72, 0xB6), QColor(0xFB, 0xBF, 0x24),
                                          QColor(0x34, 0xD3, 0x99), QColor(0xA7, 0x8B, 0xFA), QColor(0xFB, 0x92, 0x3C),
                                          QColor(0x60, 0xA5, 0xFA), QColor(0xF8, 0x71, 0x71) };
        return kSeats[((seat % 8) + 8) % 8];
    }
    }
    return kAccent;
}

QColor gameColor(GameKind kind)
{
    switch (kind) {
    case GameKind::Chess: return QColor(0x8B, 0x5C, 0xF6);
    case GameKind::ConnectFour: return QColor(0x3B, 0x82, 0xF6);
    case GameKind::Othello: return QColor(0x10, 0xB9, 0x81);
    case GameKind::Checkers: return QColor(0xEF, 0x44, 0x44);
    case GameKind::Gomoku: return QColor(0xF5, 0x9E, 0x0B);
    case GameKind::DotsAndBoxes: return QColor(0x06, 0xB6, 0xD4);
    case GameKind::Mancala: return QColor(0xF9, 0x73, 0x16);
    case GameKind::TicTacToe: return QColor(0xEC, 0x48, 0x99);
    case GameKind::Minesweeper: return QColor(0x64, 0x74, 0x8B);
    case GameKind::Spades: return QColor(0x16, 0xA3, 0x4A);
    case GameKind::Uno: return QColor(0xE5, 0x38, 0x3B);
    case GameKind::UltimateTicTacToe: return QColor(0x0E, 0xA5, 0xE9);
    }
    return kAccent;
}

QColor levelColor(int level)
{
    static const QColor kColors[kAiLevelCount] = { QColor(0x34, 0xD3, 0x99), QColor(0x60, 0xA5, 0xFA), QColor(0xF5, 0x9E, 0x0B),
                                                   QColor(0xF4, 0x3F, 0x5E), QColor(0xA8, 0x55, 0xF7) };
    return kColors[std::clamp(level, 0, kAiLevelCount - 1)];
}

QLinearGradient accentGradient(const QRectF& r)
{
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0, QColor(0x06, 0xB6, 0xD4));
    g.setColorAt(1, QColor(0x8B, 0x5C, 0xF6));
    return g;
}

QFont font(qreal pointSize, int weight)
{
    QFont f(QStringLiteral("Vazirmatn"));
    f.setPointSizeF(pointSize);
    f.setWeight(QFont::Weight(weight));
    return f;
}

QFont symbolFont(qreal pixelSize)
{
    QFont f;
    f.setFamilies({ QStringLiteral("Segoe UI Symbol"), QStringLiteral("DejaVu Sans"),
                    QStringLiteral("Noto Sans Symbols 2"), QStringLiteral("Apple Symbols"),
                    QStringLiteral("Arial Unicode MS") });
    f.setPixelSize(std::max(1, int(pixelSize)));
    return f;
}

void paintShadow(QPainter& p, const QRectF& r, qreal radius, int spread, int alpha)
{
    p.save();
    p.setPen(Qt::NoPen);
    const int steps = 6;
    for (int i = steps; i >= 1; --i) {
        const qreal grow = spread * qreal(i) / steps;
        const int a = int(alpha * (1.0 - qreal(i) / (steps + 1)) / steps * 1.6);
        p.setBrush(QColor(0, 0, 0, a));
        p.drawRoundedRect(r.adjusted(-grow, -grow * 0.6, grow, grow * 1.2), radius + grow, radius + grow);
    }
    p.restore();
}

void paintCard(QPainter& p, const QRectF& r, qreal radius, const QColor& fill, const QColor& border)
{
    p.save();
    p.setPen(border.alpha() ? QPen(border, 1) : QPen(Qt::NoPen));
    p.setBrush(fill);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    p.restore();
}

namespace {

struct BackdropStyle {
    QColor top, bottom;
    QColor glow1, glow2;
};

const BackdropStyle& backdropStyle(int style)
{
    static const BackdropStyle kStyles[kBackdrops] = {
        { QColor(0x0B, 0x11, 0x24), QColor(0x07, 0x0B, 0x17), QColor(34, 211, 238, 38), QColor(139, 92, 246, 40) },  // Night
        { QColor(0x08, 0x18, 0x1C), QColor(0x09, 0x0D, 0x1E), QColor(52, 211, 153, 46), QColor(129, 140, 248, 48) }, // Aurora
        { QColor(0x1D, 0x10, 0x1D), QColor(0x0D, 0x09, 0x17), QColor(251, 146, 60, 44), QColor(236, 72, 153, 46) },  // Sunset
        { QColor(0x0A, 0x18, 0x12), QColor(0x06, 0x0D, 0x0B), QColor(163, 230, 53, 26), QColor(16, 185, 129, 44) },  // Forest
        { QColor(0x07, 0x1A, 0x2C), QColor(0x04, 0x0C, 0x18), QColor(56, 189, 248, 48), QColor(45, 212, 191, 40) },  // Ocean
        { QColor(0x17, 0x19, 0x1F), QColor(0x0B, 0x0C, 0x0F), QColor(203, 213, 225, 20), QColor(100, 116, 139, 30) }, // Graphite
    };
    return kStyles[std::clamp(style, 0, kBackdrops - 1)];
}

} // namespace

namespace {

void paintBackdropColors(QPainter& p, const QRectF& r, const BackdropStyle& s, const QColor& tint)
{
    QLinearGradient base(r.topLeft(), r.bottomRight());
    base.setColorAt(0, s.top);
    base.setColorAt(1, s.bottom);
    p.fillRect(r, base);
    const qreal size = std::max(r.width(), r.height());
    auto glow = [&](qreal x, qreal y, qreal reach, const QColor& color) {
        QRadialGradient g(r.left() + r.width() * x, r.top() + r.height() * y, size * reach);
        g.setColorAt(0, color);
        g.setColorAt(1, withAlpha(color, 0));
        p.fillRect(r, g);
    };
    glow(0.12, 0.05, 0.55, s.glow1);
    glow(0.92, 0.95, 0.6, s.glow2);
    if (tint.isValid())
        glow(0.45, 0.55, 0.5, withAlpha(tint, 38));
}

} // namespace

void paintBackdrop(QPainter& p, const QRectF& r, int style, const QColor& tint)
{
    const BackdropStyle& s = backdropStyle(style);
    p.save();
    if (r.width() > 600) {
        // The gradients are so soft that a small picture, smoothly enlarged, looks the same - and a
        // change of mood costs next to nothing even on a 4K screen.
        QImage small((r.size() / 5).toSize(), QImage::Format_RGB32);
        QPainter sp(&small);
        paintBackdropColors(sp, QRectF(small.rect()), s, tint);
        sp.end();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(r, small);
    } else {
        paintBackdropColors(p, r, s, tint);
    }

    // A few faint stars, always in the same places.
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    uint32_t h = 0x2545F491u;
    auto next = [&h] {
        h ^= h << 13;
        h ^= h >> 17;
        h ^= h << 5;
        return (h >> 8) / 16777216.0;
    };
    const int stars = std::clamp(int(r.width() * r.height() / 11000), 12, 260);
    for (int i = 0; i < stars; ++i) {
        const qreal x = r.left() + r.width() * next();
        const qreal y = r.top() + r.height() * next();
        const qreal radius = 0.4 + 0.8 * next() * next();
        p.setBrush(QColor(255, 255, 255, int(10 + 46 * next())));
        p.drawEllipse(QPointF(x, y), radius, radius);
    }
    p.restore();
}

void paintBackdropGlow(QPainter& p, const QRectF& r, int style)
{
    const BackdropStyle& s = backdropStyle(style);
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0, withAlpha(s.glow1, 130));
    g.setColorAt(0.5, withAlpha(mix(s.glow1, s.glow2, 0.5), 40));
    g.setColorAt(1, withAlpha(s.glow2, 130));
    p.fillRect(r, g);
}

QString backdropName(int style)
{
    switch (style) {
    case 1: return QCoreApplication::translate("plota::Theme", "Aurora");
    case 2: return QCoreApplication::translate("plota::Theme", "Sunset");
    case 3: return QCoreApplication::translate("plota::Theme", "Forest");
    case 4: return QCoreApplication::translate("plota::Theme", "Ocean");
    case 5: return QCoreApplication::translate("plota::Theme", "Graphite");
    default: return QCoreApplication::translate("plota::Theme", "Night");
    }
}

void paintLogo(QPainter& p, const QRectF& r)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(r.topLeft());
    p.scale(r.width() / 100.0, r.height() / 100.0);

    QLinearGradient tile(0, 0, 100, 100);
    tile.setColorAt(0, QColor(0x22, 0xD3, 0xEE));
    tile.setColorAt(1, QColor(0x8B, 0x5C, 0xF6));
    p.setPen(Qt::NoPen);
    p.setBrush(tile);
    p.drawRoundedRect(QRectF(2, 2, 96, 96), 24, 24);

    QLinearGradient gloss(0, 0, 0, 60);
    gloss.setColorAt(0, QColor(255, 255, 255, 60));
    gloss.setColorAt(1, QColor(255, 255, 255, 0));
    p.setBrush(gloss);
    p.drawRoundedRect(QRectF(2, 2, 96, 50), 24, 24);

    QPainterPath letter;
    letter.addRoundedRect(QRectF(26, 22, 15, 58), 7.5, 7.5);
    QPainterPath bowl;
    bowl.addEllipse(QPointF(52, 42), 21, 21);
    QPainterPath hole;
    hole.addEllipse(QPointF(52, 42), 9.5, 9.5);
    letter = letter.united(bowl.subtracted(hole));
    p.setBrush(QColor(255, 255, 255, 245));
    p.drawPath(letter);

    QRadialGradient disc(QPointF(68, 70), 11);
    disc.setColorAt(0, QColor(0xFD, 0xE6, 0x8A));
    disc.setColorAt(1, QColor(0xF5, 0x9E, 0x0B));
    p.setBrush(disc);
    p.drawEllipse(QPointF(70, 72), 10, 10);
    p.restore();
}

QString formatClock(qint64 ms)
{
    if (ms < 0)
        ms = 0;
    const qint64 totalSec = ms / 1000;
    const qint64 h = totalSec / 3600;
    const qint64 m = (totalSec % 3600) / 60;
    const qint64 s = totalSec % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    if (ms < 10000)
        return QStringLiteral("0:%1.%2").arg(s, 2, 10, QLatin1Char('0')).arg((ms % 1000) / 100);
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

void setRole(QWidget* w, const char* property, const QString& value)
{
    w->setProperty(property, value);
    w->style()->unpolish(w);
    w->style()->polish(w);
    w->update();
}

QString styleSheet()
{
    return QStringLiteral(R"QSS(
QWidget { color: #E7ECF5; }
QWidget:disabled { color: #66718C; }
QToolTip { background: #1D2644; color: #E7ECF5; border: 1px solid rgba(255,255,255,0.14); border-radius: 6px; padding: 6px 8px; }

QLabel { background: transparent; }
QLabel[role="title"] { font-size: 22pt; font-weight: 800; }
QLabel[role="h1"] { font-size: 17pt; font-weight: 800; }
QLabel[role="h2"] { font-size: 13pt; font-weight: 700; }
QLabel[role="h3"] { font-size: 11pt; font-weight: 700; }
QLabel[role="dim"] { color: #9AA5BD; }
QLabel[role="muted"] { color: #66718C; font-size: 9pt; }
QLabel[role="error"] { color: #F87171; font-size: 9pt; }
QLabel[role="success"] { color: #34D399; font-size: 9pt; }
QLabel[role="badge"] { background: rgba(34,211,238,0.14); color: #67E8F9; border-radius: 9px; padding: 3px 10px; font-size: 9pt; font-weight: 700; }
QLabel[role="code"] { font-family: "Consolas", "Courier New", monospace; font-size: 15pt; font-weight: 700; color: #FDE68A; background: rgba(251,191,36,0.10); border: 1px dashed rgba(251,191,36,0.45); border-radius: 10px; padding: 12px; }

QFrame#Card, QWidget#Card { background: rgba(24,31,54,0.80); border: 1px solid rgba(255,255,255,0.07); border-radius: 16px; }
QFrame#Sidebar { background: rgba(8,12,24,0.72); border-right: 1px solid rgba(255,255,255,0.06); }
QFrame#OverlayCard { background: #141B31; border: 1px solid rgba(255,255,255,0.10); border-radius: 18px; }
QFrame#Divider { background: rgba(255,255,255,0.08); max-height: 1px; min-height: 1px; border: none; }

QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.10); border-radius: 10px; padding: 9px 16px; color: #E7ECF5; font-weight: 600; }
QPushButton:hover { background: rgba(255,255,255,0.10); border-color: rgba(34,211,238,0.55); }
QPushButton:pressed { background: rgba(255,255,255,0.04); }
QPushButton:disabled { color: #59637B; background: rgba(255,255,255,0.03); border-color: rgba(255,255,255,0.05); }
QPushButton:focus { outline: none; }
QPushButton[variant="primary"] { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #06B6D4, stop:1 #8B5CF6); border: none; color: white; padding: 10px 18px; }
QPushButton[variant="primary"]:hover { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #22D3EE, stop:1 #A78BFA); }
QPushButton[variant="primary"]:pressed { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0891B2, stop:1 #7C3AED); }
QPushButton[variant="primary"]:disabled { background: rgba(255,255,255,0.08); color: #66718C; }
QPushButton[variant="danger"] { background: rgba(248,113,113,0.12); border: 1px solid rgba(248,113,113,0.40); color: #FCA5A5; }
QPushButton[variant="danger"]:hover { background: rgba(248,113,113,0.22); border-color: #F87171; color: #FEE2E2; }
QPushButton[variant="ghost"] { background: transparent; border: 1px solid transparent; color: #9AA5BD; }
QPushButton[variant="ghost"]:hover { color: #E7ECF5; background: rgba(255,255,255,0.06); border-color: transparent; }
QPushButton[variant="link"] { background: transparent; border: none; color: #22D3EE; padding: 2px 4px; font-weight: 600; }
QPushButton[variant="link"]:hover { color: #67E8F9; text-decoration: underline; }
QPushButton[variant="nav"] { text-align: left; padding: 11px 14px; border-radius: 11px; background: transparent; border: 1px solid transparent; color: #9AA5BD; font-weight: 600; font-size: 10.5pt; }
QPushButton[variant="nav"]:hover { background: rgba(255,255,255,0.05); color: #E7ECF5; }
QPushButton[variant="nav"]:checked { background: rgba(34,211,238,0.13); border: 1px solid rgba(34,211,238,0.25); color: #FFFFFF; }
QPushButton[variant="nav"][rail="true"] { text-align: center; padding: 11px 0px; }
QPushButton[variant="icon"] { padding: 8px; border-radius: 10px; min-width: 20px; }
QPushButton[variant="chip"] { padding: 6px 12px; border-radius: 14px; font-size: 9pt; }
QPushButton[variant="chip"]:checked { background: rgba(34,211,238,0.18); border-color: #22D3EE; color: white; }

QLineEdit, QSpinBox, QComboBox, QPlainTextEdit { background: rgba(255,255,255,0.05); border: 1px solid rgba(255,255,255,0.10); border-radius: 10px; padding: 9px 12px; selection-background-color: #0891B2; color: #E7ECF5; }
QLineEdit:hover, QSpinBox:hover, QComboBox:hover { border-color: rgba(255,255,255,0.20); }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border: 1px solid #22D3EE; background: rgba(34,211,238,0.06); }
QLineEdit[invalid="true"] { border: 1px solid #F87171; background: rgba(248,113,113,0.06); }
QLineEdit:disabled { color: #66718C; }
QSpinBox::up-button, QSpinBox::down-button { width: 0px; border: none; }
QComboBox::drop-down { border: none; width: 26px; }
QComboBox::down-arrow { image: url(:/ui/chevron-down.png); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: #182039; border: 1px solid rgba(255,255,255,0.12); border-radius: 8px; selection-background-color: rgba(34,211,238,0.25); outline: none; padding: 4px; }

QSlider::groove:horizontal { height: 6px; background: rgba(255,255,255,0.10); border-radius: 3px; }
QSlider::sub-page:horizontal { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #06B6D4, stop:1 #8B5CF6); border-radius: 3px; }
QSlider::handle:horizontal { background: white; width: 16px; height: 16px; margin: -5px 0; border-radius: 8px; }

QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: rgba(255,255,255,0.14); border-radius: 4px; min-height: 30px; }
QScrollBar::handle:vertical:hover { background: rgba(255,255,255,0.26); }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle:horizontal { background: rgba(255,255,255,0.14); border-radius: 4px; min-width: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QListWidget, QTableWidget, QTextBrowser { background: transparent; border: none; outline: none; }
QListWidget::item { padding: 6px 8px; border-radius: 8px; }
QListWidget::item:hover { background: rgba(255,255,255,0.04); }
QListWidget::item:selected { background: rgba(34,211,238,0.16); color: white; }
QTableWidget { gridline-color: transparent; selection-background-color: rgba(34,211,238,0.14); alternate-background-color: rgba(255,255,255,0.02); }
QTableWidget::item { padding: 6px; border-bottom: 1px solid rgba(255,255,255,0.05); }
QHeaderView { background: transparent; }
QHeaderView::section { background: transparent; color: #66718C; border: none; border-bottom: 1px solid rgba(255,255,255,0.08); padding: 8px 6px; font-weight: 700; font-size: 9pt; }
QTableCornerButton::section { background: transparent; border: none; }
QMenu { background: #182039; border: 1px solid rgba(255,255,255,0.12); border-radius: 8px; padding: 6px; }
QMenu::item { padding: 6px 18px; border-radius: 6px; }
QMenu::item:selected { background: rgba(34,211,238,0.2); }
)QSS");
}

} // namespace plota::theme
