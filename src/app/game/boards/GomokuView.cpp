#include "GomokuView.h"

#include "Theme.h"
#include "game/GameSession.h"
#include "games/Gomoku.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <cmath>
#include <random>

namespace plota {

using namespace boardpaint;

namespace {
constexpr int N = Gomoku::kSize;
}

GomokuView::GomokuView(QWidget* parent)
    : BoardView(parent)
{
}

qreal GomokuView::step() const
{
    return boardRect().width() / (N - 1 + 1.6);
}

QPointF GomokuView::origin() const
{
    const QRectF b = boardRect();
    return QPointF(b.left() + step() * 0.8, b.top() + step() * 0.8);
}

QPointF GomokuView::point(int cell) const
{
    const qreal s = step();
    return origin() + QPointF((cell % N) * s, (cell / N) * s);
}

int GomokuView::cellAt(const QPointF& pos) const
{
    const qreal s = step();
    const QPointF rel = (pos - origin()) / s;
    const int col = int(std::lround(rel.x()));
    const int row = int(std::lround(rel.y()));
    if (col < 0 || col >= N || row < 0 || row >= N)
        return -1;
    if (std::hypot(rel.x() - col, rel.y() - row) > 0.48)
        return -1;
    return row * N + col;
}

void GomokuView::updateAmbient(bool on)
{
    if (on != m_ambientOn) {
        m_ambientOn = on;
        setAmbient(on);
    }
}

void GomokuView::onMove(const Move& m, int, const IGame&)
{
    m_animCell = m.to;
    startAnimation(260);
}

void GomokuView::onReset()
{
    m_animCell = -1;
    updateAmbient(false);
}

void GomokuView::paintStatic(QPainter& p, const QRectF& board)
{
    theme::paintShadow(p, board, 14, 20, 110);
    QLinearGradient wood(board.topLeft(), board.bottomRight());
    wood.setColorAt(0, QColor(0xE8, 0xC0, 0x7D));
    wood.setColorAt(0.5, QColor(0xDB, 0xAE, 0x66));
    wood.setColorAt(1, QColor(0xC8, 0x95, 0x4E));
    p.setPen(Qt::NoPen);
    p.setBrush(wood);
    p.drawRoundedRect(board, 14, 14);

    // Subtle wood grain.
    p.save();
    p.setClipRect(board.adjusted(2, 2, -2, -2));
    std::mt19937 rng(42);
    std::uniform_real_distribution<qreal> u(0, 1);
    for (int i = 0; i < 46; ++i) {
        const qreal y = board.top() + u(rng) * board.height();
        QPainterPath grain;
        grain.moveTo(board.left(), y);
        const qreal amp = 3 + u(rng) * 6;
        grain.cubicTo(board.left() + board.width() * 0.3, y - amp, board.left() + board.width() * 0.7, y + amp,
                      board.right(), y + (u(rng) - 0.5) * 8);
        p.setPen(QPen(QColor(120, 72, 30, 18 + int(u(rng) * 22)), 1 + u(rng) * 2));
        p.drawPath(grain);
    }
    p.restore();

    const qreal s = step();
    const QPointF o = origin();
    p.setPen(QPen(QColor(0x4A, 0x31, 0x1A, 200), std::max(1.0, s * 0.04)));
    for (int i = 0; i < N; ++i) {
        p.drawLine(o + QPointF(0, i * s), o + QPointF((N - 1) * s, i * s));
        p.drawLine(o + QPointF(i * s, 0), o + QPointF(i * s, (N - 1) * s));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x4A, 0x31, 0x1A));
    for (int r : { 3, 7, 11 })
        for (int c : { 3, 7, 11 })
            if ((r == 7) == (c == 7))
                p.drawEllipse(o + QPointF(c * s, r * s), s * 0.11, s * 0.11);

    QFont f = theme::font(1, QFont::DemiBold);
    f.setPixelSize(std::max(7, int(s * 0.32)));
    p.setFont(f);
    p.setPen(QColor(0x4A, 0x31, 0x1A, 170));
    for (int i = 0; i < N; ++i) {
        p.drawText(QRectF(o.x() + i * s - s / 2, board.top(), s, s * 0.7), Qt::AlignCenter, QString(QChar(u'A' + i)));
        p.drawText(QRectF(board.left(), o.y() + i * s - s / 2, s * 0.75, s), Qt::AlignCenter, QString::number(N - i));
    }
}

void GomokuView::paintBoard(QPainter& p)
{
    const Gomoku& g = stateOf<Gomoku>(game());
    const qreal s = step();
    const qreal r = s * 0.44;
    const bool animating = isAnimating();

    for (int cell = 0; cell < Gomoku::kCells; ++cell) {
        const int owner = g.cell(cell);
        if (owner < 0)
            continue;
        const QPointF pt = point(cell);
        if (animating && cell == m_animCell) {
            const qreal t = progress();
            const qreal scale = 1.0 + 0.35 * (1.0 - easeOutCubic(t));
            softShadow(p, pt, r * scale, t);
            stone(p, pt, r * scale, owner == 0, std::clamp(t * 1.6, 0.0, 1.0));
            continue;
        }
        softShadow(p, pt, r, 0.7);
        stone(p, pt, r, owner == 0);
    }

    if (g.lastMove() >= 0 && g.status() == Status::Ongoing) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xF4, 0x3F, 0x5E));
        p.drawEllipse(point(g.lastMove()), r * 0.2, r * 0.2);
    }

    if (canInteract() && m_hover >= 0 && g.cell(m_hover) < 0)
        stone(p, point(m_hover), r, g.toMove() == 0, 0.45);

    const Move h = hint();
    if (h.isValid())
        glowRing(p, point(h.to), r * 1.05, QColor(0xDC, 0x26, 0x26), 0.35 + 0.6 * hintPulse());

    if (g.status() == Status::Win) {
        updateAmbient(true);
        const auto& line = g.winLine();
        const QPointF a = point(line[0]);
        const QPointF b = point(line[4]);
        const qreal pulse = 0.6 + 0.4 * std::sin(timeSec() * 4.5);
        p.setPen(QPen(QColor(0xF4, 0x3F, 0x5E, int(120 * pulse)), r * 0.9, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
        p.setPen(QPen(QColor(255, 255, 255, int(220 * pulse)), r * 0.22, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
    }
}

void GomokuView::mouseMoveEvent(QMouseEvent* e)
{
    const int cell = cellAt(e->position());
    if (cell != m_hover) {
        m_hover = cell;
        setCursor(canInteract() && cell >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void GomokuView::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

void GomokuView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !canInteract())
        return;
    const int cell = cellAt(e->position());
    if (cell >= 0)
        submit(Move(-1, cell));
}

QPointF GomokuView::pointForMove(const Move& m, bool) const
{
    return point(m.to);
}

} // namespace plota
