#include "UnoTable.h"

#include "AppContext.h"
#include "Theme.h"
#include "cards/UnoController.h"
#include "game/BoardView.h"
#include "widgets/Controls.h"
#include "widgets/UnoArt.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cmath>

namespace plota {

using namespace boardpaint;
using namespace uno;

namespace {

constexpr int kDealStepMs = 42;
constexpr int kDealFlightMs = 260;
constexpr int kPlayMs = 340;
constexpr int kDrawMs = 300;
constexpr int kDrawStepMs = 95;
constexpr int kBubbleMs = 1350;
constexpr int kFrameMs = 16;  // while something moves
constexpr int kPulseMs = 100; // how often each glow changes while the table waits
constexpr qreal kSeatScale = 0.42; // opponents' cards

qreal clamp01(qreal t)
{
    return std::clamp(t, 0.0, 1.0);
}

QPointF lerp(const QPointF& a, const QPointF& b, qreal t)
{
    return a + (b - a) * t;
}

QColor withAlpha(QColor c, int a)
{
    c.setAlpha(std::clamp(a, 0, 255));
    return c;
}

} // namespace

UnoTable::UnoTable(QWidget* parent)
    : QWidget(parent)
    , m_timer(new QTimer(this))
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_clock.start();
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &UnoTable::tick);
}

qreal UnoTable::pace() const
{
    const qreal f = app().animationFactor();
    return f <= 0 ? 0.0 : f;
}

void UnoTable::setController(UnoController* controller)
{
    if (m_controller)
        disconnect(m_controller, nullptr, this, nullptr);
    m_controller = controller;
    resetVisuals();
    if (controller) {
        connect(controller, &UnoController::updated, this, &UnoTable::onUpdated);
        connect(controller, &UnoController::seatsChanged, this, qOverload<>(&QWidget::update));
    }
    update();
}

void UnoTable::resetVisuals()
{
    m_flights.clear();
    m_bubbles.clear();
    m_discard.clear();
    m_hiddenArrivals = 0;
    m_cursor = 0;
    m_reverseAt = -1;
    m_colorAt = -1;
    m_hover = -1;
    m_hint = -1;
    m_clickedAt = -1;
    m_shownCounts.clear();
    if (!m_controller)
        return;
    const PlayerView& v = m_controller->view();
    m_shownCounts = v.handCounts;
    if (m_controller->isReady())
        m_discard.push_back(Pile { v.top, 0.0, QPointF() });
    m_shownColor = v.activeColor;
    m_shownDirection = v.direction;
}

void UnoTable::noteClickedCard(int handIndex)
{
    m_clickedIndex = handIndex;
    m_clickedPos = pointForHandIndex(handIndex);
    m_clickedAt = now();
}

void UnoTable::showHint(int handIndex)
{
    m_hint = handIndex;
    wake();
    update();
}

bool UnoTable::isAnimating() const
{
    return !m_flights.empty();
}

// --- geometry --------------------------------------------------------------------------------------

int UnoTable::relative(int seat) const
{
    if (!m_controller)
        return 0;
    const PlayerView& v = m_controller->view();
    const int n = std::max(1, v.players);
    return ((seat - v.seat) % n + n) % n;
}

QSizeF UnoTable::cardSize() const
{
    const qreal h = std::clamp(height() * 0.2, 84.0, 150.0);
    return QSizeF(std::round(h / 1.5), std::round(h));
}

QPointF UnoTable::centre() const
{
    return QPointF(width() / 2.0, height() * 0.43);
}

QPointF UnoTable::deckPoint() const
{
    return centre() - QPointF(cardSize().width() * 0.78, 0);
}

QPointF UnoTable::discardPoint() const
{
    return centre() + QPointF(cardSize().width() * 0.78, 0);
}

QPointF UnoTable::handTarget() const
{
    return QPointF(width() / 2.0, height() - cardSize().height() * 0.55 - 14);
}

QPointF UnoTable::seatAnchor(int seat) const
{
    if (!m_controller)
        return {};
    const int rel = relative(seat);
    if (rel == 0)
        return handTarget();
    const int n = std::max(2, m_controller->view().players);
    // Opponents sit along the upper part of the table, in turn order from left to right.
    const qreal theta = qDegreesToRadians(160.0 + (rel - 0.5) / qreal(n - 1) * 220.0);
    const QPointF c = centre();
    return c + QPointF(std::cos(theta) * width() * 0.41, std::sin(theta) * height() * 0.37);
}

QPointF UnoTable::seatTarget(int seat) const
{
    const QRectF badge = seatRect(seat);
    QPointF d = centre() - seatAnchor(seat);
    const qreal len = std::hypot(d.x(), d.y());
    if (len > 1)
        d /= len;
    const QSizeF small = cardSize() * kSeatScale;
    const qreal reach = std::abs(d.x()) * (badge.width() / 2 + small.width() * 1.2) + std::abs(d.y()) * (badge.height() / 2 + small.height() / 2) + 8;
    return badge.center() + d * reach;
}

QRectF UnoTable::handBounds() const
{
    const QSizeF cs = cardSize();
    QRectF bounds;
    for (const Placed& pl : handLayout()) {
        const qreal a = qDegreesToRadians(std::abs(pl.angle));
        const qreal halfWidth = (cs.width() * std::cos(a) + cs.height() * std::sin(a)) / 2 + 16;
        const qreal halfHeight = (cs.width() * std::sin(a) + cs.height() * std::cos(a)) / 2 + 16;
        bounds |= QRectF(pl.centre.x() - halfWidth, pl.centre.y() - halfHeight, 2 * halfWidth, 2 * halfHeight);
    }
    return bounds.isNull() ? bounds : bounds.adjusted(-6, -cs.height() * 0.2, 6, 0); // cards rise a little under the mouse
}

