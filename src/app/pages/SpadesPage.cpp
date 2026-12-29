#include "SpadesPage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "cards/SpadesTable.h"
#include "overlays/Dialogs.h"
#include "overlays/GameOver.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"

#include <QCoreApplication>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRandomGenerator>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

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

QString signedNumber(int v)
{
    return v > 0 ? QStringLiteral("+%1").arg(v) : QString::number(v);
}

QString suitWord(int suit)
{
    switch (suit) {
    case cards::kClubs: return SpadesPage::tr("clubs");
    case cards::kDiamonds: return SpadesPage::tr("diamonds");
    case cards::kHearts: return SpadesPage::tr("hearts");
    default: return SpadesPage::tr("spades");
    }
}

} // namespace

SpadesConfig SpadesPage::makeConfig(int level, int targetScore)
{
    SpadesConfig cfg;
    cfg.level = std::clamp(level, 0, kAiLevels - 1);
    cfg.targetScore = targetScore;
    cfg.allowNil = true;
    cfg.userSeat = 0;
    UserProfile* user = app().currentUser();
    SpadesSeat me;
    me.name = user ? user->displayName : tr("You");
    me.color = user ? QColor(user->avatarColor) : theme::kAccent;
    me.human = true;
    cfg.seats[0] = me;
    const QString names[4] = { QString(), tr("Atlas"), tr("Nova"), tr("Orion") };
    const QColor colors[4] = { QColor(), QColor(0xF5, 0x9E, 0x0B), QColor(0x34, 0xD3, 0x99), QColor(0xF4, 0x3F, 0x5E) };
    for (int p = 1; p < 4; ++p) {
        SpadesSeat ai;
        ai.name = names[p];
        ai.color = colors[p];
        ai.human = false;
        ai.aiLevel = cfg.level;
        cfg.seats[size_t(p)] = ai;
    }
    return cfg;
}

SpadesPage::SpadesPage(QWidget* parent)
    : PlayPage(parent)
{
    buildUi();
}

SpadesPage::~SpadesPage()
{
    if (m_session)
        m_session->disconnect(this);
}

