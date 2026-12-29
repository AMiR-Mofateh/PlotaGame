#include "HomePage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "game/MinesweeperProgress.h"
#include "game/MinesweeperSkin.h"
#include "games/MinesweeperStages.h"
#include "widgets/Controls.h"
#include "widgets/GameArt.h"
#include "widgets/TileGrid.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QTime>
#include <QVBoxLayout>

#include <algorithm>

namespace plota {

HomePage::HomePage(QWidget* parent)
    : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll);

    auto* content = new QWidget;
    scroll->setWidget(content);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(36, 28, 36, 30);
    layout->setSpacing(20);

    auto* header = new QHBoxLayout;
    header->setSpacing(16);
    m_avatar = new AvatarWidget(60, content);
    header->addWidget(m_avatar);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(2);
    m_greeting = makeLabel(QString(), QStringLiteral("title"), content);
    m_subtitle = makeLabel(QString(), QStringLiteral("dim"), content);
    titles->addWidget(m_greeting);
    titles->addWidget(m_subtitle);
    header->addLayout(titles, 1);
    layout->addLayout(header);

    m_suggestions = new TileGrid(3, 112, 14, content);
    m_suggestions->setCount(3);
    m_suggestions->setPainter([this](QPainter& p, const TileGrid::Tile& tile) { paintSuggestion(p, tile.index, tile.rect, tile.hovered); });
    layout->addWidget(m_suggestions);
    connect(m_suggestions, &TileGrid::chosen, this, [this](int index) {
        if (index == 0)
            emit dailyChosen();
        else if (index == 1)
            emit stageChosen(mineprogress::nextStage(app().currentUser()));
        else if (m_next.direct)
            emit matchChosen(m_next.kind, m_next.level);
        else
            emit gameChosen(m_next.kind);
    });

    auto* tiles = new QHBoxLayout;
    tiles->setSpacing(14);
    for (const QString& caption : { tr("Overall rating"), tr("Games played"), tr("Win rate"), tr("Levels beaten") }) {
        auto* tile = new StatTile(caption, content);
        m_tiles.append(tile);
        tiles->addWidget(tile);
    }
    layout->addLayout(tiles);

    auto* gamesTitle = makeLabel(tr("Game library"), QStringLiteral("h2"), content);
    layout->addWidget(gamesTitle);

    m_gridHost = new QWidget(content);
    m_grid = new QGridLayout(m_gridHost);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setHorizontalSpacing(8);
    m_grid->setVerticalSpacing(8);
    for (GameKind kind : allGames()) {
        auto* card = new GameCard(kind, m_gridHost);
        connect(card, &GameCard::clicked, this, &HomePage::gameChosen);
        m_cards.append(card);
    }
    layout->addWidget(m_gridHost);
    layout->addStretch();
    relayoutGrid();
    connect(&app(), &AppContext::statsChanged, this, &HomePage::refresh);
}

HomePage::NextMatch HomePage::nextMatch() const
{
    NextMatch next;
    const UserProfile* user = app().currentUser();
    const MatchRecord* last = nullptr;
    if (user) {
        const auto it = std::find_if(user->history.begin(), user->history.end(), [](const MatchRecord& r) { return r.mode == MatchMode::Ai; });
        if (it != user->history.end())
            last = &*it;
    }
    const auto kind = last ? gameKindFromId(last->game) : std::nullopt;
    if (!last || !kind) {
        next.title = tr("Your first match");
        next.text = tr("Connect Four against a gentle computer - learned in a minute.");
        return next;
    }
    next.kind = *kind;
    next.direct = isBoardGame(*kind);
    next.level = user->recommendedLevel(last->game);
    const QString name = gameInfo(*kind).name();
    const QString level = aiLevelName(next.level);
    if (next.level > last->aiLevel) {
        next.title = tr("Next step: %1").arg(level);
        next.text = tr("%1 gets easy for you. Take on the next level!").arg(name);
    } else if (last->result == QLatin1String("loss")) {
        next.title = tr("Time for revenge");
        next.text = tr("%1 against the computer (%2) - you know its tricks now.").arg(name, level);
    } else {
        next.title = tr("One more round?");
        next.text = tr("%1 against the computer (%2).").arg(name, level);
    }
    return next;
}

