#include "UltimateView.h"

#include "Theme.h"
#include "game/GameSession.h"
#include "games/UltimateTicTacToe.h"

#include <QMouseEvent>
#include <QPainter>

#include <cmath>

namespace plota {

using namespace boardpaint;

namespace {

// X or O drawn stroke by stroke (progress 0..1).
void paintMark(QPainter& p, const QRectF& r, int owner, qreal progress, qreal alpha, bool glow)
{
    const QPointF c = r.center();
    const qreal k = r.width() * 0.28;
    const QColor color = theme::seatColor(GameKind::UltimateTicTacToe, owner);
    const qreal width = std::max(1.6, r.width() * 0.10);
    p.save();
    p.setOpacity(p.opacity() * alpha);
    p.setBrush(Qt::NoBrush);
    for (int pass = glow ? 0 : 1; pass < 2; ++pass) {
        p.setPen(QPen(pass == 0 ? theme::withAlpha(color, 55) : color, pass == 0 ? width * 2.3 : width, Qt::SolidLine, Qt::RoundCap));
        if (owner == 0) {
            const qreal a = easeOutCubic(std::clamp(progress * 2.0, 0.0, 1.0));
            const qreal b = easeOutCubic(std::clamp(progress * 2.0 - 1.0, 0.0, 1.0));
            if (a > 0)
                p.drawLine(c + QPointF(-k, -k), c + QPointF(-k, -k) + QPointF(2 * k, 2 * k) * a);
            if (b > 0)
                p.drawLine(c + QPointF(k, -k), c + QPointF(k, -k) + QPointF(-2 * k, 2 * k) * b);
        } else {
            p.drawArc(QRectF(c.x() - k, c.y() - k, 2 * k, 2 * k), 90 * 16, int(-360 * 16 * easeOutCubic(progress)));
        }
    }
    p.restore();
}

} // namespace

UltimateView::UltimateView(QWidget* parent)
    : BoardView(parent)
{
}

QRectF UltimateView::boardFrame(int board) const
{
    const QRectF b = boardRect().adjusted(14, 14, -14, -14);
    const qreal gap = b.width() * 0.022;
    const qreal s = (b.width() - 2 * gap) / 3.0;
    return QRectF(b.left() + (board % 3) * (s + gap), b.top() + (board / 3) * (s + gap), s, s);
}

QRectF UltimateView::cellRect(int index) const
{
    const QRectF f = boardFrame(index / 9);
    const qreal pad = f.width() * 0.045;
    const qreal s = (f.width() - 2 * pad) / 3.0;
    const int cell = index % 9;
    return QRectF(f.left() + pad + (cell % 3) * s, f.top() + pad + (cell / 3) * s, s, s);
}

int UltimateView::cellAt(const QPointF& pos) const
{
    for (int i = 0; i < UltimateTicTacToe::kCells; ++i)
        if (cellRect(i).contains(pos))
            return i;
    return -1;
}

void UltimateView::onMove(const Move& m, int, const IGame& before)
{
    m_animCell = m.to;
    const UltimateTicTacToe& after = stateOf<UltimateTicTacToe>(game());
    const UltimateTicTacToe& old = stateOf<UltimateTicTacToe>(before);
    const int board = m.to / 9;
    m_animBoard = old.boardWinner(board) < 0 && after.boardWinner(board) >= 0 ? board : -1;
    startAnimation(m_animBoard >= 0 ? 760 : 340);
}

void UltimateView::onReset()
{
    m_animCell = -1;
    m_animBoard = -1;
}

Sfx UltimateView::moveSound(const Move& m, const IGame& before) const
{
    return stateOf<UltimateTicTacToe>(before).isNoisy(m) ? Sfx::Capture : Sfx::Place;
}

void UltimateView::paintStatic(QPainter& p, const QRectF& board)
{
    theme::paintShadow(p, board, 24, 18, 90);
    QLinearGradient bg(board.topLeft(), board.bottomRight());
    bg.setColorAt(0, QColor(0x16, 0x1D, 0x38));
    bg.setColorAt(1, QColor(0x0E, 0x14, 0x28));
    p.setPen(QPen(QColor(255, 255, 255, 18), 1));
    p.setBrush(bg);
    p.drawRoundedRect(board, 24, 24);
    for (int b = 0; b < 9; ++b) {
        const QRectF f = boardFrame(b);
        p.setPen(QPen(QColor(255, 255, 255, 14), 1));
        p.setBrush(QColor(255, 255, 255, 9));
        p.drawRoundedRect(f, 12, 12);
        const QRectF first = cellRect(b * 9);
        const qreal s = first.width();
        p.setPen(QPen(QColor(255, 255, 255, 52), std::max(1.2, s * 0.028), Qt::SolidLine, Qt::RoundCap));
        for (int i = 1; i < 3; ++i) {
            p.drawLine(QPointF(first.left() + i * s, first.top() + s * 0.14), QPointF(first.left() + i * s, first.top() + 2.86 * s));
            p.drawLine(QPointF(first.left() + s * 0.14, first.top() + i * s), QPointF(first.left() + 2.86 * s, first.top() + i * s));
        }
    }
}

void UltimateView::paintBoard(QPainter& p)
{
    const UltimateTicTacToe& s = stateOf<UltimateTicTacToe>(game());
    const bool animating = isAnimating();
    // The mark is drawn first, then the big mark over a board that was just decided.
    const qreal markT = m_animBoard >= 0 ? std::clamp(progress() / 0.45, 0.0, 1.0) : progress();
    const qreal bigT = m_animBoard >= 0 ? std::clamp((progress() - 0.45) / 0.55, 0.0, 1.0) : 1.0;

    // Boards that may be used now.
    if (s.status() == Status::Ongoing && (!animating || progress() > 0.6)) {
        const QColor color = theme::seatColor(GameKind::UltimateTicTacToe, s.toMove());
        const qreal strength = canInteract() ? 1.0 : 0.45;
        for (int b = 0; b < 9; ++b) {
            if (!s.isBoardPlayable(b))
                continue;
            const QRectF f = boardFrame(b);
            p.setBrush(theme::withAlpha(color, int(20 * strength)));
            p.setPen(QPen(theme::withAlpha(color, int(60 * strength)), 6));
            p.drawRoundedRect(f.adjusted(1, 1, -1, -1), 12, 12);
            p.setPen(QPen(theme::withAlpha(color, int(220 * strength)), 2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(f.adjusted(1, 1, -1, -1), 12, 12);
        }
    }

    for (int i = 0; i < UltimateTicTacToe::kCells; ++i) {
        const int owner = s.cell(i);
        if (owner < 0)
            continue;
        const bool fresh = i == m_animCell;
        const bool decided = s.boardWinner(i / 9) >= 0;
        qreal alpha = 1.0;
        if (decided)
            alpha = i / 9 == m_animBoard ? 1.0 - 0.72 * bigT : 0.28;
        if (i == s.lastMove()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 26));
            p.drawRoundedRect(cellRect(i).adjusted(3, 3, -3, -3), 7, 7);
        }
        paintMark(p, cellRect(i), owner, fresh ? markT : 1.0, alpha, !decided);
    }

    for (int b = 0; b < 9; ++b) {
        const int owner = s.boardWinner(b);
        if (owner < 0)
            continue;
        const qreal t = b == m_animBoard ? bigT : 1.0;
        if (t <= 0.0)
            continue;
        const QRectF f = boardFrame(b);
        const QColor color = owner == 2 ? QColor(0x94, 0xA3, 0xB8) : theme::seatColor(GameKind::UltimateTicTacToe, owner);
        p.setPen(QPen(theme::withAlpha(color, int(130 * t)), 1.5));
        p.setBrush(theme::withAlpha(color, int((owner == 2 ? 22 : 40) * t)));
        p.drawRoundedRect(f, 12, 12);
        if (owner < 2)
            paintMark(p, f, owner, t, 1.0, true);
    }

    // The cell under the mouse, and the board it would send the opponent to.
    MoveList legal;
    if (canInteract() && m_hover >= 0) {
        s.generate(legal);
        if (legal.contains(Move(-1, m_hover))) {
            paintMark(p, cellRect(m_hover), s.toMove(), 1.0, 0.3, false);
            UltimateTicTacToe next = s;
            next.play(Move(-1, m_hover));
            const int target = next.activeBoard();
            if (next.status() == Status::Ongoing && target >= 0 && showLegal()) {
                p.setBrush(Qt::NoBrush);
                QPen pen(theme::withAlpha(theme::seatColor(GameKind::UltimateTicTacToe, next.toMove()), 190), 2.2, Qt::DashLine, Qt::RoundCap);
                p.setPen(pen);
                p.drawRoundedRect(boardFrame(target).adjusted(4, 4, -4, -4), 10, 10);
            }
        }
    }

    const Move h = hint();
    if (h.isValid()) {
        const QRectF r = cellRect(h.to);
        glowRing(p, r.center(), r.width() * 0.4, theme::kWarning, 0.35 + 0.5 * hintPulse());
    }

    if (s.status() == Status::Win && s.winLine()[0] >= 0) {
        const QPointF a = boardFrame(s.winLine()[0]).center();
        const QPointF b = boardFrame(s.winLine()[2]).center();
        const QPointF dir = (b - a) / std::max(1.0, std::hypot(b.x() - a.x(), b.y() - a.y()));
        const qreal ext = boardFrame(0).width() * 0.4;
        const QPointF from = a - dir * ext;
        const QPointF to = b + dir * ext;
        const qreal t = animating ? std::clamp((progress() - 0.7) / 0.3, 0.0, 1.0) : 1.0;
        const qreal w = boardFrame(0).width() * 0.05;
        p.setPen(QPen(theme::withAlpha(Qt::white, 60), w * 2.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(from, from + (to - from) * easeOutCubic(t));
        p.setPen(QPen(theme::seatColor(GameKind::UltimateTicTacToe, s.winner()).lighter(130), w, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(from, from + (to - from) * easeOutCubic(t));
    }
}

void UltimateView::mouseMoveEvent(QMouseEvent* e)
{
    const int cell = cellAt(e->position());
    if (cell == m_hover)
        return;
    m_hover = cell;
    bool legal = false;
    if (canInteract() && cell >= 0) {
        MoveList moves;
        stateOf<UltimateTicTacToe>(game()).generate(moves);
        legal = moves.contains(Move(-1, cell));
    }
    setCursor(legal ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void UltimateView::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

void UltimateView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !canInteract())
        return;
    const int cell = cellAt(e->position());
    if (cell >= 0)
        submit(Move(-1, cell));
}

QPointF UltimateView::pointForMove(const Move& m, bool) const
{
    return cellRect(m.to).center();
}

} // namespace plota
