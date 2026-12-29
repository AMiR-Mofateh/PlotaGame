#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <atomic>
#include <vector>

namespace plota {

// Kalah (6 pits per side, 4 seeds per pit). Pit indices:
//   0..5  player 0 pits (left to right from player 0's side), 6 = player 0 store
//   7..12 player 1 pits (left to right from player 1's side), 13 = player 1 store
// Sowing is counter-clockwise and skips the opponent's store. Landing in your own
// store grants another turn. Landing in an empty pit on your side captures that seed
// plus the opposite pit (if it is not empty). When one side runs out of seeds the
// other side's seeds go to their owner's store. Move: to = pit index.
class Mancala {
public:
    static constexpr GameKind kKind = GameKind::Mancala;
    static constexpr bool kChessLike = false;
    static constexpr bool kReduce = false;
    static constexpr int kOrderScale = 100;
    static constexpr double kEvalScale = 160.0;
    static constexpr int kPits = 14;
    static constexpr int kSeedsPerPit = 4;

    Mancala();

    static int storeOf(int player) { return player == 0 ? 6 : 13; }
    static int firstPit(int player) { return player == 0 ? 0 : 7; }
    static int opposite(int pit) { return 12 - pit; }

    int toMove() const { return m_toMove; }
    int seeds(int pit) const { return m_pits[pit]; }
    bool lastMoveGaveExtraTurn() const { return m_extraTurn; }
    int lastCapture() const { return m_lastCapture; } // pit captured from (opposite side), -1 if none

    // Pits that receive a seed when sowing from `pit` (in order), for animations.
    std::vector<int> sowPath(int pit) const;

    void generate(MoveList& out) const;
    void generateSearch(MoveList& out) const { generate(out); }
    void play(const Move& m);

    Status status() const { return m_status; }
    int winner() const { return m_winner; }
    QString endReason() const;
    QString notation(const Move& m) const;
    int score(int player) const { return m_pits[storeOf(player)]; }

    int evaluate(int player) const;
    bool knownMargin(int& margin) const; // somebody already owns more than half of the seeds
    int orderScore(const Move& m) const;
    bool isNoisy(const Move&) const { return false; }
    uint64_t hash() const;

    static constexpr int kFeatures = 9;
    void features(std::array<int, kFeatures>& f) const; // for the player to move
    int stage() const;                                  // 0 opening .. 2 endgame

    static Move think(const Mancala& s, const AiParams& params, const std::atomic<bool>* stop);
    static Analysis analyze(const Mancala& s, int timeMs, const std::atomic<bool>* stop);

private:
    std::array<int8_t, kPits> m_pits {};
    int8_t m_toMove = 0;
    int8_t m_winner = -1;
    int8_t m_lastCapture = -1;
    bool m_extraTurn = false;
    Status m_status = Status::Ongoing;
};

} // namespace plota
