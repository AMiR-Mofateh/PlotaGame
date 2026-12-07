#include "MinesweeperView.h"

#include "AppContext.h"
#include "Theme.h"
#include "game/BoardView.h"
#include "games/Minesweeper.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace plota {

using namespace boardpaint;

namespace {

constexpr int kRevealMs = 170;
constexpr int kRippleStepMs = 16;
constexpr int kFlagMs = 220;
constexpr int kMineStepMs = 38;
constexpr qreal kGap = 0.07; // fraction of a cell left between tiles

const QColor kTileTop(0x3A, 0x48, 0x75);
const QColor kTileBottom(0x2A, 0x35, 0x5A);
const QColor kOpen(0x10, 0x17, 0x2B);
const QColor kOpenLine(255, 255, 255, 14);

qreal clamp01(qreal t)
{
    return std::clamp(t, 0.0, 1.0);
}

qreal animFactor()
{
    const qreal f = app().animationFactor();
    return f <= 0 ? 0.0 : f;
}

} // namespace

QColor MinesweeperView::numberColor(int n)
{
    static const QColor kColors[9] = {
        QColor(0, 0, 0, 0), QColor(0x60, 0xA5, 0xFA), QColor(0x34, 0xD3, 0x99), QColor(0xF8, 0x71, 0x71), QColor(0xA7, 0x8B, 0xFA),
        QColor(0xFB, 0x92, 0x3C), QColor(0x22, 0xD3, 0xEE), QColor(0xF4, 0x72, 0xB6), QColor(0xCB, 0xD5, 0xE1),
    };
    return kColors[std::clamp(n, 0, 8)];
}

void MinesweeperView::paintMine(QPainter& p, const QPointF& c, qreal r, qreal alpha)
{
    p.save();
    p.setOpacity(p.opacity() * alpha);
    p.setPen(QPen(QColor(0x0B, 0x10, 0x20), r * 0.2, Qt::SolidLine, Qt::RoundCap));
    for (int i = 0; i < 8; ++i) {
        const qreal a = i * M_PI / 4;
        p.drawLine(c + QPointF(std::cos(a), std::sin(a)) * r * 0.55, c + QPointF(std::cos(a), std::sin(a)) * r * 1.05);
    }
    QRadialGradient body(c - QPointF(r * 0.25, r * 0.25), r * 1.1);
    body.setColorAt(0, QColor(0x47, 0x55, 0x69));
    body.setColorAt(1, QColor(0x05, 0x08, 0x12));
    p.setPen(Qt::NoPen);
    p.setBrush(body);
    p.drawEllipse(c, r * 0.72, r * 0.72);
    p.setBrush(QColor(255, 255, 255, 190));
    p.drawEllipse(c - QPointF(r * 0.26, r * 0.26), r * 0.17, r * 0.17);
    p.restore();
}

void MinesweeperView::paintFlag(QPainter& p, const QRectF& cell, qreal scale)
{
    if (scale <= 0.01)
        return;
    p.save();
    const QPointF base(cell.center().x(), cell.bottom() - cell.height() * 0.2);
    p.translate(base);
    p.scale(scale, scale);
    p.translate(-base);
    const qreal h = cell.height();
    const qreal poleX = cell.center().x() - h * 0.06;
    p.setPen(QPen(QColor(0xE2, 0xE8, 0xF0), std::max(1.2, h * 0.06), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(poleX, cell.top() + h * 0.2), QPointF(poleX, cell.bottom() - h * 0.24));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xE2, 0xE8, 0xF0, 200));
    p.drawRoundedRect(QRectF(poleX - h * 0.17, cell.bottom() - h * 0.27, h * 0.34, h * 0.07), h * 0.03, h * 0.03);
    QPainterPath flag;
    flag.moveTo(poleX + h * 0.02, cell.top() + h * 0.2);
    flag.quadTo(poleX + h * 0.2, cell.top() + h * 0.24, poleX + h * 0.3, cell.top() + h * 0.31);
    flag.quadTo(poleX + h * 0.18, cell.top() + h * 0.4, poleX + h * 0.02, cell.top() + h * 0.46);
    flag.closeSubpath();
    QLinearGradient g(QPointF(poleX, 0), QPointF(poleX + h * 0.3, 0));
    g.setColorAt(0, QColor(0xF4, 0x3F, 0x5E));
    g.setColorAt(1, QColor(0xFB, 0x71, 0x85));
    p.setBrush(g);
    p.drawPath(flag);
    p.restore();
}

