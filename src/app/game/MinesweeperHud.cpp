#include "MinesweeperHud.h"

#include "AppContext.h"
#include "Icons.h"
#include "Theme.h"

#include <QPainter>
#include <QVariantAnimation>

#include <algorithm>
#include <cmath>

namespace plota {

MinesweeperHud::MinesweeperHud(QWidget* parent)
    : QWidget(parent)
    , m_progressAnim(new QVariantAnimation(this))
    , m_heartAnim(new QVariantAnimation(this))
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(54);
    m_progressAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_progressAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_shownProgress = v.toReal();
        update(0, height() - 10, width(), 10);
    });
    m_heartAnim->setStartValue(0.0);
    m_heartAnim->setEndValue(1.0);
    connect(m_heartAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_heartFx = v.toReal();
        update();
    });
}

void MinesweeperHud::setState(const State& state)
{
    const qreal speed = isVisible() ? app().animationFactor() : 0.0;
    if (state.livesLeft < m_state.livesLeft && state.lives == m_state.lives && speed > 0) {
        m_heartAnim->stop();
        m_heartAnim->setDuration(int(700 * speed));
        m_heartAnim->start();
    }
    if (std::abs(state.progress - m_state.progress) > 1e-6) {
        m_progressAnim->stop();
        if (speed > 0 && state.progress > m_state.progress) {
            m_progressAnim->setDuration(int(320 * speed));
            m_progressAnim->setStartValue(m_shownProgress);
            m_progressAnim->setEndValue(state.progress);
            m_progressAnim->start();
        } else {
            m_shownProgress = state.progress;
        }
    }
    m_state = state;
    update();
}

void MinesweeperHud::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool rtl = isRightToLeft();
    const qreal h = 38;
    // Positions are measured from the leading edge and mirrored for right-to-left layouts.
    auto place = [&](qreal x, qreal w) { return QRectF(rtl ? width() - x - w : x, 0, w, h); };
    auto pill = [&](const QRectF& r, const QColor& color, int fill = 34) {
        p.setPen(QPen(theme::withAlpha(color, 88), 1));
        p.setBrush(theme::withAlpha(color, fill));
        p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), h / 2, h / 2);
    };
    const QFont bold = theme::font(11.5, QFont::Bold);
    const QFontMetricsF fm(bold);
    // Icon and number inside a pill; the number never mirrors its digits.
    auto labelled = [&](const QRectF& r, icons::Icon icon, const QColor& color, const QString& text) {
        const qreal ix = rtl ? r.right() - 14 - 17 : r.left() + 14;
        icons::paint(p, icon, QRectF(ix, r.center().y() - 8.5, 17, 17), color.lighter(120), 1.1);
        const QRectF tr = rtl ? QRectF(r.left() + 12, r.top(), r.width() - 48, h) : QRectF(r.left() + 36, r.top(), r.width() - 48, h);
        p.setFont(bold);
        p.setPen(color.lighter(135));
        p.drawText(tr, Qt::AlignCenter, text);
    };

    const QColor rose(0xF4, 0x3F, 0x5E);
    qreal lead = 0;
    const QString mines = QString::number(m_state.minesLeft);
    const qreal minesW = std::max(78.0, fm.horizontalAdvance(mines) + 58);
    const QRectF minesRect = place(lead, minesW);
    pill(minesRect, rose);
    labelled(minesRect, icons::Icon::Flag, rose, mines);
    lead += minesW + 8;

    if (m_state.lives > 1) {
        const qreal step = 23;
        const qreal w = m_state.lives * step + 20;
        const QRectF r = place(lead, w);
        pill(r, rose, 16);
        for (int i = 0; i < m_state.lives; ++i) {
            const int slot = rtl ? m_state.lives - 1 - i : i;
            const QPointF c(r.left() + 10 + step * (slot + 0.5), r.center().y() + 0.5);
            const bool alive = i < m_state.livesLeft;
            const bool breaking = i == m_state.livesLeft && m_heartFx < 1.0;
            const QRectF at(c.x() - 8.5, c.y() - 8.5, 17, 17);
            icons::paint(p, icons::Icon::Heart, at, alive ? rose : QColor(255, 255, 255, 38));
            if (breaking) {
                const qreal grow = 1.0 + 1.1 * m_heartFx;
                p.save();
                p.translate(c);
                p.scale(grow, grow);
                p.translate(-c);
                p.setOpacity(1.0 - m_heartFx);
                icons::paint(p, icons::Icon::Heart, at, QColor(0xFB, 0x71, 0x85));
                p.restore();
            }
        }
        lead += w + 8;
    }

    qreal trail = 0;
    const qreal timeW = std::max(98.0, fm.horizontalAdvance(m_state.time) + 60);
    const QRectF timeRect = place(width() - timeW, timeW);
    pill(timeRect, theme::kAccent);
    labelled(timeRect, icons::Icon::Clock, theme::kAccent, m_state.time);
    trail += timeW + 8;
    if (!m_state.par.isEmpty()) {
        const QColor gold = m_state.parMissed ? theme::kTextMuted : theme::kWarning;
        const qreal w = std::max(88.0, fm.horizontalAdvance(m_state.par) + 58);
        const QRectF r = place(width() - trail - w, w);
        pill(r, gold, 24);
        labelled(r, icons::Icon::Star, gold, m_state.par);
        trail += w + 8;
    }

    // The status fills the space in between.
    const QRectF status = place(lead, std::max(0.0, width() - lead - trail));
    if (status.width() > 70 && !m_state.status.isEmpty()) {
        const QColor accent = m_state.accent.isValid() ? m_state.accent : theme::kAccent;
        const QFont f = theme::font(10.5, QFont::DemiBold);
        const QFontMetricsF sm(f);
        const qreal w = std::min(status.width(), sm.horizontalAdvance(m_state.status) + 40);
        const QRectF r(status.center().x() - w / 2, 0, w, h);
        pill(r, accent, 26);
        p.setFont(f);
        p.setPen(accent.lighter(130));
        p.drawText(r.adjusted(14, 0, -14, 0), Qt::AlignCenter, sm.elidedText(m_state.status, Qt::ElideRight, w - 28));
    }

    // Progress.
    const QRectF track(0, height() - 7, width(), 5);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 18));
    p.drawRoundedRect(track, 2.5, 2.5);
    const qreal w = track.width() * std::clamp(m_shownProgress, 0.0, 1.0);
    if (w > 3) {
        const QRectF bar(rtl ? track.right() - w : track.left(), track.top(), w, track.height());
        QLinearGradient g(track.topLeft(), track.topRight());
        g.setColorAt(rtl ? 1 : 0, theme::kAccent);
        g.setColorAt(rtl ? 0 : 1, theme::kSuccess);
        p.setBrush(g);
        p.drawRoundedRect(bar, 2.5, 2.5);
    }
}

} // namespace plota
