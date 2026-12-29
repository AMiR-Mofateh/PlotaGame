#include "GamePage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "game/BoardView.h"
#include "game/Coach.h"
#include "game/EvalWidgets.h"
#include "game/MoveTable.h"
#include "games/Chess.h"
#include "games/Checkers.h"
#include "games/Mancala.h"
#include "games/Othello.h"
#include "net/GameClient.h"
#include "overlays/Dialogs.h"
#include "overlays/GameOver.h"
#include "overlays/GameSetup.h"
#include "widgets/CoachBar.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"
#include "widgets/GameArt.h"

#include <QHBoxLayout>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace plota {

// ---------------------------------------------------------------- PlayerPanel

class PlayerPanel : public QFrame {
public:
    explicit PlayerPanel(QWidget* parent = nullptr)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("PlayerPanel"));
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(12, 10, 12, 10);
        layout->setSpacing(12);
        m_avatar = new AvatarWidget(46, this);
        layout->addWidget(m_avatar);
        auto* texts = new QVBoxLayout;
        texts->setSpacing(1);
        auto* nameRow = new QHBoxLayout;
        nameRow->setSpacing(6);
        m_token = new SideToken(this);
        m_name = new QLabel(this);
        alignLeading(m_name);
        m_name->setFont(theme::font(10.5, QFont::Bold));
        nameRow->addWidget(m_token);
        nameRow->addWidget(m_name, 1);
        texts->addLayout(nameRow);
        m_sub = makeLabel(QString(), QStringLiteral("muted"), this);
        texts->addWidget(m_sub);
        layout->addLayout(texts, 1);
        auto* right = new QVBoxLayout;
        right->setSpacing(0);
        m_clock = new QLabel(this);
        QFont clockFont(QStringLiteral("Consolas"));
        clockFont.setPointSizeF(17);
        clockFont.setBold(true);
        m_clock->setFont(clockFont);
        m_clock->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_score = new QLabel(this);
        m_score->setFont(theme::font(10, QFont::Bold));
        m_score->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        right->addWidget(m_clock);
        right->addWidget(m_score);
        layout->addLayout(right);
        setActive(false);
    }

    void setPlayer(const SeatConfig& seat, GameKind kind, int seatIndex, const QString& subtitle)
    {
        const QString key = QStringLiteral("%1|%2|%3|%4|%5").arg(seat.name, subtitle, seat.color.name()).arg(int(kind)).arg(seatIndex);
        if (key == m_playerKey)
            return;
        m_playerKey = key;
        m_avatar->setPerson(seat.name, seat.color, seat.kind == SeatKind::Ai);
        m_name->setText(seat.name);
        m_sub->setText(subtitle);
        m_token->setSide(kind, seatIndex);
        m_seatColor = theme::seatColor(kind, seatIndex);
        m_active = -1; // force the frame style to refresh with the new colour
    }

    void setClock(const QString& text, bool visible, bool low, bool running)
    {
        m_clock->setVisible(visible); // not "if it is visible": the page may be set up before it is shown
        if (m_clock->text() != text)
            m_clock->setText(text);
        const int state = (low ? 2 : 0) | (running ? 1 : 0);
        if (state != m_clockState) {
            m_clockState = state;
            const QString color = low ? QStringLiteral("#F87171") : (running ? QStringLiteral("#FFFFFF") : QStringLiteral("#66718C"));
            m_clock->setStyleSheet(QStringLiteral("color: %1; border: none; background: transparent;").arg(color));
        }
    }

    void setScore(const QString& text)
    {
        m_score->setVisible(!text.isEmpty());
        if (m_score->text() != text)
            m_score->setText(text);
    }

    void setActive(bool active)
    {
        if (int(active) == m_active)
            return;
        m_active = int(active);
        m_avatar->setRing(m_seatColor.isValid() ? m_seatColor : theme::kAccent, active ? 1.0 : 0.0);
        setStyleSheet(active ? QStringLiteral("QFrame#PlayerPanel { background: rgba(34,211,238,0.08); border: 1px solid rgba(34,211,238,0.45); border-radius: 14px; }")
                             : QStringLiteral("QFrame#PlayerPanel { background: rgba(255,255,255,0.03); border: 1px solid rgba(255,255,255,0.06); border-radius: 14px; }"));
    }

private:
    AvatarWidget* m_avatar = nullptr;
    SideToken* m_token = nullptr;
    QLabel* m_name = nullptr;
    QLabel* m_sub = nullptr;
    QLabel* m_clock = nullptr;
    QLabel* m_score = nullptr;
    QColor m_seatColor;
    QString m_playerKey;
    int m_active = -1;
    int m_clockState = -1;
};

// ------------------------------------------------------------------- BoardArea

// Holds the board and, right beside it, the bar with the winning chances.
class BoardArea : public QWidget {
public:
    explicit BoardArea(QWidget* parent = nullptr)
        : QWidget(parent)
        , m_bar(new EvalBar(this))
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        m_bar->hide();
    }

    EvalBar* bar() const { return m_bar; }
    void setBoard(BoardView* board)
    {
        m_board = board;
        if (board) {
            place();
            board->show();
            m_bar->raise();
        }
    }
    void setBarVisible(bool on)
    {
        m_bar->setVisible(on);
        place();
    }
    QSize minimumSizeHint() const override { return { 300, 300 }; }

protected:
    void resizeEvent(QResizeEvent*) override { place(); }

private:
    void place()
    {
        if (!m_board)
            return;
        const bool bar = m_bar->isVisibleTo(this);
        m_board->setGeometry(bar ? rect().adjusted(kBarSpace, 0, 0, 0) : rect());
        if (!bar)
            return;
        const QRect board = m_board->boardGeometry().toAlignedRect().translated(m_board->pos());
        m_bar->setGeometry(board.left() - kBarSpace, board.top(), m_bar->width(), board.height());
    }

    static constexpr int kBarSpace = 30;
    EvalBar* m_bar;
    QPointer<BoardView> m_board;
};

// ------------------------------------------------------------------- helpers

