#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace plota {

// The playable cells of a field and their neighbours. Cells outside the shape have no neighbours.
struct MineTopology {
    int cols = 0;
    int rows = 0;
    std::vector<std::array<int16_t, 8>> nb;
    std::vector<uint8_t> nbCount;
    std::vector<uint8_t> valid;
    int validCount = 0;

    MineTopology() = default;
    MineTopology(int cols, int rows, const std::vector<uint8_t>& shape = {}); // shape: 1 = playable, empty = all
    int cells() const { return cols * rows; }
};

// How hard a deduction is, easiest first.
enum class MineRule : uint8_t {
    None,
    Single, // one number: all its mines are found, or every hidden neighbour must be a mine
    Pair,   // two overlapping numbers compared with each other
    Chain,  // several numbers that only fit together in one way
    Count,  // the number of mines left on the whole field decides
};

// One deduction together with the numbers that prove it.
struct MineStep {
    MineRule rule = MineRule::None;
    std::vector<int> sources;
    std::vector<int> safe;
    std::vector<int> mines;

    bool isValid() const { return rule != MineRule::None; }
};

// Works only with what a player can see: revealed numbers, mines that went off and the total number
// of mines. Everything it concludes is certain; risk() gives exact probabilities for the rest.
class MineSolver {
public:
    MineSolver(const MineTopology& topology, int mines);

    void reset();
    void reveal(int cell, int number); // a safe cell and its number
    void markMine(int cell);           // a mine whose position is known for certain
    void adjust(int cell, int delta);  // the number of a revealed cell changed (field generator)

    int known(int cell) const { return m_known[size_t(cell)]; } // -1 unknown, 0 safe, 1 mine
    int minesFound() const { return m_minesFound; }
    int unknownCount() const { return m_unknownTotal; }
    int numberAt(int cell) const { return m_number[size_t(cell)]; }        // -1 = not revealed
    int hiddenAround(int cell) const { return m_hidden[size_t(cell)]; }    // for revealed numbers

    // Applies one round of the easiest rule (not harder than `limit`) that finds something new.
    // Returns the rule used, None when stuck.
    MineRule advance(MineRule limit);
    // Cells found safe by advance() since the last call, in order of discovery.
    std::vector<int> takeSafe();

    // The easiest deduction available, without applying it. Safe cells are preferred to mines.
    MineStep nextStep(MineRule limit = MineRule::Count);
    void apply(const MineStep& step);

    // Chance of a mine per cell (0..1), -1 for revealed cells and cells outside the shape.
    std::vector<float> risk();

private:
    struct Group; // hidden cells that touch exactly the same numbers
    struct Constraint;
    struct Component;
    struct Frontier;

    void set(int cell, int value);
    void touch(int cell);
    bool singles();
    bool pairs();
    bool pairStep(int a, int b, MineStep* out);
    Frontier frontier() const;
    bool chains(MineStep* out);
    bool count(MineStep* out);
    bool lastCells(); // no mines left, or nothing but mines left
    bool solveComponent(const Frontier& f, Component& c) const;
    std::vector<int> explain(const Frontier& f, const Component& c, int group, int value) const;
    int hiddenAround(int cell, int16_t* out) const;

    const MineTopology& m_t;
    int m_mines;
    std::vector<int8_t> m_known;
    std::vector<int8_t> m_number;  // -1 = not revealed
    std::vector<int8_t> m_hidden;  // unknown neighbours of a number
    std::vector<int8_t> m_left;    // mines around a number that are not located yet
    std::vector<uint8_t> m_queued; // bit 0: in the singles queue, bit 1: in the pairs queue
    std::vector<int16_t> m_singleQueue;
    std::vector<int16_t> m_pairQueue;
    std::vector<int> m_fresh;
    int m_unknownTotal = 0;
    int m_minesFound = 0;
};

} // namespace plota
