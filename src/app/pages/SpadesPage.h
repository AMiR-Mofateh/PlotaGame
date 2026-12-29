#pragma once

#include "cards/SpadesSession.h"
#include "pages/PlayPage.h"

#include <QList>
#include <QPointer>

class QFrame;
class QLabel;
class QListWidget;
class QPushButton;

namespace plota {

class Overlay;
class SpadesTable;

// Spades screen: the table, the bidding panel and the running score sheet.
class SpadesPage : public PlayPage {
    Q_OBJECT

public:
    explicit SpadesPage(QWidget* parent = nullptr);
    ~SpadesPage() override;

    void startGame(int level, int targetScore);
    static SpadesConfig makeConfig(int level, int targetScore);

    bool isMatchInProgress() const override;
    void requestExit() override;
    void closeSession() override;
    void setImmersive(bool on) override;
    QColor ambience() const override;

    SpadesSession* session() const { return m_session; }
    SpadesTable* table() const { return m_table; }
    QWidget* bidPanel() const;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void buildUi();
    void refreshStatus();
    void refreshScores();
    void refreshButtons();
    void updateBidPanel();
    void positionBidPanel();
    void onHandFinished(const SpadesHandSummary& summary);
    void onGameFinished(int winningTeam);
    void showHandSummary(const SpadesHandSummary& summary, bool gameOver);
    void showFinalResult();
    int recordResult(bool won, const QString& reason);

    QLabel* m_title = nullptr;
    QLabel* m_subtitle = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_backBtn = nullptr;
    QPushButton* m_hintBtn = nullptr;
    QPushButton* m_soundBtn = nullptr;
    QPushButton* m_rulesBtn = nullptr;
    QPushButton* m_leaveBtn = nullptr;
    QWidget* m_tableHost = nullptr;
    SpadesTable* m_table = nullptr;
    QFrame* m_bidPanel = nullptr;
    QLabel* m_bidInfo = nullptr;
    QList<QPushButton*> m_bidButtons; // index = bid value (0 = nil)
    QLabel* m_targetLabel = nullptr;
    QLabel* m_teamName[2] = {};
    QLabel* m_teamScore[2] = {};
    QLabel* m_teamBags[2] = {};
    QLabel* m_teamHand[2] = {};
    QListWidget* m_history = nullptr;

    SpadesSession* m_session = nullptr;
    QPointer<Overlay> m_summary;
    int m_level = 1;
    int m_target = 500;
    int m_suggestedBid = -1;
    int m_ratingDelta = 0;
    bool m_recorded = false;
    bool m_newBadge = false;
    QWidget* m_side = nullptr;
    QString m_lastEvent;
};

} // namespace plota