MinesweeperView::MinesweeperView(QWidget* parent)
    : QWidget(parent)
    , m_timer(new QTimer(this))
    , m_longPress(new QTimer(this))
{
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_clock.start();
    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, [this] {
        update();
        if (now() > m_animateUntil && m_hintCell < 0)
            m_timer->stop();
    });
    m_longPress->setSingleShot(true);
    m_longPress->setInterval(450);
    connect(m_longPress, &QTimer::timeout, this, [this] {
        if (!m_game || m_pressed < 0 || m_game->isRevealed(m_pressed) || m_game->isOver())
            return;
        m_longPressFired = true;
        emit flagRequested(m_pressed);
    });
}

void MinesweeperView::setGame(const Minesweeper* game)
{
    m_game = game;
    const size_t cells = game ? size_t(game->cellCount()) : 0;
    m_revealAt.assign(cells, -1);
    m_flagAt.assign(cells, -1);
    m_mineAt.assign(cells, -1);
    m_lossAt = -1;
    m_winAt = -1;
    m_hover = -1;
    m_pressed = -1;
    m_hintCell = -1;
    m_tileSize = 0;
    updateGeometry();
    update();
}

QSize MinesweeperView::sizeHint() const
{
    if (!m_game)
        return { 640, 480 };
    return { m_game->cols() * 36 + 24, m_game->rows() * 36 + 24 };
}

qreal MinesweeperView::cellSize() const
{
    if (!m_game)
        return 0;
    const qreal pad = 12;
    const qreal s = std::min((width() - 2 * pad) / m_game->cols(), (height() - 2 * pad) / m_game->rows());
    return std::clamp(std::floor(s), 8.0, 52.0);
}

QRectF MinesweeperView::boardRect() const
{
    if (!m_game)
        return {};
    const qreal s = cellSize();
    const QSizeF size(s * m_game->cols(), s * m_game->rows());
    return QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size);
}

QRectF MinesweeperView::cellRect(int cell) const
{
    const qreal s = cellSize();
    const QRectF b = boardRect();
    const int col = m_game->colOf(cell);
    const int row = m_game->rowOf(cell);
    // Mirror the columns in right-to-left layouts? No: the field is a picture, keep it as is.
    return QRectF(b.left() + col * s, b.top() + row * s, s, s);
}

int MinesweeperView::cellAt(const QPointF& pos) const
{
    if (!m_game)
        return -1;
    const QRectF b = boardRect();
    if (!b.contains(pos))
        return -1;
    const qreal s = cellSize();
    const int col = std::clamp(int((pos.x() - b.left()) / s), 0, m_game->cols() - 1);
    const int row = std::clamp(int((pos.y() - b.top()) / s), 0, m_game->rows() - 1);
    return m_game->index(col, row);
}

QPointF MinesweeperView::pointForCell(int cell) const
{
    return m_game ? cellRect(cell).center() : QPointF();
}

void MinesweeperView::kick(int durationMs)
{
    m_animateUntil = std::max(m_animateUntil, now() + durationMs);
    if (!m_timer->isActive())
        m_timer->start();
}

void MinesweeperView::updateCell(int cell)
{
    if (m_game && cell >= 0)
        update(cellRect(cell).adjusted(-2, -2, 2, 2).toAlignedRect());
}

void MinesweeperView::animateReveal(const std::vector<int>& cells, int origin)
{
    if (!m_game || cells.empty())
        return;
    const qreal f = animFactor();
    const int oc = origin >= 0 ? m_game->colOf(origin) : m_game->colOf(cells.front());
    const int orow = origin >= 0 ? m_game->rowOf(origin) : m_game->rowOf(cells.front());
    int longest = 0;
    for (int c : cells) {
        const int dist = std::max(std::abs(m_game->colOf(c) - oc), std::abs(m_game->rowOf(c) - orow));
        const int delay = int(dist * kRippleStepMs * f);
        m_revealAt[size_t(c)] = now() + delay;
        longest = std::max(longest, delay);
    }
    if (m_hintCell >= 0 && m_game->isRevealed(m_hintCell))
        clearHint();
    kick(longest + int(kRevealMs * std::max(f, 0.01)) + 30);
}

