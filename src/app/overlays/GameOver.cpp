#include "GameOver.h"

#include "AppContext.h"
#include "Icons.h"
#include "Theme.h"
#include "widgets/Controls.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QElapsedTimer>
#include <QRegion>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <memory>

namespace plota {

GameOverOverlay::GameOverOverlay(QWidget* host, const GameOverInfo& info)
    : Overlay(host, 460)
{
    setDismissible(false);
    auto* layout = body();
    layout->setSpacing(10);

    auto* title = new QLabel(info.title);
    title->setAlignment(Qt::AlignCenter);
    title->setFont(theme::font(26, QFont::Black));
    title->setStyleSheet(QStringLiteral("color: %1;").arg(info.accent.name()));
    layout->addWidget(title);
    auto* subtitle = makeLabel(info.subtitle, QStringLiteral("dim"));
    subtitle->setAlignment(Qt::AlignCenter);
    subtitle->setWordWrap(true);
    layout->addWidget(subtitle);
    layout->addSpacing(6);

    auto* stats = new QHBoxLayout;
    stats->setSpacing(10);
    auto addStat = [&](const QString& caption, const QString& value, const QColor& color = QColor()) {
        auto* tile = new StatTile(caption);
        tile->setValue(value, color);
        stats->addWidget(tile);
    };
    if (!info.stats.isEmpty()) {
        for (const GameOverStat& s : info.stats)
            addStat(s.caption, s.value, s.color);
    } else {
        addStat(tr("Moves"), QString::number(info.moves));
        addStat(tr("Duration"), QStringLiteral("%1:%2").arg(info.durationSec / 60).arg(info.durationSec % 60, 2, 10, QLatin1Char('0')));
        if (info.rated)
            addStat(tr("Rating"), (info.ratingDelta >= 0 ? QStringLiteral("+%1") : QStringLiteral("%1")).arg(info.ratingDelta),
                    info.ratingDelta >= 0 ? theme::kSuccess : theme::kDanger);
        else
            addStat(tr("Rating"), tr("Unrated"), theme::kTextMuted);
    }
    layout->addLayout(stats);
    layout->addSpacing(8);

    auto* primary = makeButton(info.primaryText, QStringLiteral("primary"), icons::Icon::Restart, true);
    auto* reviewBtn = makeButton(tr("Review game"), QString(), icons::Icon::Play, true);
    auto* leaveBtn = makeButton(info.leaveText, QStringLiteral("ghost"));
    layout->addWidget(primary);
    auto* row = new QHBoxLayout;
    row->addWidget(reviewBtn, 1);
    row->addWidget(leaveBtn, 1);
    reviewBtn->setVisible(info.showReview);
    layout->addLayout(row);

    connect(primary, &QPushButton::clicked, this, [this] {
        dismiss(1);
        emit playAgain();
    });
    connect(reviewBtn, &QPushButton::clicked, this, [this] {
        dismiss(2);
        emit review();
    });
    connect(leaveBtn, &QPushButton::clicked, this, [this] {
        dismiss(3);
        emit leave();
    });
}

// ---------------------------------------------------------------------------

Confetti::Confetti(QWidget* host)
    : QWidget(host)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setGeometry(host->rect());
    auto* rng = QRandomGenerator::global();
    const QColor colors[] = { theme::kAccent, theme::kAccent2, theme::kSuccess, theme::kWarning,
                              QColor(0xF4, 0x72, 0xB6), QColor(0x60, 0xA5, 0xFA) };
    for (int i = 0; i < 140; ++i) {
        Particle pt;
        pt.pos = QPointF(rng->bounded(width() + 1), -rng->bounded(height() / 2 + 1) - 20.0);
        pt.vel = QPointF((rng->generateDouble() - 0.5) * 120, 160 + rng->generateDouble() * 220);
        pt.angle = rng->generateDouble() * 360;
        pt.spin = (rng->generateDouble() - 0.5) * 720;
        pt.color = colors[rng->bounded(int(std::size(colors)))];
        pt.size = 6 + rng->generateDouble() * 7;
        m_particles.append(pt);
    }
}

void Confetti::burst(QWidget* host)
{
    if (!host || app().animationFactor() <= 0)
        return;
    auto* c = new Confetti(host);
    c->show();
    c->raise();
    auto* timer = new QTimer(c);
    timer->setTimerType(Qt::PreciseTimer); // steady 60 fps on Windows
    timer->setInterval(16);
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    QObject::connect(timer, &QTimer::timeout, c, [c, clock] {
        // Real elapsed time keeps the fall speed right even if a frame is late, and only the
        // pieces themselves are repainted, not the whole window underneath.
        const qreal age = clock->elapsed() / 1000.0;
        const qreal dt = std::clamp(age - c->m_age, 0.0, 0.05);
        c->m_age = age;
        QRegion dirty;
        const QRect bounds = c->rect();
        for (Particle& pt : c->m_particles) {
            const QRect before = QRectF(pt.pos.x() - pt.size, pt.pos.y() - pt.size, 2 * pt.size, 2 * pt.size).toAlignedRect();
            pt.pos += pt.vel * dt;
            pt.vel.ry() += 40 * dt;
            pt.vel.rx() += std::sin(c->m_age * 3 + pt.size) * 12 * dt;
            pt.angle += pt.spin * dt;
            const QRect after = QRectF(pt.pos.x() - pt.size, pt.pos.y() - pt.size, 2 * pt.size, 2 * pt.size).toAlignedRect();
            const QRect area = (before | after) & bounds;
            if (!area.isEmpty())
                dirty += area;
        }
        c->update(dirty);
        if (c->m_age > 4.0)
            c->deleteLater();
    });
    timer->start();
}

void Confetti::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal fade = m_age > 3.0 ? std::max(0.0, 1.0 - (m_age - 3.0)) : 1.0;
    p.setOpacity(fade);
    p.setPen(Qt::NoPen);
    for (const Particle& pt : m_particles) {
        p.save();
        p.translate(pt.pos);
        p.rotate(pt.angle);
        p.setBrush(pt.color);
        const qreal squash = std::abs(std::sin(qDegreesToRadians(pt.angle) * 2));
        p.drawRoundedRect(QRectF(-pt.size / 2, -pt.size * 0.3 * (0.3 + squash), pt.size, pt.size * 0.6 * (0.3 + squash)), 1.5, 1.5);
        p.restore();
    }
}

} // namespace plota
