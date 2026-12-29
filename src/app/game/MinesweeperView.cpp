#include "MinesweeperView.h"

#include "AppContext.h"
#include "Icons.h"
#include "Theme.h"
#include "game/BoardView.h"
#include "game/MinesweeperSkin.h"
#include "games/Minesweeper.h"

#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cmath>

namespace plota {

using namespace boardpaint;

namespace {

constexpr int kRevealMs = 240;     // tile pops, then shrinks away
constexpr int kRippleStepMs = 18;  // delay per ring of distance from the click
constexpr int kFlagMs = 380;       // drop, squash and sway
constexpr int kUnflagMs = 210;
constexpr int kMineStepMs = 42;    // chain reaction speed after a mine goes off
constexpr int kIntroMs = 340;
constexpr int kChordFailMs = 380;
constexpr int kHoverInMs = 80;
constexpr int kHoverOutMs = 220;
constexpr int kWinWaveMs = 900;
constexpr int kMaxParticles = 900;
constexpr int kMaxHoverTrail = 12;
constexpr qreal kGap = 0.07;       // fraction of a cell left between tiles
constexpr qreal kPanelPad = 8;
constexpr qreal kShadowPad = 18;
constexpr qreal kMaxCell = 64;

// Which decoration a tile wears: most are plain, the rest is spread evenly.
int tileVariant(int cell)
{
    uint32_t h = uint32_t(cell) * 2654435761u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    const int k = int(h % 9);
    return k < 6 ? 0 : k - 5;
}

qreal clamp01(qreal t)
{
    return std::clamp(t, 0.0, 1.0);
}

qreal smoothStep(qreal t)
{
    t = clamp01(t);
    return t * t * (3.0 - 2.0 * t);
}

} // namespace

void MinesweeperView::paintMine(QPainter& p, const QPointF& c, qreal r, qreal alpha)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(p.opacity() * alpha);
    p.setPen(QPen(QColor(0x0B, 0x10, 0x20), r * 0.2, Qt::SolidLine, Qt::RoundCap));
    for (int i = 0; i < 8; ++i) {
        const qreal a = i * M_PI / 4;
        p.drawLine(c + QPointF(std::cos(a), std::sin(a)) * r * 0.55, c + QPointF(std::cos(a), std::sin(a)) * r * 1.05);
    }
    QRadialGradient body(c - QPointF(r * 0.25, r * 0.25), r * 1.1);
    body.setColorAt(0, QColor(0x47, 0x55, 0x69));
    body.setColorAt(1, QColor(0x05, 0x08, 0x12));
    p.setPen(Qt::NoPen);
    p.setBrush(body);
    p.drawEllipse(c, r * 0.72, r * 0.72);
    p.setBrush(QColor(255, 255, 255, 190));
    p.drawEllipse(c - QPointF(r * 0.26, r * 0.26), r * 0.17, r * 0.17);
    p.restore();
}

void MinesweeperView::paintFlag(QPainter& p, const QRectF& cell, qreal scale, int skinId)
{
    if (scale <= 0.01)
        return;
    const MinesweeperSkin& skin = minesweeperSkin(skinId);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF base(cell.center().x(), cell.bottom() - cell.height() * 0.2);
    p.translate(base);
    p.scale(scale, scale);
    p.translate(-base);
    const qreal h = cell.height();
    const qreal poleX = cell.center().x() - h * 0.06;
    p.setPen(QPen(skin.pole, std::max(1.2, h * 0.06), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(poleX, cell.top() + h * 0.2), QPointF(poleX, cell.bottom() - h * 0.24));
    p.setPen(Qt::NoPen);
    p.setBrush(theme::withAlpha(skin.pole, 200));
    p.drawRoundedRect(QRectF(poleX - h * 0.17, cell.bottom() - h * 0.27, h * 0.34, h * 0.07), h * 0.03, h * 0.03);
    QPainterPath flag;
    flag.moveTo(poleX + h * 0.02, cell.top() + h * 0.2);
    flag.quadTo(poleX + h * 0.2, cell.top() + h * 0.24, poleX + h * 0.3, cell.top() + h * 0.31);
    flag.quadTo(poleX + h * 0.18, cell.top() + h * 0.4, poleX + h * 0.02, cell.top() + h * 0.46);
    flag.closeSubpath();
    QLinearGradient g(QPointF(poleX, 0), QPointF(poleX + h * 0.3, 0));
    g.setColorAt(0, skin.flag[0]);
    g.setColorAt(1, skin.flag[1]);
    p.setBrush(g);
    p.drawPath(flag);
    p.restore();
}

MinesweeperView::MinesweeperView(QWidget* parent)
    : QWidget(parent)
    , m_timer(new QTimer(this))
    , m_longPress(new QTimer(this))
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_clock.start();
    // A precise timer gives an even 60 fps on Windows, where coarse timers snap to 15.6 ms.
    m_timer->setTimerType(Qt::PreciseTimer);
    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, &MinesweeperView::tick);
    m_longPress->setSingleShot(true);
    m_longPress->setInterval(450);
    connect(m_longPress, &QTimer::timeout, this, [this] {
        if (!m_game || m_pressed < 0 || m_game->isRevealed(m_pressed) || m_game->isOver() || m_paused || m_busy)
            return;
        m_longPressFired = true;
        emit flagRequested(m_pressed);
    });
}

float MinesweeperView::random01()
{
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    return float(m_rng >> 8) * (1.0f / 16777216.0f);
}

qreal MinesweeperView::anim() const
{
    const qreal f = app().animationFactor();
    return f <= 0 ? 0.0 : f;
}

void MinesweeperView::setGame(const Minesweeper* game)
{
    m_game = game;
    const size_t cells = game ? size_t(game->cellCount()) : 0;
    m_revealAt.assign(cells, -1);
    m_flagAt.assign(cells, -1);
    m_unflagAt.assign(cells, -1);
    m_mineAt.assign(cells, -1);
    m_userFlag.assign(cells, 0);
    m_particles.clear();
    m_rings.clear();
    m_dirty.clear();
    m_hoverTrail.clear();
    m_risks.clear();
    m_marks.clear();
    m_lossAt = -1;
    m_shakeAt = -1;
    m_winAt = -1;
    m_minesHidden = false;
    m_chordFailCell = -1;
    m_hover = -1;
    m_pressed = -1;
    m_chordPress = false;
    m_paused = false;
    m_busy = false;
    m_cache.panelFor = QSize(); // the outline may have changed
    if (m_cursor >= int(cells) || (m_cursor >= 0 && !game->isPlayable(m_cursor)))
        m_cursor = -1;
    m_introAt = -1;
    updateGeometry();
    if (game && anim() > 0) {
        m_introAt = now();
        const qreal step = std::min(14.0, 460.0 / (game->cols() + game->rows())) * anim();
        kick(int((game->cols() + game->rows()) * step + kIntroMs * anim()) + 20);
    }
    update();
}

void MinesweeperView::setSkin(int skin)
{
    skin = std::clamp(skin, 0, kMinesweeperSkins - 1);
    if (skin == m_skin)
        return;
    m_skin = skin;
    m_cache.size = 0; // everything is drawn again in the new colours
    update();
}

void MinesweeperView::setBusy(bool busy, const QString& text)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    m_busyText = text;
    m_busyAt = now();
    m_pressed = -1;
    m_chordPress = false;
    m_longPress->stop();
    if (busy)
        startTicking();
    update();
}

void MinesweeperView::setRiskMap(std::vector<float> risks)
{
    if (m_game && !risks.empty() && int(risks.size()) != m_game->cellCount())
        return;
    if (risks.empty() && m_risks.empty())
        return;
    m_risks = std::move(risks);
    update();
}

void MinesweeperView::setPaused(bool paused, const QString& text)
{
    m_paused = paused;
    m_pauseText = text;
    m_pressed = -1;
    m_chordPress = false;
    m_longPress->stop();
    update();
}

QSize MinesweeperView::sizeHint() const
{
    if (!m_game)
        return { 640, 480 };
    return { m_game->cols() * 36 + 32, m_game->rows() * 36 + 32 };
}

qreal MinesweeperView::cellSize() const
{
    if (!m_game)
        return 0;
    const qreal pad = 16;
    const qreal s = std::min((width() - 2 * pad) / m_game->cols(), (height() - 2 * pad) / m_game->rows());
    return std::clamp(std::floor(s), 8.0, kMaxCell);
}

QRectF MinesweeperView::boardRect() const
{
    if (!m_game)
        return {};
    const qreal s = cellSize();
    const QSizeF size(s * m_game->cols(), s * m_game->rows());
    // Whole-pixel origin keeps every cached tile crisp.
    return QRectF(QPointF(std::round((width() - size.width()) / 2), std::round((height() - size.height()) / 2)), size);
}

QRectF MinesweeperView::cellRect(int cell) const
{
    const qreal s = cellSize();
    const QRectF b = boardRect();
    // The field is a picture: it is not mirrored in right-to-left layouts.
    return QRectF(b.left() + m_game->colOf(cell) * s, b.top() + m_game->rowOf(cell) * s, s, s);
}

