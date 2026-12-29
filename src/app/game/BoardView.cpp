#include "BoardView.h"

#include "AppContext.h"
#include "GameSession.h"
#include "boards/CheckersView.h"
#include "boards/ChessView.h"
#include "boards/ConnectFourView.h"
#include "boards/DotsView.h"
#include "boards/GomokuView.h"
#include "boards/MancalaView.h"
#include "boards/OthelloView.h"
#include "boards/TicTacToeView.h"
#include "boards/UltimateView.h"

#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QTimer>
#include <QVariantAnimation>

#include <cmath>

namespace plota {

BoardView::BoardView(QWidget* parent)
    : QWidget(parent)
    , m_anim(new QVariantAnimation(this))
    , m_ambient(new QTimer(this))
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_anim->setStartValue(0.0);
    m_anim->setEndValue(1.0);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_progress = v.toReal();
        update();
    });
    connect(m_anim, &QVariantAnimation::finished, this, [this] {
        m_progress = 1.0;
        update();
    });
    m_ambient->setInterval(33);
    connect(m_ambient, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    m_clock.start();
}

BoardView::~BoardView() = default;

void BoardView::setSession(GameSession* session)
{
    if (m_session)
        disconnect(m_session, nullptr, this, nullptr);
    m_session = session;
    if (!session)
        return;
    connect(session, &GameSession::movePlayed, this, &BoardView::handleMove);
    connect(session, &GameSession::positionReset, this, &BoardView::handleReset);
    connect(session, &GameSession::hintReady, this, &BoardView::showHint);
    connect(session, &GameSession::turnChanged, this, qOverload<>(&QWidget::update));
    connect(session, &GameSession::finished, this, qOverload<>(&QWidget::update));
    handleReset();
}

void BoardView::setPerspective(int seat)
{
    m_perspective = seat == 1 ? 1 : 0;
    invalidateCache();
    update();
}

const IGame& BoardView::game() const
{
    return m_session->game();
}

bool BoardView::canInteract() const
{
    return m_session && m_session->isLocalHumanTurn() && !isAnimating();
}

bool BoardView::showLegal() const
{
    return app().showLegalHints();
}

void BoardView::submit(const Move& m)
{
    if (!m_session)
        return;
    if (!m_session->submitHumanMove(m))
        app().play(Sfx::Error);
}

QRectF BoardView::boardRect() const
{
    const qreal margin = 10;
    QRectF r = QRectF(rect()).adjusted(margin, margin, -margin, -margin);
    const qreal aspect = boardAspect();
    if (r.width() / r.height() > aspect) {
        const qreal w = r.height() * aspect;
        r = QRectF(r.center().x() - w / 2, r.top(), w, r.height());
    } else {
        const qreal h = r.width() / aspect;
        r = QRectF(r.left(), r.center().y() - h / 2, r.width(), h);
    }
    return r;
}

void BoardView::startAnimation(int baseDurationMs)
{
    const qreal factor = app().animationFactor();
    m_anim->stop();
    if (factor <= 0.0 || baseDurationMs <= 0) {
        m_progress = 1.0;
        update();
        return;
    }
    m_progress = 0.0;
    m_anim->setDuration(std::max(1, int(baseDurationMs * factor)));
    m_anim->start();
}

bool BoardView::isAnimating() const
{
    return m_anim->state() == QAbstractAnimation::Running;
}

qreal BoardView::timeSec() const
{
    return m_clock.elapsed() / 1000.0;
}

void BoardView::setAmbient(bool on)
{
    m_ambientUsers = std::max(0, m_ambientUsers + (on ? 1 : -1));
    if (m_ambientUsers > 0 && !m_ambient->isActive())
        m_ambient->start();
    else if (m_ambientUsers == 0)
        m_ambient->stop();
}

Sfx BoardView::moveSound(const Move&, const IGame&) const
{
    return Sfx::Place;
}

void BoardView::paintStatic(QPainter&, const QRectF&)
{
}

void BoardView::invalidateCache()
{
    m_cacheValid = false;
}

Move BoardView::hint() const
{
    return m_hint;
}

qreal BoardView::hintPulse() const
{
    return 0.5 + 0.5 * std::sin(m_hintClock.elapsed() / 1000.0 * 6.0);
}

void BoardView::showHint(const Move& m)
{
    if (!m.isValid())
        return;
    const bool wasShowing = m_hint.isValid();
    m_hint = m;
    m_hintClock.restart();
    if (!wasShowing)
        setAmbient(true);
    QTimer::singleShot(3500, this, [this, m] {
        if (m_hint == m) {
            m_hint = Move();
            setAmbient(false);
            update();
        }
    });
    update();
}

void BoardView::handleMove(const Move& m, int seat, std::shared_ptr<const IGame> before)
{
    if (m_hint.isValid()) {
        m_hint = Move();
        setAmbient(false);
    }
    m_lastMove = m;
    m_lastSeat = seat;
    app().play(moveSound(m, *before));
    onMove(m, seat, *before);
    update();
}

void BoardView::handleReset()
{
    m_anim->stop();
    m_progress = 1.0;
    if (m_hint.isValid()) {
        m_hint = Move();
        setAmbient(false);
    }
    if (m_session && !m_session->moves().isEmpty()) {
        m_lastMove = m_session->moves().last();
        m_lastSeat = m_session->movers().last();
    } else {
        m_lastMove = Move();
        m_lastSeat = -1;
    }
    onReset();
    update();
}

void BoardView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    invalidateCache();
}

