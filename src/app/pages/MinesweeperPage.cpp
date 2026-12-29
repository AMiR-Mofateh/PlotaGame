#include "MinesweeperPage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "game/MinesweeperHud.h"
#include "game/MinesweeperProgress.h"
#include "game/MinesweeperSkin.h"
#include "game/MinesweeperView.h"
#include "games/Minesweeper.h"
#include "games/MinesweeperStages.h"
#include "overlays/Dialogs.h"
#include "overlays/GameOver.h"
#include "pages/MinesweeperPanel.h"
#include "widgets/CoachBar.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"

#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSlider>
#include <QThreadPool>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

namespace plota {

namespace {

constexpr int kCustomMinCols = 8, kCustomMaxCols = 40;
constexpr int kCustomMinRows = 8, kCustomMaxRows = 26;

bool isHeadless()
{
    const QString platform = QGuiApplication::platformName();
    return platform == QLatin1String("offscreen") || platform == QLatin1String("minimal");
}

} // namespace

QString MinesweeperPage::levelName(int level)
{
    switch (level) {
    case 0: return tr("Beginner");
    case 1: return tr("Intermediate");
    case 2: return tr("Expert");
    case 3: return tr("Master");
    case 4: return tr("Nightmare");
    default: return tr("Custom");
    }
}

QString MinesweeperPage::formatTime(qint64 ms, bool tenths)
{
    ms = std::max<qint64>(0, ms);
    const qint64 minutes = ms / 60000;
    const qint64 seconds = (ms / 1000) % 60;
    if (!tenths)
        return QStringLiteral("%1:%2").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2.%3").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0')).arg((ms / 100) % 10);
}

QString MinesweeperPage::recordKey(int level, int fieldType)
{
    // Fields that take more thinking have records of their own.
    QString key = QStringLiteral("minesweeper/") + QString::fromLatin1(minesweeperLevel(level).id);
    if (fieldType == Tricky)
        key += QStringLiteral("-tricky");
    else if (fieldType == Fiendish)
        key += QStringLiteral("-fiendish");
    return key;
}

QString MinesweeperPage::recordTitle(const MatchRecord& record)
{
    const QString& id = record.opponent;
    if (id.startsWith(QLatin1String("stage/")))
        return tr("Stage %1").arg(id.mid(6));
    if (id.startsWith(QLatin1String("daily/")))
        return tr("Daily field, %1").arg(mineprogress::dayName(id.mid(6).toLongLong(), false));
    const QString base = id.section(QLatin1Char('-'), 0, 0);
    const QString type = id.section(QLatin1Char('-'), 1, 1);
    QString name = id;
    for (int level = 0; level < kMinesweeperLevels; ++level)
        if (base == QLatin1String(minesweeperLevel(level).id))
            name = levelName(level);
    if (base == QLatin1String("custom"))
        name = levelName(kMinesweeperLevels);
    if (type == QLatin1String("tricky"))
        name += QStringLiteral(" \u00B7 ") + tr("Tricky");
    else if (type == QLatin1String("fiendish"))
        name += QStringLiteral(" \u00B7 ") + tr("Fiendish");
    return name;
}

MinesweeperPage::MinesweeperPage(QWidget* parent)
    : PlayPage(parent)
    , m_tick(new QTimer(this))
{
    m_quickFlags = app().value(QStringLiteral("minesweeper/quickFlags"), true).toBool();
    buildUi();
    m_tick->setInterval(200);
    connect(m_tick, &QTimer::timeout, this, &MinesweeperPage::refreshStatus);
    connect(&app(), &AppContext::statsChanged, this, &MinesweeperPage::refreshSide);
    openMode(Mode::Classic);
}

MinesweeperPage::~MinesweeperPage() = default;

void MinesweeperPage::buildUi()
{
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(26, 18, 26, 18);
    root->setSpacing(20);

    auto* left = new QVBoxLayout;
    left->setSpacing(10);
    auto* bar = new QHBoxLayout;
    bar->setSpacing(8);
    m_backBtn = makeIconButton(icons::Icon::Back, tr("Back"));
    bar->addWidget(m_backBtn);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(0);
    m_title = makeLabel(gameInfo(GameKind::Minesweeper).name(), QStringLiteral("h1"));
    m_subtitle = new ElidedLabel(QStringLiteral("dim"));
    titles->addWidget(m_title);
    titles->addWidget(m_subtitle);
    bar->addSpacing(6);
    bar->addLayout(titles, 1);
    m_hintBtn = makeIconButton(icons::Icon::Hint, tr("Hint (H): the next logical step, explained"));
    m_riskBtn = makeIconButton(icons::Icon::Percent, tr("Risk map (R): the chance of a mine on every closed tile"));
    m_pauseBtn = makeIconButton(icons::Icon::Pause, tr("Pause (P)"));
    m_newBtn = makeIconButton(icons::Icon::Restart, tr("New game (N)"));
    m_musicBtn = makeMusicButton();
    m_soundBtn = makeIconButton(icons::Icon::SoundOn, tr("Sound on/off"));
    m_rulesBtn = makeIconButton(icons::Icon::Rules, tr("How to play"));
    m_panelBtn = makeIconButton(icons::Icon::Panel, tr("Show or hide the side panel"));
    auto* fullBtn = makeIconButton(icons::Icon::Expand, tr("Full screen (F11)"));
    for (QPushButton* b : { m_hintBtn, m_riskBtn, m_pauseBtn, m_newBtn, m_musicBtn, m_soundBtn, m_rulesBtn, m_panelBtn, fullBtn })
        bar->addWidget(b);
    left->addLayout(bar);

    m_hud = new MinesweeperHud(this);
    left->addWidget(m_hud);
    m_view = new MinesweeperView(this);
    left->addWidget(m_view, 1);
    m_coach = new CoachBar(this);
    left->addWidget(m_coach);
    root->addLayout(left, 1);

    m_panel = new MinesweeperPanel(this);
    m_panel->setQuickFlags(m_quickFlags);
    m_panel->setVisible(app().value(QStringLiteral("minesweeper/panel"), true).toBool());
    root->addWidget(m_panel);

    connect(m_backBtn, &QPushButton::clicked, this, &MinesweeperPage::requestExit);
    connect(m_hintBtn, &QPushButton::clicked, this, &MinesweeperPage::giveHint);
    connect(m_riskBtn, &QPushButton::clicked, this, &MinesweeperPage::toggleRiskMap);
    connect(m_pauseBtn, &QPushButton::clicked, this, &MinesweeperPage::togglePause);
    connect(m_view, &MinesweeperView::resumeRequested, this, &MinesweeperPage::resume);
    connect(m_newBtn, &QPushButton::clicked, this, [this] { confirmThen([this] { restart(); }); });
    connect(m_soundBtn, &QPushButton::clicked, this, [this] {
        app().setSoundEnabled(!app().soundEnabled());
        refreshButtons();
    });
    connect(m_rulesBtn, &QPushButton::clicked, this, [this] { showRules(window(), GameKind::Minesweeper); });
    connect(m_panelBtn, &QPushButton::clicked, this, [this] {
        const bool show = !m_panel->isVisibleTo(this);
        m_panel->setVisible(show);
        app().setValue(QStringLiteral("minesweeper/panel"), show);
    });
    connect(fullBtn, &QPushButton::clicked, this, &PlayPage::immersiveToggled);
    connect(m_coach, &CoachBar::primaryClicked, this, [this] {
        if (m_coachPrimary)
            m_coachPrimary();
    });
    connect(m_coach, &CoachBar::secondaryClicked, this, [this] {
        if (m_coachSecondary)
            m_coachSecondary();
    });

    connect(m_panel, &MinesweeperPanel::tabChosen, this, [this](int tab) {
        // Looking around is free: only without a running game does the field change at once.
        if (!isMatchInProgress())
            openMode(Mode(tab));
    });
    connect(m_panel, &MinesweeperPanel::levelChosen, this, [this](int level) {
        if (level == kMinesweeperLevels) {
            openCustomDialog();
            return;
        }
        confirmThen([this, level] { startClassic(level, m_plan.type); });
    });
    connect(m_panel, &MinesweeperPanel::fieldTypeChosen, this, [this](int type) {
        app().setValue(QStringLiteral("minesweeper/type"), type);
        if (isMatchInProgress() || m_plan.mode != Mode::Classic) {
            m_plan.type = type;
            Toast::show(window(), tr("Applies from the next game"));
        } else {
            const int level = m_plan.level;
            if (level == kMinesweeperLevels)
                startCustom(m_game->cols(), m_game->rows(), m_game->mineCount());
            else
                startClassic(level, type);
        }
    });
    connect(m_panel, &MinesweeperPanel::stageChosen, this, [this](int stage) { confirmThen([this, stage] { startStage(stage); }); });
    connect(m_panel, &MinesweeperPanel::dayChosen, this, [this](qint64 day) { confirmThen([this, day] { startDaily(day); }); });
    connect(m_panel, &MinesweeperPanel::skinChosen, this, [this](int skin) {
        app().setValue(QStringLiteral("minesweeper/skin"), skin);
        m_panel->setSkin(skin);
        if (m_plan.mode == Mode::Classic) {
            m_view->setSkin(skin);
            emit ambienceChanged();
        }
    });
    connect(m_panel, &MinesweeperPanel::flagModeChanged, this, [this](bool on) {
        m_view->setFlagMode(on);
        refreshStatus();
    });
    connect(m_panel, &MinesweeperPanel::quickFlagsChanged, this, [this](bool on) {
        m_quickFlags = on;
        app().setValue(QStringLiteral("minesweeper/quickFlags"), on);
    });
    connect(m_view, &MinesweeperView::revealRequested, this, &MinesweeperPage::revealCell);
    connect(m_view, &MinesweeperView::flagRequested, this, &MinesweeperPage::toggleFlag);
    connect(m_view, &MinesweeperView::chordRequested, this, &MinesweeperPage::chordCell);
    // Switching to another window pauses a running game (the field is hidden meanwhile).
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive && !isHeadless() && isVisible() && isMatchInProgress() && !m_paused)
            pause();
    });
    // The page keeps the keyboard: clicking a control must not steal arrows and Space.
    for (QAbstractButton* b : findChildren<QAbstractButton*>())
        b->setFocusPolicy(Qt::NoFocus);
    for (SegmentedControl* s : findChildren<SegmentedControl*>())
        s->setFocusPolicy(Qt::NoFocus);
    setFocusPolicy(Qt::StrongFocus);
}