void MinesweeperView::animateFlag(int cell)
{
    if (!m_game || cell < 0)
        return;
    m_flagAt[size_t(cell)] = now();
    if (cell == m_hintCell)
        clearHint();
    kick(kFlagMs + 20);
}

void MinesweeperView::animateLoss()
{
    if (!m_game)
        return;
    const qreal f = animFactor();
    m_lossAt = now();
    const int ex = m_game->explodedCell();
    const int ec = ex >= 0 ? m_game->colOf(ex) : 0;
    const int er = ex >= 0 ? m_game->rowOf(ex) : 0;
    int longest = 0;
    for (int c = 0; c < m_game->cellCount(); ++c) {
        if (!m_game->isMine(c))
            continue;
        const int dist = std::max(std::abs(m_game->colOf(c) - ec), std::abs(m_game->rowOf(c) - er));
        const int delay = int((dist * kMineStepMs) * f);
        m_mineAt[size_t(c)] = now() + delay;
        longest = std::max(longest, delay);
    }
    clearHint();
    kick(longest + 400);
}

void MinesweeperView::animateWin()
{
    m_winAt = now();
    clearHint();
    kick(1400);
}

void MinesweeperView::showHint(int cell, int kind)
{
    m_hintCell = cell;
    m_hintKind = kind;
    m_hintAt = now();
    kick(100);
}

void MinesweeperView::clearHint()
{
    if (m_hintCell < 0)
        return;
    m_hintCell = -1;
    update();
}

void MinesweeperView::rebuildTiles()
{
    const qreal s = cellSize();
    if (std::abs(s - m_tileSize) < 0.01 && !m_tile.isNull())
        return;
    m_tileSize = s;
    const qreal dpr = devicePixelRatioF();
    auto make = [&](const QColor& top, const QColor& bottom, bool pressed) {
        QPixmap pm(QSize(int(std::ceil(s * dpr)), int(std::ceil(s * dpr))));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal gap = std::max(1.0, s * kGap);
        const QRectF r(gap / 2, gap / 2, s - gap, s - gap);
        const qreal radius = s * 0.16;
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, top);
        g.setColorAt(1, bottom);
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawRoundedRect(r, radius, radius);
        if (!pressed) {
            p.setPen(QPen(QColor(255, 255, 255, 46), std::max(1.0, s * 0.04)));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
            p.setPen(QPen(QColor(0, 0, 0, 70), std::max(1.0, s * 0.05)));
            p.drawLine(QPointF(r.left() + radius, r.bottom() - 0.5), QPointF(r.right() - radius, r.bottom() - 0.5));
        }
        return pm;
    };
    m_tile = make(kTileTop, kTileBottom, false);
    m_tileHover = make(kTileTop.lighter(125), kTileBottom.lighter(125), false);
    m_tilePressed = make(QColor(0x1C, 0x25, 0x40), QColor(0x22, 0x2C, 0x4B), true);
}

void MinesweeperView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    rebuildTiles();
}

