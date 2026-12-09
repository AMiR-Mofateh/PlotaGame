#include "SpadesTable.h"

#include "AppContext.h"
#include "Theme.h"
#include "cards/SpadesSession.h"
#include "game/BoardView.h"
#include "widgets/CardArt.h"
#include "widgets/Controls.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

#include <algorithm>
#include <bit>
#include <cmath>

namespace plota {

using namespace boardpaint;
using namespace cards;

namespace {

constexpr int kFlightMs = 320;
constexpr int kCollectAnimMs = 430;
constexpr int kDealAnimMs = 900;
constexpr int kBubbleMs = 2300;
constexpr qreal kOpponentScale = 0.6;
const int kSuitOrder[4] = { kSpades, kHearts, kClubs, kDiamonds };

int scaled(int ms)
{
    const qreal f = app().animationFactor();
    return f <= 0 ? 1 : std::max(1, int(ms * f));
}

qreal progressOf(qint64 now, qint64 start, int durationMs)
{
    if (start < 0)
        return 1.0;
    return std::clamp((now - start) / qreal(std::max(1, durationMs)), 0.0, 1.0);
}

QPointF lerp(const QPointF& a, const QPointF& b, qreal t)
{
    return a + (b - a) * t;
}

bool beatsCard(int card, int best)
{
    if (suitOf(card) == suitOf(best))
        return rankOf(card) > rankOf(best);
    return suitOf(card) == kSpades;
}

} // namespace

SpadesTable::SpadesTable(QWidget* parent)
    : QWidget(parent)
    , m_timer(new QTimer(this))
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_clock.start();
    connect(&app(), &AppContext::settingsChanged, this, qOverload<>(&QWidget::update)); // card theme
    m_timer->setTimerType(Qt::PreciseTimer); // steady 60 fps on Windows
    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, [this] {
        update();
        if (now() <= m_animateUntil)
            return;
        const bool pulsing = m_session && !m_session->isFinished() &&
                             (m_session->thinkingPlayer() >= 0 || m_session->userToPlay() || m_session->userToBid() || m_hintCard >= 0);
        if (pulsing)
            m_timer->setInterval(40);
        else
            m_timer->stop();
    });
}

void SpadesTable::animate(int ms)
{
    m_animateUntil = std::max(m_animateUntil, now() + ms);
    m_timer->setInterval(16);
    if (!m_timer->isActive())
        m_timer->start();
}

void SpadesTable::setSession(SpadesSession* session)
{
    if (m_session)
        m_session->disconnect(this);
    m_session = session;
    for (TrickCard& t : m_trick)
        t = TrickCard();
    m_trickOrder.clear();
    m_collectStart = -1;
    m_collectWinner = -1;
    m_bubbles = {};
    m_hover = -1;
    m_hintCard = -1;
    m_dealStart = -1;
    if (session) {
        connect(session, &SpadesSession::dealt, this, &SpadesTable::onDealt);
        connect(session, &SpadesSession::bidPlaced, this, &SpadesTable::onBid);
        connect(session, &SpadesSession::cardPlayed, this, &SpadesTable::onCard);
        connect(session, &SpadesSession::trickCompleted, this, &SpadesTable::onTrickDone);
        connect(session, &SpadesSession::turnChanged, this, [this] { animate(60); });
        connect(session, &SpadesSession::thinkingChanged, this, [this] { animate(60); });
    }
    animate(60);
}

QSizeF SpadesTable::cardSize() const
{
    const qreal w = std::clamp(std::min(width() * 0.083, height() * 0.118), 44.0, 104.0);
    return { w, std::round(w * 1.45) };
}

int SpadesTable::visual(int player) const
{
    const int user = m_session ? m_session->userSeat() : 0;
    return (player - user + 4) & 3;
}

QPointF SpadesTable::anchor(int player) const
{
    const QSizeF cs = cardSize();
    const qreal w = width();
    const qreal h = height();
    switch (visual(player)) {
    case 0: return { w / 2, h - cs.height() * 0.55 - 14 };
    case 1: return { cs.height() * kOpponentScale * 0.5 + 26, h * 0.42 };
    case 2: return { w / 2, cs.height() * kOpponentScale * 0.5 + 20 };
    default: return { w - cs.height() * kOpponentScale * 0.5 - 26, h * 0.42 };
    }
}

