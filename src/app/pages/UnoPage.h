#pragma once

#include "games/Uno.h"
#include "pages/PlayPage.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QPointer>

#include <functional>
#include <vector>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QVBoxLayout;

namespace plota {

class GameClient;
class LocalUnoSession;
class Overlay;
class UnoController;
class UnoTable;

// UNO screen: the table, the action bar (draw, keep, UNO!), the colour picker for wild
// cards, the scoreboard and either the event log (offline) or the table chat (online).
class UnoPage : public PlayPage {
    Q_OBJECT

public:
    explicit UnoPage(QWidget* parent = nullptr);
    ~UnoPage() override;

    void startLocal(int opponents, int level, const uno::Rules& rules);
    void startOnline(GameClient* client, const QJsonObject& start);

    bool isMatchInProgress() const override;
    void requestExit() override;
    void closeSession() override;
    void setImmersive(bool on) override;
    QColor ambience() const override;

    UnoController* controller() const { return m_controller; }
    LocalUnoSession* localSession() const;
    UnoTable* table() const { return m_table; }
    bool unoArmed() const { return m_unoArmed; }

    // Same as clicking (tests, demo); a wild card needs a colour.
    void playCard(int handIndex, int color = uno::NoColor);
    void drawCard();
    void keepCard();
    void pressUno();
    void giveHint();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void buildUi();
    void attach(UnoController* controller);
    void onUpdated(const std::vector<uno::Event>& events);
    void onCardClicked(int handIndex);
    void chooseColor(std::function<void(int)> onChosen);
    void refresh();
    void refreshScores();
    void appendLog(const QString& line, const QColor& color = QColor());
    void describe(const uno::Event& e);
    void showHint(const uno::Decision& d);
    void showRoundSummary();
    void showGameOver();
    void record(bool won, const QString& reason);
    QString seatName(int seat) const;

    UnoController* m_controller = nullptr;
    UnoTable* m_table = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_subtitle = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_backBtn = nullptr;
    QPushButton* m_hintBtn = nullptr;
    QPushButton* m_soundBtn = nullptr;
    QPushButton* m_rulesBtn = nullptr;
    QPushButton* m_drawBtn = nullptr;
    QPushButton* m_keepBtn = nullptr;
    QPushButton* m_unoBtn = nullptr;
    QWidget* m_scores = nullptr;
    QVBoxLayout* m_scoreRows = nullptr;
    QLabel* m_logTitle = nullptr;
    QListWidget* m_log = nullptr;
    QLineEdit* m_chatInput = nullptr;
    QWidget* m_chatRow = nullptr;
    QPointer<Overlay> m_colorPicker;
    QPointer<Overlay> m_summary;

    bool m_unoArmed = false;
    bool m_recorded = false;
    bool m_newBadge = false;
    bool m_over = false;
    quint64 m_hintToken = 0; // a hint for an earlier position is thrown away
    QWidget* m_side = nullptr;
    int m_level = 1;
    int m_opponents = 3;
    uno::Rules m_rules;
    QElapsedTimer m_clock;
};

} // namespace plota