void MinesweeperPage::setImmersive(bool on)
{
    m_panel->setVisible(!on && app().value(QStringLiteral("minesweeper/panel"), true).toBool());
    layout()->setContentsMargins(on ? QMargins(18, 12, 18, 12) : QMargins(26, 18, 26, 18));
}

QColor MinesweeperPage::ambience() const
{
    return minesweeperSkin(m_view->skin()).accent;
}

// ------------------------------------------------------------------ starting a field

void MinesweeperPage::startNew(int level, bool noGuess)
{
    startClassic(level, noGuess ? Fair : Random);
}

void MinesweeperPage::startClassic(int level, int fieldType)
{
    Plan plan;
    plan.mode = Mode::Classic;
    plan.level = std::clamp(level, 0, kMinesweeperLevels - 1);
    plan.type = std::clamp(fieldType, int(Random), int(Fiendish));
    app().setValue(QStringLiteral("minesweeper/level"), plan.level);
    app().setValue(QStringLiteral("minesweeper/type"), plan.type);
    const MinesweeperLevel& L = minesweeperLevel(plan.level);
    MinesweeperSetup setup;
    setup.cols = L.cols;
    setup.rows = L.rows;
    setup.mines = L.mines;
    setup.seed = QRandomGenerator::global()->generate64();
    setup.noGuess = plan.type != Random;
    setup.logic = plan.type == Fiendish ? MineLogic::Fiendish : (plan.type == Tricky ? MineLogic::Tricky : MineLogic::Basic);
    begin(plan, setup);
}

void MinesweeperPage::startCustom(int cols, int rows, int mines)
{
    Plan plan;
    plan.mode = Mode::Classic;
    plan.level = kMinesweeperLevels;
    plan.type = std::clamp(app().value(QStringLiteral("minesweeper/type"), int(Fair)).toInt(), int(Random), int(Fiendish));
    MinesweeperSetup setup;
    setup.cols = std::clamp(cols, kCustomMinCols, kCustomMaxCols);
    setup.rows = std::clamp(rows, kCustomMinRows, kCustomMaxRows);
    setup.mines = std::clamp(mines, 5, setup.cols * setup.rows * 3 / 10);
    setup.seed = QRandomGenerator::global()->generate64();
    setup.noGuess = plan.type != Random;
    setup.logic = plan.type == Fiendish ? MineLogic::Fiendish : (plan.type == Tricky ? MineLogic::Tricky : MineLogic::Basic);
    begin(plan, setup);
}

void MinesweeperPage::startStage(int number)
{
    const MinesweeperStage stage = minesweeperStage(number);
    Plan plan = m_plan;
    plan.mode = Mode::Stages;
    plan.stage = stage.number;
    plan.startCell = stage.startCell;
    plan.parSeconds = stage.parSeconds;
    begin(plan, stage.setup);
}

void MinesweeperPage::startDaily(qint64 day)
{
    const MinesweeperStage stage = minesweeperDaily(day, mineprogress::weekday(day));
    Plan plan = m_plan;
    plan.mode = Mode::Daily;
    plan.day = day;
    plan.startCell = stage.startCell;
    plan.parSeconds = stage.parSeconds;
    begin(plan, stage.setup);
}