void MinesweeperView::paintEvent(QPaintEvent* event)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!m_game)
        return;
    rebuildTiles();
    const qint64 t = now();
    const qreal s = cellSize();
    const QRectF board = boardRect();

    // Shake when a mine goes off.
    if (m_lossAt >= 0) {
        const qreal k = (t - m_lossAt) / 450.0;
        if (k < 1.0 && animFactor() > 0) {
            const qreal amp = s * 0.18 * (1.0 - k);
            p.translate(std::sin(k * 46.0) * amp, std::cos(k * 37.0) * amp * 0.6);
        }
    }

    // Panel behind the field.
    theme::paintShadow(p, board.adjusted(-8, -8, 8, 8), 14, 16, 60);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x0B, 0x11, 0x22));
    p.drawRoundedRect(board.adjusted(-8, -8, 8, 8), 14, 14);

    const bool lost = m_game->state() == Minesweeper::State::Lost;
    const bool won = m_game->state() == Minesweeper::State::Won;
    const bool playing = !m_game->isOver() && m_interactive;
    QFont numberFont = theme::font(10, QFont::Black);
    numberFont.setPixelSize(std::max(7, int(s * 0.58)));
    p.setFont(numberFont);

    bool chordHighlight = false;
    int chordCell = -1;
    if (m_chordPress && m_pressed >= 0 && m_game->isRevealed(m_pressed)) {
        chordHighlight = true;
        chordCell = m_pressed;
    }
    auto isChordNeighbour = [&](int c) {
        if (!chordHighlight || c == chordCell)
            return false;
        return std::abs(m_game->colOf(c) - m_game->colOf(chordCell)) <= 1 && std::abs(m_game->rowOf(c) - m_game->rowOf(chordCell)) <= 1;
    };

    const QRectF dirty = QRectF(event->rect()).adjusted(-s, -s, s, s);
    const int cells = m_game->cellCount();
    for (int c = 0; c < cells; ++c) {
        const QRectF r = cellRect(c);
        if (!dirty.intersects(r))
            continue;
        const bool revealed = m_game->isRevealed(c);
        qreal open = revealed ? 1.0 : 0.0;
        if (revealed && m_revealAt[size_t(c)] >= 0) {
            const qint64 start = m_revealAt[size_t(c)];
            open = t < start ? 0.0 : clamp01((t - start) / qreal(kRevealMs * std::max(0.01, animFactor())));
            if (animFactor() <= 0)
                open = 1.0;
        }
        const bool showMine = lost && m_game->isMine(c) && !m_game->isFlagged(c);
        qreal mineT = 0.0;
        if (showMine) {
            const qint64 start = m_mineAt[size_t(c)];
            mineT = (start < 0 || animFactor() <= 0) ? 1.0 : (t < start ? 0.0 : clamp01((t - start) / 220.0));
            if (c == m_game->explodedCell())
                mineT = 1.0;
        }

        // Opened background.
        if (open > 0.0 || mineT > 0.0) {
            const qreal o = std::max(open, mineT);
            QColor bg = kOpen;
            if (c == m_game->explodedCell())
                bg = QColor(0xB9, 0x1C, 0x1C);
            p.setPen(Qt::NoPen);
            p.setOpacity(o);
            p.setBrush(bg);
            p.drawRect(r);
            p.setPen(QPen(kOpenLine, 1));
            p.setBrush(Qt::NoBrush);
            p.drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
            p.setOpacity(1.0);
        }
        // Raised tile (shrinks away while opening).
        if (open < 1.0 && mineT < 1.0) {
            const qreal k = 1.0 - std::max(open, mineT);
            const bool hovered = playing && c == m_hover && !m_game->isFlagged(c);
            const bool pressed = playing && ((c == m_pressed && !m_chordPress && !m_game->isFlagged(c)) || isChordNeighbour(c)) &&
                                 !m_game->isFlagged(c);
            const QPixmap& tile = pressed ? m_tilePressed : (hovered ? m_tileHover : m_tile);
            p.save();
            p.setOpacity(k);
            const qreal scale = 0.7 + 0.3 * k;
            p.translate(r.center());
            p.scale(scale, scale);
            p.translate(-r.center());
            p.drawPixmap(r.topLeft(), tile);
            p.restore();
            // Win wave: a soft glow sweeping across the field.
            if (won && m_winAt >= 0) {
                const qreal phase = (t - m_winAt) / 900.0 - (m_game->colOf(c) + m_game->rowOf(c)) / qreal(m_game->cols() + m_game->rows());
                if (phase > 0 && phase < 0.6) {
                    QColor glow = theme::kSuccess;
                    glow.setAlpha(int(140 * std::sin(phase / 0.6 * M_PI)));
                    p.setPen(Qt::NoPen);
                    p.setBrush(glow);
                    p.drawRoundedRect(r.adjusted(s * kGap, s * kGap, -s * kGap, -s * kGap), s * 0.16, s * 0.16);
                }
            }
        }
        // Content.
        if (revealed && !m_game->isMine(c) && m_game->adjacentMines(c) > 0 && open > 0.0) {
            const qreal pop = easeOutBack(open);
            p.save();
            p.setOpacity(open);
            p.translate(r.center());
            p.scale(0.6 + 0.4 * pop, 0.6 + 0.4 * pop);
            p.translate(-r.center());
            p.setPen(numberColor(m_game->adjacentMines(c)));
            p.drawText(r, Qt::AlignCenter, QString::number(m_game->adjacentMines(c)));
            p.restore();
        }
        if (showMine && mineT > 0.0)
            paintMine(p, r.center(), s * 0.34 * easeOutBack(mineT), mineT);
        if (m_game->isFlagged(c) && !revealed) {
            qreal k = 1.0;
            if (m_flagAt[size_t(c)] >= 0 && animFactor() > 0)
                k = easeOutBack(clamp01((t - m_flagAt[size_t(c)]) / qreal(kFlagMs)));
            paintFlag(p, r, k);
            if (lost && !m_game->isMine(c)) {
                // Wrong flag.
                p.setPen(QPen(QColor(0xF8, 0x71, 0x71), std::max(1.5, s * 0.08), Qt::SolidLine, Qt::RoundCap));
                p.drawLine(r.topLeft() + QPointF(s * 0.25, s * 0.25), r.bottomRight() - QPointF(s * 0.25, s * 0.25));
                p.drawLine(r.topRight() + QPointF(-s * 0.25, s * 0.25), r.bottomLeft() + QPointF(s * 0.25, -s * 0.25));
            }
        }
    }

    // Hint highlight.
    if (m_hintCell >= 0 && m_hintCell < cells) {
        const QRectF r = cellRect(m_hintCell);
        static const QColor kHintColors[4] = { theme::kSuccess, theme::kDanger, theme::kWarning, QColor(0xFB, 0xBF, 0x24) };
        const qreal pulse = 0.5 + 0.5 * std::sin((t - m_hintAt) / 180.0);
        glowRing(p, r.center(), s * (0.48 + 0.06 * pulse), kHintColors[std::clamp(m_hintKind, 0, 3)], 0.6 + 0.4 * pulse);
    }
}