int MinesweeperView::cellAt(const QPointF& pos) const
{
    if (!m_game)
        return -1;
    const QRectF b = boardRect();
    if (!b.contains(pos))
        return -1;
    const qreal s = cellSize();
    const int col = std::clamp(int((pos.x() - b.left()) / s), 0, m_game->cols() - 1);
    const int row = std::clamp(int((pos.y() - b.top()) / s), 0, m_game->rows() - 1);
    const int cell = m_game->index(col, row);
    return m_game->isPlayable(cell) ? cell : -1;
}

QPointF MinesweeperView::pointForCell(int cell) const
{
    return m_game ? cellRect(cell).center() : QPointF();
}

bool MinesweeperView::isAnimating() const
{
    return m_timer->isActive();
}

// --- animation bookkeeping ---------------------------------------------------------------

void MinesweeperView::startTicking()
{
    if (m_timer->isActive())
        return;
    m_lastTick = now();
    m_timer->start();
}

void MinesweeperView::kick(int durationMs)
{
    // An empty rectangle stands for the whole widget, whatever its size is by then: a new field is
    // often set up before the page has got its final size.
    m_dirty.push_back({ QRect(), now() + std::max(0, durationMs) });
    startTicking();
    update();
}

void MinesweeperView::animateRegion(const QRectF& area, int durationMs)
{
    m_dirty.push_back({ area.toAlignedRect().adjusted(-2, -2, 2, 2), now() + std::max(0, durationMs) });
    startTicking();
    update(m_dirty.back().rect);
}

void MinesweeperView::updateCell(int cell, qreal margin)
{
    if (m_game && cell >= 0 && cell < m_game->cellCount())
        update(cellRect(cell).adjusted(-margin, -margin, margin, margin).toAlignedRect());
}

void MinesweeperView::tick()
{
    const qint64 t = now();
    const float dt = std::clamp(float(t - m_lastTick) / 1000.0f, 0.0f, 0.05f);
    m_lastTick = t;
    QRect region;

    // Timed regions (each painted once more after it expires so the last frame settles).
    for (auto it = m_dirty.begin(); it != m_dirty.end();) {
        region |= it->rect.isEmpty() ? rect() : it->rect;
        if (t > it->until)
            it = m_dirty.erase(it);
        else
            ++it;
    }
    // Particles: repaint where they were and where they are now.
    if (!m_particles.empty() || !m_particleBounds.isEmpty()) {
        stepParticles(dt);
        QRectF bounds;
        for (const Particle& q : m_particles) {
            if (q.age < 0)
                continue;
            const float reach = q.size * 2.5f + (q.kind == Kind::Spark ? std::abs(q.vx) * 0.04f + std::abs(q.vy) * 0.04f : 0.0f);
            bounds |= QRectF(q.x - reach, q.y - reach, 2 * reach, 2 * reach);
        }
        const QRect current = bounds.toAlignedRect().adjusted(-2, -2, 2, 2);
        region |= m_particleBounds;
        region |= current;
        m_particleBounds = m_particles.empty() ? QRect() : current;
    }
    for (auto it = m_rings.begin(); it != m_rings.end();) {
        const float reach = it->r1 + it->width;
        region |= QRectF(it->centre.x() - reach, it->centre.y() - reach, 2 * reach, 2 * reach).toAlignedRect();
        if (t > it->start + it->ms)
            it = m_rings.erase(it);
        else
            ++it;
    }
    // Hover fades and the pulsing hint only touch their own tiles.
    bool local = false;
    if (m_hover >= 0 && t - m_hoverAt <= kHoverInMs + 20) {
        updateHover(m_hover);
        local = true;
    }
    for (auto it = m_hoverTrail.begin(); it != m_hoverTrail.end();) {
        updateHover(it->first);
        if (t - it->second > kHoverOutMs) {
            it = m_hoverTrail.erase(it);
        } else {
            local = true;
            ++it;
        }
    }
    if (!m_marks.empty() && anim() > 0) {
        update(marksRect());
        local = true;
    }
    if (m_busy) {
        const QRectF b = boardRect();
        update(QRectF(b.center().x() - 60, b.center().y() - 90, 120, 100).toAlignedRect());
        local = anim() > 0;
    }
    if (!region.isEmpty())
        update(region);
    if (m_dirty.empty() && m_particles.empty() && m_rings.empty() && !local) {
        m_introAt = -1; // the intro is over: skip its per-tile timing from now on
        m_timer->stop();
    }
}

void MinesweeperView::spawn(const Particle& particle)
{
    if (int(m_particles.size()) < kMaxParticles)
        m_particles.push_back(particle);
}

void MinesweeperView::stepParticles(float dt)
{
    for (Particle& q : m_particles) {
        const float before = q.age;
        q.age += dt;
        if (q.age <= 0.0f)
            continue;
        const float step = before < 0.0f ? q.age : dt; // only integrate the visible part
        const float damping = std::max(0.0f, 1.0f - q.drag * step);
        q.vx *= damping;
        q.vy = q.vy * damping + q.gravity * step;
        q.x += q.vx * step;
        q.y += q.vy * step;
        q.rot += q.spin * step;
    }
    m_particles.erase(std::remove_if(m_particles.begin(), m_particles.end(), [](const Particle& q) { return q.age >= q.life; }),
                      m_particles.end());
}

void MinesweeperView::spawnShards(const QRectF& cell, int count, float delay)
{
    const float s = float(cell.width());
    for (int i = 0; i < count; ++i) {
        Particle q;
        q.kind = Kind::Shard;
        q.x = float(cell.left()) + s * randomRange(0.2f, 0.8f);
        q.y = float(cell.top()) + s * randomRange(0.2f, 0.75f);
        const float outward = (q.x - float(cell.center().x())) / s;
        q.vx = (outward * 5.0f + randomRange(-1.0f, 1.0f)) * s;
        q.vy = -randomRange(3.2f, 6.4f) * s;
        q.gravity = 17.0f * s;
        q.drag = 0.5f;
        q.rot = randomRange(0.0f, 6.28f);
        q.spin = randomRange(-10.0f, 10.0f);
        q.size = s * randomRange(0.11f, 0.21f);
        q.life = randomRange(0.45f, 0.75f);
        q.age = -delay;
        // Bright chips of the tile face, a few with an accent glint.
        const MinesweeperSkin& skin = minesweeperSkin(m_skin);
        QColor c = random01() < 0.25f ? theme::mix(skin.chip, theme::kAccent, 0.45) : skin.chip.lighter(int(randomRange(96.0f, 132.0f)));
        c.setAlpha(235);
        q.color = c.rgba();
        spawn(q);
    }
}

void MinesweeperView::spawnSparks(const QPointF& at, int count, float speed, float delay, float life, bool colourful)
{
    static const QRgb kFire[] = { qRgb(255, 236, 160), qRgb(255, 196, 90), qRgb(255, 146, 60), qRgb(250, 104, 72) };
    static const QRgb kParty[] = { qRgb(0x22, 0xD3, 0xEE), qRgb(0x34, 0xD3, 0x99), qRgb(0xFB, 0xBF, 0x24),
                                   qRgb(0xA7, 0x8B, 0xFA), qRgb(0xF4, 0x72, 0xB6), qRgb(0xF8, 0xFA, 0xFC) };
    const float s = float(cellSize());
    const QRgb tint = kParty[size_t(random01() * 5.99f)];
    for (int i = 0; i < count; ++i) {
        Particle q;
        q.kind = Kind::Spark;
        const float angle = randomRange(0.0f, 6.2831853f);
        const float v = speed * s * randomRange(0.4f, 1.0f);
        q.x = float(at.x());
        q.y = float(at.y());
        q.vx = std::cos(angle) * v;
        q.vy = std::sin(angle) * v - 0.2f * v;
        q.gravity = 7.0f * s;
        q.drag = 1.7f;
        q.size = s * randomRange(0.045f, 0.085f);
        q.life = life * randomRange(0.6f, 1.0f);
        q.age = -delay;
        // Fireworks mix one main colour with a few random ones.
        q.color = colourful ? (random01() < 0.6f ? tint : kParty[size_t(random01() * 5.99f)]) : kFire[size_t(random01() * 3.99f)];
        spawn(q);
    }
}

void MinesweeperView::spawnDust(const QPointF& at, int count, float delay)
{
    const float s = float(cellSize());
    for (int i = 0; i < count; ++i) {
        Particle q;
        q.kind = Kind::Dust;
        const float side = i % 2 == 0 ? -1.0f : 1.0f;
        q.x = float(at.x()) + side * s * randomRange(0.04f, 0.18f);
        q.y = float(at.y()) - s * randomRange(0.0f, 0.06f);
        q.vx = side * s * randomRange(1.4f, 3.0f);
        q.vy = -s * randomRange(0.2f, 1.0f);
        q.drag = 5.5f;
        q.size = s * randomRange(0.045f, 0.08f);
        q.life = randomRange(0.3f, 0.45f);
        q.age = -delay;
        q.color = qRgba(226, 232, 240, 120);
        spawn(q);
    }
}