void MinesweeperPage::openMode(Mode mode)
{
    switch (mode) {
    case Mode::Classic: {
        // 2.2 only knew a "no guessing" switch.
        const int fallback = app().value(QStringLiteral("minesweeper/noGuess"), true).toBool() ? Fair : Random;
        startClassic(app().value(QStringLiteral("minesweeper/level"), 0).toInt(), app().value(QStringLiteral("minesweeper/type"), fallback).toInt());
        break;
    }
    case Mode::Stages: startStage(mineprogress::nextStage(app().currentUser())); break;
    case Mode::Daily: startDaily(mineprogress::today()); break;
    }
}

void MinesweeperPage::restart()
{
    switch (m_plan.mode) {
    case Mode::Stages: startStage(m_plan.stage); break;
    case Mode::Daily: startDaily(m_plan.day); break;
    case Mode::Classic:
        if (m_plan.level == kMinesweeperLevels)
            startCustom(m_game->cols(), m_game->rows(), m_game->mineCount());
        else
            startClassic(m_plan.level, m_plan.type);
        break;
    }
}

void MinesweeperPage::begin(const Plan& plan, const MinesweeperSetup& setup)
{
    ++m_ticket;
    m_preparing = false;
    m_plan = plan;
    if (plan.mode == Mode::Classic)
        m_plan.startCell = -1;
    m_game = std::make_unique<Minesweeper>(setup);
    int skin = std::clamp(app().value(QStringLiteral("minesweeper/skin"), 0).toInt(), 0, kMinesweeperSkins - 1);
    m_panel->setSkin(skin);
    if (plan.mode == Mode::Stages)
        skin = mineprogress::chapterSkin((plan.stage - 1) / kStagesPerChapter);
    else if (plan.mode == Mode::Daily)
        skin = mineprogress::chapterSkin(mineprogress::weekday(plan.day) % kMinesweeperChapters);
    m_view->setSkin(skin);
    emit ambienceChanged();
    m_view->setGame(m_game.get());
    m_view->setInteractive(true);
    m_assisted = false;
    m_assistWarned = false;
    m_riskMap = false;
    m_recorded = false;
    m_started = false;
    m_paused = false;
    m_step = {};
    m_lastRisk = -1.0f;
    m_lastBetterCell = -1;
    m_lastWrongFlag = false;
    m_accumMs = 0;
    m_finalMs = -1;
    m_noteStep = 2;
    m_tick->stop();

    const QString size = tr("%1 \u00D7 %2 \u00B7 %3 mines").arg(setup.cols).arg(setup.rows).arg(setup.mines);
    static const char* const kTypes[4] = { QT_TR_NOOP("Luck"), QT_TR_NOOP("Fair"), QT_TR_NOOP("Tricky"), QT_TR_NOOP("Fiendish") };
    switch (m_plan.mode) {
    case Mode::Classic: m_subtitle->setText(QStringLiteral("%1 \u00B7 %2 \u00B7 %3").arg(levelName(m_plan.level), tr(kTypes[m_plan.type]), size)); break;
    case Mode::Stages:
        m_subtitle->setText(QStringLiteral("%1 \u00B7 %2 \u00B7 %3")
                                .arg(tr("Stage %1").arg(m_plan.stage), mineprogress::chapterName((m_plan.stage - 1) / kStagesPerChapter), size));
        break;
    case Mode::Daily: m_subtitle->setText(QStringLiteral("%1 \u00B7 %2").arg(mineprogress::dayName(m_plan.day, true), size)); break;
    }
    refreshSide();
    if (m_plan.startCell >= 0) {
        prepare(m_plan.startCell, [this] {
            // The start area opens once the field has flown in.
            const int ticket = m_ticket;
            auto open = [this, ticket] {
                if (ticket != m_ticket || m_game->isRevealed(m_plan.startCell))
                    return;
                const std::vector<int> opened = m_game->reveal(m_plan.startCell);
                m_view->animateReveal(opened, m_plan.startCell);
                refreshStatus();
                refreshButtons();
            };
            const qreal pace = isVisible() ? app().animationFactor() : 0.0;
            if (pace > 0)
                QTimer::singleShot(int(420 * pace), this, open);
            else
                open();
        });
    }
    refreshStatus();
    refreshButtons();
    showTip();
    if (isVisible())
        setFocus(); // keyboard play continues after "Play again"
}

// Lays the mines for the first cell. Fields that demand real thinking take a moment to find, so
// they are built on a worker thread while the view shows that something is happening.
void MinesweeperPage::prepare(int firstCell, std::function<void()> then)
{
    if (m_game->isGenerated()) {
        then();
        return;
    }
    const MinesweeperSetup& setup = m_game->setup();
    if (!setup.noGuess || (setup.logic == MineLogic::Basic && setup.candidates <= 1)) {
        m_game->generateFor(firstCell);
        then();
        return;
    }
    m_preparing = true;
    const int ticket = m_ticket;
    auto draft = std::make_shared<Minesweeper>(*m_game);
    m_view->setBusy(true, tr("Building a fair field..."));
    refreshStatus();
    refreshButtons();
    QPointer<MinesweeperPage> self(this);
    QThreadPool::globalInstance()->start([self, ticket, draft, firstCell, then = std::move(then)] {
        draft->generateFor(firstCell);
        QMetaObject::invokeMethod(qApp, [self, ticket, draft, then] {
            if (!self || self->m_ticket != ticket)
                return; // the player has moved on to something else
            *self->m_game = std::move(*draft);
            self->m_preparing = false;
            self->m_view->setBusy(false);
            then();
            self->refreshStatus();
            self->refreshButtons();
        }, Qt::QueuedConnection);
    });
}