SessionConfig onlineConfigFromStart(const QJsonObject& info)
{
    SessionConfig cfg;
    cfg.kind = gameKindFromId(info.value(QStringLiteral("game")).toString()).value_or(GameKind::TicTacToe);
    if (!isBoardGame(cfg.kind))
        cfg.kind = GameKind::TicTacToe; // only board games are played online
    cfg.mode = MatchMode::Online;
    cfg.baseMs = qint64(info.value(QStringLiteral("base")).toDouble());
    cfg.incMs = qint64(info.value(QStringLiteral("inc")).toDouble());
    cfg.userSeat = info.value(QStringLiteral("seat")).toInt();
    const QJsonArray players = info.value(QStringLiteral("players")).toArray();
    for (int s = 0; s < 2; ++s) {
        const QJsonObject o = players.at(s).toObject();
        SeatConfig seat;
        seat.kind = s == cfg.userSeat ? SeatKind::Human : SeatKind::Remote;
        seat.name = o.value(QStringLiteral("name")).toString();
        seat.rating = o.value(QStringLiteral("rating")).toInt(1200);
        seat.color = QColor(o.value(QStringLiteral("color")).toString());
        if (!seat.color.isValid())
            seat.color = s == 0 ? theme::kAccent : QColor(0xF4, 0x72, 0xB6);
        cfg.seats[s] = seat;
    }
    return cfg;
}

namespace {

QString statusStyle(const QColor& color)
{
    return QStringLiteral("QLabel { background: rgba(%1,%2,%3,0.14); color: %4; border: 1px solid rgba(%1,%2,%3,0.35);"
                          " border-radius: 15px; padding: 6px 16px; font-weight: 700; }")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.lighter(130).name());
}

} // namespace

// ------------------------------------------------------------------- GamePage

GamePage::GamePage(QWidget* parent)
    : PlayPage(parent)
    , m_replayTimer(new QTimer(this))
{
    buildUi();
    m_replayTimer->setInterval(900);
    connect(m_replayTimer, &QTimer::timeout, this, [this] {
        if (m_replayIndex >= m_replayMoves.size()) {
            m_replayTimer->stop();
            m_replayPlay->setIcon(icons::icon(icons::Icon::Play));
            return;
        }
        replayStep(1);
    });
}

GamePage::~GamePage()
{
    if (m_session)
        m_session->disconnect(this);
    if (m_board)
        m_board->setSession(nullptr);
    disconnectClient();
}

void GamePage::buildUi()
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
    m_title = makeLabel(QString(), QStringLiteral("h1"));
    m_subtitle = new ElidedLabel(QStringLiteral("dim"));
    titles->addWidget(m_title);
    titles->addWidget(m_subtitle);
    bar->addSpacing(6);
    bar->addLayout(titles, 1);
    m_hintBtn = makeIconButton(icons::Icon::Hint, tr("Hint (H)"));
    m_undoBtn = makeIconButton(icons::Icon::Undo, tr("Undo (Ctrl+Z)"));
    m_restartBtn = makeIconButton(icons::Icon::Restart, tr("Restart"));
    m_soundBtn = makeIconButton(icons::Icon::SoundOn, tr("Sound on/off"));
    m_rulesBtn = makeIconButton(icons::Icon::Rules, tr("How to play"));
    m_panelBtn = makeIconButton(icons::Icon::Panel, tr("Show or hide the side panel"));
    auto* fullBtn = makeIconButton(icons::Icon::Expand, tr("Full screen (F11)"));
    for (QPushButton* b : { m_hintBtn, m_undoBtn, m_restartBtn, makeMusicButton(), m_soundBtn, m_rulesBtn, m_panelBtn, fullBtn })
        bar->addWidget(b);
    left->addLayout(bar);

    m_status = new QLabel(this);
    m_status->setAlignment(Qt::AlignCenter);
    left->addWidget(m_status, 0, Qt::AlignHCenter);

    m_boardHost = new BoardArea(this);
    m_evalBar = m_boardHost->bar();
    left->addWidget(m_boardHost, 1);

    m_coachBar = new CoachBar(this);
    left->addWidget(m_coachBar);
    m_graph = new EvalGraph(this);
    left->addWidget(m_graph);

    m_replayBar = new QWidget(this);
    m_replayBar->setLayoutDirection(Qt::LeftToRight); // like the notation and the curve, in every language
    auto* rb = new QHBoxLayout(m_replayBar);
    rb->setContentsMargins(0, 0, 0, 0);
    rb->setSpacing(8);
    rb->addStretch();
    auto* first = makeIconButton(icons::Icon::First, tr("Start"));
    auto* prev = makeIconButton(icons::Icon::Prev, tr("Previous move"));
    m_replayPlay = makeIconButton(icons::Icon::Play, tr("Play / pause"));
    auto* next = makeIconButton(icons::Icon::Next, tr("Next move"));
    auto* last = makeIconButton(icons::Icon::Last, tr("End"));
    m_keyMoment = makeButton(tr("Next mistake (K)"), QString(), icons::Icon::Chart, true);
    m_replayLabel = makeLabel(QString(), QStringLiteral("dim"));
    m_replayLabel->setMinimumWidth(120);
    m_replayLabel->setAlignment(Qt::AlignCenter);
    for (QWidget* w : std::initializer_list<QWidget*> { first, prev, m_replayPlay, next, last, m_replayLabel, m_keyMoment })
        rb->addWidget(w);
    rb->addStretch();
    left->addWidget(m_replayBar);
    root->addLayout(left, 1);

    auto* side = makeCard(this);
    m_side = side;
    side->setFixedWidth(340);
    auto* sl = new QVBoxLayout(side);
    sl->setContentsMargins(16, 16, 16, 16);
    sl->setSpacing(10);
    m_topPanel = new PlayerPanel(side);
    sl->addWidget(m_topPanel);
    sl->addWidget(makeLabel(tr("Moves"), QStringLiteral("muted")));
    m_moves = new MoveTable(side);
    sl->addWidget(m_moves, 1);

    m_chatBox = new QWidget(side);
    auto* cl = new QVBoxLayout(m_chatBox);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(6);
    cl->addWidget(makeLabel(tr("Chat"), QStringLiteral("muted")));
    m_chat = new QListWidget(m_chatBox);
    m_chat->setWordWrap(true);
    m_chat->setFixedHeight(130);
    m_chat->setSelectionMode(QAbstractItemView::NoSelection);
    cl->addWidget(m_chat);
    auto* inputRow = new QHBoxLayout;
    m_chatInput = new QLineEdit(m_chatBox);
    m_chatInput->setPlaceholderText(tr("Say something nice..."));
    m_chatInput->setMaxLength(300);
    auto* send = makeIconButton(icons::Icon::Send, tr("Send"));
    inputRow->addWidget(m_chatInput, 1);
    inputRow->addWidget(send);
    cl->addLayout(inputRow);
    sl->addWidget(m_chatBox);

    m_bottomPanel = new PlayerPanel(side);
    sl->addWidget(m_bottomPanel);

    m_actions = new QWidget(side);
    auto* al = new QHBoxLayout(m_actions);
    al->setContentsMargins(0, 0, 0, 0);
    m_drawBtn = makeButton(tr("Offer draw"), QString(), icons::Icon::Half, true);
    m_resignBtn = makeButton(tr("Resign"), QStringLiteral("danger"), icons::Icon::Flag, true);
    al->addWidget(m_drawBtn, 1);
    al->addWidget(m_resignBtn, 1);
    sl->addWidget(m_actions);
    root->addWidget(side);

    connect(m_backBtn, &QPushButton::clicked, this, &GamePage::requestExit);
    connect(fullBtn, &QPushButton::clicked, this, &PlayPage::immersiveToggled);
    connect(m_panelBtn, &QPushButton::clicked, this, [this] {
        const bool show = !m_side->isVisibleTo(this);
        m_side->setVisible(show);
        app().setValue(QStringLiteral("game/panel"), show);
    });
    connect(m_coachBar, &CoachBar::primaryClicked, this, [this] {
        if (const auto action = m_coachPrimary)
            action();
    });
    connect(m_coachBar, &CoachBar::secondaryClicked, this, [this] {
        if (const auto action = m_coachSecondary)
            action();
    });
    connect(m_graph, &EvalGraph::plyChosen, this, &GamePage::replayJump);
    connect(m_moves, &MoveTable::plyClicked, this, &GamePage::replayJump);
    connect(m_keyMoment, &QPushButton::clicked, this, &GamePage::nextKeyMoment);
    connect(m_hintBtn, &QPushButton::clicked, this, [this] {
        if (m_session && m_session->canHint()) {
            m_session->requestHint();
            Toast::show(window(), tr("Thinking about a good move for you..."));
        }
    });
    connect(m_undoBtn, &QPushButton::clicked, this, [this] {
        if (m_session && m_session->canUndo())
            m_session->undo();
    });
    connect(m_restartBtn, &QPushButton::clicked, this, [this] {
        if (!m_session)
            return;
        const SessionConfig cfg = m_session->config();
        if (m_session->isOver() || m_session->moves().isEmpty()) {
            startSession(cfg);
            return;
        }
        showConfirm(window(), tr("Restart the game?"), tr("The current game will be abandoned."), tr("Restart"), false,
                    [this, cfg] { startSession(cfg); });
    });
    connect(m_soundBtn, &QPushButton::clicked, this, [this] {
        app().setSoundEnabled(!app().soundEnabled());
        refreshButtons();
    });
    connect(m_rulesBtn, &QPushButton::clicked, this, [this] {
        if (m_session)
            showRules(window(), m_session->kind());
    });
    connect(m_resignBtn, &QPushButton::clicked, this, [this] {
        if (!m_session || m_session->isOver())
            return;
        auto doResign = [this] {
            if (!m_session || m_session->isOver())
                return;
            if (m_client && m_session->config().mode == MatchMode::Online) {
                m_client->resign();
            } else {
                const int seat = m_session->config().mode == MatchMode::Local ? m_session->game().toMove()
                                                                             : m_session->config().userSeat;
                m_session->resign(seat);
            }
        };
        if (app().confirmResign())
            showConfirm(window(), tr("Resign this game?"), tr("Your opponent will be awarded the win."), tr("Resign"), true, doResign);
        else
            doResign();
    });
    connect(m_drawBtn, &QPushButton::clicked, this, [this] {
        if (m_client && m_session && !m_session->isOver()) {
            m_client->offerDraw();
            Toast::show(window(), tr("Draw offer sent"));
        }
    });
    auto sendChat = [this] {
        const QString text = m_chatInput->text().trimmed();
        if (text.isEmpty() || !m_client)
            return;
        m_client->sendChat(text);
        m_chatInput->clear();
    };
    connect(send, &QPushButton::clicked, this, sendChat);
    connect(m_chatInput, &QLineEdit::returnPressed, this, sendChat);
    connect(first, &QPushButton::clicked, this, [this] { replayJump(0); });
    connect(prev, &QPushButton::clicked, this, [this] { replayStep(-1); });
    connect(next, &QPushButton::clicked, this, [this] { replayStep(1); });
    connect(last, &QPushButton::clicked, this, [this] { replayJump(int(m_replayMoves.size())); });
    connect(m_replayPlay, &QPushButton::clicked, this, [this] {
        if (m_replayTimer->isActive()) {
            m_replayTimer->stop();
            m_replayPlay->setIcon(icons::icon(icons::Icon::Play));
        } else {
            if (m_replayIndex >= m_replayMoves.size())
                replayJump(0);
            m_replayTimer->start();
            m_replayPlay->setIcon(icons::icon(icons::Icon::Pause));
        }
    });
    connect(&app(), &AppContext::settingsChanged, this, [this] {
        refreshButtons();
        if (m_board)
            m_board->update();
    });
}

