#include "OthelloView.h"

#include "Theme.h"
#include "game/GameSession.h"
#include "games/Othello.h"

#include <QMouseEvent>
#include <QPainter>

#include <cmath>

namespace plota {

using namespace boardpaint;

OthelloView::OthelloView(QWidget* parent)
    : BoardView(parent)
{
    m_flipDelay.fill(-1);
}

QRectF OthelloView::grid() const
{
    const QRectF b = boardRect();
    const qreal pad = b.width() * 0.035;
    return b.adjusted(pad, pad, -pad, -pad);
}

QPointF OthelloView::center(int sq) const
{
    const QRectF g = grid();
    const qreal c = g.width() / 8;
    return QPointF(g.left() + (sq % 8 + 0.5) * c, g.top() + (sq / 8 + 0.5) * c);
}

int OthelloView::squareAt(const QPointF& pos) const
{
    const QRectF g = grid();
    if (!g.contains(pos))
        return -1;
    const qreal c = g.width() / 8;
    const int col = std::clamp(int((pos.x() - g.left()) / c), 0, 7);
    const int row = std::clamp(int((pos.y() - g.top()) / c), 0, 7);
    return row * 8 + col;
}

void OthelloView::onMove(const Move& m, int, const IGame& before)
{
    m_flipDelay.fill(-1);
    m_placed = m.to;
    const Othello& prev = stateOf<Othello>(before);
    const Othello& now = stateOf<Othello>(game());
    const int pr = m.to / 8, pc = m.to % 8;
    qreal maxDelay = 0;
    for (int sq = 0; sq < 64; ++sq) {
        if (sq == m.to || prev.cell(sq) < 0 || prev.cell(sq) == now.cell(sq))
            continue;
        const int dist = std::max(std::abs(sq / 8 - pr), std::abs(sq % 8 - pc));
        m_flipDelay[sq] = (dist - 1) * 0.12;
        maxDelay = std::max(maxDelay, m_flipDelay[sq]);
    }
    // Normalise so the last disc finishes flipping exactly when the animation ends.
    const qreal span = maxDelay + 0.55;
    for (auto& d : m_flipDelay)
        if (d >= 0)
            d /= span;
    startAnimation(int(420 + maxDelay * 900));
}

void OthelloView::onReset()
{
    m_flipDelay.fill(-1);
    m_placed = -1;
}

Sfx OthelloView::moveSound(const Move&, const IGame&) const
{
    return Sfx::Flip;
}

void OthelloView::paintStatic(QPainter& p, const QRectF& board)
{
    theme::paintShadow(p, board, 18, 20, 110);
    QLinearGradient frame(board.topLeft(), board.bottomRight());
    frame.setColorAt(0, QColor(0x3B, 0x2A, 0x1A));
    frame.setColorAt(1, QColor(0x22, 0x17, 0x0E));
    p.setPen(Qt::NoPen);
    p.setBrush(frame);
    p.drawRoundedRect(board, 18, 18);

    const QRectF g = grid();
    QRadialGradient felt(g.center(), g.width() * 0.75);
    felt.setColorAt(0, QColor(0x14, 0x8A, 0x55));
    felt.setColorAt(1, QColor(0x0B, 0x5E, 0x3A));
    p.setBrush(felt);
    p.drawRect(g);

    const qreal c = g.width() / 8;
    p.setPen(QPen(QColor(0, 0, 0, 95), std::max(1.0, c * 0.03)));
    for (int i = 0; i <= 8; ++i) {
        p.drawLine(QPointF(g.left() + i * c, g.top()), QPointF(g.left() + i * c, g.bottom()));
        p.drawLine(QPointF(g.left(), g.top() + i * c), QPointF(g.right(), g.top() + i * c));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 120));
    for (int r : { 2, 6 })
        for (int col : { 2, 6 })
            p.drawEllipse(QPointF(g.left() + col * c, g.top() + r * c), c * 0.07, c * 0.07);

