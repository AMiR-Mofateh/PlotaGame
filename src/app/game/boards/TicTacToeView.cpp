#include "TicTacToeView.h"

#include "Theme.h"
#include "game/GameSession.h"
#include "games/TicTacToe.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

namespace plota {

using namespace boardpaint;

TicTacToeView::TicTacToeView(QWidget* parent)
    : BoardView(parent)
{
}

QRectF TicTacToeView::cellRect(int cell) const
{
    const QRectF b = boardRect().adjusted(18, 18, -18, -18);
    const qreal s = b.width() / 3.0;
    return QRectF(b.left() + (cell % 3) * s, b.top() + (cell / 3) * s, s, s);
}

int TicTacToeView::cellAt(const QPointF& pos) const
{
    for (int i = 0; i < 9; ++i)
        if (cellRect(i).contains(pos))
            return i;
    return -1;
}

void TicTacToeView::onMove(const Move& m, int, const IGame&)
{
    m_animCell = m.to;
    startAnimation(420);
}

void TicTacToeView::onReset()
{
    m_animCell = -1;
}

void TicTacToeView::paintStatic(QPainter& p, const QRectF& board)
{
    theme::paintShadow(p, board, 26, 18, 90);
    QLinearGradient bg(board.topLeft(), board.bottomRight());
    bg.setColorAt(0, QColor(0x18, 0x20, 0x3C));
    bg.setColorAt(1, QColor(0x10, 0x16, 0x2C));
    p.setPen(QPen(QColor(255, 255, 255, 18), 1));
    p.setBrush(bg);
    p.drawRoundedRect(board, 26, 26);

    const QRectF b = board.adjusted(18, 18, -18, -18);
    const qreal s = b.width() / 3.0;
    const qreal w = std::max(3.0, s * 0.045);
    for (int pass = 0; pass < 2; ++pass) {
        QPen pen(pass == 0 ? QColor(34, 211, 238, 30) : QColor(255, 255, 255, 70), pass == 0 ? w * 3.2 : w,
                 Qt::SolidLine, Qt::RoundCap);
        p.setPen(pen);
        for (int i = 1; i < 3; ++i) {
            p.drawLine(QPointF(b.left() + i * s, b.top() + s * 0.12), QPointF(b.left() + i * s, b.bottom() - s * 0.12));
            p.drawLine(QPointF(b.left() + s * 0.12, b.top() + i * s), QPointF(b.right() - s * 0.12, b.top() + i * s));
        }
    }
}

void TicTacToeView::paintMark(QPainter& p, int cell, int owner, qreal progress, qreal alpha) const
{
    const QRectF r = cellRect(cell);
    const QPointF c = r.center();
    const qreal k = r.width() * 0.27;
    const QColor color = theme::seatColor(GameKind::TicTacToe, owner);
    const qreal width = r.width() * 0.085;
    p.save();
    p.setOpacity(alpha);
    for (int pass = 0; pass < 2; ++pass) {
        QColor col = pass == 0 ? theme::withAlpha(color, 60) : color;
        p.setPen(QPen(col, pass == 0 ? width * 2.4 : width, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        if (owner == 0) {
            const qreal a = std::clamp(progress * 2.0, 0.0, 1.0);
            const qreal b = std::clamp(progress * 2.0 - 1.0, 0.0, 1.0);
            const QPointF p1(c.x() - k, c.y() - k), p2(c.x() + k, c.y() + k);
            const QPointF p3(c.x() + k, c.y() - k), p4(c.x() - k, c.y() + k);
            if (a > 0)
                p.drawLine(p1, p1 + (p2 - p1) * easeOutCubic(a));
            if (b > 0)
                p.drawLine(p3, p3 + (p4 - p3) * easeOutCubic(b));
        } else {
            const int span = int(-360 * 16 * easeOutCubic(progress));
            p.drawArc(QRectF(c.x() - k, c.y() - k, 2 * k, 2 * k), 90 * 16, span);
        }
    }
    p.restore();
}

void TicTacToeView::paintBoard(QPainter& p)
{
    const TicTacToe& s = stateOf<TicTacToe>(game());
    for (int i = 0; i < 9; ++i) {
        const int owner = s.cell(i);
        if (owner < 0)
            continue;
        const qreal prog = (i == m_animCell) ? progress() : 1.0;
        paintMark(p, i, owner, prog, 1.0);
    }

    if (canInteract() && m_hover >= 0 && s.cell(m_hover) < 0)
        paintMark(p, m_hover, s.toMove(), 1.0, 0.22);

    const Move h = hint();
    if (h.isValid()) {
        const QRectF r = cellRect(h.to);
        glowRing(p, r.center(), r.width() * 0.3, theme::kWarning, 0.35 + 0.5 * hintPulse());
    }

    if (s.status() == Status::Win) {
        const auto& line = s.winLine();
        const QPointF a = cellRect(line[0]).center();
        const QPointF b = cellRect(line[2]).center();
        const QPointF dir = (b - a) / std::max(1.0, std::hypot(b.x() - a.x(), b.y() - a.y()));
        const qreal ext = cellRect(0).width() * 0.38;
        const QPointF from = a - dir * ext;
        const QPointF to = b + dir * ext;
        const qreal t = isAnimating() ? std::clamp((progress() - 0.55) / 0.45, 0.0, 1.0) : 1.0;
        const QColor color = theme::seatColor(GameKind::TicTacToe, s.winner());
        const qreal w = cellRect(0).width() * 0.06;
        p.setPen(QPen(theme::withAlpha(Qt::white, 50), w * 3.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(from, from + (to - from) * easeOutCubic(t));
        p.setPen(QPen(color.lighter(130), w, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(from, from + (to - from) * easeOutCubic(t));
    }
}

void TicTacToeView::mouseMoveEvent(QMouseEvent* e)
{
    const int cell = cellAt(e->position());
    if (cell != m_hover) {
        m_hover = cell;
        setCursor(canInteract() && cell >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void TicTacToeView::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

void TicTacToeView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !canInteract())
        return;
    const int cell = cellAt(e->position());
    if (cell >= 0)
        submit(Move(-1, cell));
}

QPointF TicTacToeView::pointForMove(const Move& m, bool) const
{
    return cellRect(m.to).center();
}

} // namespace plota