void GamePage::installSession(const SessionConfig& config)
{
    m_replayTimer->stop();
    dropSession();
    m_recorded = false;
    m_exiting = false;
    m_newBadge = false;
    m_warnedPly = -1;
    m_session = new GameSession(config, this);
    m_board = createBoardView(config.kind, m_boardHost);
    m_boardHost->setBoard(m_board);
    m_bottomSeat = config.userSeat >= 0 ? config.userSeat : 0;
    m_board->setPerspective(m_bottomSeat);
    m_board->setSession(m_session);
    m_board->setFocus();
    m_evalBar->setSides(theme::seatColor(config.kind, m_bottomSeat), theme::seatColor(config.kind, m_bottomSeat ^ 1));
    m_evalBar->setChance(0.5);
    const bool coaching = config.coach && config.mode == MatchMode::Ai && !config.replay && config.userSeat >= 0;
    if (coaching) {
        m_coach = new Coach(m_session, config.userSeat, m_session);
        m_session->setMoveGuard([this](const Move& m) { return coachAllows(m); });
        connect(m_coach, &Coach::chanceChanged, this, &GamePage::onChanceChanged);
    }
    m_boardHost->setBarVisible(coaching || config.replay);
    m_coachBar->setVisible(config.mode != MatchMode::Online || config.replay);
    m_graph->setVisible(config.replay);
    emit ambienceChanged();

    connect(m_session, &GameSession::movePlayed, this, [this](const Move& m, int seat, std::shared_ptr<const IGame>) {
        appendMove(m, seat);
        refreshPanels();
        refreshStatus();
        refreshButtons();
        refreshSubtitle();
        if (m_session->config().replay)
            return;
        if (m_coach && seat == m_session->config().userSeat)
            coachComment();
        else if (!m_coach && m_session->moves().size() % 10 == 0)
            showTip();
        const IGame& g = m_session->game();
        if (g.isOver())
            return;
        const GameInfo& info = gameInfo(g.kind());
        if (g.kind() == GameKind::Othello && stateOf<Othello>(g).lastMoveCausedPass())
            Toast::show(window(), tr("%1 has no legal move - %2 plays again").arg(info.sideName(seat ^ 1), info.sideName(seat)), Toast::Warning);
        else if (g.kind() == GameKind::Mancala && stateOf<Mancala>(g).lastMoveGaveExtraTurn())
            Toast::show(window(), tr("Last seed in the store - extra turn!"), Toast::Success, 1600);
    });
    connect(m_session, &GameSession::positionReset, this, [this] {
        rebuildMoveList();
        refreshSubtitle();
        m_warnedPly = -1;
        refreshPanels();
        refreshStatus();
        refreshButtons();
    });
    connect(m_session, &GameSession::turnChanged, this, [this] {
        refreshStatus();
        refreshPanels();
    });
    connect(m_session, &GameSession::thinkingChanged, this, [this] {
        refreshStatus();
        refreshButtons();
    });
    connect(m_session, &GameSession::clockTick, this, &GamePage::refreshPanels);
    connect(m_session, &GameSession::finished, this, &GamePage::onFinished);
    connect(m_session, &GameSession::localMoveMade, this, [this](const QString& encoded, int ply) {
        if (m_client)
            m_client->sendMove(encoded, ply);
    });

    const GameInfo& info = gameInfo(config.kind);
    m_title->setText(info.name());
    QString subtitle;
    switch (config.mode) {
    case MatchMode::Ai:
        if (config.userSeat == 0 || config.userSeat == 1)
            subtitle = tr("You vs %1").arg(config.seats[config.userSeat ^ 1].name);
        else // computer vs computer
            subtitle = tr("%1 vs %2").arg(config.seats[0].name, config.seats[1].name);
        break;
    case MatchMode::Local:
        subtitle = tr("Local game - %1 vs %2").arg(config.seats[0].name, config.seats[1].name);
        break;
    case MatchMode::Online:
        subtitle = tr("Online match on %1").arg(m_client ? m_client->serverName() : QString());
        break;
    case MatchMode::Solo:
        break; // board games are never solo
    }
    if (config.replay)
        subtitle = tr("Replay - %1 vs %2").arg(config.seats[0].name, config.seats[1].name);
    m_subtitleText = subtitle;
    refreshSubtitle();

    const bool online = config.mode == MatchMode::Online && !config.replay;
    m_chatBox->setVisible(online);
    m_drawBtn->setVisible(online);
    m_actions->setVisible(!config.replay);
    m_replayBar->setVisible(config.replay);
    m_chat->clear();
    rebuildMoveList();
    refreshPanels();
    refreshStatus();
    refreshButtons();
    if (coaching)
        coachSay(CoachBar::Tone::Tip, tr("I am watching. If a move looks like a big mistake, I will ask before it is played."));
    else
        showTip();
}

