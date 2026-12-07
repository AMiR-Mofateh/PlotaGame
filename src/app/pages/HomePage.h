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

// Game library: greeting, quick statistics and a responsive grid of game cards.
class HomePage : public QWidget {
    Q_OBJECT

public:
    explicit HomePage(QWidget* parent = nullptr);
    void refresh();

signals:
    void gameChosen(plota::GameKind kind);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void relayoutGrid();

    AvatarWidget* m_avatar = nullptr;
    QLabel* m_greeting = nullptr;
    QLabel* m_subtitle = nullptr;
    QList<StatTile*> m_tiles;
    QWidget* m_gridHost = nullptr;
    QGridLayout* m_grid = nullptr;
    QList<GameCard*> m_cards;
    int m_columns = 0;
};

} // namespace plota