QPointF SpadesTable::slot(int player) const
{
    const QSizeF cs = cardSize();
    const QPointF c(width() / 2.0, height() * 0.44);
    switch (visual(player)) {
    case 0: return c + QPointF(0, cs.height() * 0.5);
    case 1: return c + QPointF(-cs.width() * 1.0, 0);
    case 2: return c + QPointF(0, -cs.height() * 0.5);
    default: return c + QPointF(cs.width() * 1.0, 0);
    }
}

qreal SpadesTable::slotAngle(int player) const
{
    static const qreal kAngles[4] = { -3, 7, 3, -6 };
    return kAngles[visual(player)];
}

std::vector<SpadesTable::Placed> SpadesTable::layoutFor(uint64_t mask) const
{
    std::vector<Placed> out;
    std::vector<int> sorted;
    for (int suit : kSuitOrder)
        for (int rank = 12; rank >= 0; --rank)
            if (mask & bit(cardOf(suit, rank)))
                sorted.push_back(cardOf(suit, rank));
    const int n = int(sorted.size());
    if (n == 0)
        return out;
    const QSizeF cs = cardSize();
    const qreal w = width();
    // Spread over at most ~2/3 of the table; overlap more when the table is narrow.
    const qreal maxSpan = std::min(w * 0.66, cs.width() * 0.6 * 12 + cs.width());
    const qreal step = n > 1 ? std::min(cs.width() * 0.6, (maxSpan - cs.width()) / 12.0) : 0.0;
    const qreal radius = std::max(1200.0, w * 2.6);
    // The outermost card of a full hand sits lowest; keep it (and its rotated corner) on the felt.
    const qreal outer = 6.0 * step / radius;
    const qreal drop = radius * (1.0 - std::cos(outer)) + cs.width() / 2 * std::sin(outer);
    const qreal centerY = height() - 22 - cs.height() / 2 - drop;
    const QPointF pivot(w / 2, centerY + radius);
    for (int i = 0; i < n; ++i) {
        const qreal a = (i - (n - 1) / 2.0) * step / radius;
        out.push_back({ sorted[size_t(i)], pivot + QPointF(radius * std::sin(a), -radius * std::cos(a)), a * 180.0 / M_PI });
    }
    return out;
}

std::vector<SpadesTable::Placed> SpadesTable::handLayout() const
{
    if (!m_session)
        return {};
    return layoutFor(m_session->game().hand(m_session->userSeat()));
}

QRectF SpadesTable::layoutBounds(const std::vector<Placed>& layout) const
{
    const QSizeF cs = cardSize();
    QRectF r;
    for (const Placed& pl : layout)
        r = r.united(QRectF(pl.center.x() - cs.width() / 2, pl.center.y() - cs.height() / 2, cs.width(), cs.height()));
    return r;
}

QRectF SpadesTable::handArea() const
{
    const QRectF r = layoutBounds(handLayout());
    if (!r.isNull())
        return r;
    const QSizeF cs = cardSize();
    return QRectF(width() / 2.0 - cs.width(), height() - cs.height() - 22, cs.width() * 2, cs.height());
}

QPointF SpadesTable::pointForCard(int card) const
{
    // A point on the visible part of the card: cards overlap their left neighbour.
    const auto layout = handLayout();
    const QSizeF cs = cardSize();
    for (size_t i = 0; i < layout.size(); ++i) {
        if (layout[i].card != card)
            continue;
        if (i + 1 == layout.size())
            return layout[i].center;
        const QPointF d = layout[i + 1].center - layout[i].center;
        const qreal step = std::min(std::hypot(d.x(), d.y()), cs.width());
        QTransform t;
        t.rotate(layout[i].angle);
        return layout[i].center + t.map(QPointF(-cs.width() / 2 + step / 2, -cs.height() * 0.2));
    }
    return {};
}

int SpadesTable::cardAt(const QPointF& pos) const
{
    const auto layout = handLayout();
    const QSizeF cs = cardSize();
    for (int i = int(layout.size()) - 1; i >= 0; --i) {
        const Placed& pl = layout[size_t(i)];
        QPointF center = pl.center;
        if (pl.card == m_hover) {
            const qreal a = pl.angle * M_PI / 180.0;
            center += QPointF(std::sin(a), -std::cos(a)) * cs.height() * 0.16;
        }
        QTransform t;
        t.rotate(-pl.angle);
        const QPointF local = t.map(pos - center);
        if (std::abs(local.x()) <= cs.width() / 2 && std::abs(local.y()) <= cs.height() / 2)
            return pl.card;
    }
    return -1;
}