void SpadesPage::buildUi()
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
    m_title = makeLabel(gameInfo(GameKind::Spades).name(), QStringLiteral("h1"));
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

    m_status = new QLabel(this);
    m_status->setAlignment(Qt::AlignCenter);
    left->addWidget(m_status, 0, Qt::AlignHCenter);

    m_tableHost = new QWidget(this);
    auto* hostLayout = new QVBoxLayout(m_tableHost);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    m_table = new SpadesTable(m_tableHost);
    hostLayout->addWidget(m_table);
    left->addWidget(m_tableHost, 1);
    root->addLayout(left, 1);

    // Bidding panel floats over the table, above the hand.
    m_bidPanel = new QFrame(m_tableHost);
    m_bidPanel->setObjectName(QStringLiteral("Card"));
    m_bidPanel->setStyleSheet(QStringLiteral("QFrame#Card { background: rgba(11,17,34,0.94); border: 1px solid rgba(34,211,238,0.45);"
                                             " border-radius: 18px; }"));
    auto* bl = new QVBoxLayout(m_bidPanel);
    bl->setContentsMargins(18, 14, 18, 16);
    bl->setSpacing(8);
    auto* bidTitle = makeLabel(tr("Your bid: how many tricks will you take?"), QStringLiteral("h3"), m_bidPanel);
    bidTitle->setAlignment(Qt::AlignCenter);
    bl->addWidget(bidTitle);
    m_bidInfo = makeLabel(QString(), QStringLiteral("dim"), m_bidPanel);
    m_bidInfo->setAlignment(Qt::AlignCenter);
    m_bidInfo->setWordWrap(true);
    bl->addWidget(m_bidInfo);
    auto* grid = new QGridLayout;
    grid->setSpacing(6);
    for (int value = 0; value <= 13; ++value) {
        auto* b = makeButton(value == 0 ? tr("Nil") : QString::number(value), QStringLiteral("chip"), icons::Icon::Spark, false, m_bidPanel);
        b->setMinimumSize(value == 0 ? 64 : 44, 36);
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QPushButton::clicked, this, [this, value] {
            if (m_session && m_session->submitBid(value))
                updateBidPanel();
        });
        m_bidButtons.append(b);
        grid->addWidget(b, value / 7, value % 7);
    }
    bl->addLayout(grid);
    m_bidPanel->hide();

    // Score sheet.
    auto* side = makeCard(this);
    m_side = side;
    side->setFixedWidth(330);
    auto* sl = new QVBoxLayout(side);
    sl->setContentsMargins(18, 18, 18, 18);
    sl->setSpacing(10);
    auto* scoreHeader = new QHBoxLayout;
    scoreHeader->addWidget(makeLabel(tr("Score"), QStringLiteral("h2"), side), 1);
    m_targetLabel = makeLabel(QString(), QStringLiteral("muted"), side);
    scoreHeader->addWidget(m_targetLabel);
    sl->addLayout(scoreHeader);
    for (int team = 0; team < 2; ++team) {
        auto* card = new QFrame(side);
        card->setObjectName(QStringLiteral("TeamCard"));
        const QColor c = theme::seatColor(GameKind::Spades, team);
        card->setStyleSheet(QStringLiteral("QFrame#TeamCard { background: rgba(%1,%2,%3,0.10); border: 1px solid rgba(%1,%2,%3,0.35);"
                                           " border-radius: 14px; }")
                                .arg(c.red())
                                .arg(c.green())
                                .arg(c.blue()));
        auto* cl = new QGridLayout(card);
        cl->setContentsMargins(14, 10, 14, 10);
        cl->setHorizontalSpacing(10);
        cl->setVerticalSpacing(2);
        m_teamName[team] = makeLabel(QString(), QStringLiteral("h3"), card);
        m_teamScore[team] = new QLabel(card);
        m_teamScore[team]->setFont(theme::font(22, QFont::Black));
        m_teamScore[team]->setStyleSheet(QStringLiteral("color: %1;").arg(c.lighter(115).name()));
        m_teamScore[team]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_teamHand[team] = makeLabel(QString(), QStringLiteral("dim"), card);
        m_teamBags[team] = makeLabel(QString(), QStringLiteral("muted"), card);
        cl->addWidget(m_teamName[team], 0, 0);
        cl->addWidget(m_teamScore[team], 0, 1, 2, 1);
        cl->addWidget(m_teamHand[team], 1, 0);
        cl->addWidget(m_teamBags[team], 2, 0, 1, 2);
        cl->setColumnStretch(0, 1);
        sl->addWidget(card);
    }
    sl->addWidget(makeLabel(tr("Hands"), QStringLiteral("muted"), side));
    m_history = new QListWidget(side);
    m_history->setSelectionMode(QAbstractItemView::NoSelection);
    m_history->setFocusPolicy(Qt::NoFocus);
    sl->addWidget(m_history, 1);
    auto* rulesNote = makeLabel(tr("Bags: every 10 overtricks cost 100 points. Nil: +100 / -100."), QStringLiteral("muted"), side);
    rulesNote->setWordWrap(true);
    sl->addWidget(rulesNote);
    m_leaveBtn = makeButton(tr("Leave game"), QStringLiteral("danger"), icons::Icon::Flag, true, side);
    sl->addWidget(m_leaveBtn);
    root->addWidget(side);

    connect(m_backBtn, &QPushButton::clicked, this, &SpadesPage::requestExit);
    connect(m_leaveBtn, &QPushButton::clicked, this, &SpadesPage::requestExit);
    connect(m_hintBtn, &QPushButton::clicked, this, [this] {
        if (m_session && (m_session->userToBid() || m_session->userToPlay())) {
            m_session->requestHint();
            if (m_session->userToPlay())
                Toast::show(window(), tr("Thinking about a good card for you..."));
        }
    });
    connect(m_soundBtn, &QPushButton::clicked, this, [this] {
        app().setSoundEnabled(!app().soundEnabled());
        refreshButtons();
    });
    connect(m_rulesBtn, &QPushButton::clicked, this, [this] { showRules(window(), GameKind::Spades); });
}

