#include "UnoPage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "cards/UnoController.h"
#include "cards/UnoTable.h"
#include "games/UnoDirector.h"
#include "net/GameClient.h"
#include "overlays/Dialogs.h"
#include "overlays/GameOver.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"
#include "widgets/UnoArt.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QThreadPool>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace plota {

using namespace uno;

namespace {

const char* const kComputerNames[] = { "Nova", "Atlas", "Orion", "Luna", "Milo", "Iris", "Zed" };

// Players, cards in hand and scores, painted in one go.
class ScoreBoard : public QWidget {
public:
    using QWidget::QWidget;

    void setData(const QList<UnoSeatInfo>& seats, const PlayerView& view)
    {
        m_seats = seats;
        m_view = view;
        setMinimumHeight(int(seats.size()) * 46 + 4);
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int target = m_view.rules.targetScore;
        // Geometry below is written left-to-right; mirror it for Persian.
        const bool rtl = isRightToLeft();
        const auto mirrored = [&](const QRectF& r) {
            return rtl ? QRectF(width() - r.right(), r.top(), r.width(), r.height()) : r;
        };
        for (int i = 0; i < m_seats.size() && i < m_view.players; ++i) {
            const QRectF row(0, i * 46, width(), 42);
            const bool current = (m_view.phase == Phase::Turn || m_view.phase == Phase::Drawn) && m_view.current == i;
            p.setPen(Qt::NoPen);
            p.setBrush(current ? theme::withAlpha(theme::kAccent, 34) : QColor(255, 255, 255, 8));
            p.drawRoundedRect(row, 10, 10);
            paintAvatar(p, mirrored(QRectF(row.left() + 6, row.top() + 6, 30, 30)), m_seats[i].name, m_seats[i].color, m_seats[i].bot);
            p.setPen(m_seats[i].you ? theme::kAccent : theme::kText);
            p.setFont(theme::font(9.5, QFont::Bold));
            const QRectF nameRect = mirrored(QRectF(row.left() + 44, row.top() + 3, row.width() - 120, 20));
            p.drawText(nameRect, Qt::AlignLeading | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(m_seats[i].name, Qt::ElideRight, int(nameRect.width())));
            const int cards = i < int(m_view.handCounts.size()) ? m_view.handCounts[size_t(i)] : 0;
            p.setFont(theme::font(8.3));
            p.setPen(theme::kTextDim);
            p.drawText(mirrored(QRectF(row.left() + 44, row.top() + 21, row.width() - 120, 18)), Qt::AlignLeading | Qt::AlignVCenter,
                       cards == 1 ? UnoPage::tr("1 card") : UnoPage::tr("%1 cards").arg(cards));
            const int score = i < int(m_view.scores.size()) ? m_view.scores[size_t(i)] : 0;
            p.setFont(theme::font(11, QFont::Black));
            p.setPen(theme::kText);
            p.drawText(mirrored(QRectF(row.right() - 76, row.top(), 68, 28)), Qt::AlignTrailing | Qt::AlignVCenter, QString::number(score));
            if (target > 0) {
                const QRectF bar = mirrored(QRectF(row.right() - 76, row.top() + 29, 68, 4));
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255, 25));
                p.drawRoundedRect(bar, 2, 2);
                p.setBrush(m_seats[i].color);
                const qreal fill = bar.width() * std::clamp(score / qreal(target), 0.0, 1.0);
                p.drawRoundedRect(QRectF(rtl ? bar.right() - fill : bar.left(), bar.top(), fill, 4), 2, 2);
            }
        }
    }

private:
    QList<UnoSeatInfo> m_seats;
    PlayerView m_view;
};

QString targetText(const Rules& rules)
{
    return rules.targetScore > 0 ? UnoPage::tr("to %1 points").arg(rules.targetScore) : UnoPage::tr("one round");
}

} // namespace

UnoPage::UnoPage(QWidget* parent)
    : PlayPage(parent)
{
    buildUi();
    setFocusPolicy(Qt::StrongFocus);
}

UnoPage::~UnoPage() = default;

LocalUnoSession* UnoPage::localSession() const
{
    return qobject_cast<LocalUnoSession*>(m_controller);
}