QPointF UnoTable::pointOf(const Spot& spot, int seat) const
{
    switch (spot.place) {
    case Spot::Deck: return deckPoint() + spot.offset;
    case Spot::Discard: return discardPoint() + spot.offset;
    case Spot::OwnHand: return handTarget() + spot.offset;
    case Spot::Seat: return seatTarget(seat) + spot.offset;
    case Spot::Free: break;
    }
    return spot.offset;
}

QRectF UnoTable::seatRect(int seat) const
{
    const QSizeF badge(178, 52);
    if (relative(seat) == 0) {
        // Above the hand at the left, so a long fan of cards never slides under the badge.
        const qreal handTop = handTarget().y() - cardSize().height() / 2;
        return QRectF(QPointF(16, handTop - badge.height() - 26), badge);
    }
    const QPointF a = seatAnchor(seat);
    QRectF r(a - QPointF(badge.width() / 2, badge.height() / 2), badge);
    // std::max keeps the bounds ordered while the widget is still tiny (before its first real layout).
    r.moveLeft(std::clamp(r.left(), 8.0, std::max(8.0, width() - badge.width() - 8)));
    r.moveTop(std::clamp(r.top(), 8.0, std::max(8.0, height() - badge.height() - 8)));
    return r;
}

QRectF UnoTable::catchRect(int seat) const
{
    const QRectF b = seatRect(seat);
    return QRectF(b.center().x() - 50, b.bottom() + 6, 100, 30);
}

QRectF UnoTable::drawPileRect() const
{
    const QSizeF cs = cardSize();
    return QRectF(deckPoint() - QPointF(cs.width() / 2, cs.height() / 2), cs).adjusted(-6, -6, 6, 6);
}

std::vector<int> UnoTable::sortedHand() const
{
    std::vector<int> order;
    if (!m_controller)
        return order;
    const auto& hand = m_controller->view().hand;
    const int visible = std::max(0, int(hand.size()) - m_hiddenArrivals);
    for (int i = 0; i < visible; ++i)
        order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        const Card& x = hand[size_t(a)];
        const Card& y = hand[size_t(b)];
        const int kx = (x.isWild() ? 4 : x.color) * 16 + x.value;
        const int ky = (y.isWild() ? 4 : y.color) * 16 + y.value;
        return kx < ky;
    });
    return order;
}

std::vector<UnoTable::Placed> UnoTable::handLayout() const
{
    std::vector<Placed> out;
    const std::vector<int> order = sortedHand();
    const int k = int(order.size());
    if (k == 0)
        return out;
    const QSizeF cs = cardSize();
    const qreal maxSpan = width() * 0.74 - cs.width();
    const qreal step = k > 1 ? std::min(cs.width() * 0.68, maxSpan / (k - 1)) : 0.0;
    const qreal x0 = width() / 2.0 - step * (k - 1) / 2.0;
    const QPointF base = handTarget();
    const qreal mid = (k - 1) / 2.0;
    const qreal tilt = std::min(2.6, 26.0 / std::max(1, k));
    for (int j = 0; j < k; ++j) {
        const qreal d = j - mid;
        out.push_back(Placed { order[size_t(j)], QPointF(x0 + j * step, base.y() + d * d * 0.55), d * tilt });
    }
    return out;
}

QPointF UnoTable::pointForHandIndex(int handIndex) const
{
    for (const Placed& p : handLayout())
        if (p.index == handIndex)
            return p.centre;
    return handTarget();
}

int UnoTable::handIndexAt(const QPointF& pos) const
{
    const auto layout = handLayout();
    const QSizeF cs = cardSize();
    for (auto it = layout.rbegin(); it != layout.rend(); ++it) {
        const qreal a = qDegreesToRadians(-it->angle);
        const QPointF d = pos - it->centre;
        const QPointF local(d.x() * std::cos(a) - d.y() * std::sin(a), d.x() * std::sin(a) + d.y() * std::cos(a));
        if (std::abs(local.x()) <= cs.width() / 2 && local.y() >= -cs.height() / 2 - cs.height() * 0.15 && local.y() <= cs.height() / 2)
            return it->index;
    }
    return -1;
}

int UnoTable::shownCount(int seat) const
{
    if (!m_controller)
        return 0;
    const PlayerView& v = m_controller->view();
    if (seat == v.seat)
        return std::max(0, int(v.hand.size()) - m_hiddenArrivals);
    if (seat < 0 || seat >= int(m_shownCounts.size()))
        return 0;
    return std::max(0, m_shownCounts[size_t(seat)]);
}

// --- events -----------------------------------------------------------------------------------------