void HomePage::paintSuggestion(QPainter& p, int index, const QRectF& rect, bool hovered) const
{
    const UserProfile* user = app().currentUser();
    const QRectF r = rect.adjusted(1, 1, -1, -1);
    const bool rtl = isRightToLeft();
    QColor hue;
    QString title;
    QString text;
    QString badge;
    icons::Icon icon = icons::Icon::Play;
    if (index == 0) {
        const qint64 today = mineprogress::today();
        const int stars = mineprogress::dailyStars(user, today);
        const int streak = mineprogress::dailyStreak(user, today);
        hue = theme::kWarning;
        icon = icons::Icon::Calendar;
        title = tr("Daily field");
        text = stars > 0 ? tr("Cleared for today. A new one is waiting tomorrow.")
                         : tr("%1: the same minefield for everybody.").arg(mineprogress::dayName(today, true));
        if (streak > 0)
            badge = tr("%1 in a row").arg(streak);
    } else if (index == 1) {
        const int stage = mineprogress::nextStage(user);
        const int chapter = (stage - 1) / kStagesPerChapter;
        hue = minesweeperSkin(mineprogress::chapterSkin(chapter)).accent;
        icon = icons::Icon::Flag;
        title = tr("Stage %1").arg(stage);
        text = tr("%1: the Minesweeper journey goes on.").arg(mineprogress::chapterName(chapter));
        badge = QStringLiteral("\u2605 %1").arg(mineprogress::totalStars(user));
    } else {
        hue = theme::gameColor(m_next.kind).lighter(125);
        title = m_next.title;
        text = m_next.text;
    }

    QPainterPath card;
    card.addRoundedRect(r, 16, 16);
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(rtl ? 1 : 0, theme::mix(QColor(0x18, 0x20, 0x3A), hue, hovered ? 0.42 : 0.32));
    g.setColorAt(rtl ? 0 : 1, theme::mix(QColor(0x15, 0x1C, 0x33), hue, hovered ? 0.16 : 0.08));
    p.setPen(QPen(theme::withAlpha(hue, hovered ? 190 : 90), 1.2));
    p.setBrush(g);
    p.drawPath(card);

    // Picture on the leading side.
    const QRectF pic(rtl ? r.right() - 16 - 74 : r.left() + 16, r.center().y() - 37, 74, 74);
    if (index == 2) {
        const QRectF art(pic.center().x() + (rtl ? -52 : -42), pic.center().y() - 33, 94, 66);
        p.save();
        p.setClipPath(card);
        paintGameArt(p, m_next.kind, art, hovered ? 1.0 : 0.0);
        p.restore();
    } else {
        p.setPen(Qt::NoPen);
        p.setBrush(theme::withAlpha(hue, 48));
        p.drawRoundedRect(pic, 18, 18);
        icons::paint(p, icon, pic.adjusted(19, 19, -19, -19), hue.lighter(118));
    }
    const qreal textX = 16 + 74 + (index == 2 ? 24 : 16);
    const QRectF body = rtl ? QRectF(r.left() + 16, r.top() + 18, r.width() - textX - 16, r.height() - 30)
                            : QRectF(r.left() + textX, r.top() + 18, r.width() - textX - 16, r.height() - 30);
    const Qt::Alignment lead = Qt::AlignLeading; // the painter mirrors it in right-to-left layouts
    qreal badgeWidth = 0;
    if (!badge.isEmpty()) {
        p.setFont(theme::font(8.8, QFont::Bold));
        badgeWidth = QFontMetricsF(p.font()).horizontalAdvance(badge) + 18;
        const QRectF pill(rtl ? body.left() : body.right() - badgeWidth, body.top(), badgeWidth, 21);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(8, 12, 24, 130));
        p.drawRoundedRect(pill, 10.5, 10.5);
        p.setPen(theme::kWarning);
        p.drawText(pill, Qt::AlignCenter, badge);
    }
    p.setFont(theme::font(12, QFont::Bold));
    p.setPen(QColor(Qt::white));
    const QRectF titleRect = rtl ? body.adjusted(badgeWidth + 6, 0, 0, 0) : body.adjusted(0, 0, -badgeWidth - 6, 0);
    p.drawText(titleRect, int(lead | Qt::AlignTop), QFontMetricsF(p.font()).elidedText(title, Qt::ElideRight, titleRect.width()));
    p.setFont(theme::font(9.4));
    p.setPen(QColor(0xC3, 0xCC, 0xDD));
    p.drawText(body.adjusted(0, 28, 0, 6), int(lead | Qt::AlignTop | Qt::TextWordWrap), text);
}

