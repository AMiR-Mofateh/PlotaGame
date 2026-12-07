#include "HomePage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Theme.h"
#include "games/Minesweeper.h"
#include "pages/MinesweeperPage.h"
#include "widgets/Controls.h"
#include "widgets/GameArt.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QTime>
#include <QVBoxLayout>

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
    layout->setContentsMargins(36, 30, 36, 30);
    layout->setSpacing(22);

    auto* header = new QHBoxLayout;
    header->setSpacing(16);
    m_avatar = new AvatarWidget(60, content);
    header->addWidget(m_avatar);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(2);
    m_greeting = makeLabel(QString(), QStringLiteral("title"), content);
    m_subtitle = makeLabel(tr("Pick a game and let's play."), QStringLiteral("dim"), content);
    titles->addWidget(m_greeting);
    titles->addWidget(m_subtitle);
    header->addLayout(titles, 1);
    layout->addLayout(header);

    auto* tiles = new QHBoxLayout;
    tiles->setSpacing(14);
    for (const QString& caption : { tr("Overall rating"), tr("Games played"), tr("Win rate"), tr("Best streak") }) {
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
    m_tiles[0]->setValue(QString::number(user ? user->overallRating() : 1200), theme::kAccent);
    m_tiles[1]->setValue(QString::number(played));
    m_tiles[2]->setValue(played ? QStringLiteral("%1%").arg(qRound(100.0 * totals.wins / played)) : QStringLiteral("-"),
                         theme::kSuccess);
    m_tiles[3]->setValue(QString::number(totals.bestStreak), theme::kWarning);
    for (GameCard* card : m_cards) {
        const QString id = QString::fromLatin1(gameInfo(card->kind()).id);
        if (card->kind() == GameKind::Minesweeper) {
            // Solo game: show the best time of the hardest level that was cleared.
            QString text;
            for (int level = kMinesweeperLevels - 1; user && level >= 0 && text.isEmpty(); --level) {
                const int best = user->bestTime(MinesweeperPage::recordKey(level));
                if (best > 0)
                    text = QStringLiteral("\u23F1 %1 \u00B7 %2").arg(MinesweeperPage::formatTime(best), MinesweeperPage::levelName(level));
            }
            card->setRatingText(text);
        } else if (user && user->stats.contains(id) && user->stats.value(id).played() > 0) {
            card->setRatingText(QStringLiteral("\u2605 %1").arg(user->stats.value(id).rating));
        } else {
            card->setRatingText(QString());
        }
    }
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