void UnoTable::onUpdated(const std::vector<Event>& events)
{
    if (!m_controller)
        return;
    const PlayerView& v = m_controller->view();
    if (m_shownCounts.size() != v.handCounts.size())
        m_shownCounts = v.handCounts;
    const qreal f = pace();
    if (f <= 0) {
        // Animations off: jump straight to the new state.
        m_flights.clear();
        m_bubbles.clear();
        m_hiddenArrivals = 0;
        m_shownCounts = v.handCounts;
        m_discard.clear();
        m_discard.push_back(Pile { v.top, 0.0, QPointF() });
        m_shownColor = v.activeColor;
        m_shownDirection = v.direction;
        update();
        return;
    }
    auto random = [this](qreal lo, qreal hi) {
        m_rng ^= m_rng << 13;
        m_rng ^= m_rng >> 17;
        m_rng ^= m_rng << 5;
        return lo + (hi - lo) * (m_rng % 10000) / 10000.0;
    };
    auto bubble = [&](const QString& text, const QColor& color, int seat, qint64 at) {
        m_bubbles.push_back(Bubble { text, color, seat, at, int(kBubbleMs * std::max(0.6, f)) });
    };
    qint64 t = std::max(now(), m_cursor);
    for (const Event& e : events) {
        switch (e.type) {
        case Event::Deal: {
            m_flights.clear();
            m_discard.clear();
            std::fill(m_shownCounts.begin(), m_shownCounts.end(), 0);
            m_hiddenArrivals = 0;
            const int n = v.players;
            for (int k = 0; k < e.count; ++k) {
                for (int i = 1; i <= n; ++i) {
                    const int seat = (e.player + i) % n;
                    const bool mine = seat == v.seat;
                    Flight fl;
                    fl.from.place = Spot::Deck;
                    fl.to.place = mine ? Spot::OwnHand : Spot::Seat;
                    fl.fromAngle = random(-8, 8);
                    fl.toAngle = mine ? 0 : random(-20, 20);
                    fl.fromScale = 0.9;
                    fl.toScale = mine ? 1.0 : kSeatScale;
                    fl.start = t + qint64((k * n + i - 1) * kDealStepMs * f);
                    fl.ms = int(kDealFlightMs * f);
                    fl.land = mine ? 2 : 1;
                    fl.seat = seat;
                    m_flights.push_back(fl);
                    if (mine)
                        ++m_hiddenArrivals;
                }
            }
            QTimer::singleShot(int(std::max<qint64>(0, t - now())), this, [] { app().play(Sfx::Shuffle); });
            t += qint64((e.count * n) * kDealStepMs * f + kDealFlightMs * f);
            break;
        }
        case Event::StartCard: {
            Flight fl;
            fl.code = e.card.code();
            fl.from.place = Spot::Deck;
            fl.to.place = Spot::Discard;
            fl.toAngle = random(-12, 12);
            fl.flip = true;
            fl.land = 0;
            fl.color = e.color;
            fl.start = t;
            fl.ms = int(kPlayMs * f);
            m_flights.push_back(fl);
            t += qint64(400 * f);
            break;
        }
        case Event::Play: {
            const int seat = e.player;
            Flight fl;
            fl.code = e.card.code();
            fl.seat = seat;
            if (seat == v.seat) {
                if (m_clickedAt >= 0 && now() - m_clickedAt < 4000)
                    fl.from.offset = m_clickedPos;
                else
                    fl.from.place = Spot::OwnHand;
                m_clickedAt = -1;
            } else {
                fl.from.place = Spot::Seat;
                fl.fromScale = kSeatScale;
                fl.flip = true;
                if (seat >= 0 && seat < int(m_shownCounts.size()))
                    m_shownCounts[size_t(seat)] = std::max(0, m_shownCounts[size_t(seat)] - 1);
            }
            fl.to.place = Spot::Discard;
            fl.to.offset = QPointF(random(-6, 6), random(-6, 6));
            fl.fromAngle = random(-10, 10);
            fl.toAngle = random(-24, 24);
            fl.land = 0;
            fl.color = e.color;
            fl.start = t;
            fl.ms = int(kPlayMs * f);
            m_flights.push_back(fl);
            t += qint64(kPlayMs * f * 0.9);
            break;
        }
        case Event::Draw:
        case Event::Penalty:
        case Event::Caught: {
            const int seat = e.type == Event::Draw ? e.player : e.target;
            if (seat < 0 || seat >= v.players || e.count <= 0)
                break;
            const bool mine = seat == v.seat;
            if (e.type == Event::Penalty)
                bubble(QStringLiteral("+%1").arg(e.count), QColor(0xEF, 0x44, 0x44), seat, t);
            else if (e.type == Event::Caught)
                bubble(tr("Caught! +%1").arg(e.count), QColor(0xF9, 0x73, 0x16), seat, t);
            for (int k = 0; k < e.count; ++k) {
                Flight fl;
                fl.code = mine && k < int(e.drawn.size()) ? e.drawn[size_t(k)].code() : -1;
                fl.flip = mine && fl.code >= 0;
                fl.from.place = Spot::Deck;
                fl.to.place = mine ? Spot::OwnHand : Spot::Seat;
                if (mine)
                    fl.to.offset = QPointF(random(-30, 30), 0);
                fl.fromAngle = random(-6, 6);
                fl.toAngle = mine ? 0 : random(-20, 20);
                fl.toScale = mine ? 1.0 : kSeatScale;
                fl.land = mine ? 2 : 1;
                fl.seat = seat;
                fl.start = t + qint64(k * kDrawStepMs * f);
                fl.ms = int(kDrawMs * f);
                m_flights.push_back(fl);
                if (mine)
                    ++m_hiddenArrivals;
            }
            QTimer::singleShot(int(std::max<qint64>(0, t - now())), this, [] { app().play(Sfx::Flip); });
            t += qint64(((e.count - 1) * kDrawStepMs + kDrawMs * 0.8) * f);
            break;
        }
        case Event::Skip:
            bubble(tr("Skipped"), QColor(0xF4, 0x3F, 0x5E), e.target, t);
            break;
        case Event::Reverse:
            m_reverseAt = t;
            bubble(tr("Reverse"), QColor(0xA7, 0x8B, 0xFA), e.player, t);
            break;
        case Event::UnoCall:
            bubble(QStringLiteral("UNO!"), QColor(0xFB, 0xBF, 0x24), e.player, t);
            QTimer::singleShot(int(std::max<qint64>(0, t - now())), this, [] { app().play(Sfx::Notify); });
            break;
        case Event::Reshuffle:
            while (m_discard.size() > 1)
                m_discard.pop_front();
            bubble(tr("Reshuffled"), QColor(0x94, 0xA3, 0xB8), -1, t);
            break;
        case Event::RoundOver:
            bubble(tr("+%1 points").arg(e.count), QColor(0x34, 0xD3, 0x99), e.player, t);
            break;
        case Event::Blocked:
            bubble(tr("Blocked!"), QColor(0x94, 0xA3, 0xB8), -1, t);
            break;
        default:
            break;
        }
    }
    m_cursor = t;
    m_shownDirection = v.direction;
    wake();
    update();
}