void MinesweeperPage::openCustomDialog()
{
    auto* overlay = new Overlay(window(), 480);
    auto* body = overlay->body();
    body->addWidget(makeLabel(tr("Your own field"), QStringLiteral("h1")));
    const QStringList saved = app().value(QStringLiteral("minesweeper/custom"), QStringLiteral("24,16,72")).toString().split(QLatin1Char(','));
    auto slider = [&](int lo, int hi, int value) {
        auto* s = new QSlider(Qt::Horizontal);
        s->setRange(lo, hi);
        s->setValue(value);
        return s;
    };
    auto* cols = slider(kCustomMinCols, kCustomMaxCols, saved.value(0).toInt());
    auto* rows = slider(kCustomMinRows, kCustomMaxRows, saved.value(1).toInt());
    auto* mines = slider(5, cols->value() * rows->value() * 3 / 10, saved.value(2).toInt());
    auto* colsText = makeLabel(QString(), QStringLiteral("dim"));
    auto* rowsText = makeLabel(QString(), QStringLiteral("dim"));
    auto* minesText = makeLabel(QString(), QStringLiteral("dim"));
    auto* verdict = makeLabel(QString(), QStringLiteral("muted"));
    verdict->setWordWrap(true);
    for (auto [text, control] : { std::pair { colsText, cols }, { rowsText, rows }, { minesText, mines } }) {
        body->addWidget(text);
        body->addWidget(control);
    }
    body->addWidget(verdict);
    auto update = [=] {
        const int cells = cols->value() * rows->value();
        mines->setMaximum(cells * 3 / 10);
        colsText->setText(tr("Width: %1").arg(cols->value()));
        rowsText->setText(tr("Height: %1").arg(rows->value()));
        const double share = 100.0 * mines->value() / cells;
        minesText->setText(tr("Mines: %1 (%2% of the tiles)").arg(mines->value()).arg(share, 0, 'f', 1));
        verdict->setText(share < 13   ? tr("A relaxed field.")
                         : share < 17 ? tr("About as dense as Intermediate.")
                         : share < 21 ? tr("As dense as Expert.")
                         : share < 25 ? tr("Denser than Nightmare. Good luck!")
                                      : tr("Hardly anybody clears this. Fields without guessing may not exist here."));
    };
    update();
    for (QSlider* s : { cols, rows, mines })
        connect(s, &QSlider::valueChanged, overlay, update);
    auto* row = new QHBoxLayout;
    row->addStretch();
    auto* cancel = makeButton(tr("Cancel"), QStringLiteral("ghost"));
    auto* play = makeButton(tr("Play"), QStringLiteral("primary"), icons::Icon::Play, true);
    row->addWidget(cancel);
    row->addWidget(play);
    body->addSpacing(6);
    body->addLayout(row);
    connect(cancel, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(0); });
    connect(play, &QPushButton::clicked, this, [this, overlay, cols, rows, mines] {
        const int c = cols->value();
        const int r = rows->value();
        const int m = mines->value();
        app().setValue(QStringLiteral("minesweeper/custom"), QStringLiteral("%1,%2,%3").arg(c).arg(r).arg(m));
        overlay->dismiss(1);
        confirmThen([this, c, r, m] { startCustom(c, r, m); });
    });
    overlay->open();
}

// ------------------------------------------------------------------ session

bool MinesweeperPage::isMatchInProgress() const
{
    return m_game && m_started && !m_game->isOver() && !m_recorded;
}

void MinesweeperPage::confirmThen(const std::function<void()>& action)
{
    if (!isMatchInProgress()) {
        action();
        return;
    }
    showConfirm(window(), tr("Abandon this game?"), tr("An unfinished game counts as a loss."), tr("Abandon"), true, [this, action] {
        record(false, QStringLiteral("abandoned"));
        action();
    });
}

void MinesweeperPage::requestExit()
{
    confirmThen([this] {
        m_tick->stop();
        ++m_ticket;
        emit exitRequested(false);
    });
}

void MinesweeperPage::closeSession()
{
    m_tick->stop();
    ++m_ticket; // a field that is still being laid is no longer wanted
    m_recorded = true; // nothing more is recorded for this field
}

qint64 MinesweeperPage::elapsedMs() const
{
    if (m_finalMs >= 0)
        return m_finalMs;
    if (!m_started)
        return 0;
    return m_accumMs + (m_paused || !m_clock.isValid() ? 0 : m_clock.elapsed());
}

void MinesweeperPage::startClock()
{
    if (m_started)
        return;
    m_started = true;
    m_accumMs = 0;
    m_clock.start();
    m_tick->start();
    refreshButtons();
}

void MinesweeperPage::pause()
{
    if (m_paused || !m_game || !m_started || m_game->isOver())
        return;
    m_accumMs += m_clock.elapsed();
    m_paused = true;
    m_tick->stop();
    m_view->hideCursor();
    m_view->setPaused(true, tr("Paused\nClick the field or press P to continue"));
    app().play(Sfx::Click);
    refreshStatus();
    refreshButtons();
}

void MinesweeperPage::resume()
{
    if (!m_paused)
        return;
    m_paused = false;
    m_clock.start();
    if (!m_game->isOver())
        m_tick->start();
    m_view->setPaused(false);
    app().play(Sfx::Click);
    refreshStatus();
    refreshButtons();
}

void MinesweeperPage::togglePause()
{
    if (m_paused)
        resume();
    else
        pause();
}

// ------------------------------------------------------------------ playing

void MinesweeperPage::revealCell(int cell)
{
    if (!m_game || m_game->isOver() || m_paused || m_preparing || cell < 0 || cell >= m_game->cellCount())
        return;
    if (!m_game->isPlayable(cell) || m_game->isRevealed(cell) || m_game->isFlagged(cell))
        return;
    prepare(cell, [this, cell] { revealNow(cell); });
}

void MinesweeperPage::revealNow(int cell)
{
    const bool first = !m_started;
    const int livesBefore = m_game->livesLost();
    if (m_game->isMine(cell)) {
        // Remember what the numbers said, so the result can be explained honestly.
        const Minesweeper::Odds odds = m_game->odds(cell);
        m_lastRisk = odds.risk;
        m_lastBetter = odds.betterRisk;
        m_lastBetterCell = odds.better;
        m_lastWrongFlag = false;
    }
    const std::vector<int> opened = m_game->reveal(cell);
    if (opened.empty())
        return;
    startClock();
    if (m_game->livesLost() == livesBefore)
        playOpenSound(opened.size(), first);
    afterMove(opened, cell, livesBefore, false);
}

void MinesweeperPage::chordCell(int cell)
{
    if (!m_game || m_paused || m_preparing || m_game->isOver() || cell < 0 || cell >= m_game->cellCount())
        return;
    std::array<int, 8> nb {};
    const int count = m_game->neighbours(cell, nb);
    if (!m_game->canChord(cell)) {
        if (!m_game->isRevealed(cell) || m_game->adjacentMines(cell) == 0)
            return;
        if (m_quickFlags) {
            const std::vector<int> flagged = m_game->flagObvious(cell);
            if (!flagged.empty()) {
                startClock();
                dropHint();
                for (int c : flagged)
                    m_view->animateFlag(c);
                app().play(Sfx::FlagSet);
                refreshStatus();
                return;
            }
        }
        // Only complain when there is something left to open: clicking a finished number is fine.
        for (int k = 0; k < count; ++k) {
            const int n = nb[size_t(k)];
            if (!m_game->isRevealed(n) && !m_game->isFlagged(n)) {
                app().play(Sfx::Error);
                m_view->animateChordFail(cell);
                break;
            }
        }
        return;
    }
    bool wrongFlag = false;
    for (int k = 0; k < count; ++k)
        wrongFlag = wrongFlag || (m_game->isFlagged(nb[size_t(k)]) && !m_game->isMine(nb[size_t(k)]));
    if (wrongFlag) {
        m_lastWrongFlag = true;
        m_lastRisk = -1.0f;
        m_lastBetterCell = -1;
    }
    const int livesBefore = m_game->livesLost();
    const std::vector<int> opened = m_game->chord(cell);
    startClock();
    if (m_game->livesLost() == livesBefore)
        playOpenSound(opened.size(), false);
    afterMove(opened, cell, livesBefore, true);
}

