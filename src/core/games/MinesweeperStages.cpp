#include "MinesweeperStages.h"

#include <algorithm>
#include <cmath>

namespace plota {

std::vector<uint8_t> mineShapeMask(MineShape shape, int cols, int rows)
{
    std::vector<uint8_t> mask(size_t(cols * rows), 1);
    if (shape == MineShape::Rectangle)
        return mask;
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            // -1..1 in both directions, y pointing up.
            const double x = (col + 0.5) / cols * 2.0 - 1.0;
            const double y = 1.0 - (row + 0.5) / rows * 2.0;
            const double r2 = x * x + y * y;
            bool inside = true;
            switch (shape) {
            case MineShape::Rectangle: break;
            case MineShape::Ellipse: inside = r2 <= 1.02; break;
            case MineShape::Diamond: inside = std::abs(x) + std::abs(y) <= 1.06; break;
            case MineShape::Ring: inside = r2 <= 1.02 && r2 >= 0.10; break;
            case MineShape::Cross: inside = std::abs(x) <= 0.44 || std::abs(y) <= 0.44; break;
            case MineShape::Heart: {
                const double hx = x * 1.16;
                const double hy = y * 1.12 + 0.16;
                const double a = hx * hx + hy * hy - 1.0;
                inside = a * a * a - hx * hx * hy * hy * hy <= 0.02;
                break;
            }
            case MineShape::Hourglass: inside = std::abs(x) <= std::max(0.30, std::abs(y) * 1.02); break;
            case MineShape::Skull: {
                const bool head = x * x + (y - 0.18) * (y - 0.18) * 1.5 <= 1.0;
                const bool jaw = std::abs(x) <= 0.56 && y < 0.0;
                const auto eye = [&](double cx) { return (x - cx) * (x - cx) + (y - 0.18) * (y - 0.18) <= 0.045; };
                inside = (head || jaw) && !eye(-0.40) && !eye(0.40);
                break;
            }
            case MineShape::Islands: {
                const double left = (x + 0.52) * (x + 0.52) / 0.23 + y * y;
                const double right = (x - 0.52) * (x - 0.52) / 0.23 + y * y;
                inside = left <= 1.02 || right <= 1.02 || std::abs(y) <= 0.24;
                break;
            }
            case MineShape::Crown: {
                const double tooth = std::abs(std::fmod((x + 1.0) * 1.5, 1.0) - 0.5) * 2.0; // 0 in the middle of a spike
                inside = y <= 0.15 || y <= 1.05 - tooth * 0.95;
                break;
            }
            }
            mask[size_t(row * cols + col)] = inside ? 1 : 0;
        }
    }
    return mask;
}

int minesweeperStartCell(const MinesweeperSetup& setup)
{
    const MineTopology t(setup.cols, setup.rows, setup.shape);
    int best = -1;
    double bestScore = 1e9;
    for (int c = 0; c < t.cells(); ++c) {
        if (!t.valid[size_t(c)])
            continue;
        const double dx = (c % setup.cols) - (setup.cols - 1) / 2.0;
        const double dy = (c / setup.cols) - (setup.rows - 1) / 2.0;
        const double score = std::hypot(dx, dy) + (8 - t.nbCount[size_t(c)]) * 50.0;
        if (score < bestScore) {
            bestScore = score;
            best = c;
        }
    }
    return best;
}

int minesweeperPar(const MinesweeperSetup& setup)
{
    const MineTopology t(setup.cols, setup.rows, setup.shape);
    const double density = double(setup.mines) / std::max(1, t.validCount);
    double seconds = (t.validCount - setup.mines) * (0.28 + 2.2 * density);
    if (setup.noGuess && setup.logic == MineLogic::Tricky)
        seconds *= 1.2;
    else if (setup.noGuess && setup.logic == MineLogic::Fiendish)
        seconds *= 1.5;
    return std::max(15, int(std::lround(seconds / 5.0)) * 5);
}

int minesweeperStars(int livesLost, int64_t milliseconds, int parSeconds, bool hintsUsed)
{
    if (hintsUsed)
        return 1;
    return 1 + (livesLost == 0 ? 1 : 0) + (milliseconds <= int64_t(parSeconds) * 1000 ? 1 : 0);
}

namespace {

void finish(MinesweeperStage& stage, MineShape shape, double density)
{
    MinesweeperSetup& s = stage.setup;
    if (shape != MineShape::Rectangle)
        s.shape = mineShapeMask(shape, s.cols, s.rows);
    const int cells = shape == MineShape::Rectangle ? s.cols * s.rows : int(std::count(s.shape.begin(), s.shape.end(), 1));
    s.mines = std::max(4, int(std::lround(cells * density)));
    s.noGuess = true;
    s.candidates = cells <= 230 ? 30 : 8; // small fields are quick to build, so there is more to choose from
    stage.startCell = minesweeperStartCell(s);
    stage.parSeconds = minesweeperPar(s);
}

} // namespace

