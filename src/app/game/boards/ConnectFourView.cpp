#include "ConnectFourView.h"

#include "Theme.h"
#include "game/GameSession.h"
#include "games/ConnectFour.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

namespace plota {

using namespace boardpaint;

namespace {
const QColor kDiscColors[2] = { QColor(0xF4, 0x3F, 0x5E), QColor(0xFB, 0xBF, 0x24) };
}

ConnectFourView::ConnectFourView(QWidget* parent)
    : BoardView(parent)
{
}

qreal ConnectFourView::cell() const
{
    return boardRect().width() / ConnectFour::kCols;
}

QRectF ConnectFourView::frame() const
{
    const QRectF b = boardRect();
    const qreal c = cell();
    return QRectF(b.left(), b.top() + c, b.width(), c * ConnectFour::kRows);
}

QPointF ConnectFourView::holeCenter(int row, int col) const
{
    const QRectF f = frame();
    const qreal c = cell();
    return QPointF(f.left() + (col + 0.5) * c, f.top() + (row + 0.5) * c);
}

int ConnectFourView::columnAt(const QPointF& pos) const
{
    const QRectF b = boardRect();
    if (pos.x() < b.left() || pos.x() >= b.right() || pos.y() < b.top() || pos.y() > b.bottom())
        return -1;
    return std::clamp(int((pos.x() - b.left()) / cell()), 0, ConnectFour::kCols - 1);
}

void ConnectFourView::updateAmbient(bool on)
{
    if (on != m_ambientOn) {
        m_ambientOn = on;
        setAmbient(on);
    }
}

void ConnectFourView::onMove(const Move& m, int, const IGame& before)
{
    m_animCol = m.to;
    m_animRow = stateOf<ConnectFour>(before).dropRow(m.to);
    startAnimation(330 + 60 * std::max(0, m_animRow));
}

void ConnectFourView::onReset()
{
    m_animRow = m_animCol = -1;
    updateAmbient(false);
}

Sfx ConnectFourView::moveSound(const Move&, const IGame&) const
{
    return Sfx::Drop;
}

void ConnectFourView::resizeEvent(QResizeEvent* e)
{
    BoardView::resizeEvent(e);
    m_overlay = QPixmap();
}

void ConnectFourView::paintStatic(QPainter& p, const QRectF&)
{
    const QRectF f = frame();
    theme::paintShadow(p, f, 22, 20, 110);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x08, 0x0D, 0x1E));
    p.drawRoundedRect(f.adjusted(4, 4, -4, -4), 20, 20);
}

