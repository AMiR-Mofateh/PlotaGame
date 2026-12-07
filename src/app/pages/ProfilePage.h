#pragma once

#include "accounts/UserStore.h"

#include <QList>
#include <QWidget>

class QComboBox;
class QGridLayout;
class QLabel;
class QTableWidget;

namespace plota {

class AvatarWidget;
class StatTile;

// Profile: identity, statistics per game and match history with replays.
class ProfilePage : public QWidget {
    Q_OBJECT

public:
    explicit ProfilePage(QWidget* parent = nullptr);
    void refresh();

signals:
    void replayRequested(const plota::MatchRecord& record);

private:
    void openEditor();

    AvatarWidget* m_avatar = nullptr;
    QLabel* m_name = nullptr;
    QLabel* m_username = nullptr;
    QLabel* m_since = nullptr;
    QList<StatTile*> m_tiles;
    QGridLayout* m_gameGrid = nullptr;
    QTableWidget* m_history = nullptr;
    QLabel* m_emptyHistory = nullptr;
};

// Leaderboard of all local accounts.
class LeaderboardPage : public QWidget {
    Q_OBJECT

public:
    explicit LeaderboardPage(QWidget* parent = nullptr);
    void refresh();

private:
    QComboBox* m_filter = nullptr;
    QTableWidget* m_table = nullptr;
    QLabel* m_hint = nullptr;
};

} // namespace plota
