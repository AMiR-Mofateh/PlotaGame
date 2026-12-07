#include "GamePage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "game/BoardView.h"
#include "games/Chess.h"
#include "games/Checkers.h"
#include "games/Mancala.h"
#include "games/Othello.h"
#include "net/GameClient.h"
#include "overlays/Dialogs.h"
#include "overlays/GameOver.h"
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
        if (m_clock->isVisible() != visible)
            m_clock->setVisible(visible);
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
        if (m_score->text() == text && m_score->isVisible() == !text.isEmpty())
            return;
        m_score->setVisible(!text.isEmpty());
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

QIcon seatDot(GameKind kind, int seat)
{
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    paintSideToken(p, kind, seat, QRectF(2, 2, 20, 20));
    return QIcon(pm);
}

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
    m_subtitle = makeLabel(QString(), QStringLiteral("dim"));
    titles->addWidget(m_title);
    titles->addWidget(m_subtitle);
    bar->addSpacing(6);
    bar->addLayout(titles);
    bar->addStretch();
    m_hintBtn = makeIconButton(icons::Icon::Hint, tr("Hint (H)"));
    m_undoBtn = makeIconButton(icons::Icon::Undo, tr("Undo (Ctrl+Z)"));
    m_restartBtn = makeIconButton(icons::Icon::Restart, tr("Restart"));
    m_soundBtn = makeIconButton(icons::Icon::SoundOn, tr("Sound on/off"));
    m_rulesBtn = makeIconButton(icons::Icon::Rules, tr("How to play"));
    for (QPushButton* b : { m_hintBtn, m_undoBtn, m_restartBtn, makeMusicButton(), m_soundBtn, m_rulesBtn })
        bar->addWidget(b);
    left->addLayout(bar);

    m_status = new QLabel(this);
    m_status->setAlignment(Qt::AlignCenter);
    left->addWidget(m_status, 0, Qt::AlignHCenter);

    m_boardHost = new QWidget(this);
    m_boardLayout = new QVBoxLayout(m_boardHost);
    m_boardLayout->setContentsMargins(0, 0, 0, 0);
    left->addWidget(m_boardHost, 1);

    m_replayBar = new QWidget(this);
    auto* rb = new QHBoxLayout(m_replayBar);
    rb->setContentsMargins(0, 0, 0, 0);
    rb->setSpacing(8);
    rb->addStretch();
    auto* first = makeIconButton(icons::Icon::First, tr("Start"));
    auto* prev = makeIconButton(icons::Icon::Prev, tr("Previous move"));
    m_replayPlay = makeIconButton(icons::Icon::Play, tr("Play / pause"));
    auto* next = makeIconButton(icons::Icon::Next, tr("Next move"));
    auto* last = makeIconButton(icons::Icon::Last, tr("End"));
    m_replayLabel = makeLabel(QString(), QStringLiteral("dim"));
    m_replayLabel->setMinimumWidth(120);
    m_replayLabel->setAlignment(Qt::AlignCenter);
    for (QWidget* w : std::initializer_list<QWidget*> { first, prev, m_replayPlay, next, last, m_replayLabel })
        rb->addWidget(w);
    rb->addStretch();
    left->addWidget(m_replayBar);
    root->addLayout(left, 1);

    auto* side = makeCard(this);
    side->setFixedWidth(340);
    auto* sl = new QVBoxLayout(side);
    sl->setContentsMargins(16, 16, 16, 16);
    sl->setSpacing(10);
    m_topPanel = new PlayerPanel(side);
    sl->addWidget(m_topPanel);
    sl->addWidget(makeLabel(tr("Moves"), QStringLiteral("muted")));
    m_moves = new QListWidget(side);
    m_moves->setIconSize(QSize(16, 16));
    m_moves->setSelectionMode(QAbstractItemView::NoSelection);
    m_moves->setFocusPolicy(Qt::NoFocus);
    m_moves->setLayoutDirection(Qt::LeftToRight); // move notation is always left-to-right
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
    if (m_session) {
        m_session->disconnect(this);
        m_session->deleteLater();
        m_session = nullptr;
    }
    if (m_board) {
        m_board->setSession(nullptr);
        m_board->deleteLater();
        m_board = nullptr;
    }
    m_recorded = false;
    m_exiting = false;
    m_session = new GameSession(config, this);
    m_board = createBoardView(config.kind, m_boardHost);
    m_boardLayout->addWidget(m_board);
    m_bottomSeat = config.userSeat >= 0 ? config.userSeat : 0;
    m_board->setPerspective(m_bottomSeat);
    m_board->setSession(m_session);
    m_board->setFocus();

    connect(m_session, &GameSession::movePlayed, this, [this](const Move& m, int seat, std::shared_ptr<const IGame>) {
        appendMove(m, seat);
        refreshPanels();
        refreshStatus();
        refreshButtons();
        if (m_session->config().replay)
            return;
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
    m_subtitle->setText(subtitle);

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
    refreshStatus();
}

void GamePage::replayStep(int delta)
{
    if (!m_session || !m_session->config().replay)
        return;
    if (delta > 0 && m_replayIndex < m_replayMoves.size()) {
        m_session->stepForward(m_replayMoves[m_replayIndex]);
        ++m_replayIndex;
    } else if (delta < 0 && m_replayIndex > 0) {
        replayJump(m_replayIndex - 1);
        return;
    }
    refreshStatus();
}

void GamePage::replayJump(int index)
{
    if (!m_session || !m_session->config().replay)
        return;
    m_replayIndex = std::clamp(index, 0, int(m_replayMoves.size()));
    m_session->loadMoves(m_replayMoves.mid(0, m_replayIndex));
    refreshStatus();
}

void GamePage::closeSession()
{
    m_replayTimer->stop();
    if (m_client && m_session && m_session->config().mode == MatchMode::Online && !m_session->isOver())
        m_client->leaveRoom();
    disconnectClient();
    if (m_board) {
        m_board->setSession(nullptr);
        m_board->deleteLater();
        m_board = nullptr;
    }
    if (m_session) {
        m_session->disconnect(this);
        m_session->deleteLater();
        m_session = nullptr;
    }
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
    if (!m_session)
        return;
    const int ply = int(m_session->notations().size());
    const QString san = m_session->notations().last();
    const GameKind kind = m_session->kind();
    if (kind == GameKind::Chess) {
        const int moveNo = (ply + 1) / 2;
        if (seat == 0 || m_moves->count() == 0) {
            auto* item = new QListWidgetItem(seat == 0 ? QStringLiteral("%1.  %2").arg(moveNo).arg(san)
                                                       : QStringLiteral("%1.  ...   %2").arg(moveNo).arg(san));
            m_moves->addItem(item);
        } else {
            QListWidgetItem* item = m_moves->item(m_moves->count() - 1);
            item->setText(item->text().leftJustified(16, QLatin1Char(' ')) + QStringLiteral("  ") + san);
        }
    } else {
        auto* item = new QListWidgetItem(seatDot(kind, seat), QStringLiteral("%1.  %2").arg(ply).arg(san));
        m_moves->addItem(item);
    }
    m_moves->scrollToBottom();
}

void GamePage::rebuildMoveList()
{
    m_moves->clear();
    if (!m_session)
        return;
    const auto& notations = m_session->notations();
    const auto& movers = m_session->movers();
    const GameKind kind = m_session->kind();
    for (int i = 0; i < notations.size(); ++i) {
        const int seat = movers[i];
        if (kind == GameKind::Chess) {
            const int moveNo = i / 2 + 1;
            if (seat == 0 || m_moves->count() == 0)
                m_moves->addItem(seat == 0 ? QStringLiteral("%1.  %2").arg(moveNo).arg(notations[i])
                                           : QStringLiteral("%1.  ...   %2").arg(moveNo).arg(notations[i]));
            else {
                QListWidgetItem* item = m_moves->item(m_moves->count() - 1);
                item->setText(item->text().leftJustified(16, QLatin1Char(' ')) + QStringLiteral("  ") + notations[i]);
            }
        } else {
            m_moves->addItem(new QListWidgetItem(seatDot(kind, seat), QStringLiteral("%1.  %2").arg(i + 1).arg(notations[i])));
        }
    }
    m_moves->scrollToBottom();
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
        if (sc.kind == SeatKind::Ai)
            subtitle = gameInfo(cfg.kind).sideName(seat) + QStringLiteral(" - ") + subtitle;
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
    const int delta = app().users().recordMatch(*user, rec, cfg.seats[cfg.userSeat ^ 1].rating);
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
    if (status == Status::Draw)
        app().play(Sfx::Draw);
    else if (cfg.mode == MatchMode::Local || winner == cfg.userSeat)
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
    info.leaveText = online ? tr("Back to lobby") : tr("Back to games");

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
        replayJump(int(m_replayMoves.size()));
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
            replayStep(isRightToLeft() ? -1 : 1);
            return;
        }
        if (event->key() == Qt::Key_Left) {
            replayStep(isRightToLeft() ? 1 : -1);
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
    if (event->key() == Qt::Key_Escape) {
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