void MinesweeperView::mousePressEvent(QMouseEvent* event)
{
    if (!m_game || !m_interactive || m_game->isOver())
        return;
    const int cell = cellAt(event->position());
    if (cell < 0)
        return;
    m_longPressFired = false;
    const Qt::MouseButtons both = Qt::LeftButton | Qt::RightButton;
    if ((event->buttons() & both) == both || event->button() == Qt::MiddleButton) {
        m_chordPress = true;
        m_pressed = cell;
        m_longPress->stop();
        update();
        return;
    }
    if (event->button() == Qt::RightButton) {
        if (m_game->isRevealed(cell)) {
            m_chordPress = true; // right-click on a number chords on release
            m_pressed = cell;
            update();
        } else {
            emit flagRequested(cell);
        }
        return;
    }
    if (event->button() == Qt::LeftButton) {
        m_pressed = cell;
        m_chordPress = m_game->isRevealed(cell);
        if (!m_game->isRevealed(cell) && !m_flagMode)
            m_longPress->start();
        update();
    }
}

void MinesweeperView::mouseMoveEvent(QMouseEvent* event)
{
    const int cell = cellAt(event->position());
    if (cell != m_hover) {
        const int old = m_hover;
        m_hover = cell;
        updateCell(old);
        updateCell(cell);
    }
    if (m_pressed >= 0 && cell != m_pressed && (event->buttons() & (Qt::LeftButton | Qt::RightButton | Qt::MiddleButton))) {
        m_longPress->stop();
        if (cell >= 0) {
            m_pressed = cell;
            if (!m_chordPress)
                m_chordPress = m_game && m_game->isRevealed(cell);
        }
        update();
    }
}

void MinesweeperView::mouseReleaseEvent(QMouseEvent* event)
{
    m_longPress->stop();
    if (!m_game || m_pressed < 0) {
        m_pressed = -1;
        m_chordPress = false;
        return;
    }
    const int cell = cellAt(event->position());
    const int pressed = m_pressed;
    const bool chord = m_chordPress;
    const bool stillHeld = (event->buttons() & (Qt::LeftButton | Qt::RightButton)) != 0;
    if (stillHeld && chord)
        return; // wait for the second button of a two-button chord
    m_pressed = -1;
    m_chordPress = false;
    update();
    if (m_longPressFired || cell != pressed || m_game->isOver()) {
        m_longPressFired = false;
        return;
    }
    if (m_game->isRevealed(cell)) {
        if (chord)
            emit chordRequested(cell);
        return;
    }
    if (event->button() == Qt::LeftButton) {
        if (m_flagMode)
            emit flagRequested(cell);
        else if (!m_game->isFlagged(cell))
            emit revealRequested(cell);
    }
}

void MinesweeperView::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    const int old = m_hover;
    m_hover = -1;
    updateCell(old);
}

} // namespace plota
