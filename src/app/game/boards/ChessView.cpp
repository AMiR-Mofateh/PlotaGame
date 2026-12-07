#include "ChessView.h"

#include "AppContext.h"
#include "Theme.h"
#include "game/GameSession.h"
#include "games/Chess.h"

#include <QMouseEvent>
#include <QPainter>

#include <array>
#include <cmath>

namespace plota {

using namespace boardpaint;
using P = ChessPosition;

namespace {

const QColor kLight(0xE3, 0xE8, 0xEF);
const QColor kDark(0x7F, 0x93, 0xAD);

struct Glyphs {
    std::array<QPainterPath, 7> solid;
    std::array<QPainterPath, 7> outline;
    std::array<QPointF, 7> center;
    qreal unit = 1.0; // king height
    bool ok = false;

    Glyphs()
    {
        const QFont f = theme::symbolFont(100);
        for (int type = 1; type <= 6; ++type) {
            // King..Pawn: solid U+265A.., outline U+2654.. (ordered K Q R B N P)
            static constexpr int kIndex[7] = { 0, 5, 4, 3, 2, 1, 0 };
            QPainterPath s;
            s.addText(0, 0, f, QString(QChar(char16_t(0x265A + kIndex[type]))));
            s.setFillRule(Qt::WindingFill);
            QPainterPath o;
            o.addText(0, 0, f, QString(QChar(char16_t(0x2654 + kIndex[type]))));
            o.setFillRule(Qt::WindingFill);
            solid[type] = s;
            outline[type] = o;
            center[type] = s.boundingRect().center();
        }
        unit = solid[P::King].boundingRect().height();
        ok = unit > 10 && !solid[P::Pawn].isEmpty();
    }
};

const Glyphs& glyphs()
{
    static const Glyphs g;
    return g;
}

} // namespace

ChessView::ChessView(QWidget* parent)
    : BoardView(parent)
{
}

void ChessView::paintPiece(QPainter& p, const QPointF& c, qreal s, int type, bool white, qreal alpha)
{
    if (type <= 0 || type > 6)
        return;
    const Glyphs& g = glyphs();
    p.save();
    p.setOpacity(p.opacity() * alpha);
    if (!g.ok) {
        // Fallback: lettered tokens if no font with chess glyphs is available.
        disc(p, c, s * 0.36, white ? QColor(0xF1, 0xF5, 0xF9) : QColor(0x1E, 0x29, 0x3B));
        QFont f = theme::font(1, QFont::Black);
        f.setPixelSize(int(s * 0.36));
        p.setFont(f);
        p.setPen(white ? QColor(0x1E, 0x29, 0x3B) : QColor(0xF1, 0xF5, 0xF9));
        p.drawText(QRectF(c.x() - s / 2, c.y() - s / 2, s, s), Qt::AlignCenter, QString(P::pieceLetter(type)));
        p.restore();
        return;
    }
    const qreal scale = s * 0.80 / g.unit;
    p.translate(c);
    p.scale(scale, scale);
    p.translate(-g.center[type]);
    p.setPen(Qt::NoPen);

    // Drop shadow.
    p.save();
    p.translate(2.0 / scale * 1.2, 3.0 / scale * 1.2);
    p.setBrush(QColor(0, 0, 0, 70));
    p.drawPath(g.solid[type]);
    p.restore();

    const QRectF br = g.solid[type].boundingRect();
    QLinearGradient fill(br.topLeft(), br.bottomLeft());
    if (white) {
        fill.setColorAt(0, QColor(0xFF, 0xFF, 0xFF));
        fill.setColorAt(1, QColor(0xD5, 0xDB, 0xE5));
    } else {
        fill.setColorAt(0, QColor(0x3A, 0x41, 0x50));
        fill.setColorAt(1, QColor(0x07, 0x09, 0x0D));
    }
    p.setBrush(fill);
    p.drawPath(g.solid[type]);
    if (white) {
        p.setBrush(QColor(0x1A, 0x20, 0x2C));
        p.drawPath(g.outline[type]);
    } else {
        // Light inner details, then a dark rim so the piece reads as black.
        p.setBrush(QColor(0xC7, 0xCE, 0xDA, 150));
        p.drawPath(g.outline[type]);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0x05, 0x06, 0x09), g.unit * 0.06, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(g.solid[type]);
    }
    p.restore();
}