void SpadesTable::showHintCard(int card)
{
    m_hintCard = card;
    m_hintStart = now();
    animate(4000);
}

void SpadesTable::onDealt()
{
    for (TrickCard& t : m_trick)
        t = TrickCard();
    m_trickOrder.clear();
    m_collectStart = -1;
    m_bubbles = {};
    m_hintCard = -1;
    m_dealStart = now();
    app().play(Sfx::Shuffle);
    animate(scaled(kDealAnimMs) + 60);
}

void SpadesTable::onBid(int player, int bid)
{
    m_bubbles[size_t(player)] = { bid == 0 ? tr("Nil!") : QString::number(bid), now() };
    app().play(Sfx::Click);
    animate(kBubbleMs);
}

void SpadesTable::onCard(int player, int card)
{
    if (m_collectStart >= 0) { // a new trick started before the previous one finished collecting
        for (TrickCard& t : m_trick)
            t = TrickCard();
        m_trickOrder.clear();
        m_collectStart = -1;
    }
    TrickCard t;
    t.card = card;
    t.start = now();
    if (visual(player) == 0 && m_session) {
        // Where the card was in the hand before it was played.
        const uint64_t before = m_session->game().hand(player) | bit(card);
        t.from = anchor(player);
        t.fromAngle = 0;
        for (const Placed& pl : layoutFor(before)) {
            if (pl.card == card) {
                t.from = pl.center;
                t.fromAngle = pl.angle;
            }
        }
        t.fromScale = 1.0;
        t.flip = false;
    } else {
        t.from = anchor(player);
        t.fromAngle = visual(player) == 2 ? 180 : (visual(player) == 1 ? 90 : -90);
        t.fromScale = kOpponentScale;
        t.flip = true;
    }
    m_trick[size_t(player)] = t;
    m_trickOrder.push_back(player);
    m_bubbles = {}; // bids are on the seat badges from now on
    if (card == m_hintCard)
        m_hintCard = -1;
    m_hover = -1;
    app().play(Sfx::Card);
    animate(scaled(kFlightMs) + 40);
}

void SpadesTable::onTrickDone(int winner)
{
    m_collectStart = now();
    m_collectWinner = winner;
    const qint64 started = m_collectStart;
    animate(scaled(kCollectAnimMs) + 40);
    QTimer::singleShot(scaled(kCollectAnimMs), this, [this, started] {
        if (m_collectStart != started)
            return;
        for (TrickCard& t : m_trick)
            t = TrickCard();
        m_trickOrder.clear();
        m_collectStart = -1;
        update();
    });
}

void SpadesTable::paintCardAt(QPainter& p, int card, const QPointF& center, qreal angle, qreal scale, bool faceUp, qreal opacity)
{
    const QSizeF cs = cardSize();
    const QSize base(int(cs.width()), int(cs.height()));
    p.save();
    p.translate(center);
    p.rotate(angle);
    p.scale(scale, scale);
    p.setOpacity(p.opacity() * opacity);
    const QRectF r(-base.width() / 2.0, -base.height() / 2.0, base.width(), base.height());
    const qreal radius = cardart::cornerRadius(r);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 70));
    p.drawRoundedRect(r.translated(1.5, 3.0), radius, radius);
    const QPixmap pm = faceUp ? cardart::facePixmap(card, base, devicePixelRatioF()) : cardart::backPixmap(base, devicePixelRatioF());
    p.drawPixmap(r.topLeft(), pm);
    p.restore();
}

void SpadesTable::paintOpponentHand(QPainter& p, int player, int count)
{
    if (count <= 0)
        return;
    const QSizeF cs = cardSize() * kOpponentScale;
    const QPointF a = anchor(player);
    const int v = visual(player);
    const qreal step = cs.width() * 0.3;
    for (int i = 0; i < count; ++i) {
        const qreal offset = (i - (count - 1) / 2.0) * step;
        const qreal tilt = (i - (count - 1) / 2.0) * 1.2;
        if (v == 2)
            paintCardAt(p, -1, a + QPointF(-offset, 0), 180 + tilt, kOpponentScale, false);
        else if (v == 1)
            paintCardAt(p, -1, a + QPointF(0, offset), 90 + tilt, kOpponentScale, false);
        else
            paintCardAt(p, -1, a + QPointF(0, -offset), -90 + tilt, kOpponentScale, false);
    }
}