void UnoTable::wake()
{
    m_idle = false;
    if (!m_timer->isActive() || m_timer->interval() != kFrameMs)
        m_timer->start(kFrameMs);
}

void UnoTable::tick()
{
    if (!m_controller) {
        m_timer->stop();
        return;
    }
    const qint64 t = now();
    const PlayerView& v = m_controller->view();
    for (Flight& fl : m_flights) {
        if (fl.landed || t < fl.start + fl.ms)
            continue;
        fl.landed = true;
        switch (fl.land) {
        case 0:
            m_discard.push_back(Pile { Card::fromCode(fl.code), fl.toAngle, fl.to.offset });
            while (m_discard.size() > 7)
                m_discard.pop_front();
            if (fl.color != m_shownColor) {
                m_shownColor = fl.color;
                m_colorAt = t;
            }
            app().play(Sfx::Card);
            break;
        case 1:
            if (fl.seat >= 0 && fl.seat < int(m_shownCounts.size()))
                ++m_shownCounts[size_t(fl.seat)];
            break;
        case 2:
            m_hiddenArrivals = std::max(0, m_hiddenArrivals - 1);
            break;
        default:
            break;
        }
    }
    m_flights.erase(std::remove_if(m_flights.begin(), m_flights.end(), [](const Flight& fl) { return fl.landed; }), m_flights.end());
    m_bubbles.erase(std::remove_if(m_bubbles.begin(), m_bubbles.end(), [t](const Bubble& b) { return t > b.start + b.ms; }),
                    m_bubbles.end());
    const bool busy = !m_flights.empty() || !m_bubbles.empty() || (m_reverseAt >= 0 && t - m_reverseAt < 800) ||
                      (m_colorAt >= 0 && t - m_colorAt < 700);
    if (busy) {
        wake();
        update();
        return;
    }
    // Everything has landed: make sure the counts match the real state.
    m_shownCounts = v.handCounts;
    m_hiddenArrivals = 0;
    if (!m_discard.empty() && m_discard.back().card != v.top) {
        m_discard.push_back(Pile { v.top, 0.0, QPointF() });
        m_shownColor = v.activeColor;
    }
    m_reverseAt = -1;

    // From here on only a few glows move: the seat to play, the cards we may play, the draw pile and
    // the button to catch somebody. They take turns, one small area per frame, so waiting for the
    // player costs next to nothing.
    std::array<QRectF, 4> areas;
    int count = 0;
    const bool playing = v.phase == Phase::Turn || v.phase == Phase::Drawn;
    if (playing && v.current >= 0 && v.current < v.players)
        areas[size_t(count++)] = seatRect(v.current).adjusted(-16, -16, 16, 16);
    if (v.myTurn() || m_hint >= 0) {
        areas[size_t(count++)] = handBounds();
        areas[size_t(count++)] = drawPileRect().adjusted(-14, -14, 14, 14);
    }
    if (v.vulnerable >= 0 && v.vulnerable != v.seat)
        areas[size_t(count++)] = catchRect(v.vulnerable).adjusted(-8, -8, 8, 8);
    if (!m_idle) {
        m_idle = true;
        update(); // settle on the final frame
    } else if (count > 0) {
        update(areas[size_t(m_idleArea++ % count)].toAlignedRect());
    }
    if (count == 0)
        m_timer->stop();
    else if (m_timer->interval() != kPulseMs / count)
        m_timer->start(kPulseMs / count);
}

// --- painting ----------------------------------------------------------------------------------------

void UnoTable::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    m_background = QPixmap();
}

void UnoTable::ensureBackground()
{
    const qreal dpr = devicePixelRatioF();
    const QSize pixels = (QSizeF(size()) * dpr).toSize();
    if (!m_background.isNull() && m_background.size() == pixels)
        return;
    m_background = QPixmap(pixels);
    m_background.setDevicePixelRatio(dpr);
    m_background.fill(Qt::transparent);
    QPainter p(&m_background);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF table = QRectF(rect()).adjusted(4, 4, -4, -4);
    QRadialGradient felt(centre(), std::max(width(), height()) * 0.72);
    felt.setColorAt(0.0, QColor(0x2A, 0x1F, 0x5C));
    felt.setColorAt(0.55, QColor(0x1A, 0x15, 0x40));
    felt.setColorAt(1.0, QColor(0x0D, 0x0B, 0x24));
    p.setPen(Qt::NoPen);
    p.setBrush(felt);
    p.drawRoundedRect(table, 26, 26);
    p.setPen(QPen(QColor(0xFB, 0xBF, 0x24, 50), 2));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(table.adjusted(10, 10, -10, -10), 20, 20);
    // The oval of the table.
    const QPointF c = centre();
    p.setPen(QPen(QColor(255, 255, 255, 16), 2));
    p.drawEllipse(c, width() * 0.36, height() * 0.3);
    QFont f = theme::font(10, QFont::Black);
    f.setPixelSize(int(std::min(width(), height()) * 0.16));
    f.setItalic(true);
    p.setFont(f);
    p.setPen(QColor(255, 255, 255, 10));
    p.drawText(QRectF(c.x() - 300, c.y() + height() * 0.08, 600, height() * 0.24), Qt::AlignCenter, QStringLiteral("UNO"));
}