void MinesweeperView::addRing(const QPointF& centre, float r0, float r1, float width, qint64 start, int ms, const QColor& color)
{
    m_rings.push_back({ centre, r0, r1, width, start, std::max(1, ms), color });
    startTicking();
}

// --- events from the page -----------------------------------------------------------------

void MinesweeperView::animateReveal(const std::vector<int>& cells, int origin)
{
    if (!m_game || cells.empty())
        return;
    clearHint(); // the position changed, the advice is history
    const qreal f = anim();
    if (f <= 0) {
        update();
        return;
    }
    const int oc = origin >= 0 ? m_game->colOf(origin) : m_game->colOf(cells.front());
    const int orow = origin >= 0 ? m_game->rowOf(origin) : m_game->rowOf(cells.front());
    const int n = int(cells.size());
    // A few shards per tile for small openings; big cascades are sampled to stay light.
    const int perTile = n == 1 ? 4 : (n <= 12 ? 2 : 1);
    const float chance = n <= 40 ? 1.0f : 60.0f / float(n);
    int longest = 0;
    QRectF area;
    for (int c : cells) {
        const int dist = std::max(std::abs(m_game->colOf(c) - oc), std::abs(m_game->rowOf(c) - orow));
        const int delay = int(dist * kRippleStepMs * f);
        m_revealAt[size_t(c)] = now() + delay;
        longest = std::max(longest, delay);
        const QRectF r = cellRect(c);
        area |= r;
        if (random01() < chance)
            spawnShards(r, perTile, float((delay + 0.2 * kRevealMs * f) / 1000.0));
    }
    const qreal s = cellSize();
    animateRegion(area.adjusted(-s * 0.2, -s * 0.2, s * 0.2, s * 0.2), longest + int(kRevealMs * f) + 20);
}

void MinesweeperView::animateFlag(int cell)
{
    if (!m_game || cell < 0 || cell >= m_game->cellCount())
        return;
    m_userFlag[size_t(cell)] = 1;
    m_unflagAt[size_t(cell)] = -1;
    if (std::any_of(m_marks.begin(), m_marks.end(), [cell](const Mark& m) { return m.cell == cell; }))
        clearHint();
    const qreal f = anim();
    if (f <= 0) {
        m_flagAt[size_t(cell)] = -1;
        updateCell(cell);
        return;
    }
    m_flagAt[size_t(cell)] = now();
    const QRectF r = cellRect(cell);
    const qreal s = r.width();
    spawnDust(QPointF(r.center().x(), r.bottom() - s * 0.2), 6, float(0.4 * kFlagMs * f / 1000.0));
    animateRegion(r.adjusted(-s * 0.3, -s * 0.7, s * 0.3, s * 0.1), int(kFlagMs * f) + 20);
}

void MinesweeperView::animateUnflag(int cell)
{
    if (!m_game || cell < 0 || cell >= m_game->cellCount())
        return;
    m_userFlag[size_t(cell)] = 0;
    m_flagAt[size_t(cell)] = -1;
    const qreal f = anim();
    if (f <= 0) {
        m_unflagAt[size_t(cell)] = -1;
        updateCell(cell);
        return;
    }
    m_unflagAt[size_t(cell)] = now();
    const QRectF r = cellRect(cell);
    const qreal s = r.width();
    animateRegion(r.adjusted(-s * 0.2, -s * 0.6, s * 0.2, s * 0.1), int(kUnflagMs * f) + 20);
}

void MinesweeperView::animateChordFail(int cell)
{
    if (!m_game || cell < 0 || cell >= m_game->cellCount() || anim() <= 0)
        return;
    m_chordFailCell = cell;
    m_chordFailAt = now();
    const QRectF r = cellRect(cell);
    const qreal s = r.width();
    animateRegion(r.adjusted(-s * 1.2, -s * 1.2, s * 1.2, s * 1.2), int(kChordFailMs * anim()) + 20);
}

void MinesweeperView::animateLifeLost(int cell)
{
    if (!m_game || cell < 0 || cell >= m_game->cellCount())
        return;
    clearHint();
    const qreal f = anim();
    if (f <= 0) {
        update();
        return;
    }
    const qint64 t = now();
    const QPointF centre = cellRect(cell).center();
    const float s = float(cellSize());
    m_revealAt[size_t(cell)] = t;
    m_shakeAt = t;
    m_shakePower = 0.55;
    addRing(centre, s * 0.3f, s * 4.5f, s * 0.4f, t, int(520 * f), QColor(255, 190, 120));
    spawnSparks(centre, 26, 8.0f, 0.0f, 0.75f, false);
    spawnSmoke(centre, 6);
    kick(int(620 * f));
}

void MinesweeperView::spawnSmoke(const QPointF& at, int count)
{
    const float s = float(cellSize());
    for (int i = 0; i < count; ++i) {
        Particle q;
        q.kind = Kind::Smoke;
        q.x = float(at.x()) + randomRange(-0.3f, 0.3f) * s;
        q.y = float(at.y()) + randomRange(-0.2f, 0.2f) * s;
        q.vx = randomRange(-1.2f, 1.2f) * s;
        q.vy = -randomRange(0.6f, 1.6f) * s;
        q.gravity = -0.6f * s;
        q.drag = 1.1f;
        q.size = s * randomRange(0.22f, 0.38f);
        q.life = randomRange(1.0f, 1.6f);
        q.age = -randomRange(0.0f, 0.12f);
        q.color = qRgba(52, 56, 72, 150);
        spawn(q);
    }
}

void MinesweeperView::animateSecondChance()
{
    if (!m_game)
        return;
    clearHint();
    m_lossAt = -1;
    m_shakeAt = -1;
    m_minesHidden = false;
    std::fill(m_mineAt.begin(), m_mineAt.end(), -1);
    const QRectF b = boardRect();
    addRing(b.center(), 4.0f, float(std::hypot(b.width(), b.height()) * 0.6), float(cellSize() * 0.4), now(),
            std::max(1, int(520 * anim())), theme::kSuccess);
    kick(int(560 * anim()));
}

void MinesweeperView::animateLoss(bool keepMinesHidden)
{
    if (!m_game)
        return;
    clearHint();
    const bool blast = m_lossAt < 0; // false when a kept secret is told afterwards
    m_minesHidden = keepMinesHidden;
    const qreal f = anim();
    const qint64 start = now();
    if (blast)
        m_lossAt = start;
    if (f <= 0) {
        update();
        return;
    }
    const int exploded = m_game->explodedCell();
    const QRectF board = boardRect();
    const QPointF centre = exploded >= 0 ? cellRect(exploded).center() : board.center();
    const float s = float(cellSize());
    const float reach = float(std::hypot(board.width(), board.height()));
    if (blast) {
        // The blast: flash (painted), two shock waves, a burst of sparks and rising smoke.
        m_shakeAt = start;
        m_shakePower = 1.0;
        addRing(centre, s * 0.3f, reach * 0.7f, s * 0.55f, start, int(650 * f), QColor(255, 214, 160));
        addRing(centre, s * 0.2f, reach * 0.45f, s * 0.3f, start + qint64(90 * f), int(820 * f), QColor(248, 113, 113));
        spawnSparks(centre, 44, 11.0f, 0.0f, 0.95f, false);
        spawnSmoke(centre, 10);
    }
    if (keepMinesHidden) {
        kick(int(1100 * f));
        return;
    }
    // Every other hidden mine follows in a chain reaction spreading from the blast.
    const int ec = exploded >= 0 ? m_game->colOf(exploded) : 0;
    const int er = exploded >= 0 ? m_game->rowOf(exploded) : 0;
    int mines = 0;
    for (int c = 0; c < m_game->cellCount(); ++c)
        mines += m_game->isMine(c) && !m_game->isFlagged(c) ? 1 : 0;
    const int sparksPerMine = mines > 40 ? 2 : 4;
    int longest = 0;
    for (int c = 0; c < m_game->cellCount(); ++c) {
        if (!m_game->isMine(c) || m_game->isFlagged(c))
            continue;
        if (c == exploded) {
            m_mineAt[size_t(c)] = start;
            continue;
        }
        const int dist = std::max(std::abs(m_game->colOf(c) - ec), std::abs(m_game->rowOf(c) - er));
        const int delay = int((140 + dist * kMineStepMs) * f);
        m_mineAt[size_t(c)] = start + delay;
        longest = std::max(longest, delay);
        const QPointF at = cellRect(c).center();
        addRing(at, s * 0.15f, s * 0.95f, s * 0.14f, m_mineAt[size_t(c)], int(300 * f), QColor(251, 146, 60));
        spawnSparks(at, sparksPerMine, 4.5f, float(delay / 1000.0), 0.5f, false);
    }
    kick(longest + int(750 * f));
}

