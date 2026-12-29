#include "OnlinePage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "games/Uno.h"
#include "net/GameClient.h"
#include "net/GameServer.h"
#include "net/LanDiscovery.h"
#include "net/Protocol.h"
#include "pages/GamePage.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"
#include "widgets/GameArt.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QHostInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkInterface>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace plota {

namespace {

struct ClockOption {
    qint64 base;
    qint64 inc;
};
const ClockOption kClocks[] = { { 0, 0 }, { 180000, 2000 }, { 300000, 0 }, { 600000, 0 } };

QString clockText(qint64 base, qint64 inc)
{
    if (base <= 0)
        return QCoreApplication::translate("plota::OnlinePage", "No clock");
    return inc > 0 ? QStringLiteral("%1 + %2").arg(base / 60000).arg(inc / 1000)
                   : QCoreApplication::translate("plota::OnlinePage", "%1 min").arg(base / 60000);
}

QIcon gameIcon(GameKind kind)
{
    QPixmap pm(56, 40);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(theme::withAlpha(theme::gameColor(kind), 60));
    p.drawRoundedRect(QRectF(0, 0, 56, 40), 8, 8);
    paintGameArt(p, kind, QRectF(4, 3, 48, 34), 1.0);
    return QIcon(pm);
}

QStringList localAddresses()
{
    QStringList out;
    for (const QHostAddress& a : QNetworkInterface::allAddresses())
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() && !a.toString().startsWith(QLatin1String("169.254")))
            out << a.toString();
    return out;
}

} // namespace

OnlinePage::OnlinePage(GameClient* client, QWidget* parent)
    : QWidget(parent)
    , m_client(client)
    , m_browser(new LanBrowser(this))
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(36, 30, 36, 30);
    root->setSpacing(18);
    m_views = new FadeStack(this);
    m_connectView = buildConnectView();
    m_lobbyView = buildLobbyView();
    m_views->addWidget(m_connectView);
    m_views->addWidget(m_lobbyView);
    root->addWidget(m_views);

    updateCreateOptions();
    connect(m_browser, &LanBrowser::serversChanged, this, &OnlinePage::refreshLanList);
    connect(m_client, &GameClient::connected, this, &OnlinePage::onConnected);
    connect(m_client, &GameClient::disconnected, this, &OnlinePage::onDisconnected);
    connect(m_client, &GameClient::lobbyUpdated, this, &OnlinePage::onLobby);
    connect(m_client, &GameClient::roomWaiting, this, [this](const QJsonObject& info) {
        const auto kind = gameKindFromId(info.value(QStringLiteral("game")).toString());
        setWaiting(true, tr("Room created for %1 - waiting for an opponent to join...")
                             .arg(kind ? gameInfo(*kind).name() : QString()));
    });
    connect(m_client, &GameClient::gameStarted, this, [this](const QJsonObject& info) {
        if (m_inGame)
            return; // rematches are handled by the game page
        m_inGame = true;
        setWaiting(false);
        emit matchStarted(onlineConfigFromStart(info));
    });
    connect(m_client, &GameClient::tableUpdated, this, &OnlinePage::onTable);
    connect(m_client, &GameClient::unoStarted, this, [this](const QJsonObject& info) {
        m_inGame = true;
        emit unoStarted(info);
    });
    connect(m_client, &GameClient::chatReceived, this, [this](const QString& from, const QString& text, bool room) {
        if (!room)
            appendLobbyChat(QStringLiteral("%1: %2").arg(from, text));
    });
    connect(m_client, &GameClient::serverError, this, [this](const QString& message) {
        if (!m_inGame)
            Toast::show(window(), message, Toast::Error);
    });
}

OnlinePage::~OnlinePage() = default;

