#pragma once

#include "GameTypes.h"

#include <QList>
#include <QWidget>

class QGridLayout;
class QLabel;

namespace plota {

class AvatarWidget;
class GameCard;
class StatTile;
class TileGrid;

// Game library: greeting, three suggestions that fit the player, quick statistics and a responsive
// grid of game cards.
class HomePage : public QWidget {
    Q_OBJECT

public:
    explicit HomePage(QWidget* parent = nullptr);
    void refresh();
    TileGrid* suggestions() const { return m_suggestions; }

signals:
    void gameChosen(plota::GameKind kind);
    void dailyChosen();
    void stageChosen(int stage);
    void matchChosen(plota::GameKind kind, int level); // straight into a game against the computer

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    // The board game to continue with: the last one, at the level that makes it a close game.
    struct NextMatch {
        GameKind kind = GameKind::ConnectFour;
        int level = 0;
        QString title;
        QString text;
        bool direct = true; // false: card games open their setup dialog first
    };
    NextMatch nextMatch() const;
    void relayoutGrid();
    void paintSuggestion(QPainter& p, int index, const QRectF& rect, bool hovered) const;

    AvatarWidget* m_avatar = nullptr;
    QLabel* m_greeting = nullptr;
    QLabel* m_subtitle = nullptr;
    QList<StatTile*> m_tiles;
    TileGrid* m_suggestions = nullptr;
    NextMatch m_next;
    QWidget* m_gridHost = nullptr;
    QGridLayout* m_grid = nullptr;
    QList<GameCard*> m_cards;
    int m_columns = 0;
};

} // namespace plota
