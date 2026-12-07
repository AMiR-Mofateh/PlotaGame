#pragma once

// Generic game-tree search shared by all deterministic two player games.
//
// A game type G must provide:
//   static constexpr bool kChessLike;      // pseudo-legal generation + quiescence
//   int  toMove() const;
//   void generateSearch(MoveList&) const;  // moves considered by the search
//   void play(const Move&);
//   Status status() const;  int winner() const;
//   int  evaluate(int player) const;       // positive = good for `player`
//   int  orderScore(const Move&) const;    // higher = searched first
//   bool isNoisy(const Move&) const;       // captures etc. (not used as killers)
//   uint64_t hash() const;
// Chess-like games additionally provide wasLegal(), inCheck() and generateNoisy().
//
// The search is a negamax alpha-beta with iterative deepening, a transposition
// table, killer moves and (for chess) quiescence search. Games in which a player
// may move several times in a row (Dots and Boxes, Mancala, Checkers multi-jumps)
// are handled by only negating the score when the side to move changes.

#include "GameTypes.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <random>
#include <vector>
#include <cmath>
#include <utility>

namespace plota {

constexpr int kWinScore = 1000000;
constexpr int kInfScore = 10000000;
constexpr int kMateThreshold = kWinScore - 10000;

struct SearchParams {
    int maxDepth = 6;
    int timeMs = 1000;
    int noise = 0;           // > 0: every root move gets an exact score plus random noise in [0, noise]
    int blunderPercent = 0;  // chance (0-100) of returning a random root move
    uint32_t seed = 1;
    int ttBits = 18;
};

struct SearchStats {
    int depth = 0;
    int64_t nodes = 0;
    int score = 0;
};

template <class G>
class Searcher {
public:
    Searcher(const SearchParams& params, const std::atomic<bool>* stop)
        : m_params(params)
        , m_stop(stop)
        , m_rng(params.seed ? params.seed : 1u)
    {
        m_tt.assign(size_t(1) << params.ttBits, TTEntry {});
    }

    const SearchStats& stats() const { return m_stats; }

    Move run(const G& root)
    {
        m_start = Clock::now();
        MoveList moves;
        root.generateSearch(moves);
        if constexpr (G::kChessLike) {
            MoveList legal;
            for (const Move& m : moves) {
                G child = root;
                child.play(m);
                if (child.wasLegal())
                    legal.push(m);
            }
            moves = legal;
        }
        if (moves.empty())
            return Move();
        if (moves.size() == 1)
            return moves[0];

        const int n = moves.size();
        std::shuffle(moves.begin(), moves.end(), m_rng);
        {
            std::array<int, kMaxMoves> order {};
            for (int i = 0; i < n; ++i)
                order[i] = root.orderScore(moves[i]);
            sortByScore(moves, order, n);
        }

        if (m_params.blunderPercent > 0 && int(m_rng() % 100u) < m_params.blunderPercent)
            return moves[int(m_rng() % unsigned(n))];

        const bool exact = m_params.noise > 0;
        std::array<int, kMaxMoves> scores {};
        std::array<int, kMaxMoves> lastScores {};
        bool haveScores = false;
        Move best = moves[0];

        for (int depth = 1; depth <= m_params.maxDepth; ++depth) {
            m_rootDepth = depth;
            int alpha = -kInfScore;
            const int beta = kInfScore;
            int iterBest = -1;
            int iterBestScore = -kInfScore;
            int completed = 0;
            for (int i = 0; i < n; ++i) {
                G child = root;
                child.play(moves[i]);
                const int a = exact ? -kInfScore : alpha;
                int sc;
                if (child.toMove() == root.toMove())
                    sc = search(child, depth - 1, a, beta, 1);
                else
                    sc = -search(child, depth - 1, -beta, -a, 1);
                if (m_aborted)
                    break;
                scores[i] = sc;
                ++completed;
                if (sc > iterBestScore) {
                    iterBestScore = sc;
                    iterBest = i;
                }
                if (sc > alpha)
                    alpha = sc;
            }
            if (m_aborted) {
                // A fully searched move that beat the previous best is still trustworthy.
                if (!exact && completed > 0 && iterBest > 0)
                    best = moves[iterBest];
                break;
            }
            best = moves[iterBest];
            m_stats.depth = depth;
            m_stats.score = iterBestScore;
            sortByScore(moves, scores, n);
            lastScores = scores;
            haveScores = true;
            if (std::abs(iterBestScore) >= kMateThreshold && !exact)
                break;
            if (elapsedMs() * 3 >= m_params.timeMs)
                break;
        }
        m_stats.nodes = m_nodes;

        if (exact && haveScores) {
            int pick = 0;
            int bestNoisy = -kInfScore * 2;
            for (int i = 0; i < n; ++i) {
                int value = lastScores[i];
                if (std::abs(value) < kMateThreshold)
                    value += int(m_rng() % unsigned(m_params.noise + 1));
                if (value > bestNoisy) {
                    bestNoisy = value;
                    pick = i;
                }
            }
            return moves[pick];
        }
        return best;
    }

private:
    using Clock = std::chrono::steady_clock;
    static constexpr int kMaxPly = 128;
    enum : uint8_t { kExact = 0, kLower = 1, kUpper = 2 };