QWidget* OnlinePage::buildConnectView()
{
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(18);
    l->addWidget(makeLabel(tr("Play online"), QStringLiteral("title")));
    auto* intro = makeLabel(tr("Play with friends on the same network (Wi-Fi / LAN). One player hosts a server, "
                               "everyone else joins it. The server validates every move and keeps the clocks."),
                            QStringLiteral("dim"));
    intro->setWordWrap(true);
    l->addWidget(intro);

    auto* cards = new QHBoxLayout;
    cards->setSpacing(18);

    // Host card
    auto* host = makeCard();
    auto* hl = new QVBoxLayout(host);
    hl->setContentsMargins(22, 20, 22, 20);
    hl->setSpacing(10);
    auto* hostTitle = new QHBoxLayout;
    auto* hostIcon = new QLabel;
    hostIcon->setPixmap(icons::icon(icons::Icon::Server, theme::kAccent).pixmap(26, 26));
    hostTitle->addWidget(hostIcon);
    hostTitle->addWidget(makeLabel(tr("Host a game server"), QStringLiteral("h2")), 1);
    hl->addLayout(hostTitle);
    auto* hostText = makeLabel(tr("Run a server inside Plota. Friends on your network will see it automatically."), QStringLiteral("dim"));
    hostText->setWordWrap(true);
    hl->addWidget(hostText);
    m_hostName = new QLineEdit;
    m_hostName->setMaxLength(net::kMaxNameLength);
    m_hostName->setPlaceholderText(tr("Server name"));
    hl->addWidget(makeLabel(tr("Server name"), QStringLiteral("muted")));
    hl->addWidget(m_hostName);
    m_hostPort = new QSpinBox;
    m_hostPort->setRange(1024, 65535);
    m_hostPort->setValue(app().value(QStringLiteral("online/port"), int(net::kDefaultPort)).toInt());
    hl->addWidget(makeLabel(tr("Port"), QStringLiteral("muted")));
    hl->addWidget(m_hostPort);
    m_hostBtn = makeButton(tr("Start hosting"), QStringLiteral("primary"), icons::Icon::Play, true);
    hl->addWidget(m_hostBtn);
    m_hostInfo = makeLabel(QString(), QStringLiteral("dim"));
    m_hostInfo->setWordWrap(true);
    m_hostInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    hl->addWidget(m_hostInfo);
    hl->addStretch();
    cards->addWidget(host, 1);

    // Join card
    auto* join = makeCard();
    auto* jl = new QVBoxLayout(join);
    jl->setContentsMargins(22, 20, 22, 20);
    jl->setSpacing(10);
    auto* joinTitle = new QHBoxLayout;
    auto* joinIcon = new QLabel;
    joinIcon->setPixmap(icons::icon(icons::Icon::Lan, theme::kAccent2).pixmap(26, 26));
    joinTitle->addWidget(joinIcon);
    joinTitle->addWidget(makeLabel(tr("Join a game"), QStringLiteral("h2")), 1);
    jl->addLayout(joinTitle);
    jl->addWidget(makeLabel(tr("Servers on your network"), QStringLiteral("muted")));
    m_lanList = new QListWidget;
    m_lanList->setMinimumHeight(140);
    m_lanList->setIconSize(QSize(22, 22));
    jl->addWidget(m_lanList, 1);
    m_lanEmpty = makeLabel(tr("Searching for servers..."), QStringLiteral("muted"));
    jl->addWidget(m_lanEmpty);
    jl->addWidget(makeLabel(tr("Or enter an address"), QStringLiteral("muted")));
    auto* addrRow = new QHBoxLayout;
    m_address = new QLineEdit;
    m_address->setPlaceholderText(tr("192.168.1.10:%1").arg(net::kDefaultPort));
    m_address->setText(app().value(QStringLiteral("online/lastAddress")).toString());
    m_joinBtn = makeButton(tr("Connect"), QStringLiteral("primary"));
    addrRow->addWidget(m_address, 1);
    addrRow->addWidget(m_joinBtn);
    jl->addLayout(addrRow);
    m_connectStatus = makeLabel(QString(), QStringLiteral("dim"));
    m_connectStatus->setWordWrap(true);
    jl->addWidget(m_connectStatus);
    cards->addWidget(join, 1);
    l->addLayout(cards, 1);

    auto* tip = makeLabel(tr("Playing over the internet? Forward the server's TCP port on the host's router, or use a "
                             "virtual LAN tool, then connect to the host's public address. The dedicated plota-server "
                             "program can also run on a PC or VPS without the desktop app."),
                          QStringLiteral("muted"));
    tip->setWordWrap(true);
    l->addWidget(tip);

    connect(m_hostBtn, &QPushButton::clicked, this, [this] {
        if (m_server && m_server->isRunning())
            stopHosting();
        else
            startHosting();
    });
    connect(m_joinBtn, &QPushButton::clicked, this, [this] {
        QString text = m_address->text().trimmed();
        if (text.isEmpty()) {
            m_connectStatus->setText(tr("Enter the host's address, for example 192.168.1.10."));
            return;
        }
        quint16 port = net::kDefaultPort;
        const int colon = text.lastIndexOf(QLatin1Char(':'));
        if (colon > 0) {
            port = quint16(text.mid(colon + 1).toUInt());
            text = text.left(colon);
        }
        app().setValue(QStringLiteral("online/lastAddress"), m_address->text().trimmed());
        connectTo(text, port ? port : net::kDefaultPort);
    });
    connect(m_address, &QLineEdit::returnPressed, m_joinBtn, &QPushButton::click);
    connect(m_lanList, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        connectTo(item->data(Qt::UserRole).toString(), quint16(item->data(Qt::UserRole + 1).toUInt()));
    });
    return w;
}