void UnoPage::buildUi()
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
    m_title = makeLabel(gameInfo(GameKind::Uno).name(), QStringLiteral("h1"));
    m_subtitle = makeLabel(QString(), QStringLiteral("dim"));
    titles->addWidget(m_title);
    titles->addWidget(m_subtitle);
    bar->addSpacing(6);
    bar->addLayout(titles);
    bar->addStretch();
    m_hintBtn = makeIconButton(icons::Icon::Hint, tr("Hint (H)"));
    m_soundBtn = makeIconButton(icons::Icon::SoundOn, tr("Sound on/off"));
    m_rulesBtn = makeIconButton(icons::Icon::Rules, tr("How to play"));
    auto* fullBtn = makeIconButton(icons::Icon::Expand, tr("Full screen (F11)"));
    connect(fullBtn, &QPushButton::clicked, this, &PlayPage::immersiveToggled);
    for (QPushButton* b : { m_hintBtn, makeMusicButton(), m_soundBtn, m_rulesBtn, fullBtn })
        bar->addWidget(b);
    left->addLayout(bar);

    m_table = new UnoTable(this);
    left->addWidget(m_table, 1);

    auto* actions = new QHBoxLayout;
    actions->setSpacing(10);
    m_drawBtn = makeButton(tr("Draw a card (D)"), QStringLiteral("primary"), icons::Icon::Plus, true);
    m_keepBtn = makeButton(tr("Keep it (K)"), QString(), icons::Icon::Check, true);
    m_status = makeLabel(QString(), QStringLiteral("dim"));
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);
    m_unoBtn = new QPushButton(QStringLiteral("UNO!\u200E")); // LRM keeps the "!" after UNO in RTL layouts
    m_unoBtn->setObjectName(QStringLiteral("UnoButton"));
    m_unoBtn->setCheckable(true);
    m_unoBtn->setCursor(Qt::PointingHandCursor);
    m_unoBtn->setToolTip(tr("Press before playing your second-to-last card (U)"));
    m_unoBtn->setStyleSheet(QStringLiteral(
        "QPushButton#UnoButton { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #ef4444, stop:1 #f97316);"
        " color: #fde047; font-weight: 900; font-size: 15pt; border: 2px solid rgba(255,255,255,0.55); border-radius: 22px;"
        " padding: 6px 28px; min-height: 30px; }"
        "QPushButton#UnoButton:hover { border-color: #fde047; }"
        "QPushButton#UnoButton:checked { background: #fde047; color: #b91c1c; border-color: #ffffff; }"
        "QPushButton#UnoButton:disabled { background: #1f2440; color: #4b5578; border-color: rgba(255,255,255,0.08); }"));
    actions->addWidget(m_drawBtn);
    actions->addWidget(m_keepBtn);
    actions->addWidget(m_status, 1);
    actions->addWidget(m_unoBtn);
    left->addLayout(actions);
    root->addLayout(left, 1);

    auto* side = makeCard(this);
    m_side = side;
    side->setFixedWidth(300);
    auto* sl = new QVBoxLayout(side);
    sl->setContentsMargins(18, 18, 18, 18);
    sl->setSpacing(10);
    sl->addWidget(makeLabel(tr("Scoreboard"), QStringLiteral("h3"), side));
    m_scores = new ScoreBoard(side);
    sl->addWidget(m_scores);
    sl->addWidget(makeDivider(side));
    m_logTitle = makeLabel(tr("Table log"), QStringLiteral("h3"), side);
    sl->addWidget(m_logTitle);
    m_log = new QListWidget(side);
    m_log->setWordWrap(true);
    m_log->setSelectionMode(QAbstractItemView::NoSelection);
    m_log->setFocusPolicy(Qt::NoFocus);
    sl->addWidget(m_log, 1);
    m_chatRow = new QWidget(side);
    auto* chatLayout = new QHBoxLayout(m_chatRow);
    chatLayout->setContentsMargins(0, 0, 0, 0);
    m_chatInput = new QLineEdit(m_chatRow);
    m_chatInput->setPlaceholderText(tr("Message the table"));
    auto* send = makeIconButton(icons::Icon::Send, tr("Send"), m_chatRow);
    chatLayout->addWidget(m_chatInput, 1);
    chatLayout->addWidget(send);
    sl->addWidget(m_chatRow);
    m_chatRow->hide();
    root->addWidget(side);

    for (QPushButton* b : { m_backBtn, m_hintBtn, m_soundBtn, m_rulesBtn, fullBtn, m_drawBtn, m_keepBtn, m_unoBtn })
        b->setFocusPolicy(Qt::NoFocus);

    connect(m_backBtn, &QPushButton::clicked, this, &UnoPage::requestExit);
    connect(m_hintBtn, &QPushButton::clicked, this, &UnoPage::giveHint);
    connect(m_soundBtn, &QPushButton::clicked, this, [this] {
        app().setSoundEnabled(!app().soundEnabled());
        refresh();
    });
    connect(m_rulesBtn, &QPushButton::clicked, this, [this] { showRules(window(), GameKind::Uno); });
    connect(m_drawBtn, &QPushButton::clicked, this, &UnoPage::drawCard);
    connect(m_keepBtn, &QPushButton::clicked, this, &UnoPage::keepCard);
    connect(m_unoBtn, &QPushButton::clicked, this, [this] {
        pressUno();
        m_unoBtn->setChecked(m_unoArmed);
    });
    connect(m_table, &UnoTable::cardClicked, this, &UnoPage::onCardClicked);
    connect(m_table, &UnoTable::drawClicked, this, &UnoPage::drawCard);
    connect(m_table, &UnoTable::catchClicked, this, [this](int seat) {
        if (m_controller)
            m_controller->catchPlayer(seat);
    });
    auto sendChat = [this] {
        auto* net = qobject_cast<NetUnoSession*>(m_controller);
        const QString text = m_chatInput->text().trimmed();
        if (net && !text.isEmpty()) {
            net->sendChat(text);
            m_chatInput->clear();
        }
    };
    connect(send, &QPushButton::clicked, this, sendChat);
    connect(m_chatInput, &QLineEdit::returnPressed, this, sendChat);
}

