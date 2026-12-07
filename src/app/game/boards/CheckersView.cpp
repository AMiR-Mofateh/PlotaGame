#include "CheckersView.h"

#include "AppContext.h"
#include "Icons.h"
#include "Theme.h"
#include "game/GameSession.h"
#include "games/Checkers.h"

#include <QMouseEvent>
#include <QPainter>
#include <cmath>

namespace plota {

using namespace boardpaint;

namespace {
const QColor kRed(0xDC, 0x26, 0x26);
const QColor kWhite(0xF3, 0xEC, 0xDA);
}

CheckersView::CheckersView(QWidget* parent)
    : BoardView(parent)
{
}

QRectF CheckersView::grid() const
{
    const QRectF b = boardRect();
    const qreal pad = b.width() * 0.03;
    return b.adjusted(pad, pad, -pad, -pad);
}

QRectF CheckersView::squareRect(int sq) const
{
    int row = sq / 8, col = sq % 8;
    if (m_perspective == 1) {
        row = 7 - row;
        col = 7 - col;
    }
    const QRectF g = grid();
    const qreal c = g.width() / 8;
    return QRectF(g.left() + col * c, g.top() + row * c, c, c);
}

int CheckersView::squareAt(const QPointF& pos) const
{
    const QRectF g = grid();
    if (!g.contains(pos))
        return -1;
    const qreal c = g.width() / 8;
    int col = std::clamp(int((pos.x() - g.left()) / c), 0, 7);
    int row = std::clamp(int((pos.y() - g.top()) / c), 0, 7);
    if (m_perspective == 1) {
        row = 7 - row;
        col = 7 - col;
    }
    return row * 8 + col;
}

void CheckersView::onMove(const Move& m, int, const IGame& before)
{
    m_selected = -1;
    m_capturedSq = -1;
    m_capturedPiece = 0;
    if (m.flag == 1) {
        m_capturedSq = (m.from + m.to) / 2;
        m_capturedPiece = stateOf<Checkers>(before).piece(m_capturedSq);
    }
    // Continue a multi-jump with the same piece pre-selected.
    const Checkers& now = stateOf<Checkers>(game());
    if (now.continuationSquare() >= 0)
        m_selected = now.continuationSquare();
    startAnimation(m.flag == 1 ? 320 : 240);
}

void CheckersView::onReset()
{
    m_selected = -1;
    m_capturedSq = -1;
}

Sfx CheckersView::moveSound(const Move& m, const IGame&) const
{
    return m.flag == 1 ? Sfx::Capture : Sfx::Place;
}

void CheckersView::paintStatic(QPainter& p, const QRectF& board)
{
    theme::paintShadow(p, board, 16, 20, 110);
    QLinearGradient frame(board.topLeft(), board.bottomRight());
    frame.setColorAt(0, QColor(0x5A, 0x38, 0x1E));
    frame.setColorAt(1, QColor(0x33, 0x1F, 0x10));
    p.setPen(Qt::NoPen);
    p.setBrush(frame);
    p.drawRoundedRect(board, 16, 16);
    for (int sq = 0; sq < 64; ++sq) {
        const QRectF r = squareRect(sq);
        const bool dark = Checkers::isDark(sq);
        QLinearGradient g(r.topLeft(), r.bottomRight());
        if (dark) {
            g.setColorAt(0, QColor(0x8A, 0x5A, 0x36));
            g.setColorAt(1, QColor(0x74, 0x47, 0x28));
        } else {
            g.setColorAt(0, QColor(0xEF, 0xD9, 0xB0));
            g.setColorAt(1, QColor(0xE3, 0xC8, 0x98));
        }
        p.setBrush(g);
        p.drawRect(r);
    }
}

void CheckersView::paintPiece(QPainter& p, const QPointF& c, qreal r, int piece, qreal alpha) const
{
    const bool red = piece > 0;
    softShadow(p, c, r, 0.9 * alpha);
    disc(p, c, r, red ? kRed : kWhite, alpha);
    if (Checkers::isKing(piece)) {
        const QRectF ir(c.x() - r * 0.55, c.y() - r * 0.58, r * 1.1, r * 1.1);
        p.save();
        p.setOpacity(p.opacity() * alpha);
        icons::paint(p, icons::Icon::Crown, ir, QColor(0xF5, 0xB9, 0x1E), 1.3);
        p.restore();
    }
}

void CheckersView::paintBoard(QPainter& p)
{
    const Checkers& s = stateOf<Checkers>(game());
    const qreal c = grid().width() / 8;
    const qreal r = c * 0.38;
    const bool animating = isAnimating() && m_lastMove.isValid();
    const qreal t = easeInOut(progress());

    // Last move highlight.
    if (m_lastMove.isValid()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(250, 204, 21, 60));
        p.drawRect(squareRect(m_lastMove.from));
        p.drawRect(squareRect(m_lastMove.to));
    }