QWidget* OnlinePage::buildLobbyView()
{
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(16);

    auto* header = new QHBoxLayout;
    auto* titles = new QVBoxLayout;
    titles->setSpacing(2);
    m_serverTitle = makeLabel(QString(), QStringLiteral("title"));
    m_serverSub = makeLabel(QString(), QStringLiteral("dim"));
    titles->addWidget(m_serverTitle);
    titles->addWidget(m_serverSub);
    header->addLayout(titles, 1);
    m_leaveBtn = makeButton(tr("Leave server"), QStringLiteral("danger"), icons::Icon::Logout, true);
    header->addWidget(m_leaveBtn, 0, Qt::AlignTop);
    l->addLayout(header);

    auto* columns = new QHBoxLayout;
    columns->setSpacing(18);

    auto* left = new QVBoxLayout;
    left->setSpacing(14);
    auto* create = makeCard();
    auto* cl = new QVBoxLayout(create);
    cl->setContentsMargins(20, 18, 20, 18);
    cl->setSpacing(10);
    // Hidden while we sit at a table: there is nothing to create then, and the seats need the room.
    m_createBox = new QWidget;
    auto* createLayout = new QVBoxLayout(m_createBox);
    createLayout->setContentsMargins(0, 0, 0, 0);
    createLayout->setSpacing(10);
    cl->addWidget(m_createBox);
    createLayout->addWidget(makeLabel(tr("Create a room"), QStringLiteral("h2")));
    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    m_gameCombo = new QComboBox;
    m_gameCombo->setIconSize(QSize(42, 30));
    m_gameCombo->addItem(gameIcon(GameKind::Uno), gameInfo(GameKind::Uno).name(), int(GameKind::Uno));
    for (GameKind kind : boardGames())
        m_gameCombo->addItem(gameIcon(kind), gameInfo(kind).name(), int(kind));
    m_gameCombo->setMinimumWidth(190);
    row->addWidget(m_gameCombo);
    m_boardOptions = new QWidget;
    auto* boardLayout = new QVBoxLayout(m_boardOptions);
    boardLayout->setContentsMargins(0, 0, 0, 0);
    m_clockSeg = new SegmentedControl;
    for (const ClockOption& c : kClocks)
        m_clockSeg->addOption(clockText(c.base, c.inc), int(&c - kClocks));
    boardLayout->addWidget(m_clockSeg);
    m_sideSeg = new SegmentedControl;
    m_sideSeg->addOption(tr("Random side"), -1);
    m_sideSeg->addOption(tr("Move first"), 0);
    m_sideSeg->addOption(tr("Move second"), 1);
    boardLayout->addWidget(m_sideSeg);
    row->addWidget(m_boardOptions, 1);
    // UNO tables: number of seats, target score and the stacking house rule.
    m_unoOptions = new QWidget;
    auto* unoLayout = new QVBoxLayout(m_unoOptions);
    unoLayout->setContentsMargins(0, 0, 0, 0);
    m_unoSeats = new SegmentedControl;
    for (int n = 2; n <= 8; ++n)
        m_unoSeats->addOption(tr("%1 seats").arg(n), n);
    m_unoSeats->selectData(4);
    unoLayout->addWidget(m_unoSeats);
    auto* unoRow = new QHBoxLayout;
    m_unoTarget = new SegmentedControl;
    m_unoTarget->addOption(tr("One round"), 0);
    m_unoTarget->addOption(tr("200 points"), 200);
    m_unoTarget->addOption(tr("500 points"), 500);
    m_unoTarget->selectData(200);
    unoRow->addWidget(m_unoTarget, 1);
    auto* stacking = new ToggleSwitch;
    stacking->setToolTip(tr("Stacking: answer +2 / +4 with another one"));
    m_unoStacking = stacking;
    unoRow->addWidget(makeLabel(tr("Stacking"), QStringLiteral("muted")));
    unoRow->addWidget(stacking);
    unoLayout->addLayout(unoRow);
    row->addWidget(m_unoOptions, 1);
    createLayout->addLayout(row);
    auto* row2 = new QHBoxLayout;
    row2->addStretch();
    m_createBtn = makeButton(tr("Create room"), QStringLiteral("primary"), icons::Icon::Plus, true);
    row2->addWidget(m_createBtn);
    createLayout->addLayout(row2);

    // The UNO waiting room: seats, computer players and the host's start button.
    m_tableBox = new QFrame;
    m_tableBox->setObjectName(QStringLiteral("TableBox"));
    m_tableBox->setStyleSheet(QStringLiteral("QFrame#TableBox { background: rgba(255,255,255,0.04); border: 1px solid rgba(255,255,255,0.08);"
                                             " border-radius: 14px; }"));
    auto* tl = new QVBoxLayout(m_tableBox);
    tl->setContentsMargins(14, 12, 14, 12);
    tl->setSpacing(8);
    m_tableTitle = makeLabel(QString(), QStringLiteral("h3"));
    tl->addWidget(m_tableTitle);
    m_tableSeats = new QListWidget;
    m_tableSeats->setIconSize(QSize(26, 26));
    m_tableSeats->setSelectionMode(QAbstractItemView::NoSelection);
    // Two columns, so a full table of eight fits in four compact rows.
    m_tableSeats->setFlow(QListView::LeftToRight);
    m_tableSeats->setWrapping(true);
    m_tableSeats->setResizeMode(QListView::Adjust);
    m_tableSeats->setMovement(QListView::Static);
    m_tableSeats->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tableSeats->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tableSeats->setFixedHeight(4 * kSeatRowHeight + 8);
    m_tableSeats->viewport()->installEventFilter(this);
    tl->addWidget(m_tableSeats);
    m_tableHint = makeLabel(QString(), QStringLiteral("muted"));
    m_tableHint->setWordWrap(true);
    tl->addWidget(m_tableHint);
    m_hostControls = new QWidget;
    auto* hl = new QHBoxLayout(m_hostControls);
    hl->setContentsMargins(0, 0, 0, 0);
    m_botLevel = new SegmentedControl;
    for (int i = 0; i < kAiLevels; ++i)
        m_botLevel->addOption(aiLevelName(i), i);
    m_botLevel->setCurrentIndex(1);
    hl->addWidget(m_botLevel, 1);
    m_addBot = makeButton(tr("Add computer"), QString(), icons::Icon::Robot, true);
    m_removeBot = makeIconButton(icons::Icon::Close, tr("Remove a computer player"));
    hl->addWidget(m_addBot);
    hl->addWidget(m_removeBot);
    tl->addWidget(m_hostControls);
    auto* tableButtons = new QHBoxLayout;
    auto* leaveTableBtn = makeButton(tr("Leave table"), QStringLiteral("ghost"));
    m_startTable = makeButton(tr("Start game"), QStringLiteral("primary"), icons::Icon::Play, true);
    tableButtons->addWidget(leaveTableBtn);
    tableButtons->addStretch();
    tableButtons->addWidget(m_startTable);
    tl->addLayout(tableButtons);
    cl->addWidget(m_tableBox);
    m_tableBox->hide();
    m_createBox->show();
    connect(m_addBot, &QPushButton::clicked, this, [this] { m_client->addBot(m_botLevel->currentData().toInt()); });
    connect(m_removeBot, &QPushButton::clicked, this, [this] { m_client->removeBot(); });
    connect(m_startTable, &QPushButton::clicked, this, [this] { m_client->beginGame(); });
    connect(leaveTableBtn, &QPushButton::clicked, this, &OnlinePage::leaveTable);
    connect(m_gameCombo, &QComboBox::currentIndexChanged, this, &OnlinePage::updateCreateOptions);
    m_waitingBox = new QWidget;
    auto* wl = new QHBoxLayout(m_waitingBox);
    wl->setContentsMargins(0, 0, 0, 0);
    m_waitingLabel = makeLabel(QString(), QStringLiteral("dim"));
    m_waitingLabel->setWordWrap(true);
    auto* cancelWait = makeButton(tr("Cancel"), QStringLiteral("ghost"));
    wl->addWidget(m_waitingLabel, 1);
    wl->addWidget(cancelWait);
    cl->addWidget(m_waitingBox);
    m_waitingBox->hide();
    left->addWidget(create);

    auto* roomsCard = makeCard();
    auto* rl = new QVBoxLayout(roomsCard);
    rl->setContentsMargins(20, 18, 20, 18);
    rl->addWidget(makeLabel(tr("Open rooms"), QStringLiteral("h2")));
    m_rooms = new QListWidget;
    m_rooms->setIconSize(QSize(48, 34));
    m_rooms->setSpacing(2);
    rl->addWidget(m_rooms, 1);
    m_roomsEmpty = makeLabel(tr("No rooms yet - create one and invite a friend."), QStringLiteral("muted"));
    rl->addWidget(m_roomsEmpty);
    left->addWidget(roomsCard, 1);
    columns->addLayout(left, 3);

    auto* right = new QVBoxLayout;
    right->setSpacing(14);
    auto* playersCard = makeCard();
    auto* pl = new QVBoxLayout(playersCard);
    pl->setContentsMargins(20, 18, 20, 18);
    pl->addWidget(makeLabel(tr("Players online"), QStringLiteral("h2")));
    m_players = new QListWidget;
    m_players->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_players->setTextElideMode(Qt::ElideRight);
    m_players->setIconSize(QSize(26, 26));
    m_players->setSelectionMode(QAbstractItemView::NoSelection);
    pl->addWidget(m_players);
    right->addWidget(playersCard, 2);
    auto* chatCard = makeCard();
    auto* chl = new QVBoxLayout(chatCard);
    chl->setContentsMargins(20, 18, 20, 18);
    chl->addWidget(makeLabel(tr("Lobby chat"), QStringLiteral("h2")));
    m_lobbyChat = new QListWidget;
    m_lobbyChat->setWordWrap(true);
    m_lobbyChat->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_lobbyChat->setSelectionMode(QAbstractItemView::NoSelection);
    chl->addWidget(m_lobbyChat, 1);
    auto* inputRow = new QHBoxLayout;
    m_lobbyInput = new QLineEdit;
    m_lobbyInput->setPlaceholderText(tr("Message everyone in the lobby"));
    m_lobbyInput->setMaxLength(net::kMaxChatLength);
    auto* send = makeIconButton(icons::Icon::Send, tr("Send"));
    inputRow->addWidget(m_lobbyInput, 1);
    inputRow->addWidget(send);
    chl->addLayout(inputRow);
    right->addWidget(chatCard, 3);
    columns->addLayout(right, 2);
    l->addLayout(columns, 1);

    connect(m_leaveBtn, &QPushButton::clicked, this, &OnlinePage::leaveServer);
    connect(m_createBtn, &QPushButton::clicked, this, [this] {
        const auto kind = GameKind(m_gameCombo->currentData().toInt());
        if (kind == GameKind::Uno) {
            m_client->createUnoRoom(m_unoSeats->currentData().toInt(), m_unoTarget->currentData().toInt(),
                                    static_cast<ToggleSwitch*>(m_unoStacking)->isChecked());
            app().play(Sfx::Click);
            return;
        }
        const ClockOption c = kClocks[std::clamp(m_clockSeg->currentData().toInt(), 0, 3)];
        m_client->createRoom(QString::fromLatin1(gameInfo(kind).id), c.base, c.inc, m_sideSeg->currentData().toInt());
        app().play(Sfx::Click);
    });
    connect(cancelWait, &QPushButton::clicked, this, [this] {
        m_client->leaveRoom();
        setWaiting(false);
    });
    auto sendChat = [this] {
        const QString text = m_lobbyInput->text().trimmed();
        if (!text.isEmpty()) {
            m_client->sendChat(text);
            m_lobbyInput->clear();
        }
    };
    connect(send, &QPushButton::clicked, this, sendChat);
    connect(m_lobbyInput, &QLineEdit::returnPressed, this, sendChat);
    return w;
}