QRectF SpadesTable::badgeRect(int player) const
{
    if (!m_session)
        return {};
    const QSizeF cs = cardSize();
    const int v = visual(player);
    const QSizeF badge(196, 52);
    QPointF topLeft;
    const QPointF a = anchor(player);
    // Half the length of a full fan of 13 backs (see paintOpponentHand).
    const qreal fanHalf = 6 * cs.width() * kOpponentScale * 0.3 + cs.width() * kOpponentScale * 0.5;
    switch (v) {
    case 0: {
        const QRectF hand = layoutBounds(handLayout());
        const qreal handTop = hand.isNull() ? height() - cs.height() - 30 : hand.top();
        topLeft = QPointF(18, handTop - badge.height() - 16);
        break;
    }
    case 1: topLeft = QPointF(12, a.y() - fanHalf - badge.height() - 12); break;
    case 2: topLeft = QPointF(a.x() + fanHalf + 14, a.y() - badge.height() / 2); break;
    default: topLeft = QPointF(width() - badge.width() - 12, a.y() - fanHalf - badge.height() - 12); break;
    }
    topLeft.setX(std::clamp(topLeft.x(), 8.0, width() - badge.width() - 8));
    topLeft.setY(std::clamp(topLeft.y(), 8.0, height() - badge.height() - 8));
    return QRectF(topLeft, badge);
}

void SpadesTable::paintSeat(QPainter& p, int player)
{
    if (!m_session)
        return;
    const Spades& g = m_session->game();
    const SpadesSeat& seat = m_session->config().seats[size_t(player)];
    const QRectF r = badgeRect(player);
    const bool active = g.toAct() == player && !m_session->isFinished() && !m_session->isBusy();
    const bool thinking = m_session->thinkingPlayer() == player;
    if (active || thinking) {
        const qreal pulse = 0.5 + 0.5 * std::sin(now() / 220.0);
        QColor glow = theme::kAccent;
        for (int i = 4; i >= 1; --i) {
            glow.setAlpha(int((18 + 22 * pulse) / i));
            p.setPen(Qt::NoPen);
            p.setBrush(glow);
            p.drawRoundedRect(r.adjusted(-i * 2.5, -i * 2.5, i * 2.5, i * 2.5), 18 + i * 2, 18 + i * 2);
        }
    }
    p.setPen(QPen(active || thinking ? theme::kAccent : QColor(255, 255, 255, 30), 1.2));
    p.setBrush(QColor(0x0B, 0x11, 0x22, 225));
    p.drawRoundedRect(r, 16, 16);
    paintAvatar(p, QRectF(r.left() + 8, r.top() + 8, 36, 36), seat.name, seat.color, !seat.human);
    QFont nameFont = theme::font(10, QFont::Bold);
    p.setFont(nameFont);
    p.setPen(theme::kText);
    QString name = seat.name;
    if (thinking)
        name += QStringLiteral(" ") + QString(int(now() / 300) % 3 + 1, QLatin1Char('.'));
    const QRectF nameRect(r.left() + 52, r.top() + 6, r.width() - 58, 22);
    p.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(name, Qt::ElideRight, int(nameRect.width())));
    p.setFont(theme::font(8.5, QFont::Medium));
    QString line;
    QColor lineColor = theme::kTextDim;
    const int bid = g.bid(player);
    if (bid >= 0) {
        const QString bidText = bid == 0 ? tr("Nil") : tr("Bid %1").arg(bid);
        line = tr("%1  \u00B7  Won %2").arg(bidText).arg(g.tricks(player));
        if (bid == 0 && g.tricks(player) > 0)
            lineColor = theme::kDanger;
        else if (bid > 0 && g.tricks(player) >= bid)
            lineColor = theme::kSuccess;
    } else if (g.phase() == Spades::Phase::Bidding) {
        line = tr("Bidding...");
    }
    if (g.dealer() == player)
        line = line.isEmpty() ? tr("Dealer") : line + QStringLiteral("  \u00B7  ") + tr("Dealer");
    p.setPen(lineColor);
    p.drawText(QRectF(r.left() + 52, r.top() + 27, r.width() - 58, 20), Qt::AlignLeft | Qt::AlignVCenter, line);
}

