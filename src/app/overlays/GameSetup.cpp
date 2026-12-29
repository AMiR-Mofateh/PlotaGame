#include "GameSetup.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Theme.h"
#include "widgets/Controls.h"
#include "widgets/GameArt.h"
#include "widgets/LevelPicker.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QVBoxLayout>
#include <QCoreApplication>

namespace plota {

namespace {

struct ClockOption {
    qint64 base;
    qint64 inc;
};
const ClockOption kClocks[] = { { 0, 0 }, { 60000, 0 }, { 180000, 2000 }, { 300000, 0 }, { 600000, 0 } };

QWidget* labeledRow(const QString& caption, QWidget* control)
{
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    l->addWidget(makeLabel(caption, QStringLiteral("muted")));
    l->addWidget(control);
    return w;
}

} // namespace

SessionConfig makeSessionConfig(GameKind kind, MatchMode mode, int aiLevel, int side, qint64 baseMs, qint64 incMs,
                                const QString& player2Name)
{
    SessionConfig cfg;
    cfg.kind = kind;
    cfg.mode = mode;
    cfg.baseMs = baseMs;
    cfg.incMs = incMs;
    UserProfile* user = app().currentUser();
    SeatConfig me;
    me.kind = SeatKind::Human;
    me.name = user ? user->displayName : QCoreApplication::translate("plota::GameSetup", "You");
    me.color = user ? QColor(user->avatarColor) : theme::kAccent;
    me.rating = user ? user->stats.value(QString::fromLatin1(gameInfo(kind).id)).rating : 1200;
    if (mode == MatchMode::Ai) {
        const int userSeat = side == 0 || side == 1 ? side : int(QRandomGenerator::global()->bounded(2));
        SeatConfig ai;
        ai.kind = SeatKind::Ai;
        ai.aiLevel = std::clamp(aiLevel, 0, kAiLevels - 1);
        ai.name = QCoreApplication::translate("plota::GameSetup", "Plota AI (%1)").arg(aiLevelName(ai.aiLevel));
        ai.rating = aiRating(ai.aiLevel);
        ai.color = theme::levelColor(ai.aiLevel);
        cfg.seats[userSeat] = me;
        cfg.seats[userSeat ^ 1] = ai;
        cfg.userSeat = userSeat;
    } else {
        SeatConfig other;
        other.kind = SeatKind::Human;
        other.name = player2Name.trimmed().isEmpty() ? QCoreApplication::translate("plota::GameSetup", "Player 2")
                                                     : player2Name.trimmed().left(24);
        other.color = QColor(0xF4, 0x72, 0xB6);
        cfg.seats[0] = me;
        cfg.seats[1] = other;
        cfg.userSeat = 0;
    }
    return cfg;
}

GameSetupOverlay::GameSetupOverlay(QWidget* host, GameKind kind)
    : Overlay(host, 560)
    , m_kind(kind)
{
    const GameInfo& info = gameInfo(kind);
    auto* layout = body();

    auto* header = new QHBoxLayout;
    header->setSpacing(18);
    auto* art = new GameArtWidget(kind);
    art->setFixedSize(150, 96);
    header->addWidget(art);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(4);
    titles->addWidget(makeLabel(tr("New game"), QStringLiteral("muted")));
    titles->addWidget(makeLabel(info.name(), QStringLiteral("h1")));
    auto* tagline = makeLabel(info.tagline(), QStringLiteral("dim"));
    tagline->setWordWrap(true);
    titles->addWidget(tagline);
    auto* rules = makeButton(tr("How to play"), QStringLiteral("link"));
    rules->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    titles->addWidget(rules, 0, Qt::AlignLeading);
    titles->addStretch();
    header->addLayout(titles, 1);
    layout->addLayout(header);
    layout->addWidget(makeDivider());

    m_mode = new SegmentedControl;
    m_mode->addOption(tr("vs Computer"), int(MatchMode::Ai));
    m_mode->addOption(tr("Two players"), int(MatchMode::Local));
    m_mode->addOption(tr("Online"), int(MatchMode::Online));
    layout->addWidget(labeledRow(tr("Mode"), m_mode));

    m_level = new LevelPicker(QString::fromLatin1(info.id));
    m_levelRow = labeledRow(tr("Difficulty"), m_level);
    layout->addWidget(m_levelRow);

    m_side = new SegmentedControl;
    m_side->addOption(info.sideName(0), 0);
    m_side->addOption(info.sideName(1), 1);
    m_side->addOption(tr("Random"), -1);
    m_sideRow = labeledRow(tr("Play as"), m_side);
    layout->addWidget(m_sideRow);

    m_player2 = new QLineEdit;
    m_player2->setPlaceholderText(tr("Player 2"));
    m_player2->setMaxLength(24);
    m_nameRow = labeledRow(tr("Second player's name"), m_player2);
    layout->addWidget(m_nameRow);

    m_clock = new SegmentedControl;
    m_clock->addOption(tr("No clock"), 0);
    m_clock->addOption(tr("1 min"), 1);
    m_clock->addOption(tr("3 + 2"), 2);
    m_clock->addOption(tr("5 min"), 3);
    m_clock->addOption(tr("10 min"), 4);
    m_clockRow = labeledRow(tr("Time control"), m_clock);
    layout->addWidget(m_clockRow);

    m_coachRow = new QWidget;
    auto* coachLayout = new QHBoxLayout(m_coachRow);
    coachLayout->setContentsMargins(0, 0, 0, 0);
    coachLayout->setSpacing(12);
    auto* coachTexts = new QVBoxLayout;
    coachTexts->setSpacing(0);
    coachTexts->addWidget(makeLabel(tr("Coach")));
    auto* coachDetail = makeLabel(tr("Warns you before big mistakes. Such games are not rated."), QStringLiteral("muted"));
    coachDetail->setWordWrap(true);
    coachTexts->addWidget(coachDetail);
    coachLayout->addLayout(coachTexts, 1);
    m_coach = new ToggleSwitch;
    m_coach->setChecked(app().coachEnabled());
    coachLayout->addWidget(m_coach, 0, Qt::AlignVCenter);
    layout->addWidget(m_coachRow);

    m_onlineNote = makeLabel(tr("Host a server or join one on your network from the Online page, then create a room for this game."),
                             QStringLiteral("dim"));
    m_onlineNote->setWordWrap(true);
    layout->addWidget(m_onlineNote);

    layout->addSpacing(6);
    auto* buttons = new QHBoxLayout;
    auto* cancel = makeButton(tr("Cancel"), QStringLiteral("ghost"));
    m_start = makeButton(tr("Start game"), QStringLiteral("primary"), icons::Icon::Play, true);
    m_start->setMinimumWidth(170);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(m_start);
    layout->addLayout(buttons);

    // Restore last choices for this game.
    m_mode->selectData(app().value(settingsKey("mode"), int(MatchMode::Ai)).toInt());
    m_level->setLevel(app().value(settingsKey("level"), m_level->level()).toInt()); // otherwise the suggested one
    m_side->selectData(app().value(settingsKey("side"), 0).toInt());
    m_clock->selectData(app().value(settingsKey("clock"), 0).toInt());
    m_player2->setText(app().value(QStringLiteral("setup/player2")).toString());

    connect(m_mode, &SegmentedControl::currentIndexChanged, this, &GameSetupOverlay::updateVisibility);
    connect(m_level, &LevelPicker::levelChanged, this, &GameSetupOverlay::updateVisibility); // the text may need another line
    connect(cancel, &QPushButton::clicked, this, [this] { dismiss(0); });
    connect(m_start, &QPushButton::clicked, this, &GameSetupOverlay::accept);
    connect(rules, &QPushButton::clicked, this, [this] { emit rulesRequested(m_kind); });
    updateVisibility();
}

QString GameSetupOverlay::settingsKey(const char* name) const
{
    return QStringLiteral("setup/%1_%2").arg(QString::fromLatin1(gameInfo(m_kind).id), QString::fromLatin1(name));
}

void GameSetupOverlay::updateVisibility()
{
    const auto mode = MatchMode(m_mode->currentData().toInt());
    m_levelRow->setVisible(mode == MatchMode::Ai);
    m_coachRow->setVisible(mode == MatchMode::Ai);
    m_sideRow->setVisible(mode == MatchMode::Ai);
    m_nameRow->setVisible(mode == MatchMode::Local);
    m_clockRow->setVisible(mode != MatchMode::Online);
    m_onlineNote->setVisible(mode == MatchMode::Online);
    m_start->setText(mode == MatchMode::Online ? tr("Go to Online") : tr("Start game"));
    QMetaObject::invokeMethod(this, [this] { relayout(); }, Qt::QueuedConnection);
}

void GameSetupOverlay::accept()
{
    const auto mode = MatchMode(m_mode->currentData().toInt());
    app().setValue(settingsKey("mode"), int(mode));
    app().setValue(settingsKey("level"), m_level->level());
    app().setValue(settingsKey("side"), m_side->currentData().toInt());
    app().setValue(settingsKey("clock"), m_clock->currentData().toInt());
    app().setValue(QStringLiteral("setup/player2"), m_player2->text());
    if (mode == MatchMode::Online) {
        dismiss(1);
        emit onlineRequested(m_kind);
        return;
    }
    const ClockOption clock = kClocks[std::clamp(m_clock->currentData().toInt(), 0, 4)];
    SessionConfig cfg = makeSessionConfig(m_kind, mode, m_level->level(), m_side->currentData().toInt(), clock.base, clock.inc,
                                          m_player2->text());
    if (mode == MatchMode::Ai) {
        app().setCoachEnabled(m_coach->isChecked());
        cfg.coach = m_coach->isChecked();
    }
    dismiss(1);
    emit startRequested(cfg);
}

} // namespace plota