void MinesweeperView::animateWin()
{
    if (!m_game)
        return;
    clearHint();
    m_winAt = now();
    const qreal f = anim();
    if (f <= 0) {
        update();
        return;
    }
    // The flags the player did not place drop in as the wave passes.
    const int span = m_game->cols() + m_game->rows();
    for (int c = 0; c < m_game->cellCount(); ++c) {
        if (!m_game->isMine(c) || m_userFlag[size_t(c)])
            continue;
        const qreal along = (m_game->colOf(c) + m_game->rowOf(c)) / qreal(span);
        m_flagAt[size_t(c)] = m_winAt + qint64(along * kWinWaveMs * f);
    }
    // Sparkles over the field and three fireworks.
    static const QRgb kSparkle[] = { qRgb(0xFB, 0xBF, 0x24), qRgb(0xF8, 0xFA, 0xFC), qRgb(0x22, 0xD3, 0xEE), qRgb(0x34, 0xD3, 0x99) };
    const QRectF b = boardRect();
    const float s = float(cellSize());
    for (int i = 0; i < 30; ++i) {
        Particle q;
        q.kind = Kind::Star;
        q.x = float(b.left() + b.width() * random01());
        q.y = float(b.top() + b.height() * random01());
        q.size = s * randomRange(0.22f, 0.4f);
        q.life = randomRange(0.5f, 0.8f);
        q.age = -randomRange(0.1f, 1.4f) * float(f);
        q.rot = randomRange(0.0f, 0.8f);
        q.spin = randomRange(-1.5f, 1.5f);
        q.color = kSparkle[size_t(random01() * 3.99f)];
        spawn(q);
    }
    for (int k = 0; k < 3; ++k) {
        const QPointF at(b.left() + b.width() * randomRange(0.2f, 0.8f), b.top() + b.height() * randomRange(0.15f, 0.6f));
        const float delay = (0.3f + 0.38f * k) * float(f);
        spawnSparks(at, 40, 9.0f, delay, 1.15f, true);
        addRing(at, s * 0.1f, s * 2.2f, s * 0.14f, m_winAt + qint64(delay * 1000), int(420 * f), QColor(255, 255, 255));
    }
    kick(int(1900 * f));
}

void MinesweeperView::setMarks(std::vector<Mark> marks)
{
    if (!m_marks.empty())
        update(marksRect());
    m_marks = std::move(marks);
    m_hintAt = now();
    if (m_marks.empty())
        return;
    update(marksRect());
    startTicking();
}

void MinesweeperView::showHint(int cell, int kind)
{
    if (!m_game || cell < 0 || cell >= m_game->cellCount())
        return;
    setMarks({ Mark { cell, MarkKind(std::clamp(kind, 0, 3)) } });
}

void MinesweeperView::showStep(const MineStep& step)
{
    std::vector<Mark> marks;
    for (int c : step.sources)
        marks.push_back({ c, MarkKind::Source });
    for (int c : step.safe)
        marks.push_back({ c, m_game && m_game->isFlagged(c) ? MarkKind::WrongFlag : MarkKind::Safe });
    for (int c : step.mines)
        marks.push_back({ c, MarkKind::Mine });
    setMarks(std::move(marks));
}

void MinesweeperView::clearHint()
{
    if (!m_marks.empty())
        setMarks({});
}

QRect MinesweeperView::marksRect() const
{
    QRectF area;
    for (const Mark& mark : m_marks)
        area |= cellRect(mark.cell);
    const qreal margin = cellSize() * 0.35;
    return area.adjusted(-margin, -margin, margin, margin).toAlignedRect();
}

void MinesweeperView::moveCursor(int dx, int dy)
{
    if (!m_game || m_paused || m_busy)
        return;
    const int old = m_cursor;
    if (m_cursor < 0) {
        m_cursor = m_hover;
        if (m_cursor < 0) {
            // The playable cell closest to the middle (a ring has none in the middle itself).
            double nearest = 1e9;
            for (int c = 0; c < m_game->cellCount(); ++c) {
                const double d = std::hypot(m_game->colOf(c) - m_game->cols() / 2, m_game->rowOf(c) - m_game->rows() / 2);
                if (m_game->isPlayable(c) && d < nearest) {
                    nearest = d;
                    m_cursor = c;
                }
            }
        }
    } else if (m_cursorVisible) {
        // Holes in the field are jumped over.
        int col = m_game->colOf(m_cursor) + dx;
        int row = m_game->rowOf(m_cursor) + dy;
        while (m_game->contains(col, row) && !m_game->isPlayable(m_game->index(col, row)) && (dx != 0 || dy != 0)) {
            col += dx;
            row += dy;
        }
        if (m_game->contains(col, row))
            m_cursor = m_game->index(col, row);
    }
    m_cursorVisible = true; // the first key press only shows the cursor
    const qreal margin = cellSize() * 0.2;
    updateCell(old, margin);
    updateCell(m_cursor, margin);
}

void MinesweeperView::hideCursor()
{
    if (!m_cursorVisible)
        return;
    m_cursorVisible = false;
    updateCell(m_cursor, cellSize() * 0.2);
}

// --- painting -----------------------------------------------------------------------------