    struct TTEntry {
        uint64_t key = 0;
        int32_t score = 0;
        Move move;
        int8_t depth = -1;
        uint8_t flag = kExact;
    };

    static void sortByScore(MoveList& moves, std::array<int, kMaxMoves>& scores, int n)
    {
        // Stable insertion sort (n is small) keeps the shuffled order among equal scores.
        for (int i = 1; i < n; ++i) {
            Move m = moves[i];
            int s = scores[i];
            int j = i - 1;
            while (j >= 0 && scores[j] < s) {
                moves[j + 1] = moves[j];
                scores[j + 1] = scores[j];
                --j;
            }
            moves[j + 1] = m;
            scores[j + 1] = s;
        }
    }

    int64_t elapsedMs() const
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - m_start).count();
    }

    void checkTime()
    {
        if (m_stop && m_stop->load(std::memory_order_relaxed))
            m_aborted = true;
        else if (elapsedMs() >= m_params.timeMs)
            m_aborted = true;
    }

    static int toTT(int score, int ply)
    {
        if (score >= kMateThreshold)
            return score + ply;
        if (score <= -kMateThreshold)
            return score - ply;
        return score;
    }
    static int fromTT(int score, int ply)
    {
        if (score >= kMateThreshold)
            return score - ply;
        if (score <= -kMateThreshold)
            return score + ply;
        return score;
    }

    int quiesce(const G& s, int alpha, int beta, int ply)
    {
        if ((++m_nodes & 1023) == 0)
            checkTime();
        if (m_aborted)
            return 0;
        if (s.status() == Status::Draw)
            return 0;
        const int standPat = s.evaluate(s.toMove());
        if (standPat >= beta || ply >= kMaxPly - 1)
            return standPat;
        if (standPat > alpha)
            alpha = standPat;

        MoveList moves;
        s.generateNoisy(moves);
        const int n = moves.size();
        std::array<int, kMaxMoves> order {};
        for (int i = 0; i < n; ++i)
            order[i] = s.orderScore(moves[i]);
        for (int i = 0; i < n; ++i) {
            int bi = i;
            for (int j = i + 1; j < n; ++j)
                if (order[j] > order[bi])
                    bi = j;
            std::swap(moves[i], moves[bi]);
            std::swap(order[i], order[bi]);
            G child = s;
            child.play(moves[i]);
            if (!child.wasLegal())
                continue;
            const int sc = -quiesce(child, -beta, -alpha, ply + 1);
            if (m_aborted)
                return 0;
            if (sc >= beta)
                return sc;
            if (sc > alpha)
                alpha = sc;
        }
        return alpha;
    }

    int search(const G& s, int depth, int alpha, int beta, int ply)
    {
        if ((++m_nodes & 1023) == 0)
            checkTime();
        if (m_aborted)
            return 0;

        const Status st = s.status();
        if (st != Status::Ongoing) {
            if (st == Status::Draw)
                return 0;
            return s.winner() == s.toMove() ? (kWinScore - ply) : -(kWinScore - ply);
        }
        if (depth <= 0 || ply >= kMaxPly - 1) {
            if constexpr (G::kChessLike)
                return quiesce(s, alpha, beta, ply);
            else
                return s.evaluate(s.toMove());
        }

        const int alphaOrig = alpha;
        const uint64_t key = s.hash();
        TTEntry& entry = m_tt[key & (m_tt.size() - 1)];
        Move ttMove;
        if (entry.key == key) {
            ttMove = entry.move;
            if (entry.depth >= depth) {
                const int sc = fromTT(entry.score, ply);
                if (entry.flag == kExact)
                    return sc;
                if (entry.flag == kLower && sc >= beta)
                    return sc;
                if (entry.flag == kUpper && sc <= alpha)
                    return sc;
            }
        }

        MoveList moves;
        s.generateSearch(moves);
        const int n = moves.size();
        if (n == 0) {
            if constexpr (G::kChessLike)
                return s.inCheck() ? -(kWinScore - ply) : 0;
            else
                return s.evaluate(s.toMove());
        }

        std::array<int, kMaxMoves> order {};
        for (int i = 0; i < n; ++i) {
            const Move& m = moves[i];
            int sc = s.orderScore(m);
            if (m == ttMove)
                sc += 1 << 28;
            else if (m == m_killers[ply][0])
                sc += 1 << 20;
            else if (m == m_killers[ply][1])
                sc += (1 << 20) - 1;
            order[i] = sc;
        }

        int bestScore = -kInfScore;
        Move bestMove;
        int legalCount = 0;
        for (int i = 0; i < n; ++i) {
            int bi = i;
            for (int j = i + 1; j < n; ++j)
                if (order[j] > order[bi])
                    bi = j;
            std::swap(moves[i], moves[bi]);
            std::swap(order[i], order[bi]);
            const Move m = moves[i];

            G child = s;
            child.play(m);
            int ext = 0;
            if constexpr (G::kChessLike) {
                if (!child.wasLegal())
                    continue;
                if (child.inCheck() && ply < m_rootDepth * 2)
                    ext = 1;
            }
            ++legalCount;

            int sc;
            if (child.toMove() == s.toMove())
                sc = search(child, depth - 1 + ext, alpha, beta, ply + 1);
            else
                sc = -search(child, depth - 1 + ext, -beta, -alpha, ply + 1);
            if (m_aborted)
                return 0;

            if (sc > bestScore) {
                bestScore = sc;
                bestMove = m;
            }
            if (sc > alpha)
                alpha = sc;
            if (alpha >= beta) {
                if (!s.isNoisy(m) && m != m_killers[ply][0]) {
                    m_killers[ply][1] = m_killers[ply][0];
                    m_killers[ply][0] = m;
                }
                break;
            }
        }

        if constexpr (G::kChessLike) {
            if (legalCount == 0)
                return s.inCheck() ? -(kWinScore - ply) : 0;
        }

        entry.key = key;
        entry.depth = static_cast<int8_t>(std::min(depth, 127));
        entry.move = bestMove;
        entry.score = toTT(bestScore, ply);
        entry.flag = bestScore <= alphaOrig ? kUpper : (bestScore >= beta ? kLower : kExact);
        return bestScore;
    }

    SearchParams m_params;
    const std::atomic<bool>* m_stop = nullptr;
    std::mt19937 m_rng;
    std::vector<TTEntry> m_tt;
    Move m_killers[kMaxPly][2] {};
    Clock::time_point m_start;
    int64_t m_nodes = 0;
    int m_rootDepth = 1;
    bool m_aborted = false;
    SearchStats m_stats;
};

// Helper: clamp an AI level into [0, 3].
inline int clampLevel(int level) { return std::clamp(level, 0, 3); }

inline SearchParams makeParams(const SearchParams& base, const AiParams& ai)
{
    SearchParams p = base;
    p.seed = ai.seed ? ai.seed : 1u;
    if (ai.maxTimeMs > 0)
        p.timeMs = std::max(50, std::min(p.timeMs, ai.maxTimeMs));
    return p;
}

} // namespace plota