void GamePage::dropSession()
{
    // The coach and the review belong to the session and go with it.
    m_coach = nullptr;
    m_review = nullptr;
    m_graph->setReview(nullptr, 0);
    if (m_board) {
        m_board->setSession(nullptr);
        m_board->deleteLater();
        m_board = nullptr;
    }
    if (m_session) {
        m_session->disconnect(this);
        m_session->setMoveGuard({});
        m_session->deleteLater();
        m_session = nullptr;
    }
}

// The opening of a chess game is part of its title.
void GamePage::refreshSubtitle()
{
    QString text = m_subtitleText;
    if (m_session && m_session->kind() == GameKind::Chess) {
        ChessPosition position;
        QString opening;
        const QList<Move>& moves = m_session->moves();
        for (int i = 0; i < std::min<int>(24, int(moves.size())); ++i) {
            position.play(moves[i]);
            const QString name = openings::nameOf(position);
            if (!name.isEmpty())
                opening = name;
        }
        if (!opening.isEmpty())
            text += QStringLiteral("  \u00B7  ") + opening;
    }
    m_subtitle->setText(text);
}

void GamePage::setImmersive(bool on)
{
    m_side->setVisible(!on && app().value(QStringLiteral("game/panel"), true).toBool());
    layout()->setContentsMargins(on ? QMargins(18, 12, 18, 12) : QMargins(26, 20, 26, 22));
}

QColor GamePage::ambience() const
{
    return m_session ? theme::gameColor(m_session->kind()) : QColor();
}

// ------------------------------------------------------------------- coach

void GamePage::coachSay(CoachBar::Tone tone, const QString& text, const QString& primary, std::function<void()> onPrimary,
                        const QString& secondary, std::function<void()> onSecondary)
{
    m_coachPrimary = std::move(onPrimary);
    m_coachSecondary = std::move(onSecondary);
    m_coachBar->setMessage(tone, text, primary, secondary);
}

void GamePage::showTip()
{
    if (!m_session)
        return;
    const QStringList tips = gameInfo(m_session->kind()).tips();
    if (!tips.isEmpty())
        coachSay(CoachBar::Tone::Quiet, tips[m_tip++ % tips.size()]);
}

// Asked before a move is made. A serious mistake is held back once, with the reason.
bool GamePage::coachAllows(const Move& m)
{
    if (!m_coach || !m_session)
        return true;
    const int ply = int(m_session->moves().size());
    m_verdict = m_coach->judge(m);
    m_verdictNotation = inlineNotation(m_session->game().notation(m));
    if (!m_verdict.known || m_verdict.loss() < 0.20 || (m_warnedPly == ply && m_warnedMove == m))
        return true;
    m_warnedPly = ply;
    m_warnedMove = m;
    QString text = tr("Wait! %1 would drop your winning chances from %2% to %3%.")
                       .arg(m_verdictNotation)
                       .arg(int(std::lround(100 * m_verdict.before)))
                       .arg(int(std::lround(100 * m_verdict.after)));
    const QString reply = m_coach->replyTo(m);
    if (!reply.isEmpty())
        text += QLatin1Char(' ') + tr("The answer would be %1.").arg(inlineNotation(reply));
    const Move best = m_verdict.best;
    coachSay(CoachBar::Tone::Warning, text, tr("Show a better move"), [this, best] {
        if (m_board)
            m_board->showHint(best);
    }, tr("Play it anyway"), [this, m] {
        if (m_session)
            m_session->submitHumanMove(m);
    });
    app().play(Sfx::Notify);
    return false;
}

