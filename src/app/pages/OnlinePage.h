#pragma once

#include "GameTypes.h"
#include "game/GameSession.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

namespace plota {

class FadeStack;
class GameClient;
class GameServer;
class LanBrowser;
class SegmentedControl;

// Multiplayer hub: host a server or discover/join one, then the lobby with
// rooms, players and chat. Emits matchStarted when the server starts a game.
class OnlinePage : public QWidget {
    Q_OBJECT

public:
    OnlinePage(GameClient* client, QWidget* parent = nullptr);
    ~OnlinePage() override;

    void preselectGame(GameKind kind);
    void activate();   // called when the page becomes visible
    void returnToLobby();
    GameServer* server() const { return m_server; }

signals:
    void matchStarted(const plota::SessionConfig& config);
    void unoStarted(const QJsonObject& start);

private:
    QWidget* buildConnectView();
    QWidget* buildLobbyView();
    void startHosting();
    void stopHosting();
    void connectTo(const QString& host, quint16 port);
    void leaveServer();
    void onConnected(const QString& serverName);
    void onDisconnected(const QString& reason);
    void onLobby(const QJsonArray& rooms, const QJsonArray& players);
    void refreshLanList();
    void refreshHostInfo();
    void setWaiting(bool waiting, const QString& text = {});
    void appendLobbyChat(const QString& line, bool system = false);
    void updateCreateOptions();
    void onTable(const QJsonObject& info);
    void leaveTable();
    void layoutSeatGrid();
    bool eventFilter(QObject* watched, QEvent* event) override;
    static constexpr int kSeatRowHeight = 34;

    GameClient* m_client = nullptr;
    GameServer* m_server = nullptr;
    LanBrowser* m_browser = nullptr;

    FadeStack* m_views = nullptr;
    QWidget* m_connectView = nullptr;
    QWidget* m_lobbyView = nullptr;

    QLineEdit* m_hostName = nullptr;
    QSpinBox* m_hostPort = nullptr;
    QPushButton* m_hostBtn = nullptr;
    QLabel* m_hostInfo = nullptr;
    QListWidget* m_lanList = nullptr;
    QLabel* m_lanEmpty = nullptr;
    QLineEdit* m_address = nullptr;
    QPushButton* m_joinBtn = nullptr;
    QLabel* m_connectStatus = nullptr;

    QLabel* m_serverTitle = nullptr;
    QLabel* m_serverSub = nullptr;
    QPushButton* m_leaveBtn = nullptr;
    QListWidget* m_rooms = nullptr;
    QLabel* m_roomsEmpty = nullptr;
    QComboBox* m_gameCombo = nullptr;
    SegmentedControl* m_clockSeg = nullptr;
    SegmentedControl* m_sideSeg = nullptr;
    QPushButton* m_createBtn = nullptr;
    QWidget* m_waitingBox = nullptr;
    QLabel* m_waitingLabel = nullptr;
    QListWidget* m_players = nullptr;
    QListWidget* m_lobbyChat = nullptr;
    QLineEdit* m_lobbyInput = nullptr;

    QWidget* m_boardOptions = nullptr;
    QWidget* m_unoOptions = nullptr;
    SegmentedControl* m_unoSeats = nullptr;
    SegmentedControl* m_unoTarget = nullptr;
    QWidget* m_unoStacking = nullptr;
    QWidget* m_createBox = nullptr;
    QWidget* m_tableBox = nullptr;
    QLabel* m_tableTitle = nullptr;
    QLabel* m_tableHint = nullptr;
    QListWidget* m_tableSeats = nullptr;
    SegmentedControl* m_botLevel = nullptr;
    QWidget* m_hostControls = nullptr;
    QPushButton* m_addBot = nullptr;
    QPushButton* m_removeBot = nullptr;
    QPushButton* m_startTable = nullptr;
    QJsonObject m_table;

    bool m_waiting = false;
    bool m_inGame = false;
    bool m_inTable = false;
};

} // namespace plota