void HomePage::refresh()
{
    UserProfile* user = app().currentUser();
    const int hour = QTime::currentTime().hour();
    const QString greeting = hour < 5 ? tr("Good night") : hour < 12 ? tr("Good morning") : hour < 18 ? tr("Good afternoon") : tr("Good evening");
    m_greeting->setText(user ? tr("%1, %2").arg(greeting, user->displayName) : greeting);
    if (user)
        m_avatar->setPerson(user->displayName, QColor(user->avatarColor));
    const GameStats totals = user ? user->totals() : GameStats();
    const int played = totals.played();
    m_subtitle->setText(played == 0 ? tr("Welcome! Three good places to start:") : tr("Pick a game and let's play."));
    m_next = nextMatch();
    m_suggestions->update();

    int beaten = 0;
    int possible = 0;
    for (GameCard* card : m_cards) {
        const QString id = QString::fromLatin1(gameInfo(card->kind()).id);
        const GameStats stats = user ? user->stats.value(id) : GameStats();
        if (card->kind() == GameKind::Minesweeper) {
            card->setCornerText(QStringLiteral("\u2605 %1/%2").arg(mineprogress::totalStars(user)).arg(3 * kMinesweeperStages));
            card->setRatingText(stats.wins > 0 ? tr("%1 cleared").arg(stats.wins) : QString());
            continue;
        }
        const int mask = user ? user->progress.value(QStringLiteral("mastery/") + id, 0) : 0;
        card->setMastery(mask, kAiLevels);
        beaten += popcount64(uint64_t(mask));
        possible += kAiLevels;
        if (stats.played() == 0)
            card->setRatingText(QString());
        else if (gameInfo(card->kind()).isRated())
            card->setRatingText(QStringLiteral("\u2605 %1").arg(stats.rating));
        else
            card->setRatingText(tr("%1 won").arg(stats.wins)); // no Elo at a table of up to eight
    }
    m_tiles[0]->setValue(QString::number(user ? user->overallRating() : 1200), theme::kAccent);
    m_tiles[1]->setValue(QString::number(played));
    m_tiles[2]->setValue(played ? QStringLiteral("%1%").arg(qRound(100.0 * totals.wins / played)) : QStringLiteral("-"),
                         theme::kSuccess);
    m_tiles[3]->setValue(QStringLiteral("%1 / %2").arg(beaten).arg(possible), theme::kWarning);
}

void HomePage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    relayoutGrid();
}

void HomePage::relayoutGrid()
{
    const int available = std::max(300, width() - 72);
    const int columns = std::clamp(available / 250, 1, 4);
    if (columns == m_columns)
        return;
    m_columns = columns;
    for (GameCard* card : m_cards)
        m_grid->removeWidget(card);
    for (int i = 0; i < m_cards.size(); ++i)
        m_grid->addWidget(m_cards[i], i / columns, i % columns);
    for (int c = 0; c < 4; ++c)
        m_grid->setColumnStretch(c, c < columns ? 1 : 0);
}

} // namespace plota
