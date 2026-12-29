#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <atomic>

namespace plota {

// Dots and Boxes on a 5x5 box grid (6x6 dots, 60 edges).
// Edge indices: horizontal edges 0..29 (index = row * 5 + col, row 0..5),
//               vertical edges 30..59 (index = 30 + row * 6 + col, row 0..4, col 0..5).
// Completing a box scores it and grants another move to the same player.
// Move: to = edge index.
class DotsAndBoxes {
public:
    static constexpr GameKind kKind = GameKind::DotsAndBoxes;
    static constexpr bool kChessLike = false;
    static constexpr bool kReduce = false;
    static constexpr int kOrderScale = 1000;
    static constexpr double kEvalScale = 150.0;
    static constexpr int kRows = 5;
    static constexpr int kCols = 5;
    static constexpr int kBoxes = kRows * kCols;
    static constexpr int kHEdges = (kRows + 1) * kCols;
    static constexpr int kEdges = kHEdges + kRows * (kCols + 1);

    DotsAndBoxes() = default;

    static int hEdge(int row, int col) { return row * kCols + col; }
    static int vEdge(int row, int col) { return kHEdges + row * (kCols + 1) + col; }
    static bool isHorizontal(int edge) { return edge < kHEdges; }
    static const std::array<int, 4>& boxEdges(int box);
    static const std::array<int, 2>& edgeBoxes(int edge); // -1 when on the border

    int toMove() const { return m_toMove; }
    bool hasEdge(int edge) const { return (m_edges >> edge) & 1u; }
    int boxOwner(int box) const { return m_owner[box]; }
    int sides(int box) const;
    int edgesDrawn() const { return popcount64(m_edges); }

    void generate(MoveList& out) const;
    void generateSearch(MoveList& out) const; // reduced move set for endgame search
    void play(const Move& m);

    Status status() const { return m_status; }
    int winner() const { return m_winner; }
    QString endReason() const;
    QString notation(const Move& m) const;
    int score(int player) const { return m_score[player]; }

    int evaluate(int player) const;
    int orderScore(const Move& m) const;
    bool isNoisy(const Move&) const { return false; }
    uint64_t hash() const;

    // Move classification helpers used by the AI.
    int boxesCompletedBy(int edge) const;
    bool isSafe(int edge) const; // does not complete a box and does not create a 3-sided box
    int sacrificeCost(int edge) const; // boxes the opponent can grab greedily after `edge`

    // Undrawn regions as chains and loops (boxes joined by missing lines).
    static constexpr int kMaxRegions = 24;
    struct Regions {
        std::array<int8_t, kMaxRegions> size {};
        std::array<bool, kMaxRegions> loop {};
        int count = 0;
        bool simple = true; // no box joins three or more lines
    };
    bool regions(Regions& out) const;
    int safeCount() const;
    // Final margin for the player to move when only separate chains and loops are left and
    // nothing can be taken: then the result follows from the theory of the game.
    bool knownMargin(int& margin) const;

    static Move think(const DotsAndBoxes& s, const AiParams& params, const std::atomic<bool>* stop);
    static Analysis analyze(const DotsAndBoxes& s, int timeMs, const std::atomic<bool>* stop);

private:
    uint64_t m_edges = 0;
    std::array<int8_t, kBoxes> m_owner = filledOwners();
    std::array<int8_t, 2> m_score { 0, 0 };
    int8_t m_toMove = 0;
    int8_t m_winner = -1;
    Status m_status = Status::Ongoing;

    static constexpr std::array<int8_t, kBoxes> filledOwners()
    {
        std::array<int8_t, kBoxes> a {};
        for (auto& v : a)
            v = -1;
        return a;
    }
};

} // namespace plota