void OnlinePage::activate()
{
    if (!m_browser->isActive() && !app().isOffline())
        m_browser->start();
    UserProfile* user = app().currentUser();
    if (m_hostName->text().isEmpty())
        m_hostName->setText(user ? tr("%1's server").arg(user->displayName) : tr("Plota server"));
    refreshLanList();
    refreshHostInfo();
    m_views->setCurrentWidget(m_client->isConnected() ? m_lobbyView : m_connectView);
}

void OnlinePage::preselectGame(GameKind kind)
{
    const int index = m_gameCombo->findData(int(kind));
    if (index >= 0)
        m_gameCombo->setCurrentIndex(index);
    updateCreateOptions();
}

void OnlinePage::returnToLobby()
{
    m_inGame = false;
    setWaiting(false);
    m_views->setCurrentWidget(m_client->isConnected() ? m_lobbyView : m_connectView);
    if (!m_table.isEmpty())
        onTable(m_table);
}

void OnlinePage::updateCreateOptions()
{
    const bool uno = GameKind(m_gameCombo->currentData().toInt()) == GameKind::Uno;
    m_boardOptions->setVisible(!uno);
    m_unoOptions->setVisible(uno);
    m_createBtn->setText(uno ? tr("Create table") : tr("Create room"));
}

void OnlinePage::onTable(const QJsonObject& info)
{
    m_table = info;
    const QString state = info.value(QStringLiteral("state")).toString();
    if (state == QLatin1String("playing"))
        return; // the UNO page is showing the game
    m_inTable = true;
    const QJsonArray seats = info.value(QStringLiteral("seats")).toArray();
    const int max = info.value(QStringLiteral("max")).toInt();
    const int me = info.value(QStringLiteral("me")).toInt(-1);
    const int host = info.value(QStringLiteral("host")).toInt(-1);
    const uno::Rules rules = uno::rulesFromJson(info.value(QStringLiteral("rules")).toObject());
    m_tableTitle->setText(tr("UNO table #%1  -  %2 / %3 players").arg(info.value(QStringLiteral("room")).toInt()).arg(seats.size()).arg(max));
    m_tableSeats->clear();
    for (int i = 0; i < seats.size(); ++i) {
        const QJsonObject s = seats.at(i).toObject();
        QPixmap pm(26, 26);
        pm.fill(Qt::transparent);
        {
            QPainter p(&pm);
            paintAvatar(p, QRectF(0, 0, 26, 26), s.value(QStringLiteral("name")).toString(),
                        QColor(s.value(QStringLiteral("color")).toString()), s.value(QStringLiteral("bot")).toBool());
        }
        QString line = s.value(QStringLiteral("name")).toString();
        if (s.value(QStringLiteral("bot")).toBool())
            line += QStringLiteral("  -  ") + tr("computer (%1)").arg(aiLevelName(s.value(QStringLiteral("level")).toInt()));
        if (i == host)
            line += QStringLiteral("  -  ") + tr("host");
        if (i == me)
            line += QStringLiteral("  -  ") + tr("you");
        auto* seatItem = new QListWidgetItem(QIcon(pm), line);
        seatItem->setToolTip(line);
        m_tableSeats->addItem(seatItem);
    }
    for (int i = int(seats.size()); i < max; ++i) {
        auto* item = new QListWidgetItem(tr("Free seat"));
        item->setForeground(theme::kTextMuted);
        m_tableSeats->addItem(item);
    }
    layoutSeatGrid();
    const bool isHost = me >= 0 && me == host;
    m_hostControls->setVisible(isHost);
    m_startTable->setVisible(isHost);
    m_startTable->setEnabled(seats.size() >= 2);
    m_addBot->setEnabled(seats.size() < max);
    const QString target = rules.targetScore > 0 ? tr("to %1 points").arg(rules.targetScore) : tr("one round");
    const QString stacking = rules.stacking ? tr("stacking on") : tr("no stacking");
    m_tableHint->setText(isHost ? tr("Playing %1, %2. Invite friends to join this table, fill empty seats with computer players, then "
                                     "start the game.")
                                      .arg(target, stacking)
                                : tr("Playing %1, %2. Waiting for the host to start the game...").arg(target, stacking));
    m_tableBox->show();
    m_createBox->hide();
    m_createBtn->setEnabled(false);
}