QRectF ChessView::grid() const
{
    const QRectF b = boardRect();
    const qreal pad = b.width() * 0.022;
    return b.adjusted(pad, pad, -pad, -pad);
}

QRectF ChessView::squareRect(int sq) const
{
    const int rank = sq / 8;
    const int file = sq % 8;
    const int row = m_perspective == 0 ? 7 - rank : rank;
    const int col = m_perspective == 0 ? file : 7 - file;
    const QRectF g = grid();
    const qreal c = g.width() / 8;
    return QRectF(g.left() + col * c, g.top() + row * c, c, c);
}

int ChessView::squareAt(const QPointF& pos) const
{
    const QRectF g = grid();
    if (!g.contains(pos))
        return -1;
    const qreal c = g.width() / 8;
    const int col = std::clamp(int((pos.x() - g.left()) / c), 0, 7);
    const int row = std::clamp(int((pos.y() - g.top()) / c), 0, 7);
    const int rank = m_perspective == 0 ? 7 - row : row;
    const int file = m_perspective == 0 ? col : 7 - col;
    return rank * 8 + file;
}

bool ChessView::isOwnPiece(int sq) const
{
    const ChessPosition& s = stateOf<ChessPosition>(game());
    const int piece = s.pieceAt(sq);
    return piece != 0 && (piece > 0) == (s.toMove() == 0);
}

QRectF ChessView::promoRect(int index) const
{
    const QRectF target = squareRect(m_promoTo);
    const qreal c = target.height();
    const bool down = target.top() < grid().center().y();
    return target.translated(0, (down ? 1 : -1) * c * index);
}

void ChessView::onMove(const Move& m, int, const IGame& before)
{
    const ChessPosition& b = stateOf<ChessPosition>(before);
    m_selected = -1;
    m_promoFrom = m_promoTo = -1;
    m_animFrom = m.from;
    m_animTo = m.to;
    m_animPiece = b.pieceAt(m.from);
    m_capSq = -1;
    m_capPiece = 0;
    m_rookFrom = m_rookTo = -1;
    if (b.pieceAt(m.to) != 0) {
        m_capSq = m.to;
        m_capPiece = b.pieceAt(m.to);
    } else if (std::abs(m_animPiece) == P::Pawn && m.to == b.epSquare()) {
        m_capSq = m.to + (m_animPiece > 0 ? -8 : 8);
        m_capPiece = b.pieceAt(m_capSq);
    }
    if (std::abs(m_animPiece) == P::King && std::abs(m.to - m.from) == 2) {
        m_rookFrom = m.to > m.from ? m.from + 3 : m.from - 4;
        m_rookTo = m.to > m.from ? m.from + 1 : m.from - 1;
        m_rookPiece = b.pieceAt(m_rookFrom);
    }
    startAnimation(270);
}

void ChessView::onReset()
{
    m_selected = -1;
    m_promoFrom = m_promoTo = -1;
    m_animFrom = m_animTo = -1;
    m_dragging = false;
}

Sfx ChessView::moveSound(const Move& m, const IGame& before) const
{
    const ChessPosition& b = stateOf<ChessPosition>(before);
    if (stateOf<ChessPosition>(game()).inCheck())
        return Sfx::Notify;
    return b.isCapture(m) ? Sfx::Capture : Sfx::Place;
}

