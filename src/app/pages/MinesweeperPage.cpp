#include "MinesweeperPage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "game/MinesweeperView.h"
#include "games/Minesweeper.h"
#include "overlays/Dialogs.h"
#include "overlays/GameOver.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"

#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QRandomGenerator>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

namespace plota {

namespace {

QString pillStyle(const QColor& color)
{
    return QStringLiteral("QLabel { background: rgba(%1,%2,%3,0.14); color: %4; border: 1px solid rgba(%1,%2,%3,0.35);"
                          " border-radius: 15px; padding: 6px 16px; font-weight: 700; }")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.lighter(130).name());
}

QWidget* captioned(const QString& caption, QWidget* control, QWidget* parent)
{
    auto* w = new QWidget(parent);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    l->addWidget(makeLabel(caption, QStringLiteral("muted")));
    l->addWidget(control);
    return w;
}

QWidget* switchRow(ToggleSwitch* toggle, const QString& title, const QString& detail, QWidget* parent)
{
    auto* w = new QWidget(parent);
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(10);
    auto* texts = new QVBoxLayout;
    texts->setSpacing(0);
    texts->addWidget(makeLabel(title, QString(), w));
    auto* d = makeLabel(detail, QStringLiteral("muted"), w);
    d->setWordWrap(true);
    texts->addWidget(d);
    l->addLayout(texts, 1);
    l->addWidget(toggle, 0, Qt::AlignVCenter);
    return w;
}

} // namespace