void OnlinePage::leaveTable()
{
    m_client->leaveRoom();
    m_inTable = false;
    m_table = QJsonObject();
    m_tableBox->hide();
    m_createBox->show();
    m_createBtn->setEnabled(!m_waiting);
}

void OnlinePage::startHosting()
{
    if (!m_server) {
        m_server = new GameServer(this);
        connect(m_server, &GameServer::statsChanged, this, &OnlinePage::refreshHostInfo);
    }
    QString error;
    const quint16 port = quint16(m_hostPort->value());
    if (!m_server->start(port, m_hostName->text(), true, &error)) {
        m_hostInfo->setText(tr("Could not start the server: %1").arg(error));
        Toast::show(window(), tr("Could not start the server"), Toast::Error);
        return;
    }
    app().setValue(QStringLiteral("online/port"), int(port));
    Toast::show(window(), tr("Server is running on port %1").arg(port), Toast::Success);
    refreshHostInfo();
    connectTo(QStringLiteral("127.0.0.1"), port);
}

void OnlinePage::stopHosting()
{
    if (m_client->isConnected())
        m_client->disconnectFromServer();
    if (m_server)
        m_server->stop();
    refreshHostInfo();
    m_views->setCurrentAnimated(m_connectView);
}

void OnlinePage::refreshHostInfo()
{
    const bool running = m_server && m_server->isRunning();
    m_hostBtn->setText(running ? tr("Stop hosting") : tr("Start hosting"));
    theme::setRole(m_hostBtn, "variant", running ? QStringLiteral("danger") : QStringLiteral("primary"));
    m_hostName->setEnabled(!running);
    m_hostPort->setEnabled(!running);
    if (running) {
        const QStringList addresses = localAddresses();
        m_hostInfo->setText(tr("Hosting on port %1 - players: %2, rooms: %3.\nFriends can join at: %4")
                                .arg(m_server->port())
                                .arg(m_server->clientCount())
                                .arg(m_server->roomCount())
                                .arg(addresses.isEmpty() ? QStringLiteral("127.0.0.1") : addresses.join(QStringLiteral(", "))));
    } else {
        m_hostInfo->setText(QString());
    }
}