void ChessView::paintStatic(QPainter& p, const QRectF& board)
{
    theme::paintShadow(p, board, 14, 20, 110);
    QLinearGradient frame(board.topLeft(), board.bottomRight());
    frame.setColorAt(0, QColor(0x26, 0x31, 0x4C));
    frame.setColorAt(1, QColor(0x18, 0x20, 0x36));
    p.setPen(Qt::NoPen);
    p.setBrush(frame);
    p.drawRoundedRect(board, 14, 14);

    QFont f = theme::font(1, QFont::Bold);
    const qreal c = grid().width() / 8;
    f.setPixelSize(std::max(8, int(c * 0.16)));
    p.setFont(f);
    for (int sq = 0; sq < 64; ++sq) {
        const QRectF r = squareRect(sq);
        const bool light = (sq / 8 + sq % 8) % 2 == 1;
        p.setPen(Qt::NoPen);
        p.setBrush(light ? kLight : kDark);
        p.drawRect(r);
        p.setPen(light ? kDark : kLight);
        const int rank = sq / 8, file = sq % 8;
        const bool leftColumn = (m_perspective == 0) ? file == 0 : file == 7;
        const bool bottomRow = (m_perspective == 0) ? rank == 0 : rank == 7;
        if (leftColumn)
            p.drawText(r.adjusted(c * 0.06, c * 0.03, 0, 0), Qt::AlignLeft | Qt::AlignTop, QString::number(rank + 1));
        if (bottomRow)
            p.drawText(r.adjusted(0, 0, -c * 0.06, -c * 0.02), Qt::AlignRight | Qt::AlignBottom, QString(QChar(u'a' + file)));
    }
}

void ChessView::paintBoard(QPainter& p)
{
    const ChessPosition& s = stateOf<ChessPosition>(game());
    const qreal c = grid().width() / 8;
    const bool animating = isAnimating() && m_animTo >= 0;
    const qreal t = easeOutCubic(progress());

    if (m_lastMove.isValid()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(250, 204, 21, 95));
        p.drawRect(squareRect(m_lastMove.from));
        p.drawRect(squareRect(m_lastMove.to));
    }
    if (m_selected >= 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(34, 211, 238, 120));
        p.drawRect(squareRect(m_selected));
    }
    if (s.inCheck()) {
        const QRectF kr = squareRect(s.kingSquare(s.toMove()));
        QRadialGradient g(kr.center(), c * 0.62);
        g.setColorAt(0, QColor(255, 40, 40, 230));
        g.setColorAt(0.6, QColor(230, 30, 30, 120));
        g.setColorAt(1, QColor(230, 30, 30, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawRect(kr);
    }

    // Static pieces.
    for (int sq = 0; sq < 64; ++sq) {
        const int piece = s.pieceAt(sq);
        if (piece == 0)
            continue;
        if (animating && (sq == m_animTo || sq == m_rookTo))
            continue;
        if (m_dragging && sq == m_selected)
            continue;
        paintPiece(p, squareRect(sq).center(), c, std::abs(piece), piece > 0);
    }
    if (animating) {
        if (m_capSq >= 0 && m_capPiece != 0)
            paintPiece(p, squareRect(m_capSq).center(), c, std::abs(m_capPiece), m_capPiece > 0, 1.0 - t);
        if (m_rookFrom >= 0) {
            const QPointF a = squareRect(m_rookFrom).center();
            const QPointF b = squareRect(m_rookTo).center();
            paintPiece(p, a + (b - a) * t, c, std::abs(m_rookPiece), m_rookPiece > 0);
        }
        const QPointF a = squareRect(m_animFrom).center();
        const QPointF b = squareRect(m_animTo).center();
        const int shown = progress() < 0.98 ? m_animPiece : s.pieceAt(m_animTo);
        paintPiece(p, a + (b - a) * t, c, std::abs(shown), shown > 0);
    }

    // Legal targets.
    if (m_selected >= 0 && canInteract()) {
        MoveList legal;
        game().legalMoves(legal);
        for (const Move& m : legal) {
            if (m.from != m_selected || (m.flag != 0 && m.flag != P::Queen))
                continue;
            const QRectF r = squareRect(m.to);
            const bool capture = s.isCapture(m);
            const bool hover = m.to == m_hover;
            if (hover) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(34, 211, 238, 70));
                p.drawRect(r);
            }
            if (capture) {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(15, 23, 42, 110), c * 0.08));
                p.drawEllipse(r.center(), c * 0.43, c * 0.43);
            } else if (showLegal()) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(15, 23, 42, 95));
                p.drawEllipse(r.center(), c * 0.15, c * 0.15);
            }
        }
    }

    const Move h = hint();
    if (h.isValid()) {
        const QPointF a = squareRect(h.from).center();
        const QPointF b = squareRect(h.to).center();
        const qreal alpha = 0.45 + 0.4 * hintPulse();
        p.setPen(QPen(theme::withAlpha(theme::kWarning, int(255 * alpha)), c * 0.12, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
        glowRing(p, b, c * 0.3, theme::kWarning, alpha);
    }

    if (m_dragging && m_selected >= 0) {
        const int piece = s.pieceAt(m_selected);
        paintPiece(p, m_dragPos, c * 1.12, std::abs(piece), piece > 0);
    }

    if (m_promoTo >= 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(4, 8, 20, 150));
        p.drawRect(grid());
        const bool white = s.toMove() == 0;
        static constexpr int kChoices[4] = { P::Queen, P::Rook, P::Bishop, P::Knight };
        for (int i = 0; i < 4; ++i) {
            const QRectF r = promoRect(i).adjusted(3, 3, -3, -3);
            p.setBrush(QColor(0xF8, 0xFA, 0xFC));
            p.setPen(QPen(theme::kAccent, 2));
            p.drawRoundedRect(r, 10, 10);
            paintPiece(p, r.center(), c * 0.95, kChoices[i], white);
        }
    }
}