    QFont f = theme::font(1, QFont::DemiBold);
    f.setPixelSize(std::max(8, int(c * 0.2)));
    p.setFont(f);
    p.setPen(QColor(255, 255, 255, 120));
    const qreal pad = g.left() - board.left();
    for (int i = 0; i < 8; ++i) {
        p.drawText(QRectF(g.left() + i * c, board.top(), c, pad), Qt::AlignCenter, QString(QChar(u'a' + i)));
        p.drawText(QRectF(board.left(), g.top() + i * c, pad, c), Qt::AlignCenter, QString::number(i + 1));
    }
}

void OthelloView::paintBoard(QPainter& p)
{
    const Othello& s = stateOf<Othello>(game());
    const QRectF g = grid();
    const qreal c = g.width() / 8;
    const qreal r = c * 0.41;
    const bool animating = isAnimating();

    for (int sq = 0; sq < 64; ++sq) {
        const int owner = s.cell(sq);
        if (owner < 0)
            continue;
        const QPointF pt = center(sq);
        if (animating && sq == m_placed) {
            const qreal t = easeOutBack(std::clamp(progress() / 0.35, 0.0, 1.0));
            softShadow(p, pt, r * t, 0.8);
            stone(p, pt, r * std::max(0.0, t), owner == 0);
            continue;
        }
        if (animating && m_flipDelay[sq] >= 0) {
            const qreal local = std::clamp((progress() - m_flipDelay[sq]) / 0.45, 0.0, 1.0);
            const qreal scaleX = std::abs(std::cos(local * M_PI));
            const bool showNew = local >= 0.5;
            const bool black = showNew ? owner == 0 : owner != 0;
            p.save();
            p.translate(pt);
            p.translate(0, -std::sin(local * M_PI) * r * 0.25);
            p.scale(std::max(0.02, scaleX), 1.0);
            softShadow(p, QPointF(0, 0), r, 0.6);
            stone(p, QPointF(0, 0), r, black);
            p.restore();
            continue;
        }
        softShadow(p, pt, r, 0.8);
        stone(p, pt, r, owner == 0);
    }

    if (m_placed >= 0 && !animating && s.cell(m_placed) >= 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xF4, 0x3F, 0x5E));
        p.drawEllipse(center(m_placed), r * 0.14, r * 0.14);
    }

    if (canInteract() && s.status() == Status::Ongoing) {
        const uint64_t legal = s.legalMask(s.toMove());
        if (showLegal()) {
            const QColor hintColor = s.toMove() == 0 ? QColor(0, 0, 0, 80) : QColor(255, 255, 255, 95);
            p.setPen(Qt::NoPen);
            p.setBrush(hintColor);
            for (int sq = 0; sq < 64; ++sq)
                if ((legal >> sq) & 1u)
                    p.drawEllipse(center(sq), r * 0.22, r * 0.22);
        }
        if (m_hover >= 0 && ((legal >> m_hover) & 1u))
            stone(p, center(m_hover), r, s.toMove() == 0, 0.45);
    }

    const Move h = hint();
    if (h.isValid())
        glowRing(p, center(h.to), r * 0.9, theme::kWarning, 0.3 + 0.6 * hintPulse());
}

void OthelloView::mouseMoveEvent(QMouseEvent* e)
{
    const int sq = squareAt(e->position());
    if (sq != m_hover) {
        m_hover = sq;
        bool legal = false;
        if (sq >= 0 && canInteract()) {
            const Othello& s = stateOf<Othello>(game());
            legal = (s.legalMask(s.toMove()) >> sq) & 1u;
        }
        setCursor(legal ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void OthelloView::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

void OthelloView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !canInteract())
        return;
    const int sq = squareAt(e->position());
    if (sq >= 0)
        submit(Move(-1, sq));
}

QPointF OthelloView::pointForMove(const Move& m, bool) const
{
    return center(m.to);
}

} // namespace plota