void UnoPage::attach(UnoController* controller)
{
    if (m_controller) {
        m_table->setController(nullptr);
        m_controller->disconnect(this);
        m_controller->deleteLater();
    }
    if (m_summary)
        m_summary->dismiss(0);
    if (m_colorPicker)
        m_colorPicker->dismiss(0);
    m_controller = controller;
    m_table->setController(controller);
    m_unoArmed = false;
    m_recorded = false;
    m_over = false;
    m_clock.start();
    m_log->clear();
    connect(controller, &UnoController::updated, this, &UnoPage::onUpdated);
    connect(controller, &UnoController::seatsChanged, this, &UnoPage::refreshScores);
    connect(controller, &UnoController::chatReceived, this, [this](const QString& from, const QString& text) {
        appendLog(QStringLiteral("%1: %2").arg(from, text), theme::kAccent);
        app().play(Sfx::Notify);
    });
    connect(controller, &UnoController::connectionLost, this, [this](const QString& reason) {
        if (m_over)
            return;
        m_over = true;
        Toast::show(window(), reason, Toast::Error);
        refresh();
    });
}

void UnoPage::startLocal(int opponents, int level, const Rules& rules)
{
    m_opponents = std::clamp(opponents, 1, kMaxPlayers - 1);
    m_level = std::clamp(level, 0, kAiLevels - 1);
    m_rules = rules;
    QList<UnoSeatInfo> seats;
    UserProfile* user = app().currentUser();
    UnoSeatInfo me;
    me.name = user ? user->displayName : tr("You");
    me.color = user ? QColor(user->avatarColor) : theme::kAccent;
    me.you = true;
    seats << me;
    for (int i = 0; i < m_opponents; ++i) {
        UnoSeatInfo bot;
        bot.name = QString::fromLatin1(kComputerNames[i % std::size(kComputerNames)]);
        bot.color = theme::seatColor(GameKind::Uno, i + 1);
        bot.bot = true;
        bot.level = m_level;
        seats << bot;
    }
    auto* session = new LocalUnoSession(seats, rules, QRandomGenerator::global()->generate64(), this);
    attach(session);
    m_logTitle->setText(tr("Table log"));
    m_chatRow->hide();
    m_subtitle->setText(tr("%1 players \u00B7 %2 \u00B7 %3").arg(seats.size()).arg(targetText(rules), aiLevelName(m_level)));
    session->start();
    refresh();
}

void UnoPage::startOnline(GameClient* client, const QJsonObject& start)
{
    auto* session = new NetUnoSession(client, start, this);
    attach(session);
    m_rules = session->view().rules;
    m_logTitle->setText(tr("Table chat"));
    m_chatRow->show();
    m_subtitle->setText(tr("Online \u00B7 %1 players \u00B7 %2").arg(session->seats().size()).arg(targetText(m_rules)));
    appendLog(tr("The game has started. Good luck!"), theme::kTextMuted);
    refresh();
}

bool UnoPage::isMatchInProgress() const
{
    return m_controller && !m_over && !m_recorded;
}