void OnlinePage::refreshLanList()
{
    m_lanList->clear();
    const auto servers = m_browser->servers();
    for (const LanServer& s : servers) {
        auto* item = new QListWidgetItem(icons::icon(icons::Icon::Server, theme::kAccent2),
                                         tr("%1   %2:%3   %4 online").arg(s.name, s.address.toString()).arg(s.port).arg(s.players));
        item->setData(Qt::UserRole, s.address.toString());
        item->setData(Qt::UserRole + 1, s.port);
        item->setToolTip(tr("Double-click to join"));
        m_lanList->addItem(item);
    }
    m_lanEmpty->setText(servers.isEmpty() ? tr("No servers found yet. Ask a friend to host, or host one yourself.")
                                          : tr("Double-click a server to join it."));
}

void OnlinePage::connectTo(const QString& host, quint16 port)
{
    UserProfile* user = app().currentUser();
    if (!user)
        return;
    m_connectStatus->setText(tr("Connecting to %1:%2...").arg(host).arg(port));
    m_joinBtn->setEnabled(false);
    m_client->connectToServer(host, port, user->displayName, user->overallRating(), user->avatarColor);
}

void OnlinePage::leaveServer()
{
    m_client->disconnectFromServer();
    m_inGame = false;
    setWaiting(false);
    if (m_server && m_server->isRunning())
        m_server->stop();
    refreshHostInfo();
    m_views->setCurrentAnimated(m_connectView);
    Toast::show(window(), tr("You left the server"));
}