void MinesweeperPage::toggleFlag(int cell)
{
    if (!m_game || m_paused || m_preparing || !m_game->toggleFlag(cell))
        return;
    if (m_plan.startCell >= 0)
        startClock(); // in a prepared field the first flag is a move, too
    dropHint();
    if (m_game->isFlagged(cell)) {
        m_view->animateFlag(cell);
        app().play(Sfx::FlagSet);
    } else {
        m_view->animateUnflag(cell);
        app().play(Sfx::FlagOff);
    }
    refreshStatus();
}

void MinesweeperPage::playOpenSound(size_t opened, bool first)
{
    if (opened == 0)
        return;
    if (opened == 1 && !first) {
        app().play(Sfx::Reveal);
        return;
    }
    // Openings play a soft kalimba fifth that wanders along the D major pentatonic scale
    // (in tune with the lo-fi music), so a run of cascades sounds like a little melody.
    static const int kSemitones[] = { -5, -3, 0, 2, 4 };
    constexpr int kCount = int(std::size(kSemitones));
    if (!first) {
        int move = QRandomGenerator::global()->bounded(2) ? 1 : -1;
        if (opened >= 30)
            move = 2; // a big opening climbs
        int next = m_noteStep + move;
        if (next >= kCount)
            next = kCount - 3;
        if (next < 0)
            next = 1;
        m_noteStep = next;
    }
    const float pitch = std::pow(2.0f, float(kSemitones[m_noteStep]) / 12.0f);
    app().play(Sfx::Cascade, pitch, opened >= 30 ? 1.0f : 0.8f);
}

void MinesweeperPage::afterMove(const std::vector<int>& opened, int origin, int livesBefore, bool viaNumber)
{
    const bool advised = m_step.isValid() || m_view->hintVisible();
    m_step = {};
    m_view->animateReveal(opened, origin);
    if (m_game->state() == Minesweeper::State::Lost) {
        m_finalMs = elapsedMs();
        m_tick->stop();
        m_view->setRiskMap({});
        // In the classic game the other mines stay a secret while a second chance is on offer.
        m_view->animateLoss(m_plan.mode == Mode::Classic);
        app().play(Sfx::Boom);
        onGameOver();
        return;
    }
    if (m_game->state() == Minesweeper::State::Won) {
        m_finalMs = elapsedMs();
        m_tick->stop();
        m_view->setRiskMap({});
        m_view->animateWin();
        onGameOver();
        return;
    }
    if (m_game->livesLost() > livesBefore) {
        for (int c : opened)
            if (m_game->isBlown(c))
                m_view->animateLifeLost(c);
        app().play(Sfx::Boom, 1.2f, 0.55f);
        const int left = m_game->livesLeft();
        say(CoachBar::Tone::Warning,
            (left == 1 ? tr("Careful, this is your last life!") : tr("Ouch! Lives left: %1.").arg(left)) + QLatin1Char(' ') + lossText());
    } else if (advised || m_coach->tone() == CoachBar::Tone::Warning) {
        showTip();
    }
    Q_UNUSED(viaNumber)
    refreshRisk();
    refreshStatus();
}

// What went wrong when the last mine went off.
QString MinesweeperPage::lossText() const
{
    if (m_lastWrongFlag)
        return tr("One of the flags around that number was in the wrong place.");
    if (m_lastRisk < 0.0f)
        return {};
    const auto percent = [](float risk) { return std::clamp(int(std::lround(risk * 100.0f)), 1, 99); };
    if (m_lastRisk >= 0.9995f)
        return tr("The numbers around that tile already proved the mine.");
    if (m_lastBetterCell >= 0 && m_lastBetter <= 0.0005f)
        return tr("That tile was a mine with %1% probability - and there was a tile that was certainly safe.").arg(percent(m_lastRisk));
    if (m_lastBetterCell >= 0 && m_lastBetter < m_lastRisk - 0.02f)
        return tr("That tile was a mine with %1% probability. The best choice had only %2%.").arg(percent(m_lastRisk)).arg(percent(m_lastBetter));
    return tr("Bad luck: with %1% that was the safest tile on the field.").arg(percent(m_lastRisk));
}

void MinesweeperPage::secondChance()
{
    if (!m_game || !m_game->revive())
        return;
    // Already recorded as a loss: from here on it is played for the joy of finishing.
    m_accumMs = m_finalMs;
    m_finalMs = -1;
    m_clock.start();
    m_view->animateSecondChance();
    say(CoachBar::Tone::Good, tr("Back to the moment before the mine. This run no longer counts, so take your time."));
    if (m_game->isOver()) { // that mine was all that was left
        m_finalMs = elapsedMs();
        m_view->animateWin();
        onGameOver();
    } else {
        m_tick->start();
    }
    refreshStatus();
    refreshButtons();
    setFocus();
}

void MinesweeperPage::record(bool won, const QString& reason, bool* newRecord)
{
    if (newRecord)
        *newRecord = false;
    if (m_recorded || !m_game || !m_started)
        return;
    m_recorded = true;
    UserProfile* user = app().currentUser();
    if (!user)
        return;
    const int ms = int(std::max<qint64>(1, elapsedMs()));
    MatchRecord rec;
    rec.game = QString::fromLatin1(gameInfo(GameKind::Minesweeper).id);
    rec.mode = MatchMode::Solo;
    rec.result = won ? QStringLiteral("win") : QStringLiteral("loss");
    rec.reason = reason;
    rec.durationSec = ms / 1000;
    rec.rated = false;
    const bool clean = won && !m_assisted;
    bool improved = false;
    UserStore& store = app().users();
    switch (m_plan.mode) {
    case Mode::Classic:
        rec.aiLevel = m_plan.level;
        if (m_plan.level == kMinesweeperLevels) {
            rec.opponent = QStringLiteral("custom");
            store.recordMatch(*user, rec, 0);
            break;
        }
        rec.opponent = recordKey(m_plan.level, m_plan.type).section(QLatin1Char('/'), 1);
        store.recordMatch(*user, rec, 0);
        improved = clean && store.recordBestTime(*user, recordKey(m_plan.level, m_plan.type), ms);
        break;
    case Mode::Stages:
        rec.opponent = QStringLiteral("stage/%1").arg(m_plan.stage);
        store.recordMatch(*user, rec, 0);
        if (won) {
            store.raiseProgress(*user, mineprogress::stageStarsKey(m_plan.stage),
                                minesweeperStars(m_game->livesLost(), ms, m_plan.parSeconds, m_assisted));
            improved = clean && store.recordBestTime(*user, mineprogress::stageTimeKey(m_plan.stage), ms);
        }
        break;
    case Mode::Daily:
        rec.opponent = QStringLiteral("daily/%1").arg(m_plan.day);
        store.recordMatch(*user, rec, 0);
        if (won) {
            store.raiseProgress(*user, mineprogress::dailyStarsKey(m_plan.day),
                                minesweeperStars(m_game->livesLost(), ms, m_plan.parSeconds, m_assisted));
            improved = clean && store.recordBestTime(*user, mineprogress::dailyTimeKey(m_plan.day), ms);
        }
        break;
    }
    if (newRecord)
        *newRecord = improved;
    app().notifyStatsChanged();
}