void GamePage::coachComment()
{
    const Coach::Verdict& v = m_verdict;
    if (!v.known) {
        showTip();
        return;
    }
    const QString& move = m_verdictNotation;
    const double loss = v.loss();
    if (v.onlyMove && loss < 0.02)
        coachSay(CoachBar::Tone::Good, tr("Excellent! %1 was the only good move.").arg(move));
    else if (loss < 0.02)
        coachSay(CoachBar::Tone::Good, tr("%1 - well played.").arg(move));
    else if (loss < 0.06)
        coachSay(CoachBar::Tone::Quiet, tr("%1 is fine.").arg(move));
    else if (loss < 0.12)
        coachSay(CoachBar::Tone::Tip, tr("%1 is playable, but %2 was a bit better.").arg(move, inlineNotation(v.bestNotation)));
    else
        coachSay(CoachBar::Tone::Warning, tr("%1 was not the best. %2 would have been clearly stronger.").arg(move, inlineNotation(v.bestNotation)));
}

void GamePage::onChanceChanged(double chance)
{
    // A jump on our turn means the computer has slipped.
    const bool ourTurn = m_session && !m_session->isOver() && m_session->game().toMove() == m_session->config().userSeat;
    if (ourTurn && m_verdict.known && chance > m_verdict.after + 0.18 && chance > 0.55)
        coachSay(CoachBar::Tone::Good, tr("That was a mistake by the computer. There is something to win here - look closely!"));
    m_evalBar->setChance(chance);
}

// ------------------------------------------------------------------- review

void GamePage::startReview()
{
    m_review = new GameReview(m_session->kind(), m_replayMoves, m_session);
    m_moves->reset(m_session->kind());
    for (const GameReview::Item& item : m_review->items())
        m_moves->addMove(item.seat, item.notation);
    m_moves->setClickable(true);
    m_moves->setCurrent(0);
    m_graph->setColor(theme::seatColor(m_session->kind(), m_bottomSeat));
    m_graph->setReview(m_review, m_bottomSeat);
    connect(m_review, &GameReview::advanced, this, [this] {
        const auto& items = m_review->items();
        for (int i = 0; i < int(items.size()); ++i)
            if (items[size_t(i)].grade != MoveGrade::None)
                m_moves->setGrade(i, items[size_t(i)].grade);
        refreshReview();
        refreshPanels();
    });
    m_review->start();
    refreshReview();
}

void GamePage::refreshReview()
{
    if (!m_review)
        return;
    m_graph->setCurrent(m_replayIndex);
    m_graph->refresh();
    m_moves->setCurrent(m_replayIndex);
    m_keyMoment->setEnabled(m_review->nextKeyMoment(0) >= 0);
    const double chance = m_review->chanceAt(m_replayIndex);
    if (chance >= 0.0)
        m_evalBar->setChance(m_bottomSeat == 0 ? chance : 1.0 - chance);
    const int index = m_replayIndex - 1;
    if (index < 0) {
        coachSay(CoachBar::Tone::Quiet, tr("Step through the game, click a move or the curve - or jump straight to the next mistake."));
        return;
    }
    const GameReview::Item& item = m_review->items()[size_t(std::min<int>(index, int(m_review->items().size()) - 1))];
    const QString text = m_review->comment(index);
    if (text.isEmpty()) {
        coachSay(CoachBar::Tone::Quiet, tr("Looking at this move..."));
        return;
    }
    CoachBar::Tone tone = CoachBar::Tone::Quiet;
    if (item.grade == MoveGrade::Best || item.grade == MoveGrade::Book)
        tone = CoachBar::Tone::Good;
    else if (item.grade == MoveGrade::Inaccuracy)
        tone = CoachBar::Tone::Tip;
    else if (item.grade == MoveGrade::Mistake)
        tone = CoachBar::Tone::Warning;
    else if (item.grade == MoveGrade::Blunder)
        tone = CoachBar::Tone::Danger;
    if (tone == CoachBar::Tone::Quiet || tone == CoachBar::Tone::Good) {
        coachSay(tone, text);
        return;
    }
    coachSay(tone, text, tr("Show the better move"), [this, index, best = item.best, name = item.bestNotation, before = item.before] {
        replayJump(index);
        if (m_board)
            m_board->showHint(best);
        coachSay(CoachBar::Tone::Good, tr("Better was %1: the chances would have stayed at %2%.").arg(inlineNotation(name)).arg(int(std::lround(100 * before))));
    });
}

void GamePage::nextKeyMoment()
{
    if (!m_review)
        return;
    int ply = m_review->nextKeyMoment(m_replayIndex);
    if (ply < 0)
        ply = m_review->nextKeyMoment(0); // start over from the beginning
    if (ply < 0)
        Toast::show(window(), m_review->isFinished() ? tr("No serious mistakes in this game!") : tr("Still looking through the game..."));
    else
        replayJump(ply);
}

void GamePage::startSession(const SessionConfig& config)
{
    disconnectClient();
    installSession(config);
    app().play(Sfx::Start);
    m_session->start();
}

void GamePage::startOnline(const SessionConfig& config, GameClient* client)
{
    if (client != m_client) {
        disconnectClient();
        m_client = client;
        connectClient();
    }
    installSession(config);
    m_session->setClocks(config.baseMs, config.baseMs);
    appendChat(QString(), tr("Match started. Good luck!"), true);
    app().play(Sfx::Start);
    m_session->start();
}

void GamePage::startReplay(const MatchRecord& record)
{
    disconnectClient();
    const auto kind = gameKindFromId(record.game);
    if (!kind || !isBoardGame(*kind))
        return;
    SessionConfig cfg;
    cfg.kind = *kind;
    cfg.mode = record.mode;
    cfg.replay = true;
    cfg.userSeat = std::clamp(record.side, 0, 1);
    UserProfile* user = app().currentUser();
    SeatConfig me;
    me.name = user ? user->displayName : tr("You");
    me.color = user ? QColor(user->avatarColor) : theme::kAccent;
    SeatConfig other;
    other.name = record.opponent;
    other.kind = record.mode == MatchMode::Ai ? SeatKind::Ai : SeatKind::Human;
    other.color = QColor(0xF4, 0x72, 0xB6);
    cfg.seats[cfg.userSeat] = me;
    cfg.seats[cfg.userSeat ^ 1] = other;
    // Replays never let the AI move: mark the seat as human but keep the robot avatar via kind.
    m_replayMoves.clear();
    auto temp = createGame(*kind);
    for (const QString& encoded : record.moves) {
        Move m;
        if (!temp->decodeMove(encoded, m))
            break;
        temp->play(m);
        m_replayMoves.append(m);
    }
    installSession(cfg);
    m_replayIndex = 0;
    m_session->loadMoves({});
    startReview();
    refreshStatus();
}