void UnoPage::requestExit()
{
    auto* net = qobject_cast<NetUnoSession*>(m_controller);
    if (!isMatchInProgress()) {
        emit exitRequested(net != nullptr);
        return;
    }
    showConfirm(window(), tr("Leave the table?"),
                net ? tr("A computer player takes over your seat, and the game counts as a loss.")
                    : tr("An unfinished game counts as a loss."),
                tr("Leave"), true, [this] {
                    auto* session = qobject_cast<NetUnoSession*>(m_controller);
                    record(false, QStringLiteral("left"));
                    m_over = true;
                    if (session)
                        session->leave();
                    else if (auto* local = localSession())
                        local->director()->stop();
                    emit exitRequested(session != nullptr);
                });
}

void UnoPage::closeSession()
{
    m_recorded = true;
    m_over = true;
    if (auto* local = localSession())
        local->director()->stop();
    else if (auto* net = qobject_cast<NetUnoSession*>(m_controller))
        net->leave();
    if (m_summary)
        m_summary->dismiss(0);
}

QString UnoPage::seatName(int seat) const
{
    if (!m_controller || seat < 0 || seat >= m_controller->seats().size())
        return QStringLiteral("?");
    return m_controller->seats()[seat].you ? tr("You") : m_controller->seats()[seat].name;
}

void UnoPage::appendLog(const QString& line, const QColor& color)
{
    // A right-to-left mark keeps Persian lines that start with a Latin player name in RTL order.
    auto* item = new QListWidgetItem(isRightToLeft() ? QChar(0x200F) + line : line);
    if (color.isValid())
        item->setForeground(color);
    m_log->addItem(item);
    while (m_log->count() > 200)
        delete m_log->takeItem(0);
    m_log->scrollToBottom();
}

void UnoPage::describe(const Event& e)
{
    if (!m_controller)
        return;
    const int me = m_controller->view().seat;
    const bool mine = e.player == me;
    switch (e.type) {
    case Event::Deal:
        appendLog(tr("Round %1 - %2 deals").arg(m_controller->view().round).arg(seatName(e.player)), theme::kTextMuted);
        break;
    case Event::StartCard:
        appendLog(tr("The first card is %1").arg(unoart::cardName(e.card)));
        break;
    case Event::Play: {
        QString text = mine ? tr("You play %1").arg(unoart::cardName(e.card)) : tr("%1 plays %2").arg(seatName(e.player), unoart::cardName(e.card));
        if (e.card.isWild())
            text += QStringLiteral(" \u2192 ") + unoart::colorName(e.color);
        appendLog(text, mine ? theme::kAccent : QColor());
        break;
    }
    case Event::Draw:
        if (e.count == 0)
            appendLog(mine ? tr("You cannot draw: the deck is empty") : tr("%1 cannot draw: the deck is empty").arg(seatName(e.player)));
        else if (mine && !e.drawn.empty())
            appendLog(tr("You draw %1").arg(unoart::cardName(e.drawn.front())), theme::kTextDim);
        else
            appendLog(tr("%1 draws a card").arg(seatName(e.player)), theme::kTextDim);
        break;
    case Event::Penalty:
        appendLog(e.target == me ? tr("You draw %1 cards").arg(e.count) : tr("%1 draws %2 cards").arg(seatName(e.target)).arg(e.count),
                  theme::kDanger);
        break;
    case Event::Skip:
        appendLog(e.target == me ? tr("You are skipped") : tr("%1 is skipped").arg(seatName(e.target)), theme::kWarning);
        break;
    case Event::Reverse:
        appendLog(tr("Play changes direction"), theme::kAccent2);
        break;
    case Event::UnoCall:
        appendLog(mine ? tr("You call UNO!") : tr("%1 calls UNO!").arg(seatName(e.player)), theme::kWarning);
        break;
    case Event::Caught:
        appendLog(e.target == me ? tr("%1 caught you without UNO: +%2").arg(seatName(e.player)).arg(e.count)
                                 : tr("%1 caught %2 without UNO: +%3").arg(seatName(e.player), seatName(e.target)).arg(e.count),
                  QColor(0xF9, 0x73, 0x16));
        break;
    case Event::Pass:
        appendLog(mine ? tr("You keep the card") : tr("%1 keeps the card").arg(seatName(e.player)), theme::kTextDim);
        break;
    case Event::Reshuffle:
        appendLog(tr("The discard pile is shuffled into a new deck"), theme::kTextMuted);
        break;
    case Event::Blocked:
        appendLog(tr("Nobody can play or draw: the round ends"), theme::kTextMuted);
        break;
    case Event::RoundOver:
        appendLog(mine ? tr("You win the round: +%1 points").arg(e.count) : tr("%1 wins the round: +%2 points").arg(seatName(e.player)).arg(e.count),
                  theme::kSuccess);
        break;
    case Event::GameOver:
        appendLog(mine ? tr("You win the game!") : tr("%1 wins the game").arg(seatName(e.player)), theme::kSuccess);
        break;
    }
}