void MinesweeperView::ensureCache()
{
    const qreal s = cellSize();
    const qreal dpr = devicePixelRatioF();
    auto canvas = [dpr](qreal w, qreal h) {
        QPixmap pm(QSize(int(std::ceil(w * dpr)), int(std::ceil(h * dpr))));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        return pm;
    };
    if (std::abs(s - m_cache.size) > 0.01 || std::abs(dpr - m_cache.dpr) > 0.001) {
        m_cache.size = s;
        m_cache.dpr = dpr;
        m_cache.panelFor = QSize();
        m_cache.risk.clear();
        const qreal gap = std::max(1.0, s * kGap);
        const QRectF body(gap / 2, gap / 2, s - gap, s - gap);
        const qreal radius = s * 0.16;
        const MinesweeperSkin& skin = minesweeperSkin(m_skin);
        auto tile = [&](const QColor& top, const QColor& bottom, bool raised, int variant = 0) {
            QPixmap pm = canvas(s, s);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            QLinearGradient g(body.topLeft(), body.bottomLeft());
            g.setColorAt(0, top);
            g.setColorAt(1, bottom);
            p.setPen(Qt::NoPen);
            p.setBrush(g);
            p.drawRoundedRect(body, radius, radius);
            if (raised) {
                paintTileDetail(p, body, m_skin, variant);
                p.setPen(QPen(skin.rim, std::max(1.0, s * 0.04)));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
                p.setPen(QPen(QColor(0, 0, 0, 70), std::max(1.0, s * 0.05)));
                p.drawLine(QPointF(body.left() + radius, body.bottom() - 0.5), QPointF(body.right() - radius, body.bottom() - 0.5));
            }
            return pm;
        };
        for (int parity = 0; parity < 2; ++parity)
            for (int v = 0; v < kVariants; ++v)
                m_cache.tile[parity][v] = tile(skin.tileTop[parity], skin.tileBottom[parity], true, v);
        m_cache.tilePressed = tile(theme::mix(skin.tileBottom[0], skin.open[0], 0.55), theme::mix(skin.tileBottom[0], skin.open[0], 0.35), false);
        {
            // Hover: a light sheen and an accent rim, blended over the tile.
            QPixmap pm = canvas(s, s);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            QLinearGradient g(body.topLeft(), body.bottomLeft());
            g.setColorAt(0, QColor(255, 255, 255, 52));
            g.setColorAt(1, QColor(255, 255, 255, 18));
            p.setPen(QPen(theme::withAlpha(theme::kAccent, 110), std::max(1.0, s * 0.045)));
            p.setBrush(g);
            p.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
            m_cache.tileHover = pm;
        }
        QFont numberFont = theme::font(10, QFont::Black);
        numberFont.setPixelSize(std::max(7, int(s * 0.6)));
        for (int n = 1; n <= 8; ++n) {
            QPixmap pm = canvas(s, s);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath path;
            path.addText(0, 0, numberFont, QString::number(n));
            const QRectF br = path.boundingRect();
            path.translate(s / 2 - br.center().x(), s / 2 - br.center().y());
            const QColor color = minesweeperNumberColor(n, m_skin);
            p.setPen(QPen(theme::withAlpha(color, 60), std::max(1.5, s * 0.13), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            p.setPen(Qt::NoPen);
            p.setBrush(color);
            p.drawPath(path);
            m_cache.numbers[n] = pm;
        }
        {
            QPixmap pm = canvas(s, s);
            QPainter p(&pm);
            paintFlag(p, QRectF(0, 0, s, s), 1.0, m_skin);
            m_cache.flag = pm;
        }
        {
            QPixmap pm = canvas(s, s);
            QPainter p(&pm);
            paintMine(p, QPointF(s / 2, s / 2), s * 0.34);
            m_cache.mine = pm;
        }
        {
            // A mine that went off while the game went on: scorched ground with its remains.
            QPixmap pm = canvas(s, s);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            QRadialGradient g(QPointF(s / 2, s / 2), s * 0.62);
            g.setColorAt(0.0, QColor(0x2A, 0x0C, 0x08));
            g.setColorAt(0.55, QColor(0x5C, 0x1D, 0x12));
            g.setColorAt(1.0, theme::mix(skin.open[0], QColor(0x5C, 0x1D, 0x12), 0.35));
            p.fillRect(QRectF(0, 0, s, s), g);
            paintMine(p, QPointF(s / 2, s / 2), s * 0.28, 0.85);
            m_cache.crater = pm;
        }
    }
    const QSize boardSize = boardRect().size().toSize();
    if (m_cache.panelFor != boardSize) {
        m_cache.panelFor = boardSize;
        renderPanel();
    }
}

// The frame behind the tiles: a rounded card, or the outline of a specially shaped field.
void MinesweeperView::renderPanel()
{
    const QSizeF board = boardRect().size();
    const qreal margin = kPanelPad + kShadowPad;
    const qreal dpr = devicePixelRatioF();
    const QSizeF full(board.width() + 2 * margin, board.height() + 2 * margin);
    QPixmap pm(QSize(int(std::ceil(full.width() * dpr)), int(std::ceil(full.height() * dpr))));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    const MinesweeperSkin& skin = minesweeperSkin(m_skin);
    m_cache.area = QRegion();
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    if (m_game->setup().shape.empty()) {
        const QRectF panel(kShadowPad, kShadowPad, board.width() + 2 * kPanelPad, board.height() + 2 * kPanelPad);
        theme::paintShadow(p, panel, 14, 16, 60);
        p.setPen(Qt::NoPen);
        p.setBrush(skin.panel);
        p.drawRoundedRect(panel, 14, 14);
        p.setPen(QPen(QColor(255, 255, 255, 14), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(panel.adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
        m_cache.panel = pm;
        return;
    }
    const qreal s = cellSize();
    auto paintCells = [&](QPainter& painter, qreal pad, const QColor& color) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (int c = 0; c < m_game->cellCount(); ++c) {
            if (!m_game->isPlayable(c))
                continue;
            const QRectF r(margin + m_game->colOf(c) * s, margin + m_game->rowOf(c) * s, s, s);
            painter.drawRoundedRect(r.adjusted(-pad, -pad, pad, pad), pad + 3, pad + 3);
        }
    };
    // A soft shadow of any outline: draw it tiny and let the smooth scaling blur it.
    const QSize tiny(std::max(4, int(full.width() / 9)), std::max(4, int(full.height() / 9)));
    QImage outline((full * 1.0).toSize(), QImage::Format_ARGB32_Premultiplied);
    outline.fill(Qt::transparent);
    {
        QPainter shape(&outline);
        paintCells(shape, kPanelPad, QColor(0, 0, 0));
    }
    const QImage blurred = outline.scaled(tiny, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                               .scaled(outline.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    p.setOpacity(0.5);
    p.drawImage(QPointF(0, 5), blurred);
    p.setOpacity(1.0);
    paintCells(p, kPanelPad, theme::mix(skin.panel, Qt::white, 0.07));
    paintCells(p, kPanelPad - 1.0, skin.panel);
    m_cache.panel = pm;
    for (int c = 0; c < m_game->cellCount(); ++c)
        if (m_game->isPlayable(c))
            m_cache.area |= QRectF(m_game->colOf(c) * s - kPanelPad, m_game->rowOf(c) * s - kPanelPad, s + 2 * kPanelPad, s + 2 * kPanelPad)
                                .toAlignedRect();
}

qreal MinesweeperView::hoverLevel(int cell, qint64 t) const
{
    const bool animate = anim() > 0;
    if (cell == m_hover)
        return animate ? clamp01((t - m_hoverAt) / qreal(kHoverInMs)) : 1.0;
    if (!animate)
        return 0.0;
    for (const auto& [c, at] : m_hoverTrail)
        if (c == cell)
            return 1.0 - clamp01((t - at) / qreal(kHoverOutMs));
    return 0.0;
}

void MinesweeperView::setHover(int cell)
{
    if (cell == m_hover)
        return;
    const qint64 t = now();
    if (m_hover >= 0) {
        // The tile we leave fades out from wherever its glow currently is.
        const qreal level = hoverLevel(m_hover, t);
        m_hoverTrail.erase(std::remove_if(m_hoverTrail.begin(), m_hoverTrail.end(), [this](const auto& e) { return e.first == m_hover; }),
                           m_hoverTrail.end());
        if (level > 0.0 && anim() > 0) {
            if (int(m_hoverTrail.size()) >= kMaxHoverTrail)
                m_hoverTrail.erase(m_hoverTrail.begin());
            m_hoverTrail.push_back({ m_hover, t - qint64((1.0 - level) * kHoverOutMs) });
        }
        updateHover(m_hover);
    }
    qreal start = 0.0;
    if (cell >= 0) {
        start = hoverLevel(cell, t); // re-entering a fading tile continues from its glow
        m_hoverTrail.erase(std::remove_if(m_hoverTrail.begin(), m_hoverTrail.end(), [cell](const auto& e) { return e.first == cell; }),
                           m_hoverTrail.end());
    }
    m_hover = cell;
    m_hoverAt = t - qint64(start * kHoverInMs);
    updateHover(cell);
    if (anim() > 0)
        startTicking();
}

void MinesweeperView::updateHover(int cell)
{
    // A number under the mouse also lights up its hidden neighbours.
    const bool number = m_game && cell >= 0 && cell < m_game->cellCount() && m_game->isRevealed(cell);
    updateCell(cell, number ? cellSize() + 2 : 2);
}

bool MinesweeperView::numberDone(int cell) const
{
    // A number whose mines are all flagged and whose other neighbours are all open: it has
    // nothing more to say, so it is drawn quieter to help the eye find the live edge.
    std::array<int, 8> nb {};
    const int n = m_game->neighbours(cell, nb);
    int flags = 0;
    for (int k = 0; k < n; ++k) {
        const int c = nb[size_t(k)];
        if (m_game->isFlagged(c))
            ++flags;
        else if (!m_game->isRevealed(c))
            return false;
    }
    return flags == m_game->adjacentMines(cell);
}

void MinesweeperView::paintEvent(QPaintEvent* event)
{
    QPainter p(this);
    if (!m_game)
        return;
    ensureCache();
    const MinesweeperSkin& skin = minesweeperSkin(m_skin);
    const qint64 t = now();
    const qreal f = anim();
    const qreal s = cellSize();
    const QRectF board = boardRect();
    const int cols = m_game->cols();
    const int rows = m_game->rows();
    const bool lost = m_game->state() == Minesweeper::State::Lost;
    const bool won = m_game->state() == Minesweeper::State::Won;
    const bool playing = !m_game->isOver() && m_interactive && !m_paused && !m_busy;
    const int exploded = m_game->explodedCell();

    // Camera shake right after a mine goes off.
    if (f > 0 && m_shakeAt >= 0) {
        const qreal k = (t - m_shakeAt) / (560.0 * std::max(0.6, f));
        if (k >= 0 && k < 1) {
            const qreal amp = s * 0.2 * m_shakePower * (1 - k) * (1 - k);
            p.translate(std::sin(k * 55.0) * amp, std::cos(k * 43.0) * amp * 0.7);
        }
    }
    p.drawPixmap(board.topLeft() - QPointF(kPanelPad + kShadowPad, kPanelPad + kShadowPad), m_cache.panel);

    const bool chordHighlight = playing && m_chordPress && m_pressed >= 0 && m_game->isRevealed(m_pressed);
    auto isBeside = [&](int c, int of) {
        return of >= 0 && c != of && std::abs(m_game->colOf(c) - m_game->colOf(of)) <= 1 && std::abs(m_game->rowOf(c) - m_game->rowOf(of)) <= 1;
    };
    // The number under the mouse lights up the hidden tiles it talks about.
    const bool numberHover = playing && !chordHighlight && m_hover >= 0 && m_game->isRevealed(m_hover) && m_game->adjacentMines(m_hover) > 0;
    const qreal numberHoverLevel = numberHover ? hoverLevel(m_hover, t) : 0.0;
    const bool intro = f > 0 && m_introAt >= 0;
    const qreal introStep = intro ? std::min(14.0, 460.0 / (cols + rows)) * f : 0.0;
    const bool chordFail = f > 0 && m_chordFailCell >= 0 && t - m_chordFailAt < kChordFailMs * f;
    const qreal chordFailK = chordFail ? (t - m_chordFailAt) / (kChordFailMs * f) : 1.0;
    const qreal lossDim = lost && m_lossAt >= 0 ? 0.26 * (f > 0 ? smoothStep((t - m_lossAt - 250) / (700.0 * f)) : 1.0) : 0.0;
    const qreal winWave = won && m_winAt >= 0 && f > 0 ? (t - m_winAt) / (kWinWaveMs * f) : -1.0;
    const bool showRisk = playing && !m_risks.empty();

    const QRectF dirty = QRectF(event->rect()).adjusted(-s, -s, s, s);
    const int cells = m_game->cellCount();
    for (int c = 0; c < cells; ++c) {
        if (!m_game->isPlayable(c))
            continue;
        const int col = c % cols;
        const int row = c / cols;
        const QRectF r(board.left() + col * s, board.top() + row * s, s, s);
        if (!dirty.intersects(r))
            continue;
        const int parity = (col + row) & 1;
        const bool blown = !m_paused && m_game->isBlown(c);
        const bool revealed = !m_paused && (m_game->isRevealed(c) || blown);
        const bool mine = m_game->isMine(c);
        const bool flagged = !m_paused && !revealed && m_game->isFlagged(c);

        qreal open = revealed ? 1.0 : 0.0;
        if (revealed && f > 0 && m_revealAt[size_t(c)] >= 0) {
            const qint64 start = m_revealAt[size_t(c)];
            open = t < start ? 0.0 : clamp01((t - start) / (kRevealMs * f));
        }
        const bool showMine = !m_paused && lost && mine && !blown && !m_game->isFlagged(c) && (c == exploded || !m_minesHidden);
        qreal mineT = 0.0;
        if (showMine) {
            const qint64 start = m_mineAt[size_t(c)];
            mineT = (c == exploded || start < 0 || f <= 0) ? 1.0 : (t < start ? 0.0 : clamp01((t - start) / (200.0 * f)));
        }
        const qreal uncovered = std::max(open, mineT);

        // Open ground (a faint checkerboard gives the field depth).
        if (uncovered > 0.0) {
            if (uncovered < 1.0)
                p.setOpacity(uncovered);
            if (blown) {
                p.drawPixmap(r.topLeft(), m_cache.crater);
            } else if (c == exploded) {
                QRadialGradient g(r.center(), s * 0.8);
                g.setColorAt(0, QColor(0xF9, 0x73, 0x16));
                g.setColorAt(0.55, QColor(0xB9, 0x1C, 0x1C));
                g.setColorAt(1, QColor(0x7F, 0x1D, 0x1D));
                p.fillRect(r, g);
            } else {
                p.fillRect(r, skin.open[parity]);
            }
            if (uncovered < 1.0)
                p.setOpacity(1.0);
        }

        // Raised tile: flies in with the intro, pops and shrinks away when opened.
        if (uncovered < 1.0) {
            qreal introK = 1.0;
            if (intro) {
                const qint64 start = m_introAt + qint64((col + row) * introStep);
                introK = t < start ? 0.0 : clamp01((t - start) / (kIntroMs * f));
            }
            const bool pressed = playing && !flagged && ((c == m_pressed && !m_chordPress) || (chordHighlight && isBeside(c, m_pressed)));
            const QPixmap& tile = pressed ? m_cache.tilePressed : m_cache.tile[parity][tileVariant(c)];
            if (introK > 0.0) {
                const qreal dim = (!showMine && !revealed) ? lossDim : 0.0;
                if (uncovered <= 0.0 && introK >= 1.0 && !pressed) {
                    if (dim > 0.0)
                        p.setOpacity(1.0 - dim);
                    p.drawPixmap(r.topLeft(), tile);
                    if (dim > 0.0)
                        p.setOpacity(1.0);
                } else {
                    qreal scale = 1.0;
                    qreal opacity = 1.0 - dim;
                    qreal lift = 0.0;
                    if (uncovered > 0.0) {
                        const qreal a = uncovered;
                        if (a < 0.22) {
                            scale = 1.0 + 0.1 * (a / 0.22);
                            lift = -s * 0.06 * (a / 0.22);
                        } else {
                            const qreal b = (a - 0.22) / 0.78;
                            scale = 1.1 - 0.75 * b * b;
                            opacity *= 1.0 - b;
                            lift = -s * 0.06 * (1.0 - b);
                        }
                    }
                    if (introK < 1.0) {
                        scale *= 0.5 + 0.5 * easeOutBack(introK);
                        opacity *= std::min(1.0, introK * 1.6);
                    }
                    if (pressed)
                        scale *= 0.93;
                    p.save();
                    p.setRenderHint(QPainter::SmoothPixmapTransform);
                    p.setOpacity(opacity);
                    p.translate(r.center() + QPointF(0, lift));
                    p.scale(scale, scale);
                    p.translate(-r.center());
                    p.drawPixmap(r.topLeft(), tile);
                    p.restore();
                }
                if (!pressed && uncovered <= 0.0 && introK >= 1.0 && playing) {
                    if (showRisk && !flagged && m_risks[size_t(c)] >= 0.0f)
                        p.drawPixmap(r.topLeft(), riskTile(m_risks[size_t(c)]));
                    qreal h = hoverLevel(c, t);
                    if (numberHoverLevel > 0.0 && !flagged && isBeside(c, m_hover))
                        h = std::max(h, 0.75 * numberHoverLevel);
                    if (h > 0.0) {
                        p.setOpacity(h);
                        p.drawPixmap(r.topLeft(), m_cache.tileHover);
                        p.setOpacity(1.0);
                    }
                }
                // Chord that could not fire: the hidden neighbours blush red for a moment.
                if (chordFail && !flagged && isBeside(c, m_chordFailCell)) {
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(248, 113, 113, int(120 * (1.0 - chordFailK))));
                    p.drawRoundedRect(r.adjusted(s * kGap / 2, s * kGap / 2, -s * kGap / 2, -s * kGap / 2), s * 0.16, s * 0.16);
                    p.setRenderHint(QPainter::Antialiasing, false);
                }
            }
        }

        // Light sweeping over freshly opened ground.
        if (open > 0.0 && open < 1.0)
            p.fillRect(r, blown ? QColor(255, 180, 110, int(170 * (1.0 - open))) : QColor(170, 215, 255, int(70 * (1.0 - open) * (1.0 - open))));

        // Number.
        if (revealed && !mine && open > 0.0) {
            const int n = m_game->adjacentMines(c);
            if (n > 0) {
                qreal alpha = playing && numberDone(c) ? 0.55 : 1.0;
                qreal scale = 1.0;
                QPointF shift;
                if (open < 1.0) {
                    scale = 0.4 + 0.6 * easeOutBack(clamp01((open - 0.15) / 0.85));
                    alpha *= clamp01(open * 2.0);
                }
                if (winWave >= 0.0) {
                    const qreal phase = winWave - (col + row) / qreal(cols + rows);
                    if (phase > 0.0 && phase < 0.35) {
                        const qreal hop = std::sin(phase / 0.35 * M_PI);
                        shift.ry() -= s * 0.14 * hop;
                        scale *= 1.0 + 0.12 * hop;
                    }
                }
                if (chordFail && c == m_chordFailCell)
                    shift.rx() += std::sin(chordFailK * 30.0) * s * 0.08 * (1.0 - chordFailK);
                if (scale == 1.0 && shift.isNull()) {
                    if (alpha < 1.0)
                        p.setOpacity(alpha);
                    p.drawPixmap(r.topLeft(), m_cache.numbers[n]);
                    if (alpha < 1.0)
                        p.setOpacity(1.0);
                } else {
                    p.save();
                    p.setRenderHint(QPainter::SmoothPixmapTransform);
                    p.setOpacity(alpha);
                    p.translate(r.center() + shift);
                    p.scale(scale, scale);
                    p.translate(-r.center());
                    p.drawPixmap(r.topLeft(), m_cache.numbers[n]);
                    p.restore();
                }
            }
        }

        // Mine (after a loss).
        if (showMine && mineT > 0.0) {
            if (mineT >= 1.0) {
                p.drawPixmap(r.topLeft(), m_cache.mine);
            } else {
                const qreal k = easeOutBack(mineT);
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.setOpacity(mineT);
                p.translate(r.center());
                p.scale(k, k);
                p.translate(-r.center());
                p.drawPixmap(r.topLeft(), m_cache.mine);
                p.restore();
            }
        }

        // Flag: drops in, squashes on landing and sways; lifts off when removed.
        if (flagged) {
            qreal u = 1.0;
            bool visible = true;
            const qint64 start = m_flagAt[size_t(c)];
            if (f > 0 && start >= 0) {
                if (t < start)
                    visible = false; // a win flag that the wave has not reached yet
                else
                    u = clamp01((t - start) / (kFlagMs * f));
            }
            if (visible && u >= 1.0) {
                p.drawPixmap(r.topLeft(), m_cache.flag);
            } else if (visible) {
                const QPointF base(r.center().x(), r.bottom() - s * 0.2);
                qreal fall = 0.0;
                qreal squash = 0.0;
                qreal sway = 0.0;
                qreal opacity = 1.0;
                if (u < 0.4) {
                    const qreal k = u / 0.4;
                    fall = -s * 0.6 * (1.0 - k * k);
                    opacity = std::min(1.0, u / 0.12);
                } else {
                    const qreal k = (u - 0.4) / 0.6;
                    if (k < 0.33)
                        squash = std::sin(k / 0.33 * M_PI);
                    sway = 11.0 * std::sin(k * 3.0 * M_PI) * (1.0 - k);
                }
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.setOpacity(opacity);
                p.translate(base + QPointF(0, fall));
                p.rotate(sway);
                p.scale(1.0 + 0.1 * squash, 1.0 - 0.18 * squash);
                p.translate(-base);
                p.drawPixmap(r.topLeft(), m_cache.flag);
                p.restore();
            }
            if (lost && !mine && !m_minesHidden) {
                // A flag on a safe tile: crossed out.
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(QColor(0xF8, 0x71, 0x71), std::max(1.5, s * 0.08), Qt::SolidLine, Qt::RoundCap));
                p.drawLine(r.topLeft() + QPointF(s * 0.25, s * 0.25), r.bottomRight() - QPointF(s * 0.25, s * 0.25));
                p.drawLine(r.topRight() + QPointF(-s * 0.25, s * 0.25), r.bottomLeft() + QPointF(s * 0.25, -s * 0.25));
                p.setRenderHint(QPainter::Antialiasing, false);
            }
        } else if (!revealed && !m_paused && f > 0 && m_unflagAt[size_t(c)] >= 0) {
            const qreal u = (t - m_unflagAt[size_t(c)]) / (kUnflagMs * f);
            if (u >= 0.0 && u < 1.0) {
                const qreal k = easeOutCubic(u);
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.setOpacity(1.0 - u);
                p.translate(r.center() - QPointF(0, s * 0.4 * k));
                p.rotate(-14.0 * k);
                p.scale(1.0 - 0.3 * k, 1.0 - 0.3 * k);
                p.translate(-r.center());
                p.drawPixmap(r.topLeft(), m_cache.flag);
                p.restore();
            }
        }

        // Victory: a soft green wave sweeps across the field.
        if (winWave >= 0.0) {
            const qreal phase = winWave - (col + row) / qreal(cols + rows);
            if (phase > 0.0 && phase < 0.6) {
                QColor glow = theme::kSuccess;
                glow.setAlpha(int((revealed ? 70 : 140) * std::sin(phase / 0.6 * M_PI)));
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(Qt::NoPen);
                p.setBrush(glow);
                p.drawRoundedRect(r.adjusted(s * kGap, s * kGap, -s * kGap, -s * kGap), s * 0.16, s * 0.16);
                p.setRenderHint(QPainter::Antialiasing, false);
            }
        }
    }

    p.setRenderHint(QPainter::Antialiasing);

    if (!m_marks.empty() && !m_paused && !m_busy)
        paintMarks(p, t);

    // Keyboard cursor.
    if (cursorVisible() && m_cursor < cells && !m_paused && !m_busy && !m_game->isOver()) {
        const QRectF r = cellRect(m_cursor).adjusted(1, 1, -1, -1);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(theme::withAlpha(theme::kAccent, 70), std::max(3.0, s * 0.16)));
        p.drawRoundedRect(r, s * 0.18, s * 0.18);
        p.setPen(QPen(theme::kAccent, std::max(1.6, s * 0.06)));
        p.drawRoundedRect(r, s * 0.18, s * 0.18);
    }

    // Everything below stays inside the frame of the field.
    const QRectF panel = board.adjusted(-kPanelPad, -kPanelPad, kPanelPad, kPanelPad);
    const bool shaped = !m_cache.area.isEmpty();
    p.save();
    if (shaped) {
        p.setClipRegion(m_cache.area.translated(board.topLeft().toPoint()), Qt::IntersectClip);
    } else if (!m_rings.empty()) {
        QPainterPath clip;
        clip.addRoundedRect(panel, 14, 14);
        p.setClipPath(clip, Qt::IntersectClip);
    }
    const qreal corner = shaped ? 0.0 : 14.0;

    // Explosion: flash, then a red vignette that settles over the field.
    if (lost && m_lossAt >= 0) {
        const qreal k = f > 0 ? (t - m_lossAt) / (1000.0 * f) : 1.0;
        const qreal flash = f > 0 ? std::max(0.0, 1.0 - (t - m_lossAt) / (220.0 * f)) : 0.0;
        if (flash > 0.0) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 226, 196, int(100 * flash * flash)));
            p.drawRoundedRect(panel, corner, corner);
        }
        const qreal vignette = k < 0.15 ? k / 0.15 : 1.0 - 0.6 * smoothStep((k - 0.15) / 0.85);
        QRadialGradient g(panel.center(), std::hypot(panel.width(), panel.height()) * 0.55);
        g.setColorAt(0.5, QColor(220, 38, 38, 0));
        g.setColorAt(1.0, QColor(220, 38, 38, int(135 * std::clamp(vignette, 0.0, 1.0))));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawRoundedRect(panel, corner, corner);
    }

    // Shock waves and firework flashes.
    for (const Ring& ring : m_rings) {
        if (t < ring.start)
            continue;
        const qreal k = clamp01((t - ring.start) / qreal(ring.ms));
        const qreal radius = ring.r0 + (ring.r1 - ring.r0) * easeOutCubic(k);
        QColor color = ring.color;
        color.setAlphaF(color.alphaF() * (1.0 - k) * 0.85);
        p.setPen(QPen(color, std::max(0.5, ring.width * (1.0 - 0.7 * k))));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(ring.centre, radius, radius);
    }
    // Pause and preparation covers: the field is hidden, so the clock cannot be beaten by thinking paused.
    if (m_paused || m_busy) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(6, 10, 22, m_paused ? 205 : 150));
        p.drawRoundedRect(panel, corner, corner);
    }
    p.restore();

    paintParticles(p);

    if (m_paused) {
        const int split = m_pauseText.indexOf(QLatin1Char('\n'));
        paintCover(p, split < 0 ? m_pauseText : m_pauseText.left(split), split < 0 ? QString() : m_pauseText.mid(split + 1));
    } else if (m_busy) {
        paintCover(p, m_busyText, QString());
    }
}

