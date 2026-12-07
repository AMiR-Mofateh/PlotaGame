#include "DotsView.h"

#include "Theme.h"
#include "game/GameSession.h"
#include "games/DotsAndBoxes.h"

#include <QMouseEvent>
#include <QPainter>

#include <cmath>

namespace plota {

using namespace boardpaint;
using D = DotsAndBoxes;

DotsView::DotsView(QWidget* parent)
    : BoardView(parent)
{
    m_edgeOwner.fill(-1);
    m_newBox.fill(false);
}

qreal DotsView::step() const
{
    return boardRect().width() / (D::kCols + 1.0);
}

QPointF DotsView::dot(int row, int col) const
{
    const QRectF b = boardRect();
    const qreal s = step();
    return QPointF(b.left() + s * (0.5 + col), b.top() + s * (0.5 + row));
}

void DotsView::edgeEnds(int edge, QPointF& a, QPointF& b) const
{
    if (D::isHorizontal(edge)) {
        const int r = edge / D::kCols, c = edge % D::kCols;
        a = dot(r, c);
        b = dot(r, c + 1);
    } else {
        const int v = edge - D::kHEdges;
        const int r = v / (D::kCols + 1), c = v % (D::kCols + 1);
        a = dot(r, c);
        b = dot(r + 1, c);
    }
}

int DotsView::edgeAt(const QPointF& pos) const
{
    const qreal s = step();
    int best = -1;
    qreal bestDist = s * 0.3;
    for (int e = 0; e < D::kEdges; ++e) {
        QPointF a, b;
        edgeEnds(e, a, b);
        const QPointF ab = b - a;
        const qreal len2 = ab.x() * ab.x() + ab.y() * ab.y();
        qreal t = ((pos - a).x() * ab.x() + (pos - a).y() * ab.y()) / len2;
        t = std::clamp(t, 0.12, 0.88);
        const QPointF proj = a + ab * t;
        const qreal d = std::hypot(pos.x() - proj.x(), pos.y() - proj.y());
        if (d < bestDist) {
            bestDist = d;
            best = e;
        }
    }
    return best;
}

void DotsView::rebuildOwners()
{
    m_edgeOwner.fill(-1);
    if (!m_session)
        return;
    const auto& moves = m_session->moves();
    const auto& movers = m_session->movers();
    for (int i = 0; i < moves.size(); ++i)
        m_edgeOwner[moves[i].to] = int8_t(movers[i]);
}

void DotsView::onMove(const Move& m, int seat, const IGame& before)
{
    m_edgeOwner[m.to] = int8_t(seat);
    m_newBox.fill(false);
    const D& prev = stateOf<D>(before);
    const D& now = stateOf<D>(game());
    for (int b = 0; b < D::kBoxes; ++b)
        m_newBox[b] = prev.boxOwner(b) < 0 && now.boxOwner(b) >= 0;
    startAnimation(320);
}

void DotsView::onReset()
{
    rebuildOwners();
    m_newBox.fill(false);
}

Sfx DotsView::moveSound(const Move& m, const IGame& before) const
{
    return stateOf<D>(before).boxesCompletedBy(m.to) > 0 ? Sfx::Capture : Sfx::Click;
}

void DotsView::paintStatic(QPainter& p, const QRectF& board)
{
    theme::paintShadow(p, board, 22, 18, 100);
    QLinearGradient bg(board.topLeft(), board.bottomRight());
    bg.setColorAt(0, QColor(0x17, 0x1F, 0x3A));
    bg.setColorAt(1, QColor(0x0F, 0x15, 0x2B));
    p.setPen(QPen(QColor(255, 255, 255, 18), 1));
    p.setBrush(bg);
    p.drawRoundedRect(board, 22, 22);
    // faint guide lines
    p.setPen(QPen(QColor(255, 255, 255, 14), 1, Qt::DashLine));
    for (int e = 0; e < D::kEdges; ++e) {
        QPointF a, b;
        edgeEnds(e, a, b);
        p.drawLine(a, b);
    }
}

void DotsView::paintBoard(QPainter& p)
{
    const D& s = stateOf<D>(game());
    const qreal st = step();
    const bool animating = isAnimating();
    const qreal t = easeOutCubic(progress());
    const qreal lineW = std::max(3.0, st * 0.085);

    // Claimed boxes.
    for (int b = 0; b < D::kBoxes; ++b) {
        const int owner = s.boxOwner(b);
        if (owner < 0)
            continue;
        const int r = b / D::kCols, c = b % D::kCols;
        const QPointF tl = dot(r, c);
        QRectF box(tl, QSizeF(st, st));
        qreal scale = 1.0;
        if (animating && m_newBox[b])
            scale = easeOutBack(std::clamp((progress() - 0.35) / 0.65, 0.0, 1.0));
        const QPointF center = box.center();
        box = QRectF(center.x() - st * 0.5 * scale, center.y() - st * 0.5 * scale, st * scale, st * scale);
        const QColor color = theme::seatColor(GameKind::DotsAndBoxes, owner);
        p.setPen(Qt::NoPen);
        p.setBrush(theme::withAlpha(color, 70));
        p.drawRoundedRect(box.adjusted(lineW * 0.6, lineW * 0.6, -lineW * 0.6, -lineW * 0.6), 6, 6);
        if (scale > 0.3) {
            QFont f = theme::font(1, QFont::Black);
            f.setPixelSize(std::max(8, int(st * 0.36 * scale)));
            p.setFont(f);
            p.setPen(theme::withAlpha(color.lighter(120), 230));
            const QString initial = m_session ? m_session->config().seats[owner].name.left(1).toUpper() : QString();
            p.drawText(box, Qt::AlignCenter, initial.isEmpty() ? QString::number(owner + 1) : initial);
        }
    }

    // Drawn edges.
    for (int e = 0; e < D::kEdges; ++e) {
        if (!s.hasEdge(e))
            continue;
        QPointF a, b;
        edgeEnds(e, a, b);
        const int owner = m_edgeOwner[e];
        const QColor color = owner >= 0 ? theme::seatColor(GameKind::DotsAndBoxes, owner) : theme::kText;
        if (animating && m_lastMove.isValid() && e == m_lastMove.to)
            b = a + (b - a) * t;
        p.setPen(QPen(theme::withAlpha(color, 60), lineW * 2.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
        p.setPen(QPen(color, lineW, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
    }

    // Hover preview.
    if (canInteract() && m_hover >= 0 && !s.hasEdge(m_hover)) {
        QPointF a, b;
        edgeEnds(m_hover, a, b);
        const QColor color = theme::seatColor(GameKind::DotsAndBoxes, s.toMove());
        p.setPen(QPen(theme::withAlpha(color, 140), lineW, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
    }

    const Move h = hint();
    if (h.isValid()) {
        QPointF a, b;
        edgeEnds(h.to, a, b);
        p.setPen(QPen(theme::withAlpha(theme::kWarning, int(110 + 120 * hintPulse())), lineW * 1.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
    }

    // Dots on top.
    for (int r = 0; r <= D::kRows; ++r) {
        for (int c = 0; c <= D::kCols; ++c) {
            const QPointF pt = dot(r, c);
            QRadialGradient g(pt, st * 0.12);
            g.setColorAt(0, QColor(255, 255, 255));
            g.setColorAt(0.6, QColor(0xCB, 0xD5, 0xE1));
            g.setColorAt(1, QColor(0xCB, 0xD5, 0xE1, 0));
            p.setPen(Qt::NoPen);
            p.setBrush(g);
            p.drawEllipse(pt, st * 0.12, st * 0.12);
        }
    }
}

void DotsView::mouseMoveEvent(QMouseEvent* e)
{
    int edge = edgeAt(e->position());
    if (edge >= 0 && stateOf<D>(game()).hasEdge(edge))
        edge = -1;
    if (edge != m_hover) {
        m_hover = edge;
        setCursor(canInteract() && edge >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void DotsView::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

void DotsView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !canInteract())
        return;
    const int edge = edgeAt(e->position());
    if (edge >= 0)
        submit(Move(-1, edge));
}

QPointF DotsView::pointForMove(const Move& m, bool) const
{
    QPointF a, b;
    edgeEnds(m.to, a, b);
    return (a + b) / 2;
}

} // namespace plota