void UnoPage::onUpdated(const std::vector<Event>& events)
{
    if (!m_controller)
        return;
    ++m_hintToken;
    bool roundOver = false;
    bool gameOver = false;
    bool dealt = false;
    for (const Event& e : events) {
        describe(e);
        roundOver |= e.type == Event::RoundOver;
        gameOver |= e.type == Event::GameOver;
        dealt |= e.type == Event::Deal;
        if (e.type == Event::Caught && e.target == m_controller->view().seat)
            app().play(Sfx::Error);
        if (e.type == Event::Skip && e.target == m_controller->view().seat)
            app().play(Sfx::Error);
    }
    if (dealt && m_summary)
        m_summary->dismiss(0);
    const PlayerView& v = m_controller->view();
    if (!(v.myTurn() && v.hand.size() == 2))
        m_unoArmed = false;
    if (m_colorPicker && !v.myTurn())
        m_colorPicker->dismiss(0);
    const qreal pace = app().animationFactor();
    const int settle = pace <= 0 ? 0 : int(1100 * pace);
    if (gameOver) {
        m_over = true;
        const bool won = v.gameWinner == v.seat;
        record(won, QStringLiteral("out"));
        QTimer::singleShot(settle, this, [this, won] {
            app().play(won ? Sfx::Win : Sfx::Lose);
            showGameOver();
        });
    } else if (roundOver) {
        const bool won = v.roundWinner == v.seat;
        QTimer::singleShot(settle, this, [this, won] {
            app().play(won ? Sfx::Win : Sfx::Notify);
            showRoundSummary();
        });
    }
    refresh();
}

void UnoPage::refreshScores()
{
    if (m_controller)
        static_cast<ScoreBoard*>(m_scores)->setData(m_controller->seats(), m_controller->view());
}

void UnoPage::refresh()
{
    m_soundBtn->setIcon(icons::icon(app().soundEnabled() ? icons::Icon::SoundOn : icons::Icon::SoundOff));
    if (!m_controller) {
        m_drawBtn->setEnabled(false);
        m_keepBtn->hide();
        m_unoBtn->setEnabled(false);
        return;
    }
    refreshScores();
    const PlayerView& v = m_controller->view();
    const bool ready = m_controller->isReady();
    const bool myTurn = ready && !m_over && v.myTurn();
    QString status;
    if (!ready) {
        status = tr("Waiting for the server...");
    } else if (v.phase == Phase::GameOver) {
        status = v.gameWinner == v.seat ? tr("You won the game!") : tr("%1 won the game").arg(seatName(v.gameWinner));
    } else if (v.phase == Phase::RoundOver) {
        status = tr("Round over");
    } else if (myTurn) {
        if (v.pendingDraw > 0)
            status = tr("Stack a draw card, or take %1 cards").arg(v.pendingDraw);
        else if (v.phase == Phase::Drawn)
            status = tr("You may play the card you drew, or keep it");
        else if (v.activeColor == NoColor)
            status = tr("Your turn - play any card");
        else if (v.top.isWild())
            status = tr("Your turn - play %1 or a wild card").arg(unoart::colorName(v.activeColor));
        else
            status = tr("Your turn - match %1 or %2").arg(unoart::colorName(v.activeColor), unoart::valueName(v.top));
    } else {
        status = tr("%1's turn").arg(m_controller->seats().value(v.current).name);
    }
    m_status->setText(status);
    m_drawBtn->setEnabled(myTurn && v.phase == Phase::Turn);
    m_drawBtn->setText(v.pendingDraw > 0 && myTurn ? tr("Take %1 cards (D)").arg(v.pendingDraw) : tr("Draw a card (D)"));
    m_keepBtn->setVisible(myTurn && v.phase == Phase::Drawn);
    const bool canArm = myTurn && v.hand.size() == 2 && !v.playable().empty();
    const bool canLateCall = ready && !m_over && v.vulnerable == v.seat;
    m_unoBtn->setEnabled(canArm || canLateCall);
    m_unoBtn->setChecked(m_unoArmed && canArm);
    m_hintBtn->setEnabled(myTurn);
}

void UnoPage::onCardClicked(int handIndex)
{
    if (!m_controller || m_over)
        return;
    const PlayerView& v = m_controller->view();
    if (!v.canPlay(handIndex)) {
        app().play(Sfx::Error);
        if (v.myTurn() && handIndex >= 0 && handIndex < int(v.hand.size())) {
            const Card c = v.hand[size_t(handIndex)];
            if (c.value == WildDrawFour && v.pendingDraw == 0)
                Toast::show(window(), tr("A Wild Draw Four is only allowed when you have no %1 card.").arg(unoart::colorName(v.activeColor)),
                            Toast::Warning);
            else if (v.phase == Phase::Drawn)
                Toast::show(window(), tr("Only the card you just drew can be played now."), Toast::Warning);
        }
        return;
    }
    playCard(handIndex);
}

