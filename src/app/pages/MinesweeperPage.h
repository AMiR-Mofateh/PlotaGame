#pragma once

#include "games/MinesweeperSolver.h"
#include "pages/PlayPage.h"
#include "widgets/CoachBar.h"

#include <QElapsedTimer>

#include <functional>
#include <memory>
#include <vector>

class QLabel;
class QPushButton;
class QTimer;

namespace plota {

class Minesweeper;
class MinesweeperHud;
class MinesweeperPanel;
class MinesweeperView;
struct MatchRecord;
struct MinesweeperSetup;

// Minesweeper screen: classic levels, a campaign of sixty stages and a field of the day. The page
// runs the clock, explains hints, keeps the records and offers a second chance after a mine.
class MinesweeperPage : public PlayPage {
    Q_OBJECT

public:
    enum class Mode { Classic, Stages, Daily };
    // Classic fields: pure chance, or free of guessing with more and more thinking.
    enum FieldType { Random, Fair, Tricky, Fiendish };

    explicit MinesweeperPage(QWidget* parent = nullptr);
    ~MinesweeperPage() override;

    void startNew(int level, bool noGuess);
    void startClassic(int level, int fieldType);
    void startCustom(int cols, int rows, int mines);
    void startStage(int number);
    void startDaily(qint64 day);
    void openMode(Mode mode); // the obvious next field: last level, next stage, today
    void restart();

    bool isMatchInProgress() const override;
    void requestExit() override;
    void closeSession() override;
    void setImmersive(bool on) override;
    QColor ambience() const override;

    // Direct access for tests and the smoke test.
    const Minesweeper* game() const { return m_game.get(); }
    MinesweeperView* view() const { return m_view; }
    MinesweeperPanel* panel() const { return m_panel; }
    CoachBar* coach() const { return m_coach; }
    Mode mode() const { return m_plan.mode; }
    int level() const { return m_plan.level; }
    int stage() const { return m_plan.stage; }
    bool isPreparing() const { return m_preparing; } // a field is being laid in the background
    void revealCell(int cell);
    void toggleFlag(int cell);
    void chordCell(int cell);
    void giveHint();  // explains the next step; asking again carries it out
    void applyHint();
    void dropHint();
    void toggleRiskMap();
    void secondChance();
    void pause();
    void resume();
    void togglePause();
    bool isPaused() const { return m_paused; }
    bool isAssisted() const { return m_assisted; }
    qint64 elapsedMs() const;
    void addDemoTime(qint64 ms) { m_accumMs += ms; } // screenshots: a believable clock

    static QString levelName(int level); // kMinesweeperLevels = custom
    static QString formatTime(qint64 ms, bool tenths = true);
    static QString recordKey(int level, int fieldType = Fair);
    static QString recordTitle(const MatchRecord& record); // "Expert", "Stage 12", "Daily, 3 March"

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    // What is on the field.
    struct Plan {
        Mode mode = Mode::Classic;
        int level = 0;
        int type = Fair;
        int stage = 0;
        qint64 day = 0;
        int startCell = -1; // opened before the clock starts
        int parSeconds = 0;
    };

    void buildUi();
    void begin(const Plan& plan, const MinesweeperSetup& setup);
    void prepare(int firstCell, std::function<void()> then);
    void confirmThen(const std::function<void()>& action);
    void revealNow(int cell);
    void startClock();
    void afterMove(const std::vector<int>& opened, int origin, int livesBefore, bool viaNumber);
    void onGameOver();
    void showResult(bool won, bool newRecord, int stars);
    QString lossText() const;
    bool confirmAssist(); // true when help may be given now
    void record(bool won, const QString& reason, bool* newRecord = nullptr);
    void refreshStatus();
    void refreshSide();
    void refreshButtons();
    void refreshRisk();
    void say(CoachBar::Tone tone, const QString& text, const QString& primary = {}, std::function<void()> onPrimary = {},
             const QString& secondary = {}, std::function<void()> onSecondary = {});
    void showTip();
    void playOpenSound(size_t opened, bool first);
    void activateCursor(bool flag);
    void openCustomDialog();

    std::unique_ptr<Minesweeper> m_game;
    Plan m_plan;
    int m_ticket = 0; // identifies the field being laid in the background
    bool m_preparing = false;
    bool m_assisted = false; // hints or the risk map were used
    bool m_assistWarned = false;
    bool m_quickFlags = true;
    bool m_riskMap = false;
    bool m_recorded = false;
    bool m_started = false;
    bool m_paused = false;
    MineStep m_step; // the hint that is on display
    std::function<void()> m_coachPrimary;
    std::function<void()> m_coachSecondary;
    // The moment before the last mine went off, for an honest explanation.
    float m_lastRisk = -1.0f;
    float m_lastBetter = -1.0f;
    int m_lastBetterCell = -1;
    bool m_lastWrongFlag = false;
    QElapsedTimer m_clock; // runs while the clock is ticking; paused time is banked in m_accumMs
    qint64 m_accumMs = 0;
    qint64 m_finalMs = -1;
    int m_noteStep = 2; // position of the opening chime on the pentatonic scale
    int m_tip = 0;
    bool m_sizeTipShown = false;
    QTimer* m_tick = nullptr;

    QLabel* m_title = nullptr;
    QLabel* m_subtitle = nullptr;
    QPushButton* m_backBtn = nullptr;
    QPushButton* m_hintBtn = nullptr;
    QPushButton* m_riskBtn = nullptr;
    QPushButton* m_pauseBtn = nullptr;
    QPushButton* m_musicBtn = nullptr;
    QPushButton* m_newBtn = nullptr;
    QPushButton* m_soundBtn = nullptr;
    QPushButton* m_rulesBtn = nullptr;
    QPushButton* m_panelBtn = nullptr;
    MinesweeperHud* m_hud = nullptr;
    MinesweeperView* m_view = nullptr;
    CoachBar* m_coach = nullptr;
    MinesweeperPanel* m_panel = nullptr;
};

} // namespace plota