MinesweeperStage minesweeperStage(int number)
{
    struct Chapter {
        int cols0, rows0, cols1, rows1; // first and last stage
        double density0, density1;
    };
    static constexpr Chapter kChapters[kMinesweeperChapters] = {
        { 8, 8, 11, 10, 0.110, 0.150 },   { 11, 10, 15, 12, 0.140, 0.170 }, { 14, 12, 18, 14, 0.155, 0.185 },
        { 18, 14, 22, 16, 0.170, 0.198 }, { 22, 16, 26, 18, 0.185, 0.212 }, { 26, 18, 30, 20, 0.200, 0.230 },
    };
    // The fifth and the last stage of a chapter have a special outline.
    static constexpr MineShape kMiddle[kMinesweeperChapters] = { MineShape::Diamond, MineShape::Cross,   MineShape::Ellipse,
                                                                 MineShape::Islands, MineShape::Diamond, MineShape::Ring };
    static constexpr MineShape kFinal[kMinesweeperChapters] = { MineShape::Heart,     MineShape::Hourglass, MineShape::Ring,
                                                                MineShape::Crown,     MineShape::Heart,     MineShape::Skull };
    MinesweeperStage stage;
    stage.number = std::clamp(number, 1, kMinesweeperStages);
    stage.chapter = (stage.number - 1) / kStagesPerChapter;
    const int step = (stage.number - 1) % kStagesPerChapter;
    const double t = step / double(kStagesPerChapter - 1);
    const Chapter& c = kChapters[stage.chapter];
    MinesweeperSetup& s = stage.setup;
    s.cols = int(std::lround(c.cols0 + (c.cols1 - c.cols0) * t));
    s.rows = int(std::lround(c.rows0 + (c.rows1 - c.rows0) * t));
    s.seed = 0x9107A5EED0ULL + uint64_t(stage.number) * 1000003ULL;
    s.lives = 3;
    // Basic logic first, then more and more stages that need several numbers at once.
    if (stage.chapter <= 1)
        s.logic = MineLogic::Basic;
    else if (stage.chapter == 2)
        s.logic = step % 3 == 2 || step == 9 ? MineLogic::Tricky : MineLogic::Basic;
    else if (stage.chapter == 3)
        s.logic = MineLogic::Tricky;
    else if (stage.chapter == 4)
        s.logic = step >= 5 ? MineLogic::Fiendish : MineLogic::Tricky;
    else
        s.logic = MineLogic::Fiendish;
    MineShape shape = MineShape::Rectangle;
    if (step == 4)
        shape = kMiddle[stage.chapter];
    else if (step == 9)
        shape = kFinal[stage.chapter];
    // Shapes lose cells at the corners: a slightly larger frame makes up for it.
    if (shape != MineShape::Rectangle) {
        s.cols = std::min(32, s.cols + 3);
        s.rows = std::min(20, s.rows + 2);
    }
    finish(stage, shape, c.density0 + (c.density1 - c.density0) * t);
    return stage;
}

MinesweeperStage minesweeperDaily(int64_t day, int weekday)
{
    struct Day {
        int cols, rows;
        double density;
        MineLogic logic;
    };
    static constexpr Day kDays[7] = {
        { 14, 12, 0.150, MineLogic::Basic },    { 16, 14, 0.160, MineLogic::Basic },  { 18, 14, 0.170, MineLogic::Tricky },
        { 20, 16, 0.180, MineLogic::Tricky },   { 24, 16, 0.190, MineLogic::Tricky }, { 26, 16, 0.200, MineLogic::Fiendish },
        { 30, 16, 0.206, MineLogic::Fiendish },
    };
    static constexpr MineShape kShapes[8] = { MineShape::Rectangle, MineShape::Rectangle, MineShape::Ellipse, MineShape::Rectangle,
                                              MineShape::Diamond,   MineShape::Rectangle, MineShape::Islands, MineShape::Ring };
    const Day& d = kDays[std::clamp(weekday, 0, 6)];
    MinesweeperStage stage;
    stage.number = 0;
    stage.setup.cols = d.cols;
    stage.setup.rows = d.rows;
    stage.setup.logic = d.logic;
    stage.setup.lives = 3;
    stage.setup.seed = 0xDA11F1E1DULL * uint64_t(day) + 0x5EEDULL;
    const MineShape shape = kShapes[size_t((day * 5 + 3) % 8)];
    if (shape != MineShape::Rectangle)
        stage.setup.rows += 2;
    finish(stage, shape, d.density);
    return stage;
}

} // namespace plota