QString MinesweeperPage::levelName(int level)
{
    switch (level) {
    case 0: return tr("Beginner");
    case 1: return tr("Intermediate");
    default: return tr("Expert");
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

QString MinesweeperPage::recordKey(int level)
{
    return QStringLiteral("minesweeper/") + QString::fromLatin1(minesweeperLevel(level).id);
}

MinesweeperPage::MinesweeperPage(QWidget* parent)
    : PlayPage(parent)
    , m_tick(new QTimer(this))
{
    m_level = std::clamp(app().value(QStringLiteral("minesweeper/level"), 0).toInt(), 0, kMinesweeperLevels - 1);
    m_noGuess = app().value(QStringLiteral("minesweeper/noGuess"), true).toBool();
    buildUi();
    m_tick->setInterval(200);
    connect(m_tick, &QTimer::timeout, this, &MinesweeperPage::refreshStatus);
    connect(&app(), &AppContext::statsChanged, this, &MinesweeperPage::refreshSide);
    startNew(m_level, m_noGuess);
}

MinesweeperPage::~MinesweeperPage() = default;

void MinesweeperPage::buildUi()
{
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(26, 20, 26, 22);
    root->setSpacing(22);

    auto* left = new QVBoxLayout;
    left->setSpacing(10);
    auto* bar = new QHBoxLayout;
    bar->setSpacing(8);
    m_backBtn = makeIconButton(icons::Icon::Back, tr("Back"));
    bar->addWidget(m_backBtn);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(0);
    m_title = makeLabel(gameInfo(GameKind::Minesweeper).name(), QStringLiteral("h1"));
    m_subtitle = makeLabel(QString(), QStringLiteral("dim"));
    titles->addWidget(m_title);
    titles->addWidget(m_subtitle);
    bar->addSpacing(6);
    bar->addLayout(titles);
    bar->addStretch();
    m_hintBtn = makeIconButton(icons::Icon::Hint, tr("Hint (H)"));
    m_pauseBtn = makeIconButton(icons::Icon::Pause, tr("Pause (P)"));
    m_newBtn = makeIconButton(icons::Icon::Restart, tr("New game (N)"));
    m_musicBtn = makeMusicButton();
    m_soundBtn = makeIconButton(icons::Icon::SoundOn, tr("Sound on/off"));
    m_rulesBtn = makeIconButton(icons::Icon::Rules, tr("How to play"));
    for (QPushButton* b : { m_hintBtn, m_pauseBtn, m_newBtn, m_musicBtn, m_soundBtn, m_rulesBtn })
        bar->addWidget(b);
    left->addLayout(bar);

    auto* pills = new QHBoxLayout;
    pills->setSpacing(10);
    pills->addStretch();
    m_mines = new QLabel(this);
    m_mines->setStyleSheet(pillStyle(QColor(0xF4, 0x3F, 0x5E)));
    m_mines->setToolTip(tr("Mines left (mines minus flags)"));
    m_time = new QLabel(this);
    m_time->setStyleSheet(pillStyle(theme::kAccent));
    m_time->setToolTip(tr("Time"));
    m_time->setMinimumWidth(96);
    m_time->setAlignment(Qt::AlignCenter);
    m_status = new QLabel(this);
    m_status->setAlignment(Qt::AlignCenter);
    pills->addWidget(m_mines);
    pills->addWidget(m_status);
    pills->addWidget(m_time);
    pills->addStretch();
    left->addLayout(pills);

    m_view = new MinesweeperView(this);
    left->addWidget(m_view, 1);
    root->addLayout(left, 1);

    auto* side = makeCard(this);
    side->setFixedWidth(330);
    auto* sl = new QVBoxLayout(side);
    sl->setContentsMargins(18, 18, 18, 18);
    sl->setSpacing(12);
    m_levelSeg = new SegmentedControl(side);
    for (int i = 0; i < kMinesweeperLevels; ++i)
        m_levelSeg->addOption(levelName(i), i);
    sl->addWidget(captioned(tr("Difficulty"), m_levelSeg, side));
    auto* sizes = makeLabel(tr("9 \u00D7 9 \u00B7 10 mines   |   16 \u00D7 16 \u00B7 40   |   30 \u00D7 16 \u00B7 99"), QStringLiteral("muted"), side);
    sizes->setWordWrap(true);
    sl->addWidget(sizes);
    m_noGuessSwitch = new ToggleSwitch(side);
    sl->addWidget(switchRow(m_noGuessSwitch, tr("No guessing"), tr("Every board can be cleared by logic alone"), side));
    m_flagSwitch = new ToggleSwitch(side);
    sl->addWidget(switchRow(m_flagSwitch, tr("Flag mode (F)"), tr("Clicks place flags - handy on touchpads"), side));
    sl->addWidget(makeDivider(side));

    auto* tiles = new QHBoxLayout;
    tiles->setSpacing(8);
    for (const QString& caption : { tr("Played"), tr("Won"), tr("Win rate") }) {
        auto* tile = new StatTile(caption, side);
        m_tiles.append(tile);
        tiles->addWidget(tile);
    }
    sl->addLayout(tiles);

    sl->addWidget(makeLabel(tr("Your best times"), QStringLiteral("h3"), side));
    for (int i = 0; i < kMinesweeperLevels; ++i) {
        auto* row = new QHBoxLayout;
        row->addWidget(makeLabel(levelName(i), QStringLiteral("dim"), side), 1);
        auto* value = makeLabel(QStringLiteral("-"), QString(), side);
        value->setFont(theme::font(10.5, QFont::Bold));
        m_bests.append(value);
        row->addWidget(value);
        sl->addLayout(row);
    }
    sl->addWidget(makeDivider(side));
    m_boardTitle = makeLabel(QString(), QStringLiteral("h3"), side);
    sl->addWidget(m_boardTitle);
    m_board = new QWidget(side);
    auto* boardGrid = new QGridLayout(m_board);
    boardGrid->setContentsMargins(0, 0, 0, 0);
    boardGrid->setHorizontalSpacing(10);
    boardGrid->setVerticalSpacing(6);
    boardGrid->setColumnStretch(1, 1);
    sl->addWidget(m_board);
    sl->addStretch();
    auto* tip = makeLabel(tr("Tip: click a number whose mines are all flagged to open its neighbours. "
                             "Keyboard: arrows move, Space opens, X flags, P pauses."),
                          QStringLiteral("muted"), side);
    tip->setWordWrap(true);
    sl->addWidget(tip);
    root->addWidget(side);

    m_levelSeg->setCurrentIndex(m_level);
    m_noGuessSwitch->setChecked(m_noGuess);

    connect(m_backBtn, &QPushButton::clicked, this, &MinesweeperPage::requestExit);
    connect(m_hintBtn, &QPushButton::clicked, this, &MinesweeperPage::giveHint);
    connect(m_pauseBtn, &QPushButton::clicked, this, &MinesweeperPage::togglePause);
    connect(m_view, &MinesweeperView::resumeRequested, this, &MinesweeperPage::resume);
    // Switching to another window pauses a running game (the field is hidden meanwhile).
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        static const bool headless = QGuiApplication::platformName() == QLatin1String("offscreen") ||
                                     QGuiApplication::platformName() == QLatin1String("minimal");
        if (state != Qt::ApplicationActive && !headless && isVisible() && isMatchInProgress() && !m_paused)
            pause();
    });
    // The page keeps the keyboard: clicking a control must not steal arrows and Space.
    for (QAbstractButton* b : findChildren<QAbstractButton*>())
        b->setFocusPolicy(Qt::NoFocus);
    for (SegmentedControl* s : findChildren<SegmentedControl*>())
        s->setFocusPolicy(Qt::NoFocus);
    setFocusPolicy(Qt::StrongFocus);
    connect(m_newBtn, &QPushButton::clicked, this, [this] { confirmThen([this] { restart(); }); });
    connect(m_soundBtn, &QPushButton::clicked, this, [this] {
        app().setSoundEnabled(!app().soundEnabled());
        refreshButtons();
    });
    connect(m_rulesBtn, &QPushButton::clicked, this, [this] { showRules(window(), GameKind::Minesweeper); });
    connect(m_levelSeg, &SegmentedControl::currentIndexChanged, this, [this](int index) {
        if (index == m_level)
            return;
        confirmThen([this, index] { startNew(index, m_noGuess); });
        m_levelSeg->setCurrentIndex(m_level); // reverted unless the new game starts
    });
    connect(m_noGuessSwitch, &QAbstractButton::toggled, this, [this](bool on) {
        m_noGuess = on;
        app().setValue(QStringLiteral("minesweeper/noGuess"), on);
        if (m_game && !m_started)
            startNew(m_level, on); // nothing played yet: apply immediately
        else
            Toast::show(window(), tr("Applies from the next game"));
    });
    connect(m_flagSwitch, &QAbstractButton::toggled, this, [this](bool on) { m_view->setFlagMode(on); });
    connect(m_view, &MinesweeperView::revealRequested, this, &MinesweeperPage::revealCell);
    connect(m_view, &MinesweeperView::flagRequested, this, &MinesweeperPage::toggleFlag);
    connect(m_view, &MinesweeperView::chordRequested, this, &MinesweeperPage::chordCell);
}