bool ChessView::tryMove(int from, int to)
{
    MoveList legal;
    game().legalMoves(legal);
    int promos = 0;
    Move found;
    for (const Move& m : legal) {
        if (m.from == from && m.to == to) {
            found = m;
            if (m.flag)
                ++promos;
        }
    }
    if (!found.isValid())
        return false;
    if (promos > 1) {
        m_promoFrom = from;
        m_promoTo = to;
        update();
        return true;
    }
    submit(found);
    return true;
}

void ChessView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !canInteract())
        return;
    const QPointF pos = e->position();
    if (m_promoTo >= 0) {
        static constexpr int kChoices[4] = { P::Queen, P::Rook, P::Bishop, P::Knight };
        for (int i = 0; i < 4; ++i) {
            if (promoRect(i).contains(pos)) {
                const Move m(m_promoFrom, m_promoTo, kChoices[i]);
                m_promoFrom = m_promoTo = -1;
                submit(m);
                return;
            }
        }
        m_promoFrom = m_promoTo = -1;
        update();
        return;
    }
    const int sq = squareAt(pos);
    if (sq < 0)
        return;
    if (m_selected >= 0 && sq != m_selected && !isOwnPiece(sq)) {
        if (!tryMove(m_selected, sq))
            m_selected = -1;
        update();
        return;
    }
    if (isOwnPiece(sq)) {
        m_selected = sq;
        m_pressed = true;
        m_pressPos = pos;
        m_dragPos = pos;
        app().play(Sfx::Click);
    } else {
        m_selected = -1;
    }
    update();
}

void ChessView::mouseMoveEvent(QMouseEvent* e)
{
    const QPointF pos = e->position();
    const int sq = squareAt(pos);
    if (m_pressed && (e->buttons() & Qt::LeftButton)) {
        if (!m_dragging && QLineF(pos, m_pressPos).length() > 6)
            m_dragging = true;
        if (m_dragging) {
            m_dragPos = pos;
            m_hover = sq;
            update();
            return;
        }
    }
    if (sq != m_hover) {
        m_hover = sq;
        bool active = false;
        if (canInteract() && sq >= 0) {
            if (isOwnPiece(sq)) {
                active = true;
            } else if (m_selected >= 0) {
                MoveList legal;
                game().legalMoves(legal);
                for (const Move& m : legal)
                    if (m.from == m_selected && m.to == sq)
                        active = true;
            }
        }
        setCursor(active ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void ChessView::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)
        return;
    m_pressed = false;
    if (!m_dragging)
        return;
    m_dragging = false;
    const int sq = squareAt(e->position());
    if (canInteract() && m_selected >= 0 && sq >= 0 && sq != m_selected)
        tryMove(m_selected, sq);
    update();
}

void ChessView::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

QPointF ChessView::pointForMove(const Move& m, bool origin) const
{
    return squareRect(origin ? m.from : m.to).center();
}

} // namespace plota