QWidget* SpadesPage::bidPanel() const
{
    return m_bidPanel;
}

void SpadesPage::startGame(int level, int targetScore)
{
    if (m_session) {
        m_session->disconnect(this);
        m_session->deleteLater();
    }
    if (m_summary)
        m_summary->dismiss(0);
    m_level = std::clamp(level, 0, kAiLevels - 1);
    m_target = targetScore;
    m_recorded = false;
    m_ratingDelta = 0;
    m_suggestedBid = -1;
    m_lastEvent.clear();
    m_history->clear();
    m_session = new SpadesSession(makeConfig(m_level, m_target), QRandomGenerator::global()->generate64(), this);
    m_table->setSession(m_session);
    connect(m_session, &SpadesSession::turnChanged, this, [this] {
        m_lastEvent.clear();
        updateBidPanel();
        refreshStatus();
        refreshButtons();
    });
    connect(m_session, &SpadesSession::thinkingChanged, this, [this] { refreshStatus(); });
    connect(m_session, &SpadesSession::bidPlaced, this, [this] {
        updateBidPanel();
        refreshScores();
    });
    connect(m_session, &SpadesSession::cardPlayed, this, [this] {
        refreshStatus();
        refreshButtons();
    });
    connect(m_session, &SpadesSession::trickCompleted, this, [this](int winner) {
        const SpadesSeat& seat = m_session->config().seats[size_t(winner)];
        m_lastEvent = winner == m_session->userSeat() ? tr("You win the trick") : tr("%1 wins the trick").arg(seat.name);
        app().play(Spades::teamOf(winner) == m_session->userTeam() ? Sfx::Capture : Sfx::Flip);
        refreshScores();
        refreshStatus();
    });
    connect(m_session, &SpadesSession::dealt, this, [this](int hand) {
        m_lastEvent = tr("Dealing hand %1...").arg(hand);
        m_suggestedBid = -1;
        refreshScores();
        refreshStatus();
    });
    connect(m_session, &SpadesSession::handFinished, this, &SpadesPage::onHandFinished);
    connect(m_session, &SpadesSession::gameFinished, this, &SpadesPage::onGameFinished);
    connect(m_session, &SpadesSession::hintReady, this, [this](int value, bool isBid) {
        if (isBid) {
            m_suggestedBid = value;
            updateBidPanel();
            Toast::show(window(), value == 0 ? tr("Suggested bid: Nil") : tr("Suggested bid: %1").arg(value));
        } else {
            m_table->showHintCard(value);
            Toast::show(window(), tr("Suggested card: %1").arg(cards::cardName(value)));
        }
    });
    m_subtitle->setText(tr("You & %1 vs %2 & %3  \u00B7  %4  \u00B7  first to %5")
                            .arg(m_session->config().seats[2].name, m_session->config().seats[1].name,
                                 m_session->config().seats[3].name, aiLevelName(m_level))
                            .arg(m_target));
    refreshScores();
    refreshStatus();
    refreshButtons();
    m_session->start();
}

bool SpadesPage::isMatchInProgress() const
{
    if (!m_session || m_session->isFinished() || m_recorded)
        return false;
    const Spades& g = m_session->game();
    return g.handNumber() > 1 || g.bid(m_session->userSeat()) >= 0;
}