void UnoPage::playCard(int handIndex, int color)
{
    if (!m_controller || m_over)
        return;
    const PlayerView& v = m_controller->view();
    if (!v.canPlay(handIndex))
        return;
    const Card card = v.hand[size_t(handIndex)];
    const bool call = m_unoArmed && v.hand.size() == 2;
    m_table->noteClickedCard(handIndex);
    m_table->showHint(-1);
    if (card.isWild() && (color < Red || color > Blue)) {
        chooseColor([this, handIndex, call](int chosen) {
            if (!m_controller || !m_controller->view().canPlay(handIndex))
                return;
            m_unoArmed = false;
            m_controller->play(handIndex, chosen, call);
        });
        return;
    }
    m_unoArmed = false;
    m_controller->play(handIndex, card.isWild() ? color : int(NoColor), call);
}

void UnoPage::chooseColor(std::function<void(int)> onChosen)
{
    if (m_colorPicker)
        m_colorPicker->dismiss(0);
    auto* overlay = new Overlay(window(), 420);
    m_colorPicker = overlay;
    auto* body = overlay->body();
    body->addWidget(makeLabel(tr("Choose the next colour"), QStringLiteral("h2")));
    // Suggest the colour we hold most of.
    int best = Red;
    if (m_controller) {
        int counts[4] = {};
        for (const Card& c : m_controller->view().hand)
            if (!c.isWild())
                ++counts[c.color];
        best = int(std::max_element(counts, counts + 4) - counts);
    }
    auto* grid = new QGridLayout;
    grid->setSpacing(12);
    for (int c = 0; c < kColors; ++c) {
        auto* b = new QPushButton(unoart::colorName(c));
        const QColor col = unoart::color(c);
        b->setMinimumSize(170, 76);
        b->setCursor(Qt::PointingHandCursor);
        b->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; font-weight: 800; font-size: 13pt; border-radius: 16px;"
                                        " border: %3; } QPushButton:hover { border: 3px solid white; }")
                             .arg(col.name(), c == Yellow ? QStringLiteral("#1f1300") : QStringLiteral("white"),
                                  c == best ? QStringLiteral("3px solid rgba(255,255,255,0.85)") : QStringLiteral("2px solid rgba(0,0,0,0.2)")));
        grid->addWidget(b, c / 2, c % 2);
        connect(b, &QPushButton::clicked, overlay, [overlay, onChosen, c] {
            overlay->dismiss(1);
            onChosen(c);
        });
    }
    body->addLayout(grid);
    auto* cancel = makeButton(tr("Cancel"), QStringLiteral("ghost"));
    body->addWidget(cancel, 0, Qt::AlignTrailing);
    connect(cancel, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(0); });
    overlay->open();
}

void UnoPage::drawCard()
{
    if (!m_controller || m_over)
        return;
    const PlayerView& v = m_controller->view();
    if (v.myTurn() && v.phase == Phase::Turn) {
        m_unoArmed = false;
        m_controller->draw();
    }
}

void UnoPage::keepCard()
{
    if (!m_controller || m_over)
        return;
    const PlayerView& v = m_controller->view();
    if (v.myTurn() && v.phase == Phase::Drawn)
        m_controller->pass();
}

void UnoPage::pressUno()
{
    if (!m_controller || m_over)
        return;
    const PlayerView& v = m_controller->view();
    if (v.vulnerable == v.seat) {
        m_controller->callUno();
        return;
    }
    if (v.myTurn() && v.hand.size() == 2 && !v.playable().empty()) {
        m_unoArmed = !m_unoArmed;
        app().play(m_unoArmed ? Sfx::Notify : Sfx::Click);
        if (m_unoArmed)
            Toast::show(window(), tr("UNO! Now play your card."), Toast::Success, 1600);
    }
    refresh();
}

void UnoPage::setImmersive(bool on)
{
    m_side->setVisible(!on);
    layout()->setContentsMargins(on ? QMargins(18, 12, 18, 12) : QMargins(26, 20, 26, 22));
}

QColor UnoPage::ambience() const
{
    return theme::gameColor(GameKind::Uno);
}

