#pragma once

#include "games/Minesweeper.h"

#include <cstdint>

namespace plota {

// The campaign: sixty hand-tuned steps in six chapters, from a small meadow to a 30x20 field that
// takes long chains of reasoning. Every stage is the same field for everyone.
struct MinesweeperStage {
    int number = 1;  // 1..kMinesweeperStages
    int chapter = 0; // 0..kMinesweeperChapters - 1
    MinesweeperSetup setup;
    int startCell = 0; // this area is opened at the start
    int parSeconds = 60;
};

constexpr int kMinesweeperChapters = 6;
constexpr int kStagesPerChapter = 10;
constexpr int kMinesweeperStages = kMinesweeperChapters * kStagesPerChapter;

MinesweeperStage minesweeperStage(int number);

// One field per day, the same for everyone. `day` counts days (QDate::toJulianDay()), `weekday`
// runs from 0 (Saturday, the easiest) to 6 (Friday, the hardest).
MinesweeperStage minesweeperDaily(int64_t day, int weekday);

// Seconds a good player needs for a field like this.
int minesweeperPar(const MinesweeperSetup& setup);

// Stars for a cleared stage: one for clearing it, one for not touching a mine, one for the par
// time. With hints only the first one counts.
int minesweeperStars(int livesLost, int64_t milliseconds, int parSeconds, bool hintsUsed);

enum class MineShape { Rectangle, Ellipse, Diamond, Ring, Cross, Heart, Hourglass, Skull, Islands, Crown };
std::vector<uint8_t> mineShapeMask(MineShape shape, int cols, int rows);
// A cell in the middle of the field with all eight neighbours, to open first.
int minesweeperStartCell(const MinesweeperSetup& setup);

} // namespace plota
