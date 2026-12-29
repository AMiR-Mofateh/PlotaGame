#pragma once

#include <QFrame>

#include <array>

class QGridLayout;
class QLabel;
class QPushButton;

namespace plota {

class SegmentedControl;
class TileGrid;
class ToggleSwitch;

// The card next to the field: what to play (classic levels, campaign stages, field of the day),
// personal records and a few switches. It only asks; the page starts the games.
class MinesweeperPanel : public QFrame {
    Q_OBJECT

public:
    enum Tab { Classic, Stages, Daily };

    explicit MinesweeperPanel(QWidget* parent = nullptr);

    int tab() const;
    void setTab(int tab); // silent
    // What is on the field right now; -1 / 0 when it belongs to another tab.
    void setLevel(int level);
    void setFieldType(int type);
    void setStage(int stage);
    void setDay(qint64 day);
    void setSkin(int skin);
    void setFlagMode(bool on);
    void setQuickFlags(bool on);
    void refresh(); // records and stars of the signed-in user

    TileGrid* levelTiles() const { return m_levels; }
    TileGrid* stageTiles() const { return m_stages; }
    TileGrid* dayTiles() const { return m_days; }
    int chapter() const { return m_chapter; }

signals:
    void tabChosen(int tab);
    void levelChosen(int level);
    void fieldTypeChosen(int type);
    void stageChosen(int stage);
    void dayChosen(qint64 day);
    void skinChosen(int skin);
    void flagModeChanged(bool on);
    void quickFlagsChanged(bool on);

private:
    QWidget* buildClassic();
    QWidget* buildStages();
    QWidget* buildDaily();
    void showPage(int tab);
    void showChapter(int chapter);
    void refreshRecords();
    void refreshStageInfo();
    void refreshDailyInfo();
    qint64 dayAt(int index) const;

    SegmentedControl* m_tabs = nullptr;
    std::array<QWidget*, 3> m_pages {}; // hidden pages take no room, so short tabs do not scroll

    TileGrid* m_levels = nullptr;
    SegmentedControl* m_type = nullptr;
    QLabel* m_typeInfo = nullptr;
    TileGrid* m_skins = nullptr;
    QLabel* m_totals = nullptr;
    QLabel* m_recordsTitle = nullptr;
    QWidget* m_records = nullptr;

    int m_chapter = 0;
    int m_stage = 0;
    QPushButton* m_prevChapter = nullptr;
    QPushButton* m_nextChapter = nullptr;
    QLabel* m_chapterTitle = nullptr;
    QLabel* m_chapterStars = nullptr;
    TileGrid* m_stages = nullptr;
    QLabel* m_stageTitle = nullptr;
    QLabel* m_stageGoals = nullptr;
    QLabel* m_stageTotal = nullptr;

    qint64 m_day = 0;
    TileGrid* m_days = nullptr;
    QLabel* m_dayTitle = nullptr;
    QLabel* m_dayInfo = nullptr;
    QLabel* m_streak = nullptr;

    ToggleSwitch* m_flagSwitch = nullptr;
    ToggleSwitch* m_quickSwitch = nullptr;
};

} // namespace plota