void GamePage::replayStep(int delta)
{
    if (!m_session || !m_session->config().replay)
        return;
    if (delta > 0 && m_replayIndex < m_replayMoves.size()) {
        ++m_replayIndex;
        m_session->stepForward(m_replayMoves[m_replayIndex - 1]);
    } else if (delta < 0 && m_replayIndex > 0) {
        replayJump(m_replayIndex - 1);
        return;
    }
    refreshStatus();
    refreshReview();
}

void GamePage::replayJump(int index)
{
    if (!m_session || !m_session->config().replay)
        return;
    m_replayIndex = std::clamp(index, 0, int(m_replayMoves.size()));
    m_session->loadMoves(m_replayMoves.mid(0, m_replayIndex));
    refreshStatus();
    refreshReview();
}

void GamePage::closeSession()
{
    m_replayTimer->stop();
    if (m_client && m_session && m_session->config().mode == MatchMode::Online && !m_session->isOver())
        m_client->leaveRoom();
    disconnectClient();
    dropSession();
}

bool GamePage::isMatchInProgress() const
{
    if (!m_session || m_session->isOver() || m_session->config().replay)
        return false;
    return m_session->config().mode == MatchMode::Online || !m_session->moves().isEmpty();
}

void GamePage::requestExit()
{
    const bool online = m_session && m_session->config().mode == MatchMode::Online && !m_session->config().replay;
    if (!isMatchInProgress()) {
        if (online && m_client)
            m_client->leaveRoom();
        m_replayTimer->stop();
        emit exitRequested(online);
        return;
    }
    const MatchMode mode = m_session->config().mode;
    const QString message = mode == MatchMode::Local ? tr("The current game will be abandoned.")
                                                     : tr("Leaving now counts as a resignation.");
    showConfirm(window(), tr("Leave the game?"), message, tr("Leave"), true, [this, mode, online] {
        m_exiting = true;
        if (online && m_client) {
            m_client->leaveRoom();
            const int seat = m_session ? m_session->config().userSeat : -1;
            if (m_session && !m_session->isOver() && (seat == 0 || seat == 1))
                m_session->finish(Status::Win, seat ^ 1, QStringLiteral("resign"));
        } else if (mode == MatchMode::Ai && m_session) {
            m_session->resign(m_session->config().userSeat);
        }
        emit exitRequested(online);
    });
}

void GamePage::connectClient()
{
    if (!m_client)
        return;
    GameClient* c = m_client;
    m_clientConnections << connect(c, &GameClient::moveReceived, this, [this](const QString& move, int ply, qint64 c0, qint64 c1) {
        if (m_session && !m_session->applyRemoteMove(move, ply, c0, c1))
            Toast::show(window(), tr("Out of sync with the server"), Toast::Error);
    });
    m_clientConnections << connect(c, &GameClient::gameOver, this, [this](const QJsonObject& info) {
        if (!m_session)
            return;
        const QJsonArray clock = info.value(QStringLiteral("clock")).toArray();
        if (clock.size() == 2)
            m_session->setClocks(qint64(clock[0].toDouble()), qint64(clock[1].toDouble()));
        const Status status = info.value(QStringLiteral("result")).toString() == QLatin1String("draw") ? Status::Draw : Status::Win;
        m_session->finish(status, info.value(QStringLiteral("winner")).toInt(-1), info.value(QStringLiteral("reason")).toString());
    });
    m_clientConnections << connect(c, &GameClient::chatReceived, this, [this](const QString& from, const QString& text, bool room) {
        if (room)
            appendChat(from, text);
    });
    m_clientConnections << connect(c, &GameClient::drawOffered, this, [this](const QString& from) {
        app().play(Sfx::Notify);
        Overlay* dialog = showConfirm(window(), tr("Draw offered"), tr("%1 offers a draw. Do you accept?").arg(from),
                                      tr("Accept draw"), false,
                                      [this] {
                                          if (m_client)
                                              m_client->answerDraw(true);
                                      },
                                      tr("Decline"));
        connect(dialog, &Overlay::finished, this, [this](int result) {
            if (result == 0 && m_client)
                m_client->answerDraw(false);
        });
    });
    m_clientConnections << connect(c, &GameClient::drawDeclined, this, [this] {
        Toast::show(window(), tr("Your draw offer was declined"), Toast::Warning);
    });
    m_clientConnections << connect(c, &GameClient::rematchOffered, this, [this](const QString& from) {
        app().play(Sfx::Notify);
        Toast::show(window(), tr("%1 wants a rematch!").arg(from), Toast::Success, 4000);
        appendChat(QString(), tr("%1 wants a rematch.").arg(from), true);
    });
    m_clientConnections << connect(c, &GameClient::opponentLeft, this, [this] {
        Toast::show(window(), tr("Your opponent left the room"), Toast::Warning, 3500);
        appendChat(QString(), tr("Opponent left the room."), true);
    });
    m_clientConnections << connect(c, &GameClient::gameStarted, this, &GamePage::onOnlineStart);
    m_clientConnections << connect(c, &GameClient::disconnected, this, [this](const QString& reason) {
        Toast::show(window(), reason, Toast::Error, 4000);
        if (m_session && !m_session->isOver() && m_session->config().mode == MatchMode::Online)
            m_session->finish(Status::Draw, -1, QStringLiteral("disconnect"));
    });
    m_clientConnections << connect(c, &GameClient::serverError, this, [this](const QString& message) {
        Toast::show(window(), message, Toast::Error);
    });
}

void GamePage::disconnectClient()
{
    for (const auto& conn : m_clientConnections)
        disconnect(conn);
    m_clientConnections.clear();
    m_client = nullptr;
}

void GamePage::onOnlineStart(const QJsonObject& info)
{
    // A rematch in the same room.
    const SessionConfig cfg = onlineConfigFromStart(info);
    installSession(cfg);
    m_session->setClocks(cfg.baseMs, cfg.baseMs);
    appendChat(QString(), tr("Rematch started - colours swapped."), true);
    app().play(Sfx::Start);
    m_session->start();
}

void GamePage::appendChat(const QString& from, const QString& text, bool system)
{
    auto* item = new QListWidgetItem(system ? text : QStringLiteral("%1: %2").arg(from, text));
    if (system)
        item->setForeground(theme::kTextMuted);
    m_chat->addItem(item);
    m_chat->scrollToBottom();
    if (!system && m_client && from != m_client->playerName())
        app().play(Sfx::Notify);
}

void GamePage::appendMove(const Move&, int seat)
{
    if (m_session && !m_review)
        m_moves->addMove(seat, m_session->notations().last());
}