void MinesweeperPage::onGameOver()
{
    const bool won = m_game->state() == Minesweeper::State::Won;
    const bool counts = !m_recorded;
    bool newRecord = false;
    record(won, won ? QStringLiteral("cleared") : QStringLiteral("mine"), &newRecord);
    refreshStatus();
    refreshButtons();
    if (won)
        app().play(Sfx::Win);
    int stars = -1;
    if (won && counts && m_plan.mode != Mode::Classic)
        stars = minesweeperStars(m_game->livesLost(), elapsedMs(), m_plan.parSeconds, m_assisted);
    showResult(won, newRecord, stars);
}

void MinesweeperPage::showResult(bool won, bool newRecord, int stars)
{
    const qint64 ms = elapsedMs();
    const int bv = m_game->threeBV();
    const int cleared = m_game->safeCellCount() > 0 ? 100 * m_game->revealedCount() / m_game->safeCellCount() : 0;
    UserProfile* user = app().currentUser();
    const bool classic = m_plan.mode == Mode::Classic;
    const bool custom = classic && m_plan.level == kMinesweeperLevels;
    const bool revived = m_game->wasRevived();
    // Inside a sentence: some languages say "the level Expert", but simply "Stage 5".
    const QString what = classic ? tr("%1", "a classic level inside a sentence").arg(levelName(m_plan.level))
                                 : (m_plan.mode == Mode::Stages ? tr("Stage %1").arg(m_plan.stage) : tr("Daily field"));
    int best = 0;
    if (user && !custom)
        best = user->bestTime(classic ? recordKey(m_plan.level, m_plan.type)
                                      : (m_plan.mode == Mode::Stages ? mineprogress::stageTimeKey(m_plan.stage)
                                                                     : mineprogress::dailyTimeKey(m_plan.day)));

    GameOverInfo info;
    info.title = won ? tr("Cleared!") : tr("Boom!");
    info.accent = won ? theme::kSuccess : theme::kDanger;
    info.celebrate = won;
    info.stars = stars;
    if (won && revived)
        info.subtitle = tr("%1 cleared with a second chance").arg(what);
    else if (won && newRecord)
        info.subtitle = tr("New personal best on %1!").arg(what);
    else if (won && m_assisted)
        info.subtitle = tr("%1 cleared - hints were used, so the time is not a record").arg(what);
    else if (won)
        info.subtitle = tr("%1 cleared in %2").arg(what, formatTime(ms));
    else
        info.subtitle = tr("You hit a mine on %1 with %2% of the field cleared").arg(what).arg(cleared);
    if (!won)
        info.note = lossText();
    else if (stars >= 0 && stars < 3) {
        QStringList missed;
        if (m_assisted)
            missed << tr("no hints");
        else {
            if (m_game->livesLost() > 0)
                missed << tr("no mine touched");
            if (ms > qint64(m_plan.parSeconds) * 1000)
                missed << tr("finish within %1").arg(formatTime(m_plan.parSeconds * 1000, false));
        }
        info.note = tr("Still open: %1").arg(missed.join(tr(", ")));
    } else if (m_plan.mode == Mode::Daily && stars > 0) {
        info.note = tr("Daily streak: %1").arg(std::max(1, mineprogress::dailyStreak(user, mineprogress::today())));
    }
    info.stats.append({ tr("Time"), formatTime(ms), QColor() });
    if (won)
        info.stats.append({ tr("3BV/s"), QString::number(ms > 0 ? bv * 1000.0 / ms : 0.0, 'f', 2), theme::kAccent });
    else
        info.stats.append({ tr("Cleared"), QStringLiteral("%1%").arg(cleared), theme::kWarning });
    if (!custom)
        info.stats.append({ tr("Best"), best > 0 ? formatTime(best) : QStringLiteral("-"), newRecord ? theme::kSuccess : QColor() });

    const bool nextStage = won && m_plan.mode == Mode::Stages && m_plan.stage < kMinesweeperStages;
    info.primaryText = nextStage ? tr("Next stage") : (won || classic ? tr("Play again") : tr("Try again"));
    if (nextStage)
        info.primaryIcon = icons::Icon::Play;
    if (!won && classic) {
        info.extraText = tr("Second chance");
        info.extraIcon = icons::Icon::Heart;
    } else if (nextStage && stars < 3) {
        info.extraText = tr("Try again");
        info.extraIcon = icons::Icon::Restart;
    }
    info.reviewText = tr("View the field");
    info.reviewIcon = icons::Icon::Eye;
    info.leaveText = tr("Back to games");

    // The bar below the field drops the last hint and says how it ended.
    say(won ? CoachBar::Tone::Good : CoachBar::Tone::Danger, won || info.note.isEmpty() ? info.subtitle : info.note);

    // Let the explosion / victory wave play first.
    const qreal pace = app().animationFactor();
    const int ticket = m_ticket;
    QTimer::singleShot(pace <= 0 ? 350 : int((won ? 1250 : 1150) * pace), this, [this, info, ticket, won, nextStage] {
        if (!isVisible() || ticket != m_ticket)
            return;
        auto* overlay = new GameOverOverlay(window(), info);
        const auto onwards = [this, nextStage] {
            if (nextStage)
                startStage(m_plan.stage + 1);
            else
                restart();
        };
        connect(overlay, &GameOverOverlay::playAgain, this, onwards);
        connect(overlay, &GameOverOverlay::extra, this, [this, won] {
            if (won)
                restart();
            else
                secondChance();
        });
        connect(overlay, &GameOverOverlay::review, this, [this, won, onwards, info] {
            if (!won) {
                m_view->animateLoss(false); // now every mine may be seen
                if (m_lastBetterCell >= 0 && m_lastBetter < m_lastRisk - 0.02f)
                    m_view->showHint(m_lastBetterCell, m_lastBetter <= 0.0005f ? 0 : 3);
            }
            say(won ? CoachBar::Tone::Good : CoachBar::Tone::Danger, won || info.note.isEmpty() ? info.subtitle : info.note, info.primaryText,
                onwards);
            setFocus();
        });
        connect(overlay, &GameOverOverlay::leave, this, [this] { emit exitRequested(false); });
        overlay->open();
        if (info.celebrate)
            Confetti::burst(window());
    });
}

// ------------------------------------------------------------------ help