void UnoTable::paintCard(QPainter& p, int code, const QPointF& c, qreal angle, qreal scale, qreal opacity, qreal flipX)
{
    const QSizeF cs = cardSize();
    const QSize base(int(cs.width()), int(cs.height()));
    p.save();
    p.translate(c);
    p.rotate(angle);
    p.scale(scale * flipX, scale);
    p.setOpacity(p.opacity() * opacity);
    const QRectF r(-base.width() / 2.0, -base.height() / 2.0, base.width(), base.height());
    const qreal radius = unoart::cornerRadius(r);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 80));
    p.drawRoundedRect(r.translated(1.5, 3.5), radius, radius);
    const QPixmap pm = code >= 0 ? unoart::facePixmap(Card::fromCode(code), base, devicePixelRatioF())
                                 : unoart::backPixmap(base, devicePixelRatioF());
    p.drawPixmap(r.topLeft(), pm);
    p.restore();
}

const QPixmap& UnoTable::opponentFan(int shown, qreal spread)
{
    const QSizeF full = cardSize();
    const QSize cardKey(int(full.width()), int(full.height()));
    const qreal dpr = devicePixelRatioF();
    if (cardKey != m_fanCardSize || !qFuzzyCompare(dpr, m_fanDpr)) {
        m_fanCache.clear();
        m_fanCardSize = cardKey;
        m_fanDpr = dpr;
    }
    auto it = m_fanCache.find(shown);
    if (it != m_fanCache.end())
        return *it;
    // Room for the rotated outer cards and their shadows.
    const QSizeF cs = full * kSeatScale;
    const qreal diagonal = std::hypot(cs.width(), cs.height());
    const QSizeF size((shown - 1) * spread + diagonal + 16, diagonal + shown * 0.5 + 16);
    QPixmap pm(QSize(int(std::ceil(size.width() * dpr)), int(std::ceil(size.height() * dpr))));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    {
        QPainter fp(&pm);
        fp.setRenderHint(QPainter::Antialiasing);
        fp.setRenderHint(QPainter::SmoothPixmapTransform);
        const QPointF mid(size.width() / 2, size.height() / 2);
        for (int i = 0; i < shown; ++i) {
            const qreal offset = (i - (shown - 1) / 2.0);
            paintCard(fp, -1, mid + QPointF(offset * spread, std::abs(offset) * 0.8), offset * 4.0, kSeatScale);
        }
    }
    return *m_fanCache.insert(shown, pm);
}