void GamePage::rebuildMoveList()
{
    if (m_review)
        return; // a review lists the whole game
    m_moves->reset(m_session ? m_session->kind() : GameKind::Chess);
    m_moves->setClickable(false);
    if (!m_session)
        return;
    const auto& notations = m_session->notations();
    const auto& movers = m_session->movers();
    for (int i = 0; i < notations.size(); ++i)
        m_moves->addMove(movers[i], notations[i]);
}

void GamePage::refreshPanels()
{
    if (!m_session)
        return;
    const SessionConfig& cfg = m_session->config();
    const IGame& g = m_session->game();
    for (int i = 0; i < 2; ++i) {
        const int seat = i == 0 ? (m_bottomSeat ^ 1) : m_bottomSeat;
        PlayerPanel* panel = i == 0 ? m_topPanel : m_bottomPanel;
        const SeatConfig& sc = cfg.seats[seat];
        QString subtitle;
        if (sc.kind == SeatKind::Ai)
            subtitle = tr("AI - %1").arg(aiLevelName(sc.aiLevel));
        else if (cfg.mode == MatchMode::Local || cfg.replay)
            subtitle = gameInfo(cfg.kind).sideName(seat);
        else
            subtitle = tr("%1 - Rating %2").arg(gameInfo(cfg.kind).sideName(seat)).arg(sc.rating);
        if (sc.kind == SeatKind::Ai && !cfg.replay)
            subtitle = gameInfo(cfg.kind).sideName(seat) + QStringLiteral(" - ") + subtitle;
        if (m_review) {
            subtitle = gameInfo(cfg.kind).sideName(seat);
            const double accuracy = m_review->accuracy(seat);
            if (accuracy >= 0.0)
                subtitle += QStringLiteral(" - ") + tr("accuracy %1%").arg(int(std::lround(accuracy)));
        }
        panel->setPlayer(sc, cfg.kind, seat, subtitle);
        const qint64 ms = m_session->clockMs(seat);
        const bool running = !m_session->isOver() && g.toMove() == seat;
        panel->setClock(theme::formatClock(ms), m_session->hasClock(), m_session->hasClock() && ms < 20000, running);
        QString score;
        if (cfg.kind == GameKind::Chess) {
            const ChessPosition& pos = stateOf<ChessPosition>(g);
            const int diff = (pos.materialBalance(seat) - pos.materialBalance(seat ^ 1)) / 100;
            if (diff > 0)
                score = QStringLiteral("+%1").arg(diff);
        } else if (g.score(seat) >= 0) {
            score = QString::number(g.score(seat));
        }
        panel->setScore(score);
        panel->setActive(running);
    }
}

void GamePage::refreshStatus()
{
    if (!m_session)
        return;
    const SessionConfig& cfg = m_session->config();
    const IGame& g = m_session->game();
    const GameInfo& info = gameInfo(cfg.kind);
    QString text;
    QColor color = theme::kAccent;
    if (cfg.replay) {
        text = tr("Replay - move %1 of %2").arg(m_replayIndex).arg(m_replayMoves.size());
        color = theme::kAccent2;
        m_replayLabel->setText(QStringLiteral("%1 / %2").arg(m_replayIndex).arg(m_replayMoves.size()));
        if (g.isOver() && m_replayIndex == m_replayMoves.size())
            text += QStringLiteral(" - ") + describeEndReason(g.endReason());
    } else if (m_session->isOver()) {
        const Status st = m_session->resultStatus();
        const int winner = m_session->resultWinner();
        if (st == Status::Draw) {
            text = tr("Draw - %1").arg(describeEndReason(m_session->resultReason()));
            color = theme::kWarning;
        } else {
            text = tr("%1 wins - %2").arg(cfg.seats[std::clamp(winner, 0, 1)].name, describeEndReason(m_session->resultReason()));
            color = (cfg.mode != MatchMode::Local && winner == cfg.userSeat) ? theme::kSuccess
                  : (cfg.mode == MatchMode::Local ? theme::seatColor(cfg.kind, winner) : theme::kDanger);
        }
    } else {
        const int seat = g.toMove();
        const SeatConfig& sc = cfg.seats[seat];
        if (m_session->isThinking()) {
            text = tr("%1 is thinking...").arg(sc.name);
            color = theme::kAccent2;
        } else if (sc.kind == SeatKind::Remote) {
            text = tr("Waiting for %1...").arg(sc.name);
            color = theme::kAccent2;
        } else if (cfg.mode == MatchMode::Local) {
            text = tr("%1's turn (%2)").arg(sc.name, info.sideName(seat));
            color = theme::seatColor(cfg.kind, seat);
        } else {
            text = tr("Your turn");
            color = theme::kSuccess;
        }
        if (cfg.kind == GameKind::Checkers && stateOf<Checkers>(g).continuationSquare() >= 0 && sc.kind == SeatKind::Human)
            text = tr("Keep jumping!");
    }
    m_status->setText(text);
    m_status->setStyleSheet(statusStyle(color));
}

void GamePage::refreshButtons()
{
    const bool active = m_session && !m_session->config().replay;
    const bool online = active && m_session->config().mode == MatchMode::Online;
    m_hintBtn->setVisible(active && !online);
    m_undoBtn->setVisible(active && !online);
    m_restartBtn->setVisible(active && !online);
    m_hintBtn->setEnabled(m_session && m_session->canHint());
    m_undoBtn->setEnabled(m_session && m_session->canUndo());
    m_resignBtn->setEnabled(m_session && !m_session->isOver());
    m_drawBtn->setEnabled(m_session && !m_session->isOver());
    m_soundBtn->setIcon(icons::icon(app().soundEnabled() ? icons::Icon::SoundOn : icons::Icon::SoundOff));
}