void SpadesTable::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const qint64 t = now();
    const QRectF table = QRectF(rect()).adjusted(4, 4, -4, -4);

    // Felt.
    QRadialGradient felt(QPointF(width() / 2.0, height() * 0.44), std::max(width(), height()) * 0.7);
    felt.setColorAt(0.0, QColor(0x14, 0x7D, 0x55));
    felt.setColorAt(0.55, QColor(0x0D, 0x55, 0x3B));
    felt.setColorAt(1.0, QColor(0x07, 0x2E, 0x22));
    p.setPen(Qt::NoPen);
    p.setBrush(felt);
    p.drawRoundedRect(table, 26, 26);
    p.setPen(QPen(QColor(0xFD, 0xE6, 0x8A, 55), 2));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(table.adjusted(10, 10, -10, -10), 20, 20);
    {
        const qreal s = std::min(width(), height()) * 0.2;
        const QPointF c(width() / 2.0, height() * 0.44);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 14));
        p.drawPath(cardart::suitPath(kSpades, QRectF(c.x() - s / 2, c.y() - s / 2, s, s)));
    }
    if (!m_session)
        return;
    const Spades& g = m_session->game();
    const int user = m_session->userSeat();

    // Dealing progress.
    const qreal deal = m_dealStart >= 0 ? progressOf(t, m_dealStart, scaled(kDealAnimMs)) : 1.0;
    auto dealtCount = [&](int player) {
        const int actual = g.cardsLeft(player);
        if (deal >= 1.0)
            return actual;
        return std::min(actual, int(deal * 13.0 + 0.999));
    };

    // Opponents' hands and all seats.
    for (int q = 0; q < 4; ++q)
        if (q != user)
            paintOpponentHand(p, q, dealtCount(q));
    for (int q = 0; q < 4; ++q)
        paintSeat(p, q);

    // Cards flying from the deck while dealing.
    if (deal < 1.0) {
        const QPointF deck(width() / 2.0, height() * 0.44);
        const qreal phase = std::fmod(deal * 13.0, 1.0);
        for (int q = 0; q < 4; ++q) {
            const QPointF target = visual(q) == 0 ? handArea().center() : anchor(q);
            const qreal k = std::clamp(phase * 1.15 - q * 0.05, 0.0, 1.0);
            paintCardAt(p, -1, lerp(deck, target, easeOutCubic(k)), k * 180 + q * 30, kOpponentScale, false, 1.0 - k * 0.3);
        }
    }

    // Current trick.
    int winnerPlayer = -1;
    if (m_trickOrder.size() >= 2) {
        int best = m_trick[size_t(m_trickOrder.front())].card;
        winnerPlayer = m_trickOrder.front();
        for (size_t i = 1; i < m_trickOrder.size(); ++i) {
            const int q = m_trickOrder[i];
            if (beatsCard(m_trick[size_t(q)].card, best)) {
                best = m_trick[size_t(q)].card;
                winnerPlayer = q;
            }
        }
    }
    const qreal collect = m_collectStart >= 0 ? progressOf(t, m_collectStart, scaled(kCollectAnimMs)) : 0.0;
    for (int q : m_trickOrder) {
        const TrickCard& tc = m_trick[size_t(q)];
        if (tc.card < 0)
            continue;
        const qreal k = easeOutCubic(progressOf(t, tc.start, scaled(kFlightMs)));
        QPointF pos = lerp(tc.from, slot(q), k);
        qreal angle = tc.fromAngle + (slotAngle(q) - tc.fromAngle) * k;
        qreal scale = tc.fromScale + (1.0 - tc.fromScale) * k;
        qreal opacity = 1.0;
        bool faceUp = !tc.flip || k > 0.45;
        qreal flipScaleX = tc.flip ? std::abs(std::cos(std::min(k, 0.9) / 0.9 * M_PI)) : 1.0;
        if (collect > 0.0) {
            const qreal c = easeInOut(collect);
            pos = lerp(slot(q), anchor(m_collectWinner), c);
            angle = slotAngle(q) + c * 25;
            scale = 1.0 - 0.45 * c;
            opacity = 1.0 - c;
            faceUp = true;
            flipScaleX = 1.0;
        }
        if (q == winnerPlayer && collect <= 0.0 && k >= 1.0) {
            QColor glow = theme::kWarning;
            const QSizeF cs = cardSize();
            p.save();
            p.translate(pos);
            p.rotate(angle);
            for (int i = 3; i >= 1; --i) {
                glow.setAlpha(40 / i + 20);
                p.setPen(Qt::NoPen);
                p.setBrush(glow);
                p.drawRoundedRect(QRectF(-cs.width() / 2 - i * 3, -cs.height() / 2 - i * 3, cs.width() + i * 6, cs.height() + i * 6),
                                  10 + i * 3, 10 + i * 3);
            }
            p.restore();
        }
        p.save();
        p.translate(pos);
        p.scale(flipScaleX, 1.0);
        p.translate(-pos);
        paintCardAt(p, tc.card, pos, angle, scale, faceUp, opacity);
        p.restore();
    }

    // The human's hand.
    const auto layout = handLayout();
    const bool myTurn = m_session->userToPlay();
    const uint64_t legal = myTurn ? g.legalCards() : 0;
    const QSizeF cs = cardSize();
    const int visible = deal >= 1.0 ? int(layout.size()) : std::min(int(layout.size()), int(deal * 13.0 + 0.999));
    for (int i = 0; i < visible; ++i) {
        const Placed& pl = layout[size_t(i)];
        const qreal a = pl.angle * M_PI / 180.0;
        const bool isLegal = (legal & bit(pl.card)) != 0;
        QPointF center = pl.center;
        if (pl.card == m_hover && myTurn && isLegal)
            center += QPointF(std::sin(a), -std::cos(a)) * cs.height() * 0.16;
        if (pl.card == m_hintCard) {
            const qreal pulse = 0.5 + 0.5 * std::sin((t - m_hintStart) / 160.0);
            center += QPointF(std::sin(a), -std::cos(a)) * cs.height() * 0.08;
            p.save();
            p.translate(center);
            p.rotate(pl.angle);
            QColor glow = theme::kSuccess;
            for (int k = 3; k >= 1; --k) {
                glow.setAlpha(int((30 + 50 * pulse) / k));
                p.setPen(Qt::NoPen);
                p.setBrush(glow);
                p.drawRoundedRect(QRectF(-cs.width() / 2 - k * 4, -cs.height() / 2 - k * 4, cs.width() + k * 8, cs.height() + k * 8),
                                  10 + k * 4, 10 + k * 4);
            }
            p.restore();
        }
        paintCardAt(p, pl.card, center, pl.angle, 1.0, true);
        if (myTurn && !isLegal) {
            p.save();
            p.translate(center);
            p.rotate(pl.angle);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(8, 12, 24, 135));
            const QRectF r(-cs.width() / 2, -cs.height() / 2, int(cs.width()), int(cs.height()));
            p.drawRoundedRect(r, cardart::cornerRadius(r), cardart::cornerRadius(r));
            p.restore();
        }
    }

    // Bid bubbles.
    for (int q = 0; q < 4; ++q) {
        const Bubble& b = m_bubbles[size_t(q)];
        if (b.start < 0 || b.text.isEmpty())
            continue;
        const qreal age = (t - b.start) / qreal(kBubbleMs);
        if (age >= 1.0)
            continue;
        const qreal in = easeOutBack(std::clamp(age * 6.0, 0.0, 1.0));
        const qreal alpha = age > 0.8 ? (1.0 - age) / 0.2 : 1.0;
        QPointF c = visual(q) == 0 ? QPointF(width() / 2.0, handArea().top() - 34) : lerp(anchor(q), slot(q), 0.55);
        p.save();
        p.setOpacity(alpha);
        p.translate(c);
        p.scale(in, in);
        QFont f = theme::font(13, QFont::Black);
        p.setFont(f);
        const qreal tw = std::max(44.0, qreal(p.fontMetrics().horizontalAdvance(b.text)) + 28);
        const QRectF r(-tw / 2, -21, tw, 42);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 80));
        p.drawRoundedRect(r.translated(0, 3), 21, 21);
        p.setBrush(QColor(0xF8, 0xFA, 0xFC));
        p.drawRoundedRect(r, 21, 21);
        p.setPen(b.text.size() > 2 ? QColor(0xDB, 0x27, 0x77) : QColor(0x0F, 0x17, 0x2A));
        p.drawText(r, Qt::AlignCenter, b.text);
        p.restore();
    }
}

void SpadesTable::mouseMoveEvent(QMouseEvent* event)
{
    const int card = (m_session && m_session->userToPlay()) ? cardAt(event->position()) : -1;
    if (card != m_hover) {
        m_hover = card;
        const bool legal = card >= 0 && (m_session->game().legalCards() & bit(card));
        setCursor(legal ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void SpadesTable::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !m_session || !m_session->userToPlay())
        return;
    const int card = cardAt(event->position());
    if (card < 0)
        return;
    if (!m_session->game().isLegal(card)) {
        app().play(Sfx::Error);
        return;
    }
    m_session->submitCard(card);
}

void SpadesTable::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    if (m_hover >= 0) {
        m_hover = -1;
        update();
    }
}

} // namespace plota