void UnoTable::paintCentre(QPainter& p, qint64 t)
{
    const PlayerView& v = m_controller->view();
    const QSizeF cs = cardSize();
    const QPointF c = centre();

    // Direction ring in the colour in play.
    const QColor ring = m_shownColor == NoColor ? QColor(0xE2, 0xE8, 0xF0) : unoart::lightColor(m_shownColor);
    const qreal rx = cs.width() * 2.15;
    const qreal ry = cs.height() * 0.95;
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(withAlpha(ring, 40), 12));
    p.drawEllipse(c, rx, ry);
    p.setPen(QPen(withAlpha(ring, 170), 2.5));
    p.drawEllipse(c, rx, ry);
    qreal spin = 0.0;
    if (m_reverseAt >= 0 && t >= m_reverseAt)
        spin = easeOutCubic(clamp01((t - m_reverseAt) / 800.0)) * 360.0;
    p.setPen(Qt::NoPen);
    p.setBrush(withAlpha(ring, 220));
    for (int k = 0; k < 4; ++k) {
        const qreal theta = qDegreesToRadians(k * 90.0 + 45.0 + spin * m_shownDirection);
        const QPointF at = c + QPointF(std::cos(theta) * rx, std::sin(theta) * ry);
        // Tangent pointing the way play goes (clockwise on screen for direction +1).
        QPointF tangent(-std::sin(theta) * rx, std::cos(theta) * ry);
        const qreal len = std::hypot(tangent.x(), tangent.y());
        tangent = tangent / len * qreal(m_shownDirection);
        const QPointF normal(-tangent.y(), tangent.x());
        QPolygonF head;
        head << at + tangent * 13 << at - tangent * 6 + normal * 8 << at - tangent * 6 - normal * 8;
        p.drawPolygon(head);
    }

    // Colour burst when the colour changes.
    if (m_colorAt >= 0 && t - m_colorAt < 700) {
        const qreal k = clamp01((t - m_colorAt) / 700.0);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(withAlpha(ring, int(220 * (1 - k))), 6 * (1 - k) + 1));
        p.drawEllipse(discardPoint(), cs.width() * (0.6 + 1.4 * easeOutCubic(k)), cs.width() * (0.6 + 1.4 * easeOutCubic(k)));
    }

    // Draw pile.
    const QPointF deck = deckPoint();
    const bool canDraw = v.myTurn() && v.phase == Phase::Turn;
    if (canDraw) {
        const qreal pulse = 0.5 + 0.5 * std::sin(t / 230.0);
        p.setPen(Qt::NoPen);
        for (int i = 3; i >= 1; --i) {
            p.setBrush(withAlpha(theme::kAccent, int((22 + 30 * pulse) / i)));
            p.drawRoundedRect(QRectF(deck - QPointF(cs.width() / 2 + i * 4, cs.height() / 2 + i * 4),
                                     QSizeF(cs.width() + i * 8, cs.height() + i * 8)),
                              10 + i * 3, 10 + i * 3);
        }
    }
    const int layers = std::clamp(v.drawPile / 12 + 1, 1, 4);
    for (int i = 0; i < layers; ++i)
        paintCard(p, -1, deck + QPointF(-i * 1.5, -i * 2.0), 0, 1.0);
    p.setFont(theme::font(9, QFont::Bold));
    p.setPen(withAlpha(theme::kText, 200));
    const QString pileText = canDraw ? (v.pendingDraw > 0 ? tr("Take %1").arg(v.pendingDraw) : tr("Draw")) : QString::number(v.drawPile);
    p.drawText(QRectF(deck.x() - 60, deck.y() + cs.height() / 2 + 6, 120, 20), Qt::AlignCenter, pileText);

    // Discard pile (recent cards slightly scattered, the top one last).
    for (const Pile& pile : m_discard)
        paintCard(p, pile.card.code(), discardPoint() + pile.offset, pile.angle, 1.0);
    // Colour chip (shows the colour chosen for a wild card).
    if (m_shownColor != NoColor) {
        const QPointF chip = discardPoint() + QPointF(cs.width() * 0.62, -cs.height() * 0.5);
        p.setPen(QPen(QColor(255, 255, 255, 230), 2));
        p.setBrush(unoart::color(m_shownColor));
        p.drawEllipse(chip, 11, 11);
    }
    if (v.pendingDraw > 0) {
        const QRectF badge(discardPoint().x() - 30, discardPoint().y() - cs.height() / 2 - 34, 60, 26);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xDC, 0x26, 0x26));
        p.drawRoundedRect(badge, 13, 13);
        p.setPen(Qt::white);
        p.setFont(theme::font(11, QFont::Black));
        p.drawText(badge, Qt::AlignCenter, QStringLiteral("+%1").arg(v.pendingDraw));
    }
}

void UnoTable::paintSeat(QPainter& p, int seat)
{
    const PlayerView& v = m_controller->view();
    const auto& seats = m_controller->seats();
    if (seat < 0 || seat >= seats.size())
        return;
    const UnoSeatInfo& info = seats[seat];
    const QRectF r = seatRect(seat);
    const qint64 t = now();
    const bool playing = v.phase == Phase::Turn || v.phase == Phase::Drawn;
    const bool active = playing && v.current == seat;
    const int count = shownCount(seat);

    // Opponents' cards, fanned between the seat and the middle of the table.
    if (seat != v.seat && count > 0) {
        const QPointF a = seatAnchor(seat);
        QPointF d = centre() - a;
        const qreal len = std::hypot(d.x(), d.y());
        if (len > 1)
            d /= len;
        const int shown = std::min(count, 12);
        const qreal spread = std::min(9.0, 70.0 / std::max(1, shown));
        // Just outside the name badge, on the side facing the middle of the table.
        const QSizeF cs = cardSize() * kSeatScale;
        const qreal halfFanW = (shown - 1) * spread / 2 + cs.width() / 2;
        const qreal reach = std::abs(d.x()) * (seatRect(seat).width() / 2 + halfFanW) + std::abs(d.y()) * (seatRect(seat).height() / 2 + cs.height() / 2) + 8;
        const QPointF fanCentre = seatRect(seat).center() + d * reach;
        // One cached pixmap per card count instead of a dozen rotated cards per opponent and frame.
        const QPixmap& fan = opponentFan(shown, spread);
        const QSizeF fanSize = QSizeF(fan.size()) / fan.devicePixelRatio();
        p.drawPixmap(fanCentre - QPointF(fanSize.width() / 2, fanSize.height() / 2), fan);
    }

    if (active) {
        const qreal pulse = 0.5 + 0.5 * std::sin(t / 220.0);
        for (int i = 4; i >= 1; --i) {
            p.setPen(Qt::NoPen);
            p.setBrush(withAlpha(theme::kAccent, int((18 + 24 * pulse) / i)));
            p.drawRoundedRect(r.adjusted(-i * 2.5, -i * 2.5, i * 2.5, i * 2.5), 18 + i * 2, 18 + i * 2);
        }
    }
    p.setPen(QPen(active ? theme::kAccent : QColor(255, 255, 255, 30), 1.2));
    p.setBrush(QColor(0x0B, 0x0E, 0x22, 230));
    p.drawRoundedRect(r, 16, 16);
    paintAvatar(p, QRectF(r.left() + 8, r.top() + 8, 36, 36), info.name, info.color, info.bot);
    // Online turn timer around our avatar.
    if (seat == v.seat && active) {
        const qint64 left = m_controller->turnTimeLeftMs();
        if (left >= 0) {
            const qreal k = clamp01(left / 30000.0);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(k < 0.25 ? theme::kDanger : theme::kWarning, 3, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(r.left() + 5, r.top() + 5, 42, 42), 90 * 16, int(k * 360 * 16));
        }
    }
    QString name = info.name;
    if (m_controller->thinkingSeat() == seat)
        name += QStringLiteral(" ") + QString(int(t / 300) % 3 + 1, QLatin1Char('.'));
    p.setFont(theme::font(10, QFont::Bold));
    p.setPen(theme::kText);
    const QRectF nameRect(r.left() + 52, r.top() + 6, r.width() - 58, 22);
    p.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(name, Qt::ElideRight, int(nameRect.width())));
    p.setFont(theme::font(8.5, QFont::Medium));
    p.setPen(theme::kTextDim);
    const int score = seat < int(v.scores.size()) ? v.scores[size_t(seat)] : 0;
    const QString line = (count == 1 ? tr("1 card") : tr("%1 cards").arg(count)) + QStringLiteral("  \u00B7  ") + tr("%1 pts").arg(score);
    p.drawText(QRectF(r.left() + 52, r.top() + 27, r.width() - 58, 20), Qt::AlignLeft | Qt::AlignVCenter, line);

    // UNO badge.
    const bool called = seat < int(v.unoCalled.size()) && v.unoCalled[size_t(seat)] && count == 1;
    if (called || (v.vulnerable == seat && count == 1)) {
        const QRectF badge(r.right() - 46, r.top() - 10, 52, 22);
        p.setPen(Qt::NoPen);
        p.setBrush(called ? QColor(0xDC, 0x26, 0x26) : QColor(0x47, 0x55, 0x69));
        p.drawRoundedRect(badge, 11, 11);
        p.setPen(called ? QColor(0xFB, 0xBF, 0x24) : QColor(0xCB, 0xD5, 0xE1));
        p.setFont(theme::font(8.5, QFont::Black));
        p.drawText(badge, Qt::AlignCenter, called ? QStringLiteral("UNO") : tr("1 card"));
    }
}