// A card in the middle of the covered field: paused, or a new field is being laid.
void MinesweeperView::paintCover(QPainter& p, const QString& title, const QString& detail)
{
    const QRectF board = boardRect();
    const qreal w = std::min(width() - 24.0, 380.0);
    const qreal h = detail.isEmpty() ? 128 : 156;
    const QRectF card(board.center().x() - w / 2, board.center().y() - h / 2, w, h);
    p.setBrush(QColor(0x17, 0x1F, 0x3A, 240));
    p.setPen(QPen(QColor(255, 255, 255, 22), 1));
    p.drawRoundedRect(card, 16, 16);
    const QRectF iconRect(card.center().x() - 22, card.top() + 20, 44, 44);
    if (m_busy) {
        // A mine field in the making: dots light up one after another around a circle.
        const qreal turn = anim() > 0 ? (now() - m_busyAt) / 900.0 : 0.0;
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * M_PI / 4 - M_PI / 2;
            const qreal lag = std::fmod(turn - i / 8.0 + 8.0, 1.0);
            p.setBrush(theme::withAlpha(theme::kAccent, int(255 - 200 * lag)));
            p.drawEllipse(iconRect.center() + QPointF(std::cos(a), std::sin(a)) * 17.0, 3.6, 3.6);
        }
    } else {
        p.setPen(Qt::NoPen);
        p.setBrush(theme::withAlpha(theme::kAccent, 40));
        p.drawEllipse(iconRect.adjusted(-6, -6, 6, 6));
        icons::paint(p, icons::Icon::Pause, iconRect.adjusted(8, 8, -8, -8), theme::kAccent);
    }
    p.setPen(theme::kText);
    p.setFont(theme::font(13, QFont::Bold));
    p.drawText(QRectF(card.left() + 16, iconRect.bottom() + 10, card.width() - 32, 28), Qt::AlignCenter, title);
    if (detail.isEmpty())
        return;
    p.setPen(theme::kTextDim);
    p.setFont(theme::font(9.5));
    p.drawText(QRectF(card.left() + 16, iconRect.bottom() + 40, card.width() - 32, card.bottom() - iconRect.bottom() - 46),
               Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, detail);
}