void OnlinePage::onConnected(const QString& serverName)
{
    m_joinBtn->setEnabled(true);
    m_connectStatus->clear();
    m_serverTitle->setText(serverName);
    m_serverSub->setText(tr("Connected to %1:%2 as %3").arg(m_client->hostAddress()).arg(m_client->hostPort()).arg(m_client->playerName()));
    m_lobbyChat->clear();
    appendLobbyChat(tr("Welcome to %1! Create a room or join one below.").arg(serverName), true);
    m_views->setCurrentAnimated(m_lobbyView);
    app().play(Sfx::Notify);
}

void OnlinePage::onDisconnected(const QString& reason)
{
    m_joinBtn->setEnabled(true);
    m_inGame = false;
    m_inTable = false;
    m_table = QJsonObject();
    m_tableBox->hide();
    m_createBox->show();
    setWaiting(false);
    m_connectStatus->setText(reason);
    if (m_views->currentWidget() == m_lobbyView) {
        m_views->setCurrentAnimated(m_connectView);
        Toast::show(window(), reason, Toast::Error);
    }
    refreshHostInfo();
}

void OnlinePage::onLobby(const QJsonArray& rooms, const QJsonArray& players)
{
    m_rooms->clear();
    int visible = 0;
    for (const QJsonValue& v : rooms) {
        const QJsonObject r = v.toObject();
        const auto kind = gameKindFromId(r.value(QStringLiteral("game")).toString());
        if (!kind)
            continue;
        const QString state = r.value(QStringLiteral("state")).toString();
        const bool waiting = state == QLatin1String("waiting");
        const QString host = r.value(QStringLiteral("host")).toString();
        const bool mine = host == m_client->playerName();
        auto* item = new QListWidgetItem(m_rooms);
        item->setSizeHint(QSize(100, 54));
        auto* rowWidget = new QWidget;
        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(6, 4, 6, 4);
        auto* icon = new QLabel;
        icon->setPixmap(gameIcon(*kind).pixmap(48, 34));
        rowLayout->addWidget(icon);
        auto* texts = new QVBoxLayout;
        texts->setSpacing(0);
        auto* title = makeLabel(gameInfo(*kind).name(), QStringLiteral("h3"));
        texts->addWidget(title);
        const bool isUno = *kind == GameKind::Uno;
        const int playersIn = r.value(QStringLiteral("players")).toInt();
        const int maxPlayers = r.value(QStringLiteral("max")).toInt(2);
        if (isUno)
            texts->addWidget(makeLabel(tr("by %1  -  %2 / %3 players").arg(host).arg(playersIn).arg(maxPlayers), QStringLiteral("muted")));
        else
            texts->addWidget(makeLabel(tr("by %1  -  %2").arg(host, clockText(qint64(r.value(QStringLiteral("base")).toDouble()),
                                                                             qint64(r.value(QStringLiteral("inc")).toDouble()))),
                                       QStringLiteral("muted")));
        rowLayout->addLayout(texts, 1);
        const bool inThisTable = isUno && m_inTable && m_table.value(QStringLiteral("room")).toInt() == r.value(QStringLiteral("id")).toInt();
        if (waiting && !mine && !inThisTable && (!isUno || playersIn < maxPlayers)) {
            auto* join = makeButton(tr("Join"), QStringLiteral("primary"));
            const int id = r.value(QStringLiteral("id")).toInt();
            connect(join, &QPushButton::clicked, this, [this, id] { m_client->joinRoom(id); });
            rowLayout->addWidget(join);
        } else {
            const QString badgeText = (mine || inThisTable) && waiting ? tr("Your room")
                                    : waiting                          ? tr("Full")
                                    : (state == QLatin1String("playing") ? tr("Playing") : tr("Finished"));
            auto* badge = makeLabel(badgeText, QStringLiteral("badge"));
            rowLayout->addWidget(badge);
        }
        m_rooms->setItemWidget(item, rowWidget);
        ++visible;
    }
    m_roomsEmpty->setVisible(visible == 0);

    m_players->clear();
    for (const QJsonValue& v : players) {
        const QJsonObject o = v.toObject();
        QPixmap pm(26, 26);
        pm.fill(Qt::transparent);
        {
            QPainter p(&pm);
            paintAvatar(p, QRectF(0, 0, 26, 26), o.value(QStringLiteral("name")).toString(), QColor(o.value(QStringLiteral("color")).toString()));
        }
        const QString status = o.value(QStringLiteral("status")).toString();
        const QString statusText = status == QLatin1String("playing") ? tr("in a game")
                                 : status == QLatin1String("waiting") ? tr("waiting in a room")
                                                                      : tr("in the lobby");
        m_players->addItem(new QListWidgetItem(QIcon(pm), tr("%1  (%2)  -  %3")
                                                              .arg(o.value(QStringLiteral("name")).toString())
                                                              .arg(o.value(QStringLiteral("rating")).toInt())
                                                              .arg(statusText)));
    }
    m_serverSub->setText(tr("Connected to %1:%2 as %3  -  players online: %4")
                             .arg(m_client->hostAddress())
                             .arg(m_client->hostPort())
                             .arg(m_client->playerName())
                             .arg(players.size()));
}

void OnlinePage::setWaiting(bool waiting, const QString& text)
{
    m_waiting = waiting;
    m_waitingBox->setVisible(waiting);
    m_waitingLabel->setText(text);
    m_createBtn->setEnabled(!waiting && !m_inTable);
}

void OnlinePage::appendLobbyChat(const QString& line, bool system)
{
    auto* item = new QListWidgetItem(line);
    if (system)
        item->setForeground(theme::kTextMuted);
    m_lobbyChat->addItem(item);
    m_lobbyChat->scrollToBottom();
}

void OnlinePage::layoutSeatGrid()
{
    const int columnWidth = std::max(120, (m_tableSeats->viewport()->width() - 2) / 2);
    if (m_tableSeats->gridSize().width() != columnWidth)
        m_tableSeats->setGridSize(QSize(columnWidth, kSeatRowHeight));
}

bool OnlinePage::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_tableSeats->viewport() && event->type() == QEvent::Resize)
        layoutSeatGrid();
    return QWidget::eventFilter(watched, event);
}

} // namespace plota