void MinesweeperPage::say(CoachBar::Tone tone, const QString& text, const QString& primary, std::function<void()> onPrimary,
                          const QString& secondary, std::function<void()> onSecondary)
{
    m_coachPrimary = std::move(onPrimary);
    m_coachSecondary = std::move(onSecondary);
    m_coach->setMessage(tone, text, primary, secondary);
}

void MinesweeperPage::showTip()
{
    static const char* const kTips[] = {
        QT_TR_NOOP("A number tells how many mines touch that tile. Left-click opens a tile, right-click plants a flag."),
        QT_TR_NOOP("When a number has all its flags, click the number: everything else around it opens at once."),
        QT_TR_NOOP("Count the closed tiles around a number. Exactly as many as the number? Then all of them are mines - click it to flag them."),
        QT_TR_NOOP("Rest the mouse on a number to see which closed tiles it is talking about."),
        QT_TR_NOOP("1-2-1 along a wall: the mines are next to the two 1s, the tile next to the 2 is safe."),
        QT_TR_NOOP("1-2-2-1 along a wall: the mines are next to the two 2s."),
        QT_TR_NOOP("Compare two neighbouring numbers: if one sees all closed tiles of the other, just subtract."),
        QT_TR_NOOP("Stuck? Press H and Plota explains the next logical step."),
        QT_TR_NOOP("Press R for the risk map: the chance of a mine on every closed tile."),
        QT_TR_NOOP("Near the end, count: the mines that are left often decide the last corners."),
        QT_TR_NOOP("In a corner every number has only few neighbours - that is often where the logic starts."),
        QT_TR_NOOP("Keyboard: arrows move, Space opens, X flags, H helps, P pauses, N starts over."),
    };
    constexpr int kCount = int(std::size(kTips));
    // The first stages teach one idea each; later any tip may come along.
    const int index = m_plan.mode == Mode::Stages && m_plan.stage <= 10 ? m_plan.stage - 1 : m_tip++ % kCount;
    if (m_game && m_game->isGenerated() && m_game->wantsNoGuess() && !m_game->isGuessFree()) {
        say(CoachBar::Tone::Quiet, tr("With so many mines there was no field without guessing. You may need some luck here."));
        return;
    }
    if (!m_sizeTipShown && isVisible() && !window()->isFullScreen() && m_view->tileSize() < 24.0) {
        m_sizeTipShown = true;
        say(CoachBar::Tone::Tip, tr("Small tiles? Full screen gives the whole room to the field."), tr("Full screen (F11)"),
            [this] { emit immersiveToggled(); });
        return;
    }
    say(CoachBar::Tone::Quiet, tr(kTips[index % kCount]));
}

bool MinesweeperPage::confirmAssist()
{
    if (m_assisted || m_assistWarned || m_plan.mode == Mode::Classic || m_recorded)
        return true;
    m_assistWarned = true;
    say(CoachBar::Tone::Warning, tr("With help this field earns one star at most. Ask again if that is fine."));
    return false;
}

void MinesweeperPage::giveHint()
{
    if (!m_game || m_game->isOver() || m_paused || m_preparing)
        return;
    if (!m_game->isGenerated()) {
        m_view->showHint(m_game->bestGuess(), 0);
        say(CoachBar::Tone::Tip, tr("Click any tile to begin - the first click is always safe."));
        return;
    }
    if (m_step.isValid()) {
        applyHint(); // asked twice: do it
        return;
    }
    if (!confirmAssist())
        return;
    m_assisted = true;
    refreshStatus();
    const QString doIt = tr("Do it (H)");
    // A flag in the wrong place comes first: it would spoil everything that follows.
    if (const auto h = m_game->hint(); h && !h->mine && m_game->isFlagged(h->cell)) {
        m_step.rule = MineRule::Single;
        m_step.safe = { h->cell };
        m_view->showStep(m_step);
        say(CoachBar::Tone::Warning, tr("This flag is wrong: the numbers prove that there is no mine here."), doIt, [this] { applyHint(); });
        return;
    }
    m_step = m_game->explainedHint();
    if (!m_step.isValid()) {
        const int guess = m_game->bestGuess();
        if (guess < 0)
            return;
        m_view->showHint(guess, 3);
        const int percent = std::clamp(int(std::lround(m_game->odds(guess).risk * 100.0f)), 0, 100);
        say(CoachBar::Tone::Warning, tr("Logic alone does not help here. This is your best guess: the risk is %1%.").arg(percent));
        return;
    }
    m_view->showStep(m_step);
    const int number = m_step.sources.empty() ? 0 : m_game->adjacentMines(m_step.sources.front());
    const bool safe = !m_step.safe.empty();
    const bool both = safe && !m_step.mines.empty();
    QString text;
    switch (m_step.rule) {
    case MineRule::Single:
        text = safe ? tr("This %1 has already found all its mines, so the other tiles around it are safe.").arg(number)
                    : tr("There are only as many closed tiles left around this %1 as it needs: all of them are mines.").arg(number);
        break;
    case MineRule::Pair:
        text = both   ? tr("Compare the two marked numbers: only one arrangement suits both. Green is safe, red is a mine.")
               : safe ? tr("Compare the two marked numbers: the mines of one lie completely within reach of the other. That leaves the green tiles safe.")
                      : tr("Compare the two marked numbers: the bigger one needs more mines than they can share. The red tiles must be mines.");
        break;
    case MineRule::Chain:
        text = both   ? tr("These numbers only fit together in one way. Green is safe, red is a mine.")
               : safe ? tr("Look at the marked numbers together: a mine on the green tiles would leave one of them unsatisfied.")
                      : tr("Look at the marked numbers together: without a mine on the red tiles one of them would come up short.");
        break;
    default:
        text = both   ? tr("Count the mines that are left on the whole field: only this arrangement uses exactly that many.")
               : safe ? tr("Count the mines that are left on the whole field: none of them can be on the green tiles.")
                      : tr("Count the mines that are left on the whole field: they need all of the red tiles.");
        break;
    }
    say(CoachBar::Tone::Tip, text, doIt, [this] { applyHint(); });
}

// The player went on without waiting for the hint, so it is out of date.
void MinesweeperPage::dropHint()
{
    const bool advised = m_step.isValid() || m_view->hintVisible();
    m_step = {};
    if (!advised)
        return;
    m_view->clearHint();
    showTip();
}

void MinesweeperPage::applyHint()
{
    if (!m_step.isValid() || !m_game || m_game->isOver() || m_paused)
        return;
    const MineStep step = m_step;
    m_step = {};
    m_view->clearHint();
    for (int c : step.mines)
        if (!m_game->isFlagged(c))
            toggleFlag(c);
    for (int c : step.safe) {
        if (m_game->isFlagged(c))
            toggleFlag(c);
        revealCell(c);
    }
    if (!m_game->isOver())
        showTip();
}