void SpadesPage::requestExit()
{
    if (!isMatchInProgress()) {
        if (m_session && !m_session->isFinished())
            m_session->resign(); // nothing was played yet: leave without a result
        emit exitRequested(false);
        return;
    }
    showConfirm(window(), tr("Leave the game?"), tr("Leaving now counts as a loss."), tr("Leave"), true, [this] {
        if (m_session && !m_session->isFinished())
            m_session->resign();
        emit exitRequested(false);
    });
}

void SpadesPage::closeSession()
{
    if (m_summary)
        m_summary->dismiss(0);
    if (m_session) {
        m_recorded = true; // silent: nothing is recorded
        m_session->disconnect(this);
        m_session->resign();
    }
    m_bidPanel->hide();
}

void SpadesPage::refreshButtons()
{
    m_soundBtn->setIcon(icons::icon(app().soundEnabled() ? icons::Icon::SoundOn : icons::Icon::SoundOff));
    m_hintBtn->setEnabled(m_session && (m_session->userToBid() || m_session->userToPlay()));
    m_leaveBtn->setEnabled(m_session && !m_session->isFinished());
}

void SpadesPage::refreshStatus()
{
    if (!m_session)
        return;
    const Spades& g = m_session->game();
    QString text;
    QColor color = theme::kAccent;
    const int thinking = m_session->thinkingPlayer();
    if (m_session->isFinished()) {
        const bool won = g.winningTeam() == m_session->userTeam() && !m_session->resigned();
        text = won ? tr("Victory!") : tr("Game over");
        color = won ? theme::kSuccess : theme::kDanger;
    } else if (!m_lastEvent.isEmpty()) {
        text = m_lastEvent;
        color = theme::kWarning;
    } else if (m_session->userToBid()) {
        text = tr("Your bid");
        color = theme::kSuccess;
    } else if (m_session->userToPlay()) {
        const int led = g.ledSuit();
        text = led < 0 ? tr("Your lead - play any card") : tr("Your turn - follow %1 if you can").arg(suitWord(led));
        if (led < 0 && !g.spadesBroken() && (g.hand(m_session->userSeat()) & ~cards::suitMask(cards::kSpades)))
            text = tr("Your lead - spades are not broken yet");
        color = theme::kSuccess;
    } else if (thinking >= 0) {
        const QString name = m_session->config().seats[size_t(thinking)].name;
        text = g.phase() == Spades::Phase::Bidding ? tr("%1 is bidding...").arg(name) : tr("%1 is thinking...").arg(name);
        color = theme::kAccent2;
    } else if (g.phase() == Spades::Phase::HandOver) {
        text = tr("Hand %1 complete").arg(g.handNumber());
        color = theme::kWarning;
    } else {
        text = tr("Hand %1").arg(g.handNumber());
    }
    m_status->setText(text);
    m_status->setStyleSheet(pillStyle(color));
}

void SpadesPage::refreshScores()
{
    if (!m_session)
        return;
    const Spades& g = m_session->game();
    const auto& seats = m_session->config().seats;
    m_targetLabel->setText(tr("First to %1").arg(m_target));
    m_teamName[0]->setText(tr("You & %1").arg(seats[2].name));
    m_teamName[1]->setText(tr("%1 & %2").arg(seats[1].name, seats[3].name));
    for (int team = 0; team < 2; ++team) {
        m_teamScore[team]->setText(QString::number(g.score(team)));
        m_teamBags[team]->setText(tr("Bags: %1 / 10").arg(g.bags(team)));
        const bool bidsDone = g.phase() != Spades::Phase::Bidding;
        QStringList parts;
        for (int q = team; q < 4; q += 2) {
            const int b = g.bid(q);
            if (b == 0)
                parts << tr("%1 Nil").arg(seats[size_t(q)].name);
        }
        QString hand = bidsDone ? tr("Bid %1  \u00B7  Won %2").arg(g.teamContract(team)).arg(g.teamTricks(team)) : tr("Bidding...");
        if (!parts.isEmpty())
            hand += QStringLiteral("  \u00B7  ") + parts.join(QStringLiteral(", "));
        m_teamHand[team]->setText(hand);
    }
}