    MoveList legal;
    const bool interactive = canInteract();
    if (interactive)
        game().legalMoves(legal);

    // Pieces that can move (helps with mandatory captures).
    if (interactive && m_selected < 0) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(theme::withAlpha(theme::kAccent, 140), 2.5));
        QList<int> shown;
        for (const Move& m : legal) {
            if (shown.contains(m.from))
                continue;
            shown << m.from;
            const QRectF sr = squareRect(m.from);
            p.drawEllipse(sr.center(), r * 1.12, r * 1.12);
        }
    }
    if (m_selected >= 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(theme::withAlpha(theme::kAccent, 90));
        p.drawRect(squareRect(m_selected));
    }

    for (int sq = 0; sq < 64; ++sq) {
        const int piece = s.piece(sq);
        if (piece == 0)
            continue;
        if (animating && sq == m_lastMove.to)
            continue;
        paintPiece(p, squareRect(sq).center(), r, piece);
    }
    if (animating && m_capturedSq >= 0 && m_capturedPiece != 0)
        paintPiece(p, squareRect(m_capturedSq).center(), r * (1.0 - 0.3 * t), m_capturedPiece, 1.0 - t);
    if (animating) {
        const QPointF a = squareRect(m_lastMove.from).center();
        const QPointF b = squareRect(m_lastMove.to).center();
        const qreal lift = std::sin(t * M_PI) * (m_lastMove.flag == 1 ? 0.18 : 0.08);
        paintPiece(p, a + (b - a) * t, r * (1.0 + lift), s.piece(m_lastMove.to));
    }

    // Targets of the selected piece.
    if (interactive && m_selected >= 0) {
        for (const Move& m : legal) {
            if (m.from != m_selected)
                continue;
            const QRectF tr = squareRect(m.to);
            const bool hover = m.to == m_hover;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, hover ? 150 : 95));
            p.drawEllipse(tr.center(), r * (hover ? 0.42 : 0.3), r * (hover ? 0.42 : 0.3));
        }
    }

    const Move h = hint();
    if (h.isValid()) {
        glowRing(p, squareRect(h.from).center(), r * 1.1, theme::kWarning, 0.3 + 0.6 * hintPulse());
        glowRing(p, squareRect(h.to).center(), r * 0.6, theme::kWarning, 0.3 + 0.6 * hintPulse());
    }
}

void CheckersView::mouseMoveEvent(QMouseEvent* e)
{
    const int sq = squareAt(e->position());
    if (sq != m_hover) {
        m_hover = sq;
        bool active = false;
        if (sq >= 0 && canInteract()) {
            MoveList legal;
            game().legalMoves(legal);
            for (const Move& m : legal)
                if (m.from == sq || (m.from == m_selected && m.to == sq))
                    active = true;
        }
        setCursor(active ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void CheckersView::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

void CheckersView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !canInteract())
        return;
    const int sq = squareAt(e->position());
    if (sq < 0)
        return;
    MoveList legal;
    game().legalMoves(legal);
    if (m_selected >= 0) {
        for (const Move& m : legal) {
            if (m.from == m_selected && m.to == sq) {
                submit(m);
                return;
            }
        }
    }
    const int continuation = stateOf<Checkers>(game()).continuationSquare();
    for (const Move& m : legal) {
        if (m.from == sq && (continuation < 0 || continuation == sq)) {
            m_selected = sq;
            app().play(Sfx::Click);
            update();
            return;
        }
    }
    if (continuation < 0)
        m_selected = -1;
    update();
}

QPointF CheckersView::pointForMove(const Move& m, bool origin) const
{
    return squareRect(origin ? m.from : m.to).center();
}

} // namespace plota
