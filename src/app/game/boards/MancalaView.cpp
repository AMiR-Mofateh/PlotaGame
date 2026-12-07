#include "MancalaView.h"

#include "Theme.h"
#include "game/GameSession.h"

#include <QMouseEvent>
#include <QPainter>

#include <array>
#include <cmath>

namespace plota {

using namespace boardpaint;

namespace {
const std::array<QColor, 6> kSeedColors = {
    QColor(0xF8, 0x71, 0x71), QColor(0x60, 0xA5, 0xFA), QColor(0x34, 0xD3, 0x99),
    QColor(0xFB, 0xBF, 0x24), QColor(0xA7, 0x8B, 0xFA), QColor(0xF4, 0x72, 0xB6),
};
}

MancalaView::MancalaView(QWidget* parent)
    : BoardView(parent)
{
}

QRectF MancalaView::pitRect(int pit) const
{
    const QRectF b = boardRect();
    const qreal storeW = b.width() * 0.115;
    const qreal margin = b.height() * 0.08;
    const int bottomPlayer = m_perspective;
    if (pit == 6 || pit == 13) {
        const int owner = pit == 6 ? 0 : 1;
        const bool right = owner == bottomPlayer;
        const qreal x = right ? b.right() - margin - storeW : b.left() + margin;
        return QRectF(x, b.top() + margin, storeW, b.height() - 2 * margin);
    }
    const int owner = pit < 6 ? 0 : 1;
    const int local = owner == 0 ? pit : pit - 7;
    const bool bottom = owner == bottomPlayer;
    const int col = bottom ? local : 5 - local;
    const qreal innerLeft = b.left() + margin * 2 + storeW;
    const qreal innerW = b.width() - 2 * (margin * 2 + storeW);
    const qreal cw = innerW / 6.0;
    const qreal rowH = (b.height() - 2 * margin) / 2.0;
    const qreal size = std::min(cw, rowH) * 0.84;
    const QPointF center(innerLeft + (col + 0.5) * cw, b.top() + margin + rowH * (bottom ? 1.5 : 0.5));
    return QRectF(center.x() - size / 2, center.y() - size / 2, size, size);
}

int MancalaView::pitAt(const QPointF& pos) const
{
    for (int pit = 0; pit < Mancala::kPits; ++pit) {
        if (pit == 6 || pit == 13)
            continue;
        const QRectF r = pitRect(pit);
        if (std::hypot(pos.x() - r.center().x(), pos.y() - r.center().y()) <= r.width() / 2)
            return pit;
    }
    return -1;
}

QPointF MancalaView::seedPos(int pit, int index, int count) const
{
    const QRectF r = pitRect(pit);
    const bool store = pit == 6 || pit == 13;
    const qreal golden = 2.39996323;
    if (store) {
        const int perRow = 3;
        const qreal seedR = r.width() * 0.13;
        const int row = index / perRow;
        const int col = index % perRow;
        const qreal jitter = std::sin(index * 12.9898 + pit) * seedR * 0.35;
        const qreal x = r.left() + r.width() * (0.25 + 0.25 * col) + jitter;
        const qreal y = r.bottom() - seedR * 1.6 - row * seedR * 1.45 + std::cos(index * 7.1) * seedR * 0.3;
        return QPointF(x, std::max(r.top() + seedR * 1.2, y));
    }
    const qreal radius = r.width() * 0.33;
    const qreal rr = radius * std::sqrt((index + 0.5) / std::max(1, std::min(count, 14)));
    const qreal a = index * golden + pit * 0.7;
    return r.center() + QPointF(std::cos(a) * std::min(rr, radius), std::sin(a) * std::min(rr, radius));
}

void MancalaView::paintSeeds(QPainter& p, int pit, int count) const
{
    const QRectF r = pitRect(pit);
    const bool store = pit == 6 || pit == 13;
    const qreal seedR = (store ? r.width() * 0.13 : r.width() * 0.12);
    const int shown = std::min(count, store ? 48 : 18);
    for (int i = 0; i < shown; ++i) {
        const QPointF c = seedPos(pit, i, count);
        const QColor color = kSeedColors[(i * 7 + pit * 3) % int(kSeedColors.size())];
        p.setPen(Qt::NoPen);
        QRadialGradient g(c + QPointF(-seedR * 0.35, -seedR * 0.4), seedR * 1.4);
        g.setColorAt(0, color.lighter(160));
        g.setColorAt(0.5, color);
        g.setColorAt(1, color.darker(160));
        p.setBrush(QColor(0, 0, 0, 60));
        p.drawEllipse(c + QPointF(seedR * 0.12, seedR * 0.2), seedR, seedR * 0.9);
        p.setBrush(g);
        p.drawEllipse(c, seedR, seedR);
    }
}

void MancalaView::onMove(const Move& m, int, const IGame& before)
{
    m_before = stateOf<Mancala>(before);
    m_path = m_before.sowPath(m.to);
    m_source = m.to;
    startAnimation(int(260 + 140 * std::min<size_t>(m_path.size(), 18)));
}

void MancalaView::onReset()
{
    m_path.clear();
    m_source = -1;
}

Sfx MancalaView::moveSound(const Move&, const IGame&) const
{
    return Sfx::Place;
}

void MancalaView::paintStatic(QPainter& p, const QRectF& board)
{
    theme::paintShadow(p, board, board.height() * 0.2, 22, 120);
    QLinearGradient wood(board.topLeft(), board.bottomLeft());
    wood.setColorAt(0, QColor(0x9A, 0x63, 0x34));
    wood.setColorAt(1, QColor(0x6B, 0x41, 0x1F));
    p.setPen(QPen(QColor(0x3E, 0x24, 0x10), 2));
    p.setBrush(wood);
    p.drawRoundedRect(board, board.height() * 0.2, board.height() * 0.2);
    p.setPen(QPen(QColor(255, 225, 180, 40), 2));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(board.adjusted(5, 5, -5, -5), board.height() * 0.18, board.height() * 0.18);

    for (int pit = 0; pit < Mancala::kPits; ++pit) {
        const QRectF r = pitRect(pit);
        const bool store = pit == 6 || pit == 13;
        QRadialGradient g(r.center() + QPointF(0, -r.height() * 0.15), std::max(r.width(), r.height()) * 0.7);
        g.setColorAt(0, QColor(0x2B, 0x17, 0x08));
        g.setColorAt(1, QColor(0x4A, 0x2B, 0x13));
        p.setPen(QPen(QColor(255, 220, 170, 50), 1.5));
        p.setBrush(g);
        if (store)
            p.drawRoundedRect(r, r.width() / 2, r.width() / 2);
        else
            p.drawEllipse(r);
    }
}

void MancalaView::paintBoard(QPainter& p)
{
    const Mancala& s = stateOf<Mancala>(game());
    const bool animating = isAnimating() && m_source >= 0 && !m_path.empty();

    std::array<int, Mancala::kPits> counts {};
    int flying = -1;
    qreal frac = 0;
    if (animating) {
        for (int i = 0; i < Mancala::kPits; ++i)
            counts[i] = m_before.seeds(i);
        counts[m_source] = 0;
        const int n = int(m_path.size());
        const qreal pos = progress() * n;
        const int landed = std::min(n, int(pos));
        for (int i = 0; i < landed; ++i)
            ++counts[m_path[i]];
        if (landed < n) {
            flying = landed;
            frac = pos - landed;
        }
    } else {
        for (int i = 0; i < Mancala::kPits; ++i)
            counts[i] = s.seeds(i);
    }

    // Hover highlight + landing preview.
    if (canInteract() && m_hover >= 0 && s.seeds(m_hover) > 0) {
        const int owner = m_hover < 7 ? 0 : 1;
        if (owner == s.toMove()) {
            const QRectF r = pitRect(m_hover);
            glowRing(p, r.center(), r.width() / 2, theme::kAccent, 0.8);
            const auto path = s.sowPath(m_hover);
            if (!path.empty()) {
                const QRectF lr = pitRect(path.back());
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(255, 255, 255, 140), 2, Qt::DashLine));
                if (path.back() == 6 || path.back() == 13)
                    p.drawRoundedRect(lr.adjusted(-3, -3, 3, 3), lr.width() / 2, lr.width() / 2);
                else
                    p.drawEllipse(lr.adjusted(-3, -3, 3, 3));
            }
        }
    }
    const Move h = hint();
    if (h.isValid()) {
        const QRectF r = pitRect(h.to);
        glowRing(p, r.center(), r.width() / 2, theme::kWarning, 0.3 + 0.6 * hintPulse());
    }

    for (int pit = 0; pit < Mancala::kPits; ++pit)
        paintSeeds(p, pit, counts[pit]);

    if (flying >= 0) {
        const int fromPit = flying == 0 ? m_source : m_path[flying - 1];
        const int toPit = m_path[flying];
        const QPointF a = pitRect(fromPit).center();
        const QPointF b = seedPos(toPit, counts[toPit], counts[toPit] + 1);
        const qreal t = easeInOut(frac);
        QPointF c = a + (b - a) * t;
        c.ry() -= std::sin(t * M_PI) * pitRect(0).height() * 0.45;
        const qreal seedR = pitRect(0).width() * 0.13;
        const QColor color = kSeedColors[flying % int(kSeedColors.size())];
        disc(p, c, seedR * 1.15, color);
    }

    // Counts.
    QFont f = theme::font(1, QFont::Bold);
    for (int pit = 0; pit < Mancala::kPits; ++pit) {
        const QRectF r = pitRect(pit);
        const bool store = pit == 6 || pit == 13;
        f.setPixelSize(std::max(9, int(r.width() * (store ? 0.32 : 0.2))));
        p.setFont(f);
        const QString text = QString::number(counts[pit]);
        if (store) {
            p.setPen(QColor(255, 240, 220, 230));
            p.drawText(QRectF(r.left(), r.top() + r.width() * 0.15, r.width(), r.width() * 0.5), Qt::AlignCenter, text);
        } else {
            const bool bottomRow = r.center().y() > boardRect().center().y();
            const qreal y = bottomRow ? r.bottom() + 2 : r.top() - r.height() * 0.28 - 2;
            p.setPen(QColor(255, 235, 210, 200));
            p.drawText(QRectF(r.left(), y, r.width(), r.height() * 0.28), Qt::AlignCenter, text);
        }
    }
}

void MancalaView::mouseMoveEvent(QMouseEvent* e)
{
    const int pit = pitAt(e->position());
    if (pit != m_hover) {
        m_hover = pit;
        bool playable = false;
        if (pit >= 0 && canInteract()) {
            const Mancala& s = stateOf<Mancala>(game());
            playable = (pit < 7 ? 0 : 1) == s.toMove() && s.seeds(pit) > 0;
        }
        setCursor(playable ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void MancalaView::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

void MancalaView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !canInteract())
        return;
    const int pit = pitAt(e->position());
    if (pit >= 0)
        submit(Move(-1, pit));
}

QPointF MancalaView::pointForMove(const Move& m, bool) const
{
    return pitRect(m.to).center();
}

} // namespace plota