void UnoPage::giveHint()
{
    if (!m_controller || m_over)
        return;
    const PlayerView& v = m_controller->view();
    if (!v.myTurn())
        return;
    // The best player plays out many possible deals: that happens off the interface thread.
    const quint64 token = ++m_hintToken;
    const uint64_t seed = QRandomGenerator::global()->generate64();
    QPointer<UnoPage> self(this);
    QThreadPool::globalInstance()->start([self, token, view = v, seed] {
        const Decision d = decide(view, kAiLevelCount - 1, seed);
        QMetaObject::invokeMethod(qApp, [self, token, d] {
            if (self && self->m_hintToken == token)
                self->showHint(d);
        }, Qt::QueuedConnection);
    });
}

void UnoPage::showHint(const Decision& d)
{
    if (!m_controller || m_over)
        return;
    const PlayerView& v = m_controller->view();
    if (!v.myTurn())
        return;
    if (d.kind == Decision::Play && d.index >= 0 && d.index < int(v.hand.size())) {
        m_table->showHint(d.index);
        QString text = tr("Try %1.").arg(unoart::cardName(v.hand[size_t(d.index)]));
        if (v.hand.size() == 2)
            text += QStringLiteral(" ") + tr("Don't forget to press UNO first!");
        Toast::show(window(), text, Toast::Info);
    } else if (d.kind == Decision::Pass) {
        Toast::show(window(), tr("Keep the card you drew."), Toast::Info);
    } else {
        Toast::show(window(), v.pendingDraw > 0 ? tr("You cannot answer this penalty - take the cards.") : tr("No card fits - draw one."),
                    Toast::Info);
    }
}

void UnoPage::showRoundSummary()
{
    if (!m_controller || m_over)
        return;
    const PlayerView& v = m_controller->view();
    if (v.phase != Phase::RoundOver)
        return;
    if (m_summary)
        m_summary->dismiss(0);
    auto* overlay = new Overlay(window(), 480);
    m_summary = overlay;
    auto* body = overlay->body();
    body->addWidget(makeLabel(tr("Round %1").arg(v.round), QStringLiteral("muted")));
    const int winner = v.roundWinner;
    const int points = winner >= 0 ? v.roundPoints[size_t(winner)] : 0;
    body->addWidget(makeLabel(winner == v.seat ? tr("You went out!") : tr("%1 went out").arg(seatName(winner)), QStringLiteral("h1")));
    body->addWidget(makeLabel(tr("+%1 points from the cards left in the other hands").arg(points), QStringLiteral("dim")));
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(6);
    grid->addWidget(makeLabel(tr("Player"), QStringLiteral("muted")), 0, 0);
    grid->addWidget(makeLabel(tr("Cards left"), QStringLiteral("muted")), 0, 1);
    grid->addWidget(makeLabel(tr("Total"), QStringLiteral("muted")), 0, 2);
    for (int s = 0; s < v.players; ++s) {
        auto* name = makeLabel(seatName(s));
        if (s == winner)
            name->setStyleSheet(QStringLiteral("color: %1; font-weight: 700;").arg(theme::kSuccess.name()));
        grid->addWidget(name, s + 1, 0);
        grid->addWidget(makeLabel(QString::number(v.handCounts[size_t(s)])), s + 1, 1);
        auto* total = makeLabel(QString::number(v.scores[size_t(s)]));
        total->setFont(theme::font(10.5, QFont::Bold));
        grid->addWidget(total, s + 1, 2);
    }
    grid->setColumnStretch(0, 1);
    body->addLayout(grid);
    if (v.rules.targetScore > 0)
        body->addWidget(makeLabel(tr("First to %1 points wins.").arg(v.rules.targetScore), QStringLiteral("muted")));
    auto* row = new QHBoxLayout;
    row->addStretch();
    if (m_controller->isOnline()) {
        row->addWidget(makeLabel(tr("The next round starts in a few seconds..."), QStringLiteral("dim")));
        auto* ok = makeButton(tr("OK"), QStringLiteral("ghost"));
        row->addWidget(ok);
        connect(ok, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(0); });
    } else {
        auto* next = makeButton(tr("Next round"), QStringLiteral("primary"), icons::Icon::Play, true);
        row->addWidget(next);
        connect(next, &QPushButton::clicked, overlay, [this, overlay] {
            overlay->dismiss(1);
            if (m_controller)
                m_controller->nextRound();
        });
    }
    body->addLayout(row);
    if (!m_controller->isOnline())
        connect(overlay, &Overlay::finished, this, [this](int result) {
            // Closing the summary any other way also continues the game.
            if (result == 0 && m_controller && !m_controller->isOnline() && m_controller->view().phase == Phase::RoundOver)
                m_controller->nextRound();
        });
    overlay->open();
}

