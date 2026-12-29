#pragma once

#include "accounts/UserStore.h"
#include "game/Coach.h"
#include "game/GameSession.h"
#include "pages/PlayPage.h"
#include "widgets/CoachBar.h"

#include <QJsonObject>
#include <QPointer>
#include <QWidget>

#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTimer;

namespace plota {

class BoardArea;
class BoardView;
class EvalBar;
class EvalGraph;
class GameClient;
class MoveTable;
class PlayerPanel;

// Builds the session configuration for an online match from the server's "start" message.
SessionConfig onlineConfigFromStart(const QJsonObject& info);

// The match screen: board, players, clocks, move list, chat and controls.
// Works for AI / local games, online games (with a GameClient) and replays.
class GamePage : public PlayPage {
    Q_OBJECT

public:
    explicit GamePage(QWidget* parent = nullptr);
    ~GamePage() override;

    void startSession(const SessionConfig& config);
    void startOnline(const SessionConfig& config, GameClient* client);
    void startReplay(const MatchRecord& record);

    GameSession* session() const { return m_session; }
    bool isMatchInProgress() const override;
    void requestExit() override;
    void closeSession() override; // abandon the current match silently (e.g. on sign-out)
    void setImmersive(bool on) override;
    QColor ambience() const override;

    // Direct access for tests and demos.
    BoardView* board() const { return m_board; }
    CoachBar* coachBar() const { return m_coachBar; }
    Coach* coach() const { return m_coach; }
    GameReview* review() const { return m_review; }
    int replayIndex() const { return m_replayIndex; }
    void replayJump(int index);
    void nextKeyMoment();

signals:
    void statsChanged();

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    void buildUi();
    void installSession(const SessionConfig& config);
    void dropSession();
    void refreshSubtitle();
    void coachSay(CoachBar::Tone tone, const QString& text, const QString& primary = {}, std::function<void()> onPrimary = {},
                  const QString& secondary = {}, std::function<void()> onSecondary = {});
    void showTip();
    bool coachAllows(const Move& m);
    void coachComment();
    void onChanceChanged(double chance);
    void startReview();
    void refreshReview();
    void connectClient();
    void disconnectClient();
    void refreshPanels();
    void refreshStatus();
    void refreshButtons();
    void appendMove(const Move& m, int seat);
    void rebuildMoveList();
    void onFinished(Status status, int winner, const QString& reason);
    int recordResult(Status status, int winner, const QString& reason, bool* rated);
    void showGameOver(Status status, int winner, const QString& reason, int delta, bool rated);
    void replayStep(int delta);
    void appendChat(const QString& from, const QString& text, bool system = false);
    void onOnlineStart(const QJsonObject& info);

    QLabel* m_title = nullptr;
    QLabel* m_subtitle = nullptr;
    QPushButton* m_backBtn = nullptr;
    QPushButton* m_hintBtn = nullptr;
    QPushButton* m_undoBtn = nullptr;
    QPushButton* m_restartBtn = nullptr;
    QPushButton* m_soundBtn = nullptr;
    QPushButton* m_rulesBtn = nullptr;
    QLabel* m_status = nullptr;
    BoardArea* m_boardHost = nullptr;
    BoardView* m_board = nullptr;
    PlayerPanel* m_topPanel = nullptr;
    PlayerPanel* m_bottomPanel = nullptr;
    MoveTable* m_moves = nullptr;
    QWidget* m_side = nullptr;
    QPushButton* m_panelBtn = nullptr;
    EvalBar* m_evalBar = nullptr;
    EvalGraph* m_graph = nullptr;
    CoachBar* m_coachBar = nullptr;
    QPushButton* m_keyMoment = nullptr;
    QWidget* m_chatBox = nullptr;
    QListWidget* m_chat = nullptr;
    QLineEdit* m_chatInput = nullptr;
    QWidget* m_actions = nullptr;
    QPushButton* m_resignBtn = nullptr;
    QPushButton* m_drawBtn = nullptr;
    QWidget* m_replayBar = nullptr;
    QPushButton* m_replayPlay = nullptr;
    QLabel* m_replayLabel = nullptr;
    QTimer* m_replayTimer = nullptr;

    GameSession* m_session = nullptr;
    QPointer<GameClient> m_client;
    QList<QMetaObject::Connection> m_clientConnections;
    QList<Move> m_replayMoves;
    int m_replayIndex = 0;
    bool m_recorded = false;
    bool m_exiting = false;
    bool m_newBadge = false;
    int m_bottomSeat = 0;
    QString m_subtitleText;
    int m_tip = 0;

    Coach* m_coach = nullptr;       // children of the session
    GameReview* m_review = nullptr;
    Coach::Verdict m_verdict;       // about the latest move of the player
    QString m_verdictNotation;
    int m_warnedPly = -1;
    Move m_warnedMove;
    std::function<void()> m_coachPrimary;
    std::function<void()> m_coachSecondary;
};

} // namespace plota