int GamePage::recordResult(Status status, int winner, const QString& reason, bool* rated)
{
    *rated = false;
    if (m_recorded || !m_session || m_session->config().replay)
        return 0;
    m_recorded = true;
    UserProfile* user = app().currentUser();
    const SessionConfig& cfg = m_session->config();
    if (!user || cfg.userSeat < 0)
        return 0;
    MatchRecord rec;
    rec.game = QString::fromLatin1(gameInfo(cfg.kind).id);
    rec.mode = cfg.mode;
    rec.side = cfg.userSeat;
    rec.opponent = cfg.seats[cfg.userSeat ^ 1].name;
    rec.aiLevel = cfg.seats[cfg.userSeat ^ 1].kind == SeatKind::Ai ? cfg.seats[cfg.userSeat ^ 1].aiLevel : -1;
    rec.result = status == Status::Draw ? QStringLiteral("draw") : (winner == cfg.userSeat ? QStringLiteral("win") : QStringLiteral("loss"));
    rec.reason = reason;
    rec.date = QDateTime::currentDateTime();
    rec.durationSec = m_session->durationSec();
    rec.moves = m_session->encodedMoves();
    rec.rated = (cfg.mode == MatchMode::Ai && !m_session->assisted()) || cfg.mode == MatchMode::Online;
    if (cfg.mode == MatchMode::Online && reason == QLatin1String("disconnect") && status == Status::Draw)
        rec.rated = false;
    const bool hadBadge = rec.aiLevel >= 0 && user->hasBeaten(rec.game, rec.aiLevel);
    const int delta = app().users().recordMatch(*user, rec, cfg.seats[cfg.userSeat ^ 1].rating);
    m_newBadge = !hadBadge && rec.aiLevel >= 0 && user->hasBeaten(rec.game, rec.aiLevel);
    *rated = rec.rated;
    app().notifyStatsChanged();
    emit statsChanged();
    return delta;
}

void GamePage::onFinished(Status status, int winner, const QString& reason)
{
    refreshStatus();
    refreshPanels();
    refreshButtons();
    if (!m_session || m_session->config().replay)
        return;
    bool rated = false;
    const int delta = recordResult(status, winner, reason, &rated);
    if (m_exiting)
        return;
    const SessionConfig& cfg = m_session->config();
    const bool good = status != Status::Draw && (cfg.mode == MatchMode::Local || winner == cfg.userSeat);
    coachSay(good ? CoachBar::Tone::Good : CoachBar::Tone::Quiet, m_status->text()); // advice for the last move is out of date
    if (status == Status::Draw)
        app().play(Sfx::Draw);
    else if (good)
        app().play(Sfx::Win);
    else
        app().play(Sfx::Lose);
    QPointer<GameSession> guard(m_session);
    QTimer::singleShot(int(700 * std::max<qreal>(0.3, app().animationFactor())), this, [this, guard, status, winner, reason, delta, rated] {
        if (guard && guard == m_session && !m_exiting)
            showGameOver(status, winner, reason, delta, rated);
    });
}

void GamePage::showGameOver(Status status, int winner, const QString& reason, int delta, bool rated)
{
    const SessionConfig cfg = m_session->config();
    const bool online = cfg.mode == MatchMode::Online;
    GameOverInfo info;
    if (cfg.mode == MatchMode::Local) {
        if (status == Status::Draw) {
            info.title = tr("It's a draw");
            info.accent = theme::kWarning;
        } else {
            info.title = tr("%1 wins!").arg(cfg.seats[std::clamp(winner, 0, 1)].name);
            info.accent = theme::seatColor(cfg.kind, winner).lighter(110);
            info.celebrate = true;
        }
    } else if (status == Status::Draw) {
        info.title = tr("Draw");
        info.accent = theme::kWarning;
    } else if (winner == cfg.userSeat) {
        info.title = tr("Victory!");
        info.accent = theme::kSuccess;
        info.celebrate = true;
    } else {
        info.title = tr("Defeat");
        info.accent = theme::kDanger;
    }
    info.subtitle = QStringLiteral("%1 - %2").arg(describeEndReason(reason), gameInfo(cfg.kind).name());
    info.moves = int(m_session->moves().size());
    info.durationSec = m_session->durationSec();
    info.ratingDelta = delta;
    info.rated = rated;
    info.primaryText = online ? tr("Rematch") : tr("Play again");
    info.reviewText = tr("Analyse the game");
    info.reviewIcon = icons::Icon::Chart;
    info.leaveText = online ? tr("Back to lobby") : tr("Back to games");
    int otherLevel = -1;
    if (cfg.mode == MatchMode::Ai && cfg.userSeat >= 0) {
        if (!rated)
            info.note = tr("Played with help, so this game is not rated.");
        otherLevel = addLevelAdvice(info, QString::fromLatin1(gameInfo(cfg.kind).id), cfg.seats[cfg.userSeat ^ 1].aiLevel, m_newBadge);
    }

    auto* overlay = new GameOverOverlay(window(), info);
    connect(overlay, &GameOverOverlay::playAgain, this, [this, cfg, online] {
        if (online) {
            if (m_client) {
                m_client->requestRematch();
                Toast::show(window(), tr("Rematch requested - waiting for your opponent"));
            }
        } else {
            startSession(cfg);
        }
    });
    connect(overlay, &GameOverOverlay::extra, this, [this, cfg, otherLevel] {
        SessionConfig next = makeSessionConfig(cfg.kind, MatchMode::Ai, otherLevel, cfg.userSeat, cfg.baseMs, cfg.incMs);
        next.coach = cfg.coach;
        app().setValue(QStringLiteral("setup/%1_level").arg(QString::fromLatin1(gameInfo(cfg.kind).id)), otherLevel);
        startSession(next);
    });
    connect(overlay, &GameOverOverlay::review, this, [this] {
        if (!m_session)
            return;
        MatchRecord rec;
        rec.game = QString::fromLatin1(gameInfo(m_session->kind()).id);
        rec.mode = m_session->config().mode;
        rec.side = std::max(0, m_session->config().userSeat);
        rec.opponent = m_session->config().seats[rec.side ^ 1].name;
        rec.moves = m_session->encodedMoves();
        startReplay(rec);
    });
    connect(overlay, &GameOverOverlay::leave, this, [this, online] {
        if (online && m_client)
            m_client->leaveRoom();
        emit exitRequested(online);
    });
    overlay->open();
    if (info.celebrate)
        Confetti::burst(window());
}

void GamePage::keyPressEvent(QKeyEvent* event)
{
    if (m_session && m_session->config().replay) {
        if (event->key() == Qt::Key_Right) {
            replayStep(1);
            return;
        }
        if (event->key() == Qt::Key_Left) {
            replayStep(-1);
            return;
        }
        if (event->key() == Qt::Key_K) {
            nextKeyMoment();
            return;
        }
    }
    if (event->matches(QKeySequence::Undo) && m_session && m_session->canUndo()) {
        m_session->undo();
        return;
    }
    if (event->key() == Qt::Key_H && m_session && m_session->canHint()) {
        m_session->requestHint();
        return;
    }
    if (event->key() == Qt::Key_Escape && !window()->isFullScreen()) {
        requestExit();
        return;
    }
    if (event->key() == Qt::Key_M) {
        toggleMusic(window());
        return;
    }
    QWidget::keyPressEvent(event);
}

} // namespace plota
