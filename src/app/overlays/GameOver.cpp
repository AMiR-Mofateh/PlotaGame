#include "GameOver.h"

#include "AppContext.h"
#include "GameInfo.h"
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
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <memory>

namespace plota {

namespace {

// Three stars that pop in one after another, each with a note of a rising chord.
class StarRow : public QWidget {
public:
    StarRow(int stars, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_stars(stars)
    {
        setFixedHeight(58);
        const qreal pace = app().animationFactor();
        if (pace <= 0)
            return;
        m_t = 0.0;
        auto* anim = new QVariantAnimation(this);
        anim->setDuration(int((420 + 260 * 3) * pace));
        anim->setStartValue(0.0);
        anim->setEndValue(4.6);
        connect(anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            const qreal before = m_t;
            m_t = v.toReal();
            for (int i = 0; i < m_stars; ++i) {
                static const float kPitch[3] = { 1.0f, 1.26f, 1.5f };
                if (before < start(i) + 0.1 && m_t >= start(i) + 0.1)
                    app().play(Sfx::Cascade, kPitch[i], 0.9f);
            }
            update();
        });
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        for (int i = 0; i < 3; ++i) {
            const qreal size = i == 1 ? 46 : 36;
            const QPointF c(width() / 2.0 + (i - 1) * 54.0, height() / 2.0 + (i == 1 ? -2 : 5));
            const QRectF r(c.x() - size / 2, c.y() - size / 2, size, size);
            icons::paint(p, icons::Icon::Star, r, QColor(255, 255, 255, 30));
            const qreal k = std::clamp(m_t - start(i), 0.0, 1.0);
            if (i >= m_stars || k <= 0.0)
                continue;
            const qreal overshoot = 1.0 + 0.45 * std::sin(k * M_PI) * (1.0 - k);
            p.save();
            p.translate(c);
            p.rotate((1.0 - k) * -40.0);
            p.scale(k * overshoot, k * overshoot);
            p.translate(-c);
            icons::paint(p, icons::Icon::Star, r, theme::kWarning);
            p.restore();
        }
    }

private:
    static qreal start(int i) { return 0.8 + i * 0.95; }
    int m_stars;
    qreal m_t = 100.0;
};

} // namespace

int addLevelAdvice(GameOverInfo& info, const QString& game, int level, bool newBadge)
{
    const UserProfile* user = app().currentUser();
    if (!user || level < 0)
        return -1;
    if (newBadge)
        info.note = GameOverOverlay::tr("First win against this level: %1!").arg(aiLevelName(level));
    const int suggested = user->recommendedLevel(game);
    if (suggested == level)
        return -1;
    info.extraText = suggested > level ? GameOverOverlay::tr("Ready for %1?").arg(aiLevelName(suggested))
                                       : GameOverOverlay::tr("Try %1").arg(aiLevelName(suggested));
    info.extraIcon = icons::Icon::Trophy;
    return suggested;
}

GameOverOverlay::GameOverOverlay(QWidget* host, const GameOverInfo& info)
    : Overlay(host, 480)
{
    setDismissible(false);
    auto* layout = body();
    layout->setSpacing(10);

    auto* title = new QLabel(info.title);
    title->setAlignment(Qt::AlignCenter);
    title->setFont(theme::font(26, QFont::Black));
    title->setStyleSheet(QStringLiteral("color: %1;").arg(info.accent.name()));
    layout->addWidget(title);
    if (info.stars >= 0)
        layout->addWidget(new StarRow(info.stars));
    auto* subtitle = makeLabel(info.subtitle, QStringLiteral("dim"));
    subtitle->setAlignment(Qt::AlignCenter);
    subtitle->setWordWrap(true);
    layout->addWidget(subtitle);
    if (!info.note.isEmpty()) {
        auto* note = makeLabel(info.note, QStringLiteral("muted"));
        note->setAlignment(Qt::AlignCenter);
        note->setWordWrap(true);
        layout->addWidget(note);
    }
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

    auto* primary = makeButton(info.primaryText, QStringLiteral("primary"), info.primaryIcon, true);
    auto* extraBtn = makeButton(info.extraText, QString(), info.extraIcon, true);
    auto* reviewBtn = makeButton(info.reviewText.isEmpty() ? tr("Review game") : info.reviewText, QString(), info.reviewIcon, true);
    auto* leaveBtn = makeButton(info.leaveText, QStringLiteral("ghost"));
    layout->addWidget(primary);
    auto* row = new QHBoxLayout;
    row->setSpacing(8);
    row->addWidget(extraBtn, 1);
    row->addWidget(reviewBtn, 1);
    extraBtn->setVisible(!info.extraText.isEmpty());
    reviewBtn->setVisible(info.showReview);
    if (info.extraText.isEmpty()) {
        row->addWidget(leaveBtn, 1);
        layout->addLayout(row);
    } else {
        layout->addLayout(row);
        layout->addWidget(leaveBtn);
    }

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
    connect(extraBtn, &QPushButton::clicked, this, [this] {
        dismiss(4);
        emit extra();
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
