#pragma once

#include <QMetaType>
#include <QString>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <vector>

namespace plota {

// Every game shipped with Plota. The numeric values are part of the save format
// and of the network protocol (via GameInfo::id), so only append new entries.
enum class GameKind : int {
    TicTacToe = 0,
    ConnectFour,
    Othello,
    Gomoku,
    Checkers,
    Chess,
    DotsAndBoxes,
    Mancala,
    Minesweeper, // single player puzzle
    Spades,      // four-player partnership card game
    Uno,         // 2-8 players, offline against the computer or online
    UltimateTicTacToe,
};
constexpr int kGameCount = 12;
constexpr int kBoardGameCount = 9; // the two-player games driven by IGame (AI, hot-seat, online, replays)

enum class Status : uint8_t { Ongoing, Win, Draw };

// A compact, game-agnostic move. Each game documents how it uses the fields:
//   to   - target cell / column / edge / pit (always >= 0 for a real move)
//   from - origin square for games that move pieces (chess, checkers), else -1
//   flag - game specific extra data (promotion piece, capture marker, ...)
struct Move {
    int16_t from = -1;
    int16_t to = -1;
    int16_t flag = 0;

    constexpr Move() = default;
    constexpr Move(int f, int t, int fl = 0)
        : from(static_cast<int16_t>(f)), to(static_cast<int16_t>(t)), flag(static_cast<int16_t>(fl)) {}

    constexpr bool isValid() const { return to >= 0; }

    friend constexpr bool operator==(const Move& a, const Move& b)
    {
        return a.from == b.from && a.to == b.to && a.flag == b.flag;
    }
    friend constexpr bool operator!=(const Move& a, const Move& b) { return !(a == b); }
};

constexpr int kMaxMoves = 256;

// Fixed capacity move container that lives on the stack (no allocations in the AI). The storage is
// deliberately left uninitialised: the search creates one per node.
class MoveList {
public:
    MoveList() {}

    void push(const Move& m)
    {
        if (m_count < kMaxMoves)
            m_moves[m_count++] = m;
    }
    void clear() { m_count = 0; }
    int size() const { return m_count; }
    bool empty() const { return m_count == 0; }
    const Move& operator[](int i) const { return m_moves[i]; }
    Move& operator[](int i) { return m_moves[i]; }
    Move* begin() { return m_moves.data(); }
    Move* end() { return m_moves.data() + m_count; }
    const Move* begin() const { return m_moves.data(); }
    const Move* end() const { return m_moves.data() + m_count; }
    bool contains(const Move& m) const { return std::find(begin(), end(), m) != end(); }
    void truncate(int n) { m_count = std::min(m_count, std::max(0, n)); }

private:
    union {
        std::array<Move, kMaxMoves> m_moves;
    };
    int m_count = 0;
};

constexpr int kAiLevelCount = 5; // easy, medium, hard, expert, master

// Parameters handed to a game's AI entry point.
struct AiParams {
    int level = 1;          // 0 = easy, 1 = medium, 2 = hard, 3 = expert, 4 = master
    uint32_t seed = 1;      // deterministic randomness for reproducible tests
    int maxTimeMs = 0;      // optional cap (e.g. when the AI is low on clock), 0 = none
};

// The legal moves with their search scores for the player to move, best first. Gomoku only lists the
// moves near the action. Scores are in the game's own units; IGame::winChance() turns them into a
// 0..1 probability.
struct ScoredMove {
    Move move;
    int score = 0;
};
struct Analysis {
    std::vector<ScoredMove> moves;
    int depth = 0;

    bool isValid() const { return !moves.empty(); }
    const ScoredMove* find(const Move& m) const
    {
        for (const ScoredMove& s : moves)
            if (s.move == m)
                return &s;
        return nullptr;
    }
};

inline int popcount64(uint64_t x) { return std::popcount(x); }
inline int lowestBit(uint64_t x) { return std::countr_zero(x); }

// Fast 64-bit mixer (splitmix64 finaliser) used to build position hashes.
constexpr uint64_t mix64(uint64_t z)
{
    z += 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// Deterministic pseudo random sequence for Zobrist tables.
class SplitMix64 {
public:
    explicit constexpr SplitMix64(uint64_t seed) : m_state(seed) {}
    constexpr uint64_t next()
    {
        uint64_t z = (m_state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

private:
    uint64_t m_state;
};

} // namespace plota

Q_DECLARE_METATYPE(plota::Move)