void UnoPage::showGameOver()
{
    if (!m_controller)
        return;
    if (m_summary)
        m_summary->dismiss(2);
    const PlayerView& v = m_controller->view();
    const bool won = v.gameWinner == v.seat;
    const bool online = m_controller->isOnline();
    int place = 1;
    for (int s = 0; s < v.players; ++s)
        if (s != v.seat && v.scores[size_t(s)] > v.scores[size_t(v.seat)])
            ++place;
    GameOverInfo info;
    info.title = won ? tr("You win!") : tr("%1 wins").arg(m_controller->seats().value(v.gameWinner).name);
    info.accent = won ? theme::kSuccess : theme::kDanger;
    info.celebrate = won;
    if (v.rules.targetScore <= 0)
        info.subtitle = tr("Single round");
    else if (v.round == 1)
        info.subtitle = tr("First to %1 points in a single round").arg(v.rules.targetScore);
    else
        info.subtitle = tr("First to %1 points after %2 rounds").arg(v.rules.targetScore).arg(v.round);
    info.stats.append({ tr("Your score"), QString::number(v.scores[size_t(v.seat)]), theme::kAccent });
    info.stats.append({ tr("Place"), QStringLiteral("%1 / %2").arg(place).arg(v.players), won ? theme::kSuccess : QColor() });
    info.stats.append({ tr("Rounds"), QString::number(v.round), QColor() });
    info.primaryText = online ? tr("Back to the table") : tr("Play again");
    info.leaveText = online ? tr("Leave the table") : tr("Back to games");
    info.showReview = false;
    const int otherLevel = online ? -1 : addLevelAdvice(info, QString::fromLatin1(gameInfo(GameKind::Uno).id), m_level, m_newBadge);
    auto* overlay = new GameOverOverlay(window(), info);
    connect(overlay, &GameOverOverlay::extra, this, [this, otherLevel] {
        app().setValue(QStringLiteral("uno/level"), otherLevel);
        startLocal(m_opponents, otherLevel, m_rules);
    });
    connect(overlay, &GameOverOverlay::playAgain, this, [this, online] {
        if (online)
            emit exitRequested(true);
        else
            startLocal(m_opponents, m_level, m_rules);
    });
    connect(overlay, &GameOverOverlay::leave, this, [this, online] {
        if (online) {
            if (auto* net = qobject_cast<NetUnoSession*>(m_controller))
                net->leave();
            emit exitRequested(true);
        } else {
            emit exitRequested(false);
        }
    });
    overlay->open();
    if (won)
        Confetti::burst(window());
}

void UnoPage::record(bool won, const QString& reason)
{
    if (m_recorded || !m_controller)
        return;
    m_recorded = true;
    UserProfile* user = app().currentUser();
    if (!user)
        return;
    const bool online = m_controller->isOnline();
    MatchRecord rec;
    rec.game = QString::fromLatin1(gameInfo(GameKind::Uno).id);
    rec.mode = online ? MatchMode::Online : MatchMode::Ai;
    const int others = int(m_controller->seats().size()) - 1;
    rec.opponent = online ? tr("%1 other players online").arg(others) : tr("%1 computer players (%2)").arg(others).arg(aiLevelName(m_level));
    rec.aiLevel = online ? -1 : m_level;
    rec.side = m_controller->view().seat;
    rec.result = won ? QStringLiteral("win") : QStringLiteral("loss");
    rec.reason = reason;
    rec.durationSec = int(m_clock.elapsed() / 1000);
    rec.rated = false;
    const bool hadBadge = rec.aiLevel >= 0 && user->hasBeaten(rec.game, rec.aiLevel);
    app().users().recordMatch(*user, rec, 0);
    m_newBadge = !hadBadge && rec.aiLevel >= 0 && user->hasBeaten(rec.game, rec.aiLevel);
    app().notifyStatsChanged();
}

void UnoPage::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_D:
        drawCard();
        return;
    case Qt::Key_K:
        keepCard();
        return;
    case Qt::Key_U:
        pressUno();
        return;
    case Qt::Key_H:
        giveHint();
        return;
    case Qt::Key_M:
        toggleMusic(window());
        return;
    case Qt::Key_Escape:
        if (window()->isFullScreen())
            break; // the main window leaves full screen first
        requestExit();
        return;
    default:
        break;
    }
    PlayPage::keyPressEvent(event);
}

void UnoPage::showEvent(QShowEvent* event)
{
    PlayPage::showEvent(event);
    refresh();
    setFocus();
}

} // namespace plota