void SpadesPage::updateBidPanel()
{
    const bool show = m_session && m_session->userToBid();
    if (!show) {
        m_bidPanel->hide();
        return;
    }
    const Spades& g = m_session->game();
    const int user = m_session->userSeat();
    const int partner = Spades::partnerOf(user);
    const int estimate = std::clamp(int(std::lround(Spades::estimateTricks(g.hand(user)))), 0, 13);
    QString info = estimate == 1 ? tr("Your hand looks like about one trick.") : tr("Your hand looks like about %1 tricks.").arg(estimate);
    if (g.bid(partner) >= 0)
        info += QStringLiteral("  ") + (g.bid(partner) == 0 ? tr("Partner bid Nil.") : tr("Partner bid %1.").arg(g.bid(partner)));
    else
        info += QStringLiteral("  ") + tr("Partner has not bid yet.");
    m_bidInfo->setText(info);
    for (int value = 0; value < m_bidButtons.size(); ++value) {
        QPushButton* b = m_bidButtons[value];
        b->setEnabled(g.canBid(value));
        theme::setRole(b, "variant", value == m_suggestedBid ? QStringLiteral("primary") : QStringLiteral("chip"));
    }
    positionBidPanel();
    m_bidPanel->show();
    m_bidPanel->raise();
}

void SpadesPage::positionBidPanel()
{
    if (!m_bidPanel)
        return;
    m_bidPanel->adjustSize();
    const QSize size = m_bidPanel->sizeHint().expandedTo(QSize(420, 0));
    const QRectF hand = m_table->handArea();
    const QRectF badge = m_session ? m_table->badgeRect(m_session->userSeat()) : QRectF();
    const QPoint tableTopLeft = m_table->geometry().topLeft();
    int x = (m_table->width() - size.width()) / 2;
    if (!badge.isNull() && x < badge.right() + 12)
        x = std::min(int(badge.right()) + 12, m_table->width() - size.width() - 8); // keep the player's badge visible
    x += tableTopLeft.x();
    const int y = std::max(8, tableTopLeft.y() + int(hand.top()) - size.height() - 18);
    m_bidPanel->setGeometry(QRect(QPoint(x, y), size));
}

void SpadesPage::resizeEvent(QResizeEvent* event)
{
    PlayPage::resizeEvent(event);
    if (m_bidPanel->isVisible())
        QTimer::singleShot(0, this, [this] { positionBidPanel(); });
}

void SpadesPage::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_H) {
        m_hintBtn->click();
        return;
    }
    if (event->key() == Qt::Key_M) {
        toggleMusic(window());
        return;
    }
    PlayPage::keyPressEvent(event);
}

void SpadesPage::onHandFinished(const SpadesHandSummary& summary)
{
    m_lastEvent.clear();
    refreshScores();
    refreshStatus();
    refreshButtons();
    const int hand = int(m_session->game().history().size());
    const int us = m_session->userTeam();
    auto* item = new QListWidgetItem(tr("Hand %1:   %2   /   %3").arg(hand).arg(signedNumber(summary.total[size_t(us)])).arg(signedNumber(summary.total[size_t(us ^ 1)])));
    item->setForeground(summary.total[size_t(us)] >= summary.total[size_t(us ^ 1)] ? theme::kSuccess : theme::kDanger);
    m_history->insertItem(0, item);
    app().play(Sfx::Notify);
    const bool gameOver = m_session->game().phase() == Spades::Phase::GameOver;
    if (!m_session->autoPlay() && !m_session->isFinished() && !gameOver) {
        // Wait for the player before dealing again (autoplay sessions continue by themselves).
        if (!m_summary)
            showHandSummary(summary, false);
    }
}