void ConnectFourView::paintBoard(QPainter& p)
{
    const ConnectFour& s = stateOf<ConnectFour>(game());
    const qreal c = cell();
    const qreal r = c * 0.39;

    // Hover: column band and ghost disc.
    if (canInteract() && m_hoverCol >= 0 && s.dropRow(m_hoverCol) >= 0) {
        const QRectF f = frame();
        QRectF band(f.left() + m_hoverCol * c, f.top(), c, f.height());
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 14));
        p.drawRoundedRect(band.adjusted(3, 3, -3, -3), 12, 12);
        const QPointF top(f.left() + (m_hoverCol + 0.5) * c, f.top() - c * 0.5);
        disc(p, top, r, kDiscColors[s.toMove()], 0.55);
    }

    // Discs (behind the board overlay).
    const bool animating = isAnimating() && m_animRow >= 0;
    for (int row = 0; row < ConnectFour::kRows; ++row) {
        for (int col = 0; col < ConnectFour::kCols; ++col) {
            const int owner = s.cell(row, col);
            if (owner < 0)
                continue;
            QPointF center = holeCenter(row, col);
            if (animating && row == m_animRow && col == m_animCol) {
                const qreal startY = frame().top() - c * 0.5;
                center.setY(startY + (center.y() - startY) * easeOutBounce(progress()));
            }
            disc(p, center, r, kDiscColors[owner]);
        }
    }

    // Board overlay with holes (cached).
    const qreal dpr = devicePixelRatioF();
    if (m_overlay.isNull() || m_overlay.size() != (QSizeF(size()) * dpr).toSize()) {
        m_overlay = QPixmap((QSizeF(size()) * dpr).toSize());
        m_overlay.setDevicePixelRatio(dpr);
        m_overlay.fill(Qt::transparent);
        QPainter op(&m_overlay);
        op.setRenderHint(QPainter::Antialiasing);
        const QRectF f = frame();
        QPainterPath board;
        board.setFillRule(Qt::OddEvenFill);
        board.addRoundedRect(f, 22, 22);
        for (int row = 0; row < ConnectFour::kRows; ++row)
            for (int col = 0; col < ConnectFour::kCols; ++col)
                board.addEllipse(holeCenter(row, col), r + 1.5, r + 1.5);
        QLinearGradient g(f.topLeft(), f.bottomLeft());
        g.setColorAt(0, QColor(0x2F, 0x5B, 0xE8));
        g.setColorAt(1, QColor(0x1C, 0x36, 0xA8));
        op.setPen(Qt::NoPen);
        op.setBrush(g);
        op.drawPath(board);
        op.setBrush(Qt::NoBrush);
        for (int row = 0; row < ConnectFour::kRows; ++row) {
            for (int col = 0; col < ConnectFour::kCols; ++col) {
                const QPointF hc = holeCenter(row, col);
                op.setPen(QPen(QColor(0, 0, 0, 70), 3));
                op.drawArc(QRectF(hc.x() - r - 2, hc.y() - r - 2, 2 * r + 4, 2 * r + 4), 20 * 16, 140 * 16);
                op.setPen(QPen(QColor(255, 255, 255, 45), 2));
                op.drawArc(QRectF(hc.x() - r - 2, hc.y() - r - 2, 2 * r + 4, 2 * r + 4), 200 * 16, 140 * 16);
            }
        }
        op.setPen(QPen(QColor(255, 255, 255, 40), 1.5));
        op.drawRoundedRect(f.adjusted(0.75, 0.75, -0.75, -0.75), 22, 22);
    }
    p.drawPixmap(0, 0, m_overlay);

    // Highlights on top of the board.
    if (m_lastMove.isValid() && !animating && s.status() == Status::Ongoing) {
        const int row = s.dropRow(m_lastMove.to) + 1;
        if (row >= 0 && row < ConnectFour::kRows) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 160));
            p.drawEllipse(holeCenter(row, m_lastMove.to), r * 0.12, r * 0.12);
        }
    }
    const Move h = hint();
    if (h.isValid()) {
        const QRectF f = frame();
        const QPointF top(f.left() + (h.to + 0.5) * c, f.top() - c * 0.5);
        glowRing(p, top, r, theme::kWarning, 0.3 + 0.6 * hintPulse());
    }
    if (s.status() == Status::Win && !animating) {
        updateAmbient(true);
        const qreal pulse = 0.55 + 0.45 * std::sin(timeSec() * 5.0);
        for (int idx : s.winningCells())
            glowRing(p, holeCenter(idx / ConnectFour::kCols, idx % ConnectFour::kCols), r * 1.02, Qt::white, pulse);
    }
}

void ConnectFourView::mouseMoveEvent(QMouseEvent* e)
{
    const int col = columnAt(e->position());
    if (col != m_hoverCol) {
        m_hoverCol = col;
        setCursor(canInteract() && col >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void ConnectFourView::leaveEvent(QEvent*)
{
    m_hoverCol = -1;
    update();
}

void ConnectFourView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !canInteract())
        return;
    const int col = columnAt(e->position());
    if (col >= 0)
        submit(Move(-1, col));
}

QPointF ConnectFourView::pointForMove(const Move& m, bool) const
{
    const QRectF f = frame();
    return QPointF(f.left() + (m.to + 0.5) * cell(), f.top() + cell());
}

} // namespace plota