void UnoTable::paintHand(QPainter& p, qint64 t)
{
    const PlayerView& v = m_controller->view();
    const auto layout = handLayout();
    const QSizeF cs = cardSize();
    const bool myTurn = v.myTurn();
    std::vector<uint8_t> playable(v.hand.size(), 0);
    if (myTurn)
        for (int i : v.playable())
            playable[size_t(i)] = 1;
    const qreal pulse = 0.5 + 0.5 * std::sin(t / 260.0);
    for (const Placed& pl : layout) {
        const bool canPlay = myTurn && pl.index < int(playable.size()) && playable[size_t(pl.index)];
        const qreal a = qDegreesToRadians(pl.angle);
        const QPointF up(std::sin(a), -std::cos(a));
        qreal lift = 0.0;
        if (canPlay)
            lift = cs.height() * (pl.index == m_hover ? 0.18 : 0.06);
        if (pl.index == m_hint)
            lift = std::max(lift, cs.height() * 0.1);
        const QPointF c = pl.centre + up * lift;
        if (canPlay || pl.index == m_hint) {
            const QColor glow = pl.index == m_hint ? theme::kSuccess : QColor(0xFD, 0xE6, 0x8A);
            p.save();
            p.translate(c);
            p.rotate(pl.angle);
            p.setPen(Qt::NoPen);
            for (int k = 3; k >= 1; --k) {
                p.setBrush(withAlpha(glow, int((pl.index == m_hint ? 40 + 50 * pulse : 16 + 18 * pulse) / k)));
                p.drawRoundedRect(QRectF(-cs.width() / 2 - k * 3.5, -cs.height() / 2 - k * 3.5, cs.width() + k * 7, cs.height() + k * 7),
                                  10 + k * 3, 10 + k * 3);
            }
            p.restore();
        }
        paintCard(p, v.hand[size_t(pl.index)].code(), c, pl.angle, 1.0);
        if (myTurn && !canPlay) {
            p.save();
            p.translate(c);
            p.rotate(pl.angle);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(6, 8, 22, 120));
            const QRectF r(-cs.width() / 2, -cs.height() / 2, int(cs.width()), int(cs.height()));
            p.drawRoundedRect(r, unoart::cornerRadius(r), unoart::cornerRadius(r));
            p.restore();
        }
    }
}

void UnoTable::paintBubbles(QPainter& p, qint64 t)
{
    for (const Bubble& b : m_bubbles) {
        if (t < b.start)
            continue;
        const qreal age = (t - b.start) / qreal(b.ms);
        if (age >= 1.0)
            continue;
        const qreal in = easeOutBack(clamp01(age * 6.0));
        const qreal alpha = age > 0.75 ? (1.0 - age) / 0.25 : 1.0;
        QPointF at = b.seat < 0 ? centre() - QPointF(0, cardSize().height() * 0.85)
                                : (relative(b.seat) == 0 ? handTarget() - QPointF(0, cardSize().height() * 0.95)
                                                         : seatRect(b.seat).center() + QPointF(0, 44));
        at.ry() -= age * 14;
        p.save();
        p.setOpacity(alpha);
        p.translate(at);
        p.scale(in, in);
        QFont f = theme::font(13, QFont::Black);
        p.setFont(f);
        const qreal tw = std::max(56.0, qreal(p.fontMetrics().horizontalAdvance(b.text)) + 30);
        const QRectF r(-tw / 2, -20, tw, 40);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 90));
        p.drawRoundedRect(r.translated(0, 3), 20, 20);
        p.setBrush(b.color);
        p.drawRoundedRect(r, 20, 20);
        p.setPen(b.color.lightness() > 150 ? QColor(0x1A, 0x14, 0x05) : Qt::white);
        p.drawText(r, Qt::AlignCenter, b.text);
        p.restore();
    }
}