void SpadesPage::showHandSummary(const SpadesHandSummary& s, bool gameOver)
{
    const int us = m_session->userTeam();
    const int them = us ^ 1;
    auto* overlay = new Overlay(window(), 520);
    m_summary = overlay;
    overlay->setDismissible(false);
    auto* body = overlay->body();
    body->addWidget(makeLabel(tr("Hand %1 results").arg(m_session->game().history().size()), QStringLiteral("h1")));
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(6);
    grid->addWidget(makeLabel(tr("Us"), QStringLiteral("h3")), 0, 1, Qt::AlignRight);
    grid->addWidget(makeLabel(tr("Them"), QStringLiteral("h3")), 0, 2, Qt::AlignRight);
    int row = 1;
    auto addRow = [&](const QString& caption, const QString& a, const QString& b, bool strong = false) {
        grid->addWidget(makeLabel(caption, strong ? QStringLiteral("h3") : QStringLiteral("dim")), row, 0);
        auto* la = makeLabel(a, strong ? QStringLiteral("h3") : QString());
        auto* lb = makeLabel(b, strong ? QStringLiteral("h3") : QString());
        grid->addWidget(la, row, 1, Qt::AlignRight);
        grid->addWidget(lb, row, 2, Qt::AlignRight);
        ++row;
    };
    auto tricksOf = [&](int team) { return s.tricks[size_t(team)] + s.tricks[size_t(team + 2)]; };
    addRow(tr("Bid"), QString::number(s.contract[size_t(us)]), QString::number(s.contract[size_t(them)]));
    addRow(tr("Tricks won"), QString::number(tricksOf(us)), QString::number(tricksOf(them)));
    addRow(tr("Contract"), signedNumber(s.contractPoints[size_t(us)]), signedNumber(s.contractPoints[size_t(them)]));
    addRow(tr("Nil"), s.nilPoints[size_t(us)] ? signedNumber(s.nilPoints[size_t(us)]) : QStringLiteral("-"),
           s.nilPoints[size_t(them)] ? signedNumber(s.nilPoints[size_t(them)]) : QStringLiteral("-"));
    addRow(tr("Bags"), signedNumber(s.bags[size_t(us)]), signedNumber(s.bags[size_t(them)]));
    addRow(tr("Bag penalty"), s.bagPenalty[size_t(us)] ? signedNumber(s.bagPenalty[size_t(us)]) : QStringLiteral("-"),
           s.bagPenalty[size_t(them)] ? signedNumber(s.bagPenalty[size_t(them)]) : QStringLiteral("-"));
    addRow(tr("This hand"), signedNumber(s.total[size_t(us)]), signedNumber(s.total[size_t(them)]), true);
    addRow(tr("Score"), QString::number(s.scoreAfter[size_t(us)]), QString::number(s.scoreAfter[size_t(them)]), true);
    body->addLayout(grid);
    QString verdict;
    if (s.contract[size_t(us)] > 0)
        verdict = s.made[size_t(us)] ? tr("Your team made its bid.") : tr("Your team was set.");
    if (!verdict.isEmpty())
        body->addWidget(makeLabel(verdict, QStringLiteral("dim")));
    auto* next = makeButton(gameOver ? tr("See the result") : tr("Next hand"), QStringLiteral("primary"), icons::Icon::Next, true);
    body->addWidget(next);
    QObject::connect(next, &QPushButton::clicked, overlay, [this, overlay, gameOver] {
        overlay->dismiss(1);
        if (gameOver)
            showFinalResult();
        else if (m_session)
            m_session->continueAfterHand();
    });
    overlay->open();
}

void SpadesPage::setImmersive(bool on)
{
    m_side->setVisible(!on);
    layout()->setContentsMargins(on ? QMargins(18, 12, 18, 12) : QMargins(26, 20, 26, 22));
}

QColor SpadesPage::ambience() const
{
    return theme::gameColor(GameKind::Spades);
}