void MinesweeperPage::startNew(int level, bool noGuess)
{
    m_level = std::clamp(level, 0, kMinesweeperLevels - 1);
    m_noGuess = noGuess;
    app().setValue(QStringLiteral("minesweeper/level"), m_level);
    app().setValue(QStringLiteral("minesweeper/noGuess"), m_noGuess);
    const MinesweeperLevel& L = minesweeperLevel(m_level);
    m_game = std::make_unique<Minesweeper>(L.cols, L.rows, L.mines, QRandomGenerator::global()->generate64(), m_noGuess);
    m_view->setGame(m_game.get());
    m_view->setInteractive(true);
    m_hintsUsed = false;
    m_recorded = false;
    m_started = false;
    m_paused = false;
    m_accumMs = 0;
    m_finalMs = -1;
    m_noteStep = 2;
    m_tick->stop();
    {
        const QSignalBlocker block(m_levelSeg);
        m_levelSeg->setCurrentIndex(m_level);
    }
    {
        const QSignalBlocker block(m_noGuessSwitch);
        m_noGuessSwitch->setChecked(m_noGuess);
    }
    m_subtitle->setText(tr("%1 \u00B7 %2 \u00D7 %3 \u00B7 %4 mines").arg(levelName(m_level)).arg(L.cols).arg(L.rows).arg(L.mines));
    refreshStatus();
    refreshSide();
    refreshButtons();
    if (isVisible())
        setFocus(); // keyboard play continues after "Play again"
}