void UnoTable::paintEvent(QPaintEvent* event)
{
    const QRectF dirty = event->rect();
    QPainter p(this);
    ensureBackground();
    p.drawPixmap(0, 0, m_background);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!m_controller || !m_controller->isReady()) {
        p.setPen(theme::kTextDim);
        p.setFont(theme::font(12, QFont::Bold));
        p.drawText(rect(), Qt::AlignCenter, tr("Shuffling the deck..."));
        return;
    }
    const PlayerView& v = m_controller->view();
    const qint64 t = now();
    // Small updates skip whatever is far away (with a generous margin for fans, glows and shadows).
    const QSizeF cs = cardSize();
    const QPointF c = centre();
    if (dirty.intersects(QRectF(c.x() - cs.width() * 3, c.y() - cs.height() * 1.3, cs.width() * 6, cs.height() * 2.6)))
        paintCentre(p, t);
    for (int s = 0; s < v.players; ++s)
        if (s != v.seat && dirty.intersects(seatRect(s).adjusted(-cs.width() * 3, -cs.height() * 2, cs.width() * 3, cs.height() * 2)))
            paintSeat(p, s);
    if (dirty.intersects(seatRect(v.seat).adjusted(-20, -20, 20, 20)))
        paintSeat(p, v.seat);
    if (dirty.intersects(handBounds().adjusted(-20, -20, 20, 20)))
        paintHand(p, t);

    // Cards in flight.
    for (const Flight& fl : m_flights) {
        if (t < fl.start)
            continue;
        const qreal k = easeOutCubic(clamp01((t - fl.start) / qreal(std::max(1, fl.ms))));
        const QPointF pos = lerp(pointOf(fl.from, fl.seat), pointOf(fl.to, fl.seat), k);
        const qreal angle = fl.fromAngle + (fl.toAngle - fl.fromAngle) * k;
        const qreal scale = fl.fromScale + (fl.toScale - fl.fromScale) * k;
        int code = fl.code;
        qreal flipX = 1.0;
        if (fl.flip) {
            flipX = std::max(0.05, std::abs(std::cos(k * M_PI)));
            if (k < 0.5)
                code = -1;
        }
        // Arc upwards a little while flying.
        const QPointF arc(0, -std::sin(k * M_PI) * 26);
        paintCard(p, code, pos + arc, angle, scale * (1.0 + 0.08 * std::sin(k * M_PI)), 1.0, flipX);
    }
    paintBubbles(p, t);

    // "Catch!" button on a player who forgot to call UNO.
    if (v.vulnerable >= 0 && v.vulnerable != v.seat && (v.phase == Phase::Turn || v.phase == Phase::Drawn)) {
        const QRectF r = catchRect(v.vulnerable);
        const qreal pulse = 0.5 + 0.5 * std::sin(t / 150.0);
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(QColor(0xF9, 0x73, 0x16), int(60 + 60 * pulse)));
        p.drawRoundedRect(r.adjusted(-4, -4, 4, 4), 19, 19);
        p.setBrush(QColor(0xF9, 0x73, 0x16));
        p.drawRoundedRect(r, 15, 15);
        p.setPen(Qt::white);
        p.setFont(theme::font(10, QFont::Black));
        p.drawText(r, Qt::AlignCenter, tr("Catch!"));
    }
}

// --- input ----------------------------------------------------------------------------------------------

void UnoTable::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_controller || !m_controller->isReady())
        return;
    const int hover = handIndexAt(event->position());
    const PlayerView& v = m_controller->view();
    if (hover != m_hover) {
        m_hover = hover;
        const QSizeF cs = cardSize();
        update(QRectF(0, handTarget().y() - cs.height() * 1.4, width(), cs.height() * 2.2).toAlignedRect());
        // Resting the mouse on a card explains what it does.
        if (hover >= 0 && hover < int(v.hand.size())) {
            const Card& card = v.hand[size_t(hover)];
            setToolTip(QStringLiteral("<b>%1</b><br>%2").arg(unoart::cardName(card).toHtmlEscaped(), unoart::cardHelp(card).toHtmlEscaped()));
        } else {
            setToolTip(QString());
        }
    }
    const bool overPlayable = hover >= 0 && v.canPlay(hover);
    const bool overDeck = v.myTurn() && v.phase == Phase::Turn && drawPileRect().contains(event->position());
    const bool overCatch = v.vulnerable >= 0 && v.vulnerable != v.seat && catchRect(v.vulnerable).contains(event->position());
    setCursor(overPlayable || overDeck || overCatch ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void UnoTable::mousePressEvent(QMouseEvent* event)
{
    if (!m_controller || !m_controller->isReady() || event->button() != Qt::LeftButton)
        return;
    const PlayerView& v = m_controller->view();
    const QPointF pos = event->position();
    if (v.vulnerable >= 0 && v.vulnerable != v.seat && catchRect(v.vulnerable).contains(pos)) {
        emit catchClicked(v.vulnerable);
        return;
    }
    if (!v.myTurn())
        return;
    const int index = handIndexAt(pos);
    if (index >= 0) {
        emit cardClicked(index);
        return;
    }
    if (v.phase == Phase::Turn && drawPileRect().contains(pos))
        emit drawClicked();
}

void UnoTable::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    if (m_hover >= 0) {
        m_hover = -1;
        setToolTip(QString());
        update();
    }
}

} // namespace plota