int SpadesPage::recordResult(bool won, const QString& reason)
{
    if (m_recorded)
        return 0;
    m_recorded = true;
    UserProfile* user = app().currentUser();
    if (!user || !m_session)
        return 0;
    MatchRecord rec;
    rec.game = QString::fromLatin1(gameInfo(GameKind::Spades).id);
    rec.mode = MatchMode::Ai;
    rec.opponent = QCoreApplication::translate("plota::GameSetup", "Plota AI (%1)").arg(aiLevelName(m_level));
    rec.aiLevel = m_level;
    rec.side = 0;
    rec.result = won ? QStringLiteral("win") : QStringLiteral("loss");
    rec.reason = reason;
    rec.durationSec = m_session->durationSec();
    rec.rated = true;
    const bool hadBadge = user->hasBeaten(rec.game, m_level);
    const int delta = app().users().recordMatch(*user, rec, aiRating(m_level));
    m_newBadge = !hadBadge && user->hasBeaten(rec.game, m_level);
    app().notifyStatsChanged();
    return delta;
}

void SpadesPage::onGameFinished(int winningTeam)
{
    m_bidPanel->hide();
    refreshScores();
    refreshStatus();
    refreshButtons();
    if (!m_session)
        return;
    const bool won = !m_session->resigned() && winningTeam == m_session->userTeam();
    QString reason = QStringLiteral("target");
    if (m_session->resigned())
        reason = QStringLiteral("resign");
    else if (m_session->game().score(0) <= -200 || m_session->game().score(1) <= -200)
        reason = QStringLiteral("mercy");
    if (m_recorded)
        return; // closed silently (sign-out)
    m_ratingDelta = recordResult(won, reason);
    if (m_session->resigned() || m_session->game().history().empty() || m_session->autoPlay())
        return;
    app().play(won ? Sfx::Win : Sfx::Lose);
    if (m_summary)
        m_summary->dismiss(0);
    showHandSummary(m_session->game().history().back(), true);
}

void SpadesPage::showFinalResult()
{
    if (!m_session)
        return;
    const Spades& g = m_session->game();
    const int us = m_session->userTeam();
    const bool won = g.winningTeam() == us;
    GameOverInfo info;
    info.title = won ? tr("Victory!") : tr("Defeat");
    info.accent = won ? theme::kSuccess : theme::kDanger;
    info.celebrate = won;
    const int hands = int(g.history().size());
    info.subtitle = hands == 1 ? tr("Final score %1 - %2 after one hand").arg(g.score(us)).arg(g.score(us ^ 1))
                               : tr("Final score %1 - %2 after %3 hands").arg(g.score(us)).arg(g.score(us ^ 1)).arg(hands);
    info.stats.append({ tr("Us"), QString::number(g.score(us)), theme::seatColor(GameKind::Spades, 0) });
    info.stats.append({ tr("Them"), QString::number(g.score(us ^ 1)), theme::seatColor(GameKind::Spades, 1) });
    info.stats.append({ tr("Rating"), signedNumber(m_ratingDelta), m_ratingDelta >= 0 ? theme::kSuccess : theme::kDanger });
    info.primaryText = tr("Play again");
    info.leaveText = tr("Back to games");
    info.showReview = false;
    const int otherLevel = addLevelAdvice(info, QString::fromLatin1(gameInfo(GameKind::Spades).id), m_level, m_newBadge);
    auto* overlay = new GameOverOverlay(window(), info);
    connect(overlay, &GameOverOverlay::playAgain, this, [this] { startGame(m_level, m_target); });
    connect(overlay, &GameOverOverlay::extra, this, [this, otherLevel] {
        app().setValue(QStringLiteral("spades/level"), otherLevel);
        startGame(otherLevel, m_target);
    });
    connect(overlay, &GameOverOverlay::leave, this, [this] { emit exitRequested(false); });
    overlay->open();
    if (won)
        Confetti::burst(window());
}

} // namespace plota