void MinesweeperPage::restart()
{
    startNew(m_level, m_noGuess);
}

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
        emit exitRequested(false);
    });
}

void MinesweeperPage::closeSession()
{
    m_tick->stop();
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

void MinesweeperPage::pause()
{
    if (m_paused || !isMatchInProgress())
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
    if (isMatchInProgress())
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

void MinesweeperPage::revealCell(int cell)
{
    if (!m_game || m_game->isOver() || m_paused || cell < 0 || cell >= m_game->cellCount())
        return;
    const bool first = !m_game->isGenerated();
    const std::vector<int> opened = m_game->reveal(cell);
    if (opened.empty())
        return;
    if (first) {
        m_started = true;
        m_accumMs = 0;
        m_clock.start();
        m_tick->start();
        refreshButtons();
    }
    if (m_game->state() != Minesweeper::State::Lost)
        playOpenSound(opened.size(), first);
    afterReveal(opened, cell);
}

void MinesweeperPage::chordCell(int cell)
{
    if (!m_game || m_paused)
        return;
    if (!m_game->canChord(cell)) {
        if (!m_game->isRevealed(cell) || m_game->isOver() || m_game->adjacentMines(cell) == 0)
            return;
        // Only complain when there is something left to open: clicking a finished number is fine.
        std::array<int, 8> nb {};
        const int count = m_game->neighbours(cell, nb);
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
    const std::vector<int> opened = m_game->chord(cell);
    if (m_game->state() != Minesweeper::State::Lost)
        playOpenSound(opened.size(), false);
    afterReveal(opened, cell);
}

void MinesweeperPage::toggleFlag(int cell)
{
    if (!m_game || m_paused || !m_game->toggleFlag(cell))
        return;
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

void MinesweeperPage::afterReveal(const std::vector<int>& opened, int origin)
{
    if (m_game->state() == Minesweeper::State::Lost) {
        m_finalMs = elapsedMs();
        m_tick->stop();
        m_view->animateReveal(opened, origin);
        m_view->animateLoss();
        app().play(Sfx::Boom);
        onGameOver();
        return;
    }
    m_view->animateReveal(opened, origin);
    if (m_game->state() == Minesweeper::State::Won) {
        m_finalMs = elapsedMs();
        m_tick->stop();
        m_view->animateWin();
        onGameOver();
    }
    refreshStatus();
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
    MatchRecord rec;
    rec.game = QString::fromLatin1(gameInfo(GameKind::Minesweeper).id);
    rec.mode = MatchMode::Solo;
    rec.opponent = QString::fromLatin1(minesweeperLevel(m_level).id);
    rec.aiLevel = m_level;
    rec.result = won ? QStringLiteral("win") : QStringLiteral("loss");
    rec.reason = reason;
    rec.durationSec = int(elapsedMs() / 1000);
    rec.rated = false;
    app().users().recordMatch(*user, rec, 0);
    if (won && !m_hintsUsed) {
        const bool improved = app().users().recordBestTime(*user, recordKey(m_level), int(std::max<qint64>(1, elapsedMs())));
        if (newRecord)
            *newRecord = improved;
    }
    app().notifyStatsChanged();
}

void MinesweeperPage::onGameOver()
{
    const bool won = m_game->state() == Minesweeper::State::Won;
    bool newRecord = false;
    record(won, won ? QStringLiteral("cleared") : QStringLiteral("mine"), &newRecord);
    refreshStatus();
    refreshButtons();
    const qint64 ms = elapsedMs();
    const int level = m_level;
    const int bv = m_game->threeBV();
    const int cleared = m_game->safeCellCount() > 0 ? 100 * m_game->revealedCount() / m_game->safeCellCount() : 0;
    UserProfile* user = app().currentUser();
    const int best = user ? user->bestTime(recordKey(level)) : 0;
    if (won)
        app().play(Sfx::Win);

    GameOverInfo info;
    info.title = won ? tr("Cleared!") : tr("Boom!");
    info.accent = won ? theme::kSuccess : theme::kDanger;
    info.celebrate = won;
    if (won && newRecord)
        info.subtitle = tr("New personal best on %1!").arg(levelName(level));
    else if (won && m_hintsUsed)
        info.subtitle = tr("%1 cleared - hints were used, so the time is not a record").arg(levelName(level));
    else if (won)
        info.subtitle = tr("%1 cleared in %2").arg(levelName(level), formatTime(ms));
    else
        info.subtitle = tr("You hit a mine on %1 with %2% of the field cleared").arg(levelName(level)).arg(cleared);
    info.stats.append({ tr("Time"), formatTime(ms), QColor() });
    if (won)
        info.stats.append({ tr("3BV/s"), QString::number(ms > 0 ? bv * 1000.0 / ms : 0.0, 'f', 2), theme::kAccent });
    else
        info.stats.append({ tr("Cleared"), QStringLiteral("%1%").arg(cleared), theme::kWarning });
    info.stats.append({ tr("Best"), best > 0 ? formatTime(best) : QStringLiteral("-"), newRecord ? theme::kSuccess : QColor() });
    info.primaryText = tr("Play again");
    info.leaveText = tr("Back to games");
    info.showReview = false;

    // Let the explosion / victory wave play first.
    const qreal pace = app().animationFactor();
    QTimer::singleShot(pace <= 0 ? 350 : int((won ? 1250 : 1500) * pace), this, [this, info] {
        if (!isVisible())
            return;
        auto* overlay = new GameOverOverlay(window(), info);
        connect(overlay, &GameOverOverlay::playAgain, this, [this] { restart(); });
        connect(overlay, &GameOverOverlay::leave, this, [this] { emit exitRequested(false); });
        overlay->open();
        if (info.celebrate)
            Confetti::burst(window());
    });
}

void MinesweeperPage::giveHint()
{
    if (!m_game || m_game->isOver() || m_paused)
        return;
    if (!m_game->isGenerated()) {
        m_view->showHint(m_game->bestGuess(), 0);
        Toast::show(window(), tr("Click any tile to begin - the first click is always safe."));
        return;
    }
    m_hintsUsed = true;
    if (const auto h = m_game->hint()) {
        const bool wrongFlag = !h->mine && m_game->isFlagged(h->cell);
        m_view->showHint(h->cell, wrongFlag ? 2 : (h->mine ? 1 : 0));
        Toast::show(window(), wrongFlag ? tr("This flag is wrong - there is no mine here.")
                                        : (h->mine ? tr("This tile must be a mine - flag it.") : tr("This tile is safe to open.")),
                    wrongFlag ? Toast::Warning : Toast::Info);
    } else {
        const int guess = m_game->bestGuess();
        if (guess >= 0) {
            m_view->showHint(guess, 3);
            Toast::show(window(), tr("No safe tile can be deduced - this is your best guess."), Toast::Warning);
        }
    }
}

void MinesweeperPage::refreshStatus()
{
    if (!m_game)
        return;
    m_mines->setText(QStringLiteral("\u2691  %1").arg(m_game->minesLeft()));
    m_time->setText(QStringLiteral("\u23F1  %1").arg(formatTime(elapsedMs(), false)));
    QString text;
    QColor color = theme::kAccent;
    switch (m_game->state()) {
    case Minesweeper::State::Ready:
        text = tr("Click any tile to start - the first click is always safe");
        break;
    case Minesweeper::State::Playing:
        if (m_paused) {
            text = tr("Paused");
            color = theme::kWarning;
            break;
        }
        text = m_view->flagMode() ? tr("Flag mode: clicks place flags") : tr("Clear every safe tile");
        color = m_view->flagMode() ? QColor(0xF4, 0x3F, 0x5E) : theme::kAccent2;
        break;
    case Minesweeper::State::Won:
        text = tr("Cleared in %1!").arg(formatTime(elapsedMs()));
        color = theme::kSuccess;
        break;
    case Minesweeper::State::Lost:
        text = tr("Boom! You hit a mine");
        color = theme::kDanger;
        break;
    }
    m_status->setText(text);
    m_status->setStyleSheet(pillStyle(color));
}

void MinesweeperPage::refreshButtons()
{
    m_soundBtn->setIcon(icons::icon(app().soundEnabled() ? icons::Icon::SoundOn : icons::Icon::SoundOff));
    m_hintBtn->setEnabled(m_game && !m_game->isOver());
    m_pauseBtn->setEnabled(isMatchInProgress());
    m_pauseBtn->setIcon(icons::icon(m_paused ? icons::Icon::Play : icons::Icon::Pause, m_paused ? theme::kAccent : theme::kText));
    m_pauseBtn->setToolTip(m_paused ? tr("Continue (P)") : tr("Pause (P)"));
}

void MinesweeperPage::refreshSide()
{
    UserProfile* user = app().currentUser();
    const GameStats s = user ? user->stats.value(QString::fromLatin1(gameInfo(GameKind::Minesweeper).id)) : GameStats();
    m_tiles[0]->setValue(QString::number(s.played()));
    m_tiles[1]->setValue(QString::number(s.wins), theme::kSuccess);
    m_tiles[2]->setValue(s.played() ? QStringLiteral("%1%").arg(qRound(100.0 * s.wins / s.played())) : QStringLiteral("-"), theme::kAccent);
    for (int i = 0; i < m_bests.size(); ++i) {
        const int best = user ? user->bestTime(recordKey(i)) : 0;
        m_bests[i]->setText(best > 0 ? formatTime(best) : QStringLiteral("-"));
        m_bests[i]->setStyleSheet(best > 0 ? QStringLiteral("color: %1;").arg(theme::kSuccess.name()) : QString());
    }
    // Local leaderboard for the current difficulty.
    m_boardTitle->setText(tr("Local records - %1").arg(levelName(m_level)));
    struct Entry {
        QString name;
        int ms;
        bool me;
    };
    QList<Entry> entries;
    for (const auto& u : app().users().users()) {
        const int best = u->bestTime(recordKey(m_level));
        if (best > 0)
            entries.append({ u->displayName, best, u.get() == user });
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.ms < b.ms; });
    auto* grid = static_cast<QGridLayout*>(m_board->layout());
    while (QLayoutItem* item = grid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    if (entries.isEmpty()) {
        grid->addWidget(makeLabel(tr("No records yet - be the first!"), QStringLiteral("muted"), m_board), 0, 0, 1, 3);
        return;
    }
    for (int i = 0; i < std::min<int>(5, int(entries.size())); ++i) {
        const Entry& e = entries[i];
        const QString color = QStringLiteral("color: %1;").arg(e.me ? theme::kAccent.name() : theme::kText.name());
        auto* rank = makeLabel(QStringLiteral("%1.").arg(i + 1), QStringLiteral("muted"), m_board);
        auto* name = makeLabel(e.name, QString(), m_board);
        name->setStyleSheet(color);
        auto* time = makeLabel(formatTime(e.ms), QString(), m_board);
        time->setFont(theme::font(10, QFont::Bold));
        time->setStyleSheet(color);
        grid->addWidget(rank, i, 0);
        grid->addWidget(name, i, 1);
        grid->addWidget(time, i, 2, Qt::AlignTrailing);
    }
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
    case Qt::Key_N:
    case Qt::Key_F2:
        confirmThen([this] { restart(); });
        return;
    case Qt::Key_F:
        m_flagSwitch->setChecked(!m_flagSwitch->isChecked());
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
}

} // namespace plota