void MinesweeperPage::toggleRiskMap()
{
    if (!m_game || m_paused || m_preparing || m_game->isOver())
        return;
    if (!m_game->isGenerated()) {
        say(CoachBar::Tone::Tip, tr("Open a tile first - then the risk map has something to work with."));
        return;
    }
    if (!m_riskMap && !confirmAssist())
        return;
    m_riskMap = !m_riskMap;
    if (m_riskMap) {
        m_assisted = true;
        say(CoachBar::Tone::Tip, tr("Risk map: the chance of a mine on every closed tile. Green is certainly safe, red certainly a mine."));
    } else {
        showTip();
    }
    refreshRisk();
    refreshButtons();
    refreshStatus();
}

void MinesweeperPage::refreshRisk()
{
    if (m_riskMap && m_game && m_game->state() == Minesweeper::State::Playing)
        m_view->setRiskMap(m_game->risks());
    else
        m_view->setRiskMap({});
}

// ------------------------------------------------------------------ chrome

void MinesweeperPage::refreshStatus()
{
    if (!m_game)
        return;
    MinesweeperHud::State s;
    s.minesLeft = m_game->minesLeft();
    s.lives = m_game->setup().lives;
    s.livesLeft = m_game->livesLeft();
    s.progress = m_game->safeCellCount() > 0 ? qreal(m_game->revealedCount()) / m_game->safeCellCount() : 0.0;
    s.time = formatTime(elapsedMs(), false);
    if (m_plan.parSeconds > 0 && m_plan.mode != Mode::Classic) {
        s.par = formatTime(m_plan.parSeconds * 1000, false);
        s.parMissed = m_assisted || elapsedMs() > qint64(m_plan.parSeconds) * 1000;
    }
    s.accent = theme::kAccent;
    if (m_preparing) {
        s.status = tr("Laying the mines...");
    } else {
        switch (m_game->state()) {
        case Minesweeper::State::Ready: s.status = tr("Click any tile to start - the first click is always safe"); break;
        case Minesweeper::State::Playing:
            if (m_paused) {
                s.status = tr("Paused");
                s.accent = theme::kWarning;
            } else if (m_view->flagMode()) {
                s.status = tr("Flag mode: clicks place flags");
                s.accent = QColor(0xF4, 0x3F, 0x5E);
            } else if (!m_started) {
                s.status = tr("The clock starts with your first move");
            } else if (m_game->wasRevived()) {
                s.status = tr("Second chance - just for fun");
                s.accent = theme::kSuccess;
            } else if (m_assisted) {
                s.status = m_plan.mode == Mode::Classic ? tr("With help - no record") : tr("With help - one star at most");
                s.accent = theme::kWarning;
            } else {
                s.status = tr("Clear every safe tile");
                s.accent = theme::kAccent2;
            }
            break;
        case Minesweeper::State::Won:
            s.status = tr("Cleared in %1!").arg(formatTime(elapsedMs()));
            s.accent = theme::kSuccess;
            break;
        case Minesweeper::State::Lost:
            s.status = tr("Boom! You hit a mine");
            s.accent = theme::kDanger;
            break;
        }
    }
    m_hud->setState(s);
}

void MinesweeperPage::refreshButtons()
{
    const bool running = m_game && !m_game->isOver() && !m_preparing;
    m_soundBtn->setIcon(icons::icon(app().soundEnabled() ? icons::Icon::SoundOn : icons::Icon::SoundOff));
    m_hintBtn->setEnabled(running);
    m_riskBtn->setEnabled(running);
    m_riskBtn->setIcon(icons::icon(icons::Icon::Percent, m_riskMap ? theme::kAccent : theme::kText));
    m_pauseBtn->setEnabled(running && m_started);
    m_pauseBtn->setIcon(icons::icon(m_paused ? icons::Icon::Play : icons::Icon::Pause, m_paused ? theme::kAccent : theme::kText));
    m_pauseBtn->setToolTip(m_paused ? tr("Continue (P)") : tr("Pause (P)"));
}

void MinesweeperPage::refreshSide()
{
    m_panel->setTab(int(m_plan.mode));
    m_panel->setLevel(m_plan.mode == Mode::Classic ? m_plan.level : -1);
    m_panel->setFieldType(m_plan.type);
    m_panel->setStage(m_plan.mode == Mode::Stages ? m_plan.stage : 0);
    m_panel->setDay(m_plan.mode == Mode::Daily ? m_plan.day : 0);
    m_panel->refresh();
}

void MinesweeperPage::activateCursor(bool flag)
{
    if (!m_game || m_game->isOver())
        return;
    if (!m_view->cursorVisible()) {
        m_view->moveCursor(0, 0); // first press shows where the cursor is
        return;
    }
    const int cell = m_view->cursorCell();
    if (flag || (m_view->flagMode() && !m_game->isRevealed(cell))) {
        toggleFlag(cell);
        return;
    }
    if (m_game->isRevealed(cell))
        chordCell(cell);
    else if (!m_game->isFlagged(cell))
        revealCell(cell);
}

void MinesweeperPage::keyPressEvent(QKeyEvent* event)
{
    if (m_paused && event->key() != Qt::Key_M && event->key() != Qt::Key_N && event->key() != Qt::Key_F2) {
        if (event->key() == Qt::Key_P || event->key() == Qt::Key_Pause || event->key() == Qt::Key_Space ||
            event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
            resume();
        else
            PlayPage::keyPressEvent(event);
        return;
    }
    switch (event->key()) {
    case Qt::Key_Left:
        m_view->moveCursor(-1, 0);
        return;
    case Qt::Key_Right:
        m_view->moveCursor(1, 0);
        return;
    case Qt::Key_Up:
        m_view->moveCursor(0, -1);
        return;
    case Qt::Key_Down:
        m_view->moveCursor(0, 1);
        return;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        activateCursor(false);
        return;
    case Qt::Key_X:
        activateCursor(true);
        return;
    case Qt::Key_P:
    case Qt::Key_Pause:
        togglePause();
        return;
    case Qt::Key_M:
        toggleMusic(window());
        return;
    case Qt::Key_H:
        giveHint();
        return;
    case Qt::Key_R:
        toggleRiskMap();
        return;
    case Qt::Key_N:
    case Qt::Key_F2:
        confirmThen([this] { restart(); });
        return;
    case Qt::Key_F:
        m_view->setFlagMode(!m_view->flagMode());
        m_panel->setFlagMode(m_view->flagMode());
        refreshStatus();
        return;
    default:
        break;
    }
    PlayPage::keyPressEvent(event);
}

void MinesweeperPage::showEvent(QShowEvent* event)
{
    PlayPage::showEvent(event);
    refreshSide();
    refreshButtons();
    setFocus();
    // Only now the size of the tiles is known.
    QTimer::singleShot(0, this, [this] {
        if (!m_sizeTipShown && !m_started && isVisible() && m_view->tileSize() < 24.0)
            showTip();
    });
}

} // namespace plota