void BoardView::paintEvent(QPaintEvent*)
{
    if (!m_session)
        return;
    const qreal dpr = devicePixelRatioF();
    const QSize pixelSize = (QSizeF(size()) * dpr).toSize();
    if (!m_cacheValid || m_cache.size() != pixelSize) {
        m_cache = QPixmap(pixelSize);
        m_cache.setDevicePixelRatio(dpr);
        m_cache.fill(Qt::transparent);
        QPainter cp(&m_cache);
        cp.setRenderHint(QPainter::Antialiasing);
        cp.setRenderHint(QPainter::SmoothPixmapTransform);
        paintStatic(cp, boardRect());
        m_cacheValid = true;
    }
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawPixmap(0, 0, m_cache);
    paintBoard(p);
}

// ---------------------------------------------------------------------------

namespace boardpaint {

qreal easeOutCubic(qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    const qreal u = 1 - t;
    return 1 - u * u * u;
}

qreal easeOutBack(qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    const qreal c1 = 1.70158;
    const qreal c3 = c1 + 1;
    return 1 + c3 * std::pow(t - 1, 3) + c1 * std::pow(t - 1, 2);
}

qreal easeOutBounce(qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    const qreal n1 = 7.5625;
    const qreal d1 = 2.75;
    if (t < 1 / d1)
        return n1 * t * t;
    if (t < 2 / d1) {
        t -= 1.5 / d1;
        return n1 * t * t + 0.75;
    }
    if (t < 2.5 / d1) {
        t -= 2.25 / d1;
        return n1 * t * t + 0.9375;
    }
    t -= 2.625 / d1;
    return n1 * t * t + 0.984375;
}

qreal easeInOut(qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;
}

void softShadow(QPainter& p, const QPointF& c, qreal r, qreal alpha)
{
    QRadialGradient g(c + QPointF(r * 0.06, r * 0.14), r * 1.18);
    g.setColorAt(0.0, QColor(0, 0, 0, int(110 * alpha)));
    g.setColorAt(0.75, QColor(0, 0, 0, int(55 * alpha)));
    g.setColorAt(1.0, QColor(0, 0, 0, 0));
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(c + QPointF(r * 0.06, r * 0.14), r * 1.18, r * 1.18);
    p.restore();
}

void disc(QPainter& p, const QPointF& c, qreal r, const QColor& base, qreal alpha)
{
    if (r <= 0.5)
        return;
    p.save();
    p.setOpacity(p.opacity() * alpha);
    p.setPen(Qt::NoPen);
    QRadialGradient g(c + QPointF(-r * 0.35, -r * 0.4), r * 1.45);
    g.setColorAt(0.0, base.lighter(150));
    g.setColorAt(0.45, base);
    g.setColorAt(1.0, base.darker(170));
    p.setBrush(g);
    p.drawEllipse(c, r, r);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(base.darker(135), std::max(1.0, r * 0.07)));
    p.drawEllipse(c, r * 0.72, r * 0.72);
    p.setPen(QPen(QColor(255, 255, 255, 70), std::max(1.0, r * 0.05)));
    p.drawArc(QRectF(c.x() - r * 0.86, c.y() - r * 0.86, r * 1.72, r * 1.72), 40 * 16, 100 * 16);
    p.restore();
}

void stone(QPainter& p, const QPointF& c, qreal r, bool black, qreal alpha)
{
    if (r <= 0.5)
        return;
    p.save();
    p.setOpacity(p.opacity() * alpha);
    p.setPen(Qt::NoPen);
    QRadialGradient g(c + QPointF(-r * 0.38, -r * 0.42), r * 1.5);
    if (black) {
        g.setColorAt(0.0, QColor(0x6B, 0x72, 0x80));
        g.setColorAt(0.25, QColor(0x2A, 0x2E, 0x36));
        g.setColorAt(1.0, QColor(0x05, 0x06, 0x08));
    } else {
        g.setColorAt(0.0, QColor(0xFF, 0xFF, 0xFF));
        g.setColorAt(0.55, QColor(0xEC, 0xEE, 0xF2));
        g.setColorAt(1.0, QColor(0xB4, 0xBA, 0xC4));
    }
    p.setBrush(g);
    p.drawEllipse(c, r, r);
    p.restore();
}

void glowRing(QPainter& p, const QPointF& c, qreal r, const QColor& color, qreal strength)
{
    p.save();
    p.setBrush(Qt::NoBrush);
    for (int i = 4; i >= 1; --i) {
        QColor col = color;
        col.setAlphaF(float(std::clamp(strength * 0.22 * (5 - i) / 4.0, 0.0, 1.0)));
        p.setPen(QPen(col, r * 0.09 * i));
        p.drawEllipse(c, r, r);
    }
    QColor core = color;
    core.setAlphaF(float(std::clamp(strength, 0.0, 1.0)));
    p.setPen(QPen(core, std::max(1.5, r * 0.08)));
    p.drawEllipse(c, r, r);
    p.restore();
}

} // namespace boardpaint

BoardView* createBoardView(GameKind kind, QWidget* parent)
{
    switch (kind) {
    case GameKind::TicTacToe: return new TicTacToeView(parent);
    case GameKind::ConnectFour: return new ConnectFourView(parent);
    case GameKind::Othello: return new OthelloView(parent);
    case GameKind::Gomoku: return new GomokuView(parent);
    case GameKind::Checkers: return new CheckersView(parent);
    case GameKind::Chess: return new ChessView(parent);
    case GameKind::DotsAndBoxes: return new DotsView(parent);
    case GameKind::Mancala: return new MancalaView(parent);
    case GameKind::UltimateTicTacToe: return new UltimateView(parent);
    case GameKind::Minesweeper:
    case GameKind::Spades:
    case GameKind::Uno:
        break; // these games have dedicated pages
    }
    return nullptr;
}

} // namespace plota