// How dangerous a hidden tile is: green is proven safe, red is proven to be a mine.
const QPixmap& MinesweeperView::riskTile(float risk)
{
    const bool safe = risk <= 0.0005f;
    const bool certain = risk >= 0.9995f;
    const int percent = safe ? 0 : (certain ? 100 : std::clamp(int(std::lround(risk * 100.0f)), 1, 99));
    m_cache.risk.resize(101);
    QPixmap& pm = m_cache.risk[size_t(percent)];
    if (!pm.isNull())
        return pm;
    const qreal s = m_cache.size;
    pm = QPixmap(QSize(int(std::ceil(s * m_cache.dpr)), int(std::ceil(s * m_cache.dpr))));
    pm.setDevicePixelRatio(m_cache.dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor good(0x10, 0xB9, 0x81);
    const QColor doubt(0xF5, 0x9E, 0x0B);
    const QColor bad(0xDC, 0x26, 0x26);
    const QColor hue = percent < 35 ? theme::mix(good, doubt, percent / 35.0) : theme::mix(doubt, bad, (percent - 35) / 50.0);
    const QRectF r(0, 0, s, s);
    const qreal inset = std::max(0.8, s * 0.06);
    p.setPen(Qt::NoPen);
    p.setBrush(theme::withAlpha(hue, safe || certain ? 235 : 190));
    p.drawRoundedRect(r.adjusted(inset, inset, -inset, -inset), s * 0.16, s * 0.16);
    QFont f = theme::font(10, QFont::Bold);
    f.setPixelSize(std::max(7, int(s * (s >= 30 ? 0.34 : 0.42))));
    p.setFont(f);
    p.setPen(QColor(255, 255, 255, 240));
    const QString text = QString::number(percent);
    p.drawText(r, Qt::AlignCenter, s >= 30 ? text + QLatin1Char('%') : text);
    return pm;
}

// A hint: the numbers to look at get an amber frame, safe tiles pulse green, mines red.
void MinesweeperView::paintMarks(QPainter& p, qint64 t)
{
    static const QColor kColors[5] = { theme::kSuccess, theme::kDanger, theme::kWarning, QColor(0xFB, 0xBF, 0x24), QColor(0xFB, 0xBF, 0x24) };
    const qreal s = cellSize();
    const qreal pulse = anim() > 0 ? 0.5 + 0.5 * std::sin((t - m_hintAt) / 190.0) : 0.8;
    const bool single = m_marks.size() == 1;
    for (const Mark& mark : m_marks) {
        const QRectF r = cellRect(mark.cell);
        const QColor color = kColors[size_t(mark.kind)];
        if (single && mark.kind != MarkKind::Source) {
            glowRing(p, r.center(), s * (0.48 + 0.06 * pulse), color, 0.6 + 0.4 * pulse);
            continue;
        }
        const qreal inset = std::max(1.0, s * 0.05);
        const QRectF body = r.adjusted(inset, inset, -inset, -inset);
        if (mark.kind == MarkKind::Source) {
            p.setBrush(theme::withAlpha(color, 34));
            p.setPen(QPen(theme::withAlpha(color, 235), std::max(1.6, s * 0.07)));
            p.drawRoundedRect(body, s * 0.18, s * 0.18);
            continue;
        }
        p.setBrush(theme::withAlpha(color, int(80 + 70 * pulse)));
        p.setPen(QPen(theme::withAlpha(color, 240), std::max(1.6, s * 0.06)));
        p.drawRoundedRect(body, s * 0.18, s * 0.18);
        const qreal icon = s * 0.46;
        const QRectF at(r.center().x() - icon / 2, r.center().y() - icon / 2, icon, icon);
        if (mark.kind == MarkKind::Mine)
            paintMine(p, r.center(), s * 0.24, 0.9);
        else if (mark.kind == MarkKind::Safe)
            icons::paint(p, icons::Icon::Check, at, QColor(255, 255, 255, 235), 1.35);
        else
            icons::paint(p, icons::Icon::Close, at, QColor(255, 255, 255, 235), 1.35);
    }
}

void MinesweeperView::paintParticles(QPainter& p)
{
    if (m_particles.empty())
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    for (const Particle& q : m_particles) {
        if (q.age < 0.0f)
            continue;
        const float k = std::clamp(q.age / q.life, 0.0f, 1.0f);
        QColor color = QColor::fromRgba(q.color);
        switch (q.kind) {
        case Kind::Shard: {
            color.setAlphaF(color.alphaF() * (1.0f - k * k));
            const float h = q.size * 0.5f;
            const float cs = std::cos(q.rot) * h;
            const float sn = std::sin(q.rot) * h;
            const QPointF pts[4] = {
                { q.x - cs + sn, q.y - sn - cs },
                { q.x + cs + sn, q.y + sn - cs },
                { q.x + cs - sn, q.y + sn + cs },
                { q.x - cs - sn, q.y - sn + cs },
            };
            p.setBrush(color);
            p.drawConvexPolygon(pts, 4);
            break;
        }
        case Kind::Spark: {
            color.setAlphaF(color.alphaF() * (1.0f - k));
            p.setPen(QPen(color, q.size * (1.0f - 0.5f * k), Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(q.x, q.y), QPointF(q.x - q.vx * 0.035f, q.y - q.vy * 0.035f));
            p.setPen(Qt::NoPen);
            break;
        }
        case Kind::Dust:
        case Kind::Smoke: {
            const float fadeIn = q.kind == Kind::Smoke ? std::min(1.0f, k * 6.0f) : 1.0f;
            color.setAlphaF(color.alphaF() * (1.0f - k) * fadeIn);
            const float radius = q.size * (0.6f + 1.4f * k);
            p.setBrush(color);
            p.drawEllipse(QPointF(q.x, q.y), radius, radius);
            break;
        }
        case Kind::Star: {
            const float twinkle = std::sin(float(M_PI) * k);
            const float outer = q.size * twinkle;
            const float inner = outer * 0.28f;
            QPointF pts[8];
            for (int i = 0; i < 8; ++i) {
                const float a = q.rot + float(i) * float(M_PI) / 4.0f;
                const float radius = i % 2 == 0 ? outer : inner;
                pts[i] = QPointF(q.x + std::cos(a) * radius, q.y + std::sin(a) * radius);
            }
            color.setAlphaF(color.alphaF() * twinkle);
            p.setBrush(color);
            p.drawPolygon(pts, 8);
            break;
        }
        }
    }
    p.restore();
}

// --- input -----------------------------------------------------------------------------------

void MinesweeperView::mousePressEvent(QMouseEvent* event)
{
    if (m_paused) {
        if (event->button() == Qt::LeftButton)
            emit resumeRequested();
        return;
    }
    if (!m_game || !m_interactive || m_busy || m_game->isOver())
        return;
    const int cell = cellAt(event->position());
    if (cell < 0)
        return;
    hideCursor();
    m_longPressFired = false;
    const Qt::MouseButtons both = Qt::LeftButton | Qt::RightButton;
    if ((event->buttons() & both) == both || event->button() == Qt::MiddleButton) {
        m_chordPress = true;
        m_pressed = cell;
        m_longPress->stop();
        update();
        return;
    }
    if (event->button() == Qt::RightButton) {
        if (m_game->isRevealed(cell)) {
            m_chordPress = true; // right-click on a number opens its neighbours on release
            m_pressed = cell;
            update();
        } else {
            emit flagRequested(cell);
        }
        return;
    }
    if (event->button() == Qt::LeftButton) {
        m_pressed = cell;
        m_chordPress = m_game->isRevealed(cell);
        if (!m_game->isRevealed(cell) && !m_flagMode)
            m_longPress->start();
        update();
    }
}

void MinesweeperView::mouseMoveEvent(QMouseEvent* event)
{
    const int cell = m_paused ? -1 : cellAt(event->position());
    if (cell >= 0 && m_cursorVisible)
        hideCursor();
    setHover(cell);
    if (m_pressed >= 0 && cell != m_pressed && (event->buttons() & (Qt::LeftButton | Qt::RightButton | Qt::MiddleButton))) {
        m_longPress->stop();
        if (cell >= 0) {
            m_pressed = cell;
            if (!m_chordPress)
                m_chordPress = m_game && m_game->isRevealed(cell);
        }
        update();
    }
}

void MinesweeperView::mouseReleaseEvent(QMouseEvent* event)
{
    m_longPress->stop();
    if (!m_game || m_pressed < 0 || m_paused) {
        m_pressed = -1;
        m_chordPress = false;
        return;
    }
    const int cell = cellAt(event->position());
    const int pressed = m_pressed;
    const bool chord = m_chordPress;
    const bool stillHeld = (event->buttons() & (Qt::LeftButton | Qt::RightButton)) != 0;
    if (stillHeld && chord)
        return; // wait for the second button of a two-button chord
    m_pressed = -1;
    m_chordPress = false;
    update();
    if (m_longPressFired || cell != pressed || m_game->isOver()) {
        m_longPressFired = false;
        return;
    }
    if (m_game->isRevealed(cell)) {
        if (chord)
            emit chordRequested(cell);
        return;
    }
    if (event->button() == Qt::LeftButton) {
        if (m_flagMode)
            emit flagRequested(cell);
        else if (!m_game->isFlagged(cell))
            emit revealRequested(cell);
    }
}

void MinesweeperView::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    setHover(-1);
}

void MinesweeperView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    for (Dirty& area : m_dirty)
        area.rect = QRect(); // the tiles are somewhere else now
    m_particles.clear();     // positions are in widget pixels; just drop the debris
    m_particleBounds = QRect();
    m_rings.clear();
}

void MinesweeperView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::DevicePixelRatioChange || event->type() == QEvent::ScreenChangeInternal)
        m_cache.size = 0; // re-render the cached tiles for the new screen
}

} // namespace plota
