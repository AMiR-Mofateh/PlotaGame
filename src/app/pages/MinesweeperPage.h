#pragma once

#include "pages/PlayPage.h"

#include <QElapsedTimer>
#include <QList>

#include <functional>

#include <memory>
#include <vector>

class QLabel;
class QPushButton;
class QTimer;

namespace plota {

class Minesweeper;
class MinesweeperView;
class SegmentedControl;
class StatTile;
class ToggleSwitch;

// Minesweeper screen: the field, mine counter, stopwatch, difficulty, personal records
// and the local leaderboard of best times.
class MinesweeperPage : public PlayPage {
    Q_OBJECT

public:
    explicit MinesweeperPage(QWidget* parent = nullptr);
    ~MinesweeperPage() override;

    void startNew(int level, bool noGuess);
    void restart();

    bool isMatchInProgress() const override;
    void requestExit() override;
    void closeSession() override;

    // Direct access for tests and the smoke test.
    const Minesweeper* game() const { return m_game.get(); }
    MinesweeperView* view() const { return m_view; }
    int level() const { return m_level; }
    void revealCell(int cell);
    void toggleFlag(int cell);
    void chordCell(int cell);
    void giveHint();

    static QString levelName(int level);
    static QString formatTime(qint64 ms, bool tenths = true);
    static QString recordKey(int level);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void buildUi();
    void confirmThen(const std::function<void()>& action);
    void afterReveal(const std::vector<int>& opened, int origin);
    void onGameOver();
    void record(bool won, const QString& reason, bool* newRecord = nullptr);
    void refreshStatus();
    void refreshSide();
    void refreshButtons();
    qint64 elapsedMs() const;

    std::unique_ptr<Minesweeper> m_game;
    int m_level = 0;
    bool m_noGuess = true;
    bool m_hintsUsed = false;
    bool m_recorded = false;
    bool m_started = false;
    QElapsedTimer m_clock;
    qint64 m_finalMs = -1;
    QTimer* m_tick = nullptr;

    QLabel* m_title = nullptr;
    QLabel* m_subtitle = nullptr;
    QLabel* m_mines = nullptr;
    QLabel* m_time = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_backBtn = nullptr;
    QPushButton* m_hintBtn = nullptr;
    QPushButton* m_newBtn = nullptr;
    QPushButton* m_soundBtn = nullptr;
    QPushButton* m_rulesBtn = nullptr;
    MinesweeperView* m_view = nullptr;
    SegmentedControl* m_levelSeg = nullptr;
    ToggleSwitch* m_noGuessSwitch = nullptr;
    ToggleSwitch* m_flagSwitch = nullptr;
    QList<StatTile*> m_tiles;
    QList<QLabel*> m_bests;
    QLabel* m_boardTitle = nullptr;
    QWidget* m_board = nullptr; // local leaderboard rows (a grid of labels follows the layout direction)
};

} // namespace plota
