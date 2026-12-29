#pragma once

// Generic game-tree search shared by the deterministic two player games.
//
// A game type G must provide:
//   static constexpr bool kChessLike;      // pseudo-legal generation, quiescence, null move
//   static constexpr bool kReduce;         // late move reductions are sound enough for this game
//   static constexpr int kOrderScale;      // weight of orderScore() against the history heuristic
//   int  toMove() const;
//   void generateSearch(MoveList&) const;  // moves considered by the search
//   void play(const Move&);
//   Status status() const;  int winner() const;
//   int  evaluate(int player) const;       // positive = good for `player`
//   int  orderScore(const Move&) const;    // higher = searched first
//   bool isNoisy(const Move&) const;       // captures etc. (not used as killers, never reduced)
//   uint64_t hash() const;
// Optional:
//   bool isQuiet() const;                  // false: the leaf is too sharp to evaluate, look further
//   int  forcedWin(int budget) const;      // plies to a forced win the search need not expand, or 0
//   bool knownMargin(int& margin) const;   // the final margin under perfect play is already certain
// Chess-like games additionally provide wasLegal(), inCheck(), generateNoisy(), see(), playNull(),
// hasPieces() and halfmoveClock().
//
// The search is a principal variation search with iterative deepening, aspiration windows, a
// transposition table that several threads can share, killer moves, the history heuristic, late move
// reductions and - for chess - null move pruning, futility pruning, repetition detection and a
// quiescence search. Games in which a player may move several times in a row (Dots and Boxes,
// Mancala, Checkers multi-jumps) are handled by only negating the score when the side changes.

#include "GameTypes.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <thread>
#include <utility>
#include <vector>

namespace plota {

constexpr int kWinScore = 1000000;
constexpr int kInfScore = 10000000;
constexpr int kMateThreshold = kWinScore - 10000;

struct SearchParams {
    int maxDepth = 6;
    int timeMs = 1000;
    // Human-like play: every root move gets an exact score and one is picked with a probability
    // that falls off with the points it gives away (0 = always the best move).
    int temperature = 0;
    int blunderPercent = 0; // chance (0-100) of overlooking something: a much looser pick
    uint32_t seed = 1;
    int ttBits = 18;
    int threads = 1;
    bool exact = false; // score every root move exactly (analysis)
    int tactics = 0;    // effort for G::forcedWin() at every node (games that provide it)
};

struct SearchStats {
    int depth = 0;
    int64_t nodes = 0;
    int score = 0;
};

struct RootMove {
    Move move;
    int score = -kInfScore;
};

// Threads worth using for the strongest level: two processors stay free for the interface. The
// threads keep their normal priority on purpose. On a machine that is busy with something else a
// thread below normal hardly ever gets its turn, and the search has to wait for all of them.
int searchThreads(int wanted);

// Lock-free table: each slot stores key ^ data next to the data, so a torn write is just a miss.
class TransTable {
public:
    enum : uint8_t { kExact = 0, kLower = 1, kUpper = 2 };

    struct Entry {
        bool hit = false;
        Move move;
        int score = 0;
        int depth = -1;
        uint8_t flag = kExact;
    };

    explicit TransTable(int bits)
        : m_slots(new Slot[size_t(1) << std::clamp(bits, 8, 25)]())
        , m_mask((size_t(1) << std::clamp(bits, 8, 25)) - 2)
    {
    }

    Entry probe(uint64_t key) const
    {
        const Slot* bucket = &m_slots[key & m_mask];
        for (int i = 0; i < 2; ++i) {
            const uint64_t data = bucket[i].data.load(std::memory_order_relaxed);
            if (data != 0 && (bucket[i].check.load(std::memory_order_relaxed) ^ data) == key)
                return unpack(data);
        }
        return {};
    }

    void store(uint64_t key, const Move& move, int score, int depth, uint8_t flag)
    {
        Slot* bucket = &m_slots[key & m_mask];
        const uint64_t data = pack(move, score, depth, flag);
        const uint64_t first = bucket[0].data.load(std::memory_order_relaxed);
        const bool sameKey = first != 0 && (bucket[0].check.load(std::memory_order_relaxed) ^ first) == key;
        // Slot 0 keeps the deepest result, slot 1 the most recent one.
        const int slot = sameKey || first == 0 || depth >= unpack(first).depth ? 0 : 1;
        bucket[slot].check.store(key ^ data, std::memory_order_relaxed);
        bucket[slot].data.store(data, std::memory_order_relaxed);
    }

private:
    struct Slot {
        std::atomic<uint64_t> check;
        std::atomic<uint64_t> data;
    };

    // score:22 | depth:8 | flag:2 | from+1:8 | to+1:9 | move flag:5 | used:1
    static uint64_t pack(const Move& m, int score, int depth, uint8_t flag)
    {
        uint64_t d = uint64_t(std::clamp(score, -2000000, 2000000) + 2097152);
        d |= uint64_t(uint8_t(std::clamp(depth, -1, 126) + 1)) << 22;
        d |= uint64_t(flag & 3) << 30;
        d |= uint64_t(uint8_t(m.from + 1)) << 32;
        d |= uint64_t((m.to + 1) & 511) << 40;
        d |= uint64_t(m.flag & 31) << 49;
        d |= uint64_t(1) << 63;
        return d;
    }

    static Entry unpack(uint64_t d)
    {
        Entry e;
        e.hit = true;
        e.score = int(d & 0x3FFFFF) - 2097152;
        e.depth = int((d >> 22) & 0xFF) - 1;
        e.flag = uint8_t((d >> 30) & 3);
        e.move = Move(int((d >> 32) & 0xFF) - 1, int((d >> 40) & 511) - 1, int((d >> 49) & 31));
        return e;
    }

    std::unique_ptr<Slot[]> m_slots;
    size_t m_mask;
};

template <class G>
class Searcher {
public:
    Searcher(const SearchParams& params, const std::atomic<bool>* stop)
        : m_params(params)
        , m_stop(stop)
        , m_rng(params.seed ? params.seed : 1u)
        , m_tt(params.ttBits)
    {
    }

    const SearchStats& stats() const { return m_stats; }
    // Root moves of the last finished iteration, best first (exact scores in exact mode).
    const std::vector<RootMove>& rootMoves() const { return m_root; }
    // Hashes of the positions played before the root (chess repetition detection).
    void setHistory(std::vector<uint64_t> hashes) { m_history = std::move(hashes); }

    Move run(const G& root)
    {
        m_start = Clock::now();
        m_root.clear();
        MoveList moves;
        root.generateSearch(moves);
        for (const Move& m : moves) {
            if constexpr (G::kChessLike) {
                G child = root;
                child.play(m);
                if (!child.wasLegal())
                    continue;
            }
            m_root.push_back({ m, -kInfScore });
        }
        if (m_root.empty())
            return Move();
        const bool human = m_params.temperature > 0 || m_params.blunderPercent > 0;
        if (m_root.size() == 1 && !m_params.exact)
            return m_root[0].move;

        std::shuffle(m_root.begin(), m_root.end(), m_rng);
        std::stable_sort(m_root.begin(), m_root.end(), [&](const RootMove& a, const RootMove& b) {
            return root.orderScore(a.move) > root.orderScore(b.move);
        });

        const bool exact = m_params.exact || human;
        Worker main(*this, m_root, 0);
        std::vector<std::unique_ptr<Worker>> helpers;
        std::vector<std::thread> threads;
        for (int i = 1; i < m_params.threads; ++i)
            helpers.push_back(std::make_unique<Worker>(*this, m_root, i));
        for (auto& h : helpers)
            threads.emplace_back([&root, exact, w = h.get()] { w->iterate(root, exact); });
        main.iterate(root, exact);
        m_halt.store(true, std::memory_order_relaxed);
        for (std::thread& t : threads)
            t.join();

        m_stats = main.stats;
        m_stats.nodes = main.nodes;
        for (const auto& h : helpers)
            m_stats.nodes += h->nodes;
        m_root = main.root;
        return human ? pickLikeAHuman() : m_root.front().move;
    }

private:
    using Clock = std::chrono::steady_clock;
    static constexpr int kMaxPly = 128;
    static constexpr int kHistoryMax = 16384;
    static constexpr int kFromSlots = 65;
    static constexpr int kToSlots = 256;

    int64_t elapsedMs() const
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - m_start).count();
    }

    // Weighted choice among the root moves: small inaccuracies are common, big ones rare.
    Move pickLikeAHuman()
    {
        const int best = m_root.front().score;
        double temperature = std::max(1, m_params.temperature);
        if (m_params.blunderPercent > 0 && int(m_rng() % 100u) < m_params.blunderPercent)
            temperature *= 5.0;
        double sum = 0.0;
        std::vector<double> weights;
        for (const RootMove& r : m_root) {
            const double loss = std::min<double>(double(best) - r.score, 1e7);
            weights.push_back(std::exp(-loss / temperature));
            sum += weights.back();
        }
        double x = double(m_rng()) / 4294967296.0 * sum;
        for (size_t i = 0; i < weights.size(); ++i) {
            x -= weights[i];
            if (x <= 0.0)
                return m_root[i].move;
        }
        return m_root.front().move;
    }

    struct Worker {
        Worker(Searcher& s, std::vector<RootMove> rootMoves, int index)
            : owner(s)
            , root(std::move(rootMoves))
            , id(index)
            , history(size_t(2 * kFromSlots * kToSlots), 0)
        {
        }

        void iterate(const G& state, bool exact)
        {
            const SearchParams& p = owner.m_params;
            int stable = 0;
            path[0] = state.hash();
            for (int depth = 1; depth <= p.maxDepth; ++depth) {
                // Helpers skip some depths so the threads spread over the tree.
                if (id > 0 && depth > 2 && (depth + id) % 4 == 0)
                    continue;
                rootDepth = depth;
                const Move previousBest = root.front().move;
                std::vector<RootMove> snapshot = root;
                int score = exact ? searchRootExact(state, depth) : searchRootWindow(state, depth, stats.score);
                if (aborted) {
                    // A move that already proved better than the old best is still trustworthy.
                    if (exact || root.front().score <= -kInfScore)
                        root = std::move(snapshot);
                    break;
                }
                stats.depth = depth;
                stats.score = score;
                stable = root.front().move == previousBest ? stable + 1 : 0;
                if (id > 0)
                    continue;
                if (std::abs(score) >= kMateThreshold && !exact)
                    break;
                const int64_t used = owner.elapsedMs();
                // Another iteration costs several times the last one: stop when it cannot finish,
                // and sooner when the choice has been clear for a while.
                if (used * 2 >= p.timeMs || (stable >= 5 && used * 7 >= p.timeMs * 2))
                    break;
            }
        }

        // Full window for every root move: exact scores.
        int searchRootExact(const G& state, int depth)
        {
            for (RootMove& r : root) {
                G child = state;
                child.play(r.move);
                const int score = child.toMove() == state.toMove() ? search(child, depth - 1, -kInfScore, kInfScore, 1, true)
                                                                   : -search(child, depth - 1, -kInfScore, kInfScore, 1, true);
                if (aborted)
                    return 0;
                r.score = score;
            }
            std::stable_sort(root.begin(), root.end(), [](const RootMove& a, const RootMove& b) { return a.score > b.score; });
            return root.front().score;
        }

        int searchRootWindow(const G& state, int depth, int guess)
        {
            int delta = 40;
            int alpha = -kInfScore;
            int beta = kInfScore;
            if (depth >= 5 && std::abs(guess) < kMateThreshold) {
                alpha = guess - delta;
                beta = guess + delta;
            }
            for (;;) {
                const int score = searchRoot(state, depth, alpha, beta);
                if (aborted)
                    return score;
                if (score <= alpha && alpha > -kInfScore) {
                    alpha = delta > 600 ? -kInfScore : std::max(-kInfScore, score - delta);
                } else if (score >= beta && beta < kInfScore) {
                    beta = delta > 600 ? kInfScore : std::min(kInfScore, score + delta);
                } else {
                    return score;
                }
                delta *= 3;
            }
        }

        int searchRoot(const G& state, int depth, int alpha, int beta)
        {
            int best = -kInfScore;
            size_t bestIndex = 0;
            for (size_t i = 0; i < root.size(); ++i) {
                G child = state;
                child.play(root[i].move);
                const bool same = child.toMove() == state.toMove();
                auto go = [&](int d, int a, int b) { return same ? search(child, d, a, b, 1, true) : -search(child, d, -b, -a, 1, true); };
                int score;
                if (i == 0) {
                    score = go(depth - 1, alpha, beta);
                } else {
                    score = go(depth - 1, alpha, alpha + 1);
                    if (!aborted && score > alpha && score < beta)
                        score = go(depth - 1, alpha, beta);
                }
                if (aborted)
                    break;
                root[i].score = score;
                if (score > best) {
                    best = score;
                    bestIndex = i;
                }
                alpha = std::max(alpha, score);
                if (alpha >= beta)
                    break;
            }
            // Best move first, the rest keep their order.
            if (best > -kInfScore && bestIndex > 0)
                std::rotate(root.begin(), root.begin() + long(bestIndex), root.begin() + long(bestIndex) + 1);
            return best;
        }

        void checkTime()
        {
            if (owner.m_halt.load(std::memory_order_relaxed) || (owner.m_stop && owner.m_stop->load(std::memory_order_relaxed)) ||
                owner.elapsedMs() >= owner.m_params.timeMs)
                aborted = true;
        }

        bool tick()
        {
            if ((++nodes & 1023) == 0)
                checkTime();
            return aborted;
        }

        static int toTT(int score, int ply)
        {
            return score >= kMateThreshold ? score + ply : (score <= -kMateThreshold ? score - ply : score);
        }
        static int fromTT(int score, int ply)
        {
            return score >= kMateThreshold ? score - ply : (score <= -kMateThreshold ? score + ply : score);
        }

        int32_t& historyOf(int side, const Move& m) { return history[size_t((side * kFromSlots + m.from + 1) * kToSlots + m.to)]; }

        void reward(int side, const Move& m, int bonus)
        {
            int32_t& h = historyOf(side, m);
            h += bonus - h * std::abs(bonus) / kHistoryMax;
        }

        // The position already occurred on the way here (or in the game): treat it as a draw.
        bool repeated(const G& s, int ply) const
        {
            const uint64_t key = path[ply];
            const int reach = s.halfmoveClock();
            for (int back = 4; back <= reach; back += 2) {
                const int i = ply - back;
                if (i >= 0) {
                    if (path[i] == key)
                        return true;
                } else {
                    const int j = int(owner.m_history.size()) + i;
                    if (j < 0)
                        return false;
                    if (owner.m_history[size_t(j)] == key)
                        return true;
                }
            }
            return false;
        }

        int quiesce(const G& s, int alpha, int beta, int ply, int qply)
        {
            if (tick())
                return 0;
            if (s.status() == Status::Draw)
                return 0;
            if (ply >= kMaxPly - 1)
                return s.evaluate(s.toMove());
            const bool inCheck = qply < 4 && s.inCheck();
            int best = -kInfScore;
            int standPat = 0;
            if (!inCheck) {
                standPat = s.evaluate(s.toMove());
                if (standPat >= beta)
                    return standPat;
                best = standPat;
                alpha = std::max(alpha, standPat);
            }
            MoveList moves;
            if (inCheck)
                s.generateSearch(moves);
            else
                s.generateNoisy(moves);
            const int n = moves.size();
            int order[kMaxMoves];
            for (int i = 0; i < n; ++i)
                order[i] = s.orderScore(moves[i]);
            int legal = 0;
            for (int i = 0; i < n; ++i) {
                pickBest(moves, order, i, n);
                const Move m = moves[i];
                if (!inCheck) {
                    // Captures that cannot lift the score to alpha, or that lose material, are skipped.
                    if (standPat + s.gain(m) + 180 <= alpha || s.see(m) < 0)
                        continue;
                }
                G child = s;
                child.play(m);
                if (!child.wasLegal())
                    continue;
                ++legal;
                const int score = -quiesce(child, -beta, -alpha, ply + 1, qply + 1);
                if (aborted)
                    return 0;
                if (score > best) {
                    best = score;
                    alpha = std::max(alpha, score);
                    if (alpha >= beta)
                        break;
                }
            }
            if (inCheck && legal == 0)
                return -(kWinScore - ply);
            return best;
        }

        static void pickBest(MoveList& moves, int* order, int i, int n)
        {
            int bi = i;
            for (int j = i + 1; j < n; ++j)
                if (order[j] > order[bi])
                    bi = j;
            if (bi != i) {
                std::swap(moves[i], moves[bi]);
                std::swap(order[i], order[bi]);
            }
        }

        static int reduction(int depth, int count)
        {
            static const std::array<std::array<int8_t, 64>, 64> table = [] {
                std::array<std::array<int8_t, 64>, 64> t {};
                for (int d = 1; d < 64; ++d)
                    for (int c = 1; c < 64; ++c)
                        t[size_t(d)][size_t(c)] = int8_t(0.6 + std::log(d) * std::log(c) / 2.1);
                return t;
            }();
            return table[size_t(std::min(depth, 63))][size_t(std::min(count, 63))];
        }

        int search(const G& s, int depth, int alpha, int beta, int ply, bool nullOk)
        {
            if (tick())
                return 0;
            const Status st = s.status();
            if (st != Status::Ongoing) {
                if (st == Status::Draw)
                    return 0;
                return s.winner() == s.toMove() ? (kWinScore - ply) : -(kWinScore - ply);
            }
            const uint64_t key = s.hash();
            path[ply] = key;
            bool inCheck = false;
            if constexpr (G::kChessLike) {
                if (repeated(s, ply))
                    return 0;
                inCheck = s.inCheck();
                if (inCheck && ply < 2 * rootDepth)
                    ++depth;
            }
            if (depth <= 0 || ply >= kMaxPly - 1) {
                if constexpr (G::kChessLike) {
                    return quiesce(s, alpha, beta, ply, 0);
                } else if constexpr (requires { s.isQuiet(); }) {
                    if (ply >= kMaxPly - 1 || s.isQuiet()) {
                        if constexpr (requires { s.forcedWin(1); })
                            if (owner.m_params.tactics > 0)
                                if (const int plies = s.forcedWin(owner.m_params.tactics / 4))
                                    return kWinScore - ply - plies;
                        return s.evaluate(s.toMove());
                    }
                    depth = 1;
                } else {
                    return s.evaluate(s.toMove());
                }
            }
            if constexpr (requires(int& margin) { s.knownMargin(margin); }) {
                int margin = 0;
                if (s.knownMargin(margin))
                    return margin == 0 ? 0 : (margin > 0 ? kWinScore - 3000 + margin : -kWinScore + 3000 + margin);
            }
            if constexpr (requires { s.forcedWin(1); }) {
                if (owner.m_params.tactics > 0)
                    if (const int plies = s.forcedWin(owner.m_params.tactics))
                        return kWinScore - ply - plies;
            }
            // No line can beat a win that is already closer to the root.
            alpha = std::max(alpha, -(kWinScore - ply));
            beta = std::min(beta, kWinScore - ply - 1);
            if (alpha >= beta)
                return alpha;

            const bool pv = beta - alpha > 1;
            const int alphaOrig = alpha;
            const TransTable::Entry entry = owner.m_tt.probe(key);
            if (entry.hit && entry.depth >= depth && (!pv || !G::kChessLike)) {
                const int score = fromTT(entry.score, ply);
                if (entry.flag == TransTable::kExact || (entry.flag == TransTable::kLower && score >= beta) ||
                    (entry.flag == TransTable::kUpper && score <= alpha))
                    return score;
            }

            int staticEval = 0;
            bool futile = false;
            if constexpr (G::kChessLike) {
                if (!inCheck && !pv) {
                    staticEval = s.evaluate(s.toMove());
                    if (entry.hit && std::abs(entry.score) < kMateThreshold &&
                        (entry.flag == TransTable::kExact || (entry.flag == TransTable::kLower && entry.score > staticEval) ||
                         (entry.flag == TransTable::kUpper && entry.score < staticEval)))
                        staticEval = entry.score;
                    if (depth <= 6 && staticEval - 85 * depth >= beta && std::abs(beta) < kMateThreshold)
                        return staticEval;
                    if (nullOk && depth >= 3 && staticEval >= beta && s.hasPieces(s.toMove()) && std::abs(beta) < kMateThreshold) {
                        G pass = s;
                        pass.playNull();
                        const int r = 3 + depth / 4 + std::min(2, (staticEval - beta) / 200);
                        const int score = -search(pass, depth - 1 - r, -beta, -beta + 1, ply + 1, false);
                        if (aborted)
                            return 0;
                        if (score >= beta)
                            return score >= kMateThreshold ? beta : score;
                    }
                    futile = depth <= 4 && staticEval + 110 + 95 * depth <= alpha && std::abs(alpha) < kMateThreshold;
                }
                if (!entry.hit && depth >= 5)
                    --depth; // no idea where to look first: a cheaper pass fills the table
            }

            MoveList moves;
            s.generateSearch(moves);
            const int n = moves.size();
            if (n == 0) {
                if constexpr (G::kChessLike)
                    return inCheck ? -(kWinScore - ply) : 0;
                else
                    return s.evaluate(s.toMove());
            }
            // A forced reply costs nothing to follow.
            if constexpr (!G::kChessLike)
                if (n == 1 && ply < 2 * rootDepth + 8)
                    ++depth;

            const int side = s.toMove();
            int order[kMaxMoves];
            for (int i = 0; i < n; ++i) {
                const Move& m = moves[i];
                if (entry.hit && m == entry.move) {
                    order[i] = 1 << 30;
                    continue;
                }
                const int base = s.orderScore(m);
                if constexpr (G::kChessLike) {
                    if (base != 0)
                        order[i] = base > 0 ? (1 << 24) + base : -(1 << 24) + base;
                    else if (m == killers[ply][0])
                        order[i] = 1 << 22;
                    else if (m == killers[ply][1])
                        order[i] = (1 << 22) - 1;
                    else
                        order[i] = historyOf(side, m);
                } else {
                    order[i] = base * G::kOrderScale + historyOf(side, m);
                    if (m == killers[ply][0])
                        order[i] += 12000;
                    else if (m == killers[ply][1])
                        order[i] += 9000;
                }
            }

            int best = -kInfScore;
            Move bestMove;
            int count = 0;
            int quietCount = 0;
            Move tried[64];
            for (int i = 0; i < n; ++i) {
                pickBest(moves, order, i, n);
                const Move m = moves[i];
                const bool noisy = s.isNoisy(m);
                G child = s;
                child.play(m);
                bool check = false;
                if constexpr (G::kChessLike) {
                    if (!child.wasLegal())
                        continue;
                    check = child.inCheck();
                    if (count > 0 && !noisy && !check && !inCheck && !pv && best > -kMateThreshold) {
                        if (futile || (depth <= 3 && quietCount > 5 + 5 * depth * depth))
                            continue;
                    }
                    if (count > 0 && noisy && !pv && !inCheck && !check && depth <= 4 && order[i] < 0 && best > -kMateThreshold &&
                        s.see(m) < -90 * depth)
                        continue;
                }
                ++count;
                if (!noisy) {
                    if (quietCount < 64)
                        tried[quietCount] = m;
                    ++quietCount;
                }

                const bool same = child.toMove() == side;
                auto go = [&](int d, int a, int b) {
                    return same ? search(child, d, a, b, ply + 1, true) : -search(child, d, -b, -a, ply + 1, true);
                };
                int score;
                if (count == 1) {
                    score = go(depth - 1, alpha, beta);
                } else {
                    int r = 0;
                    if constexpr (G::kReduce) {
                        if (depth >= 3 && count > (pv ? 4 : 3) && !noisy && !inCheck && !check) {
                            r = reduction(depth, count);
                            if (pv)
                                --r;
                            if (m == killers[ply][0] || m == killers[ply][1])
                                --r;
                            r -= historyOf(side, m) / 7000;
                            r = std::clamp(r, 0, depth - 2);
                        }
                    }
                    score = go(depth - 1 - r, alpha, alpha + 1);
                    if (!aborted && r > 0 && score > alpha)
                        score = go(depth - 1, alpha, alpha + 1);
                    if (!aborted && score > alpha && score < beta)
                        score = go(depth - 1, alpha, beta);
                }
                if (aborted)
                    return 0;
                if (score > best) {
                    best = score;
                    bestMove = m;
                }
                alpha = std::max(alpha, score);
                if (alpha >= beta) {
                    if (!noisy) {
                        if (m != killers[ply][0]) {
                            killers[ply][1] = killers[ply][0];
                            killers[ply][0] = m;
                        }
                        const int bonus = std::min(1600, 32 * depth * depth);
                        reward(side, m, bonus);
                        for (int q = 0; q < std::min(quietCount, 64); ++q)
                            if (tried[q] != m)
                                reward(side, tried[q], -bonus);
                    }
                    break;
                }
            }
            if constexpr (G::kChessLike) {
                if (count == 0)
                    return inCheck ? -(kWinScore - ply) : 0;
            }
            owner.m_tt.store(key, bestMove, toTT(best, ply), depth,
                             best <= alphaOrig ? TransTable::kUpper : (best >= beta ? TransTable::kLower : TransTable::kExact));
            return best;
        }

        Searcher& owner;
        std::vector<RootMove> root;
        int id = 0;
        SearchStats stats;
        int64_t nodes = 0;
        int rootDepth = 1;
        bool aborted = false;
        Move killers[kMaxPly][2] {};
        uint64_t path[kMaxPly] {};
        std::vector<int32_t> history;
    };

    SearchParams m_params;
    const std::atomic<bool>* m_stop = nullptr;
    std::atomic<bool> m_halt { false };
    std::mt19937 m_rng;
    TransTable m_tt;
    std::vector<uint64_t> m_history;
    std::vector<RootMove> m_root;
    Clock::time_point m_start;
    SearchStats m_stats;
};

// Helper: clamp an AI level into the valid range.
inline int clampLevel(int level) { return std::clamp(level, 0, kAiLevelCount - 1); }

inline SearchParams makeParams(const SearchParams& base, const AiParams& ai)
{
    SearchParams p = base;
    p.seed = ai.seed ? ai.seed : 1u;
    if (ai.maxTimeMs > 0)
        p.timeMs = std::max(40, std::min(p.timeMs, ai.maxTimeMs));
    p.threads = p.threads > 1 ? searchThreads(p.threads) : 1;
    return p;
}

// Scores every legal move of a position (for hints, the coach and the game review).
template <class G>
Analysis analyzeBySearch(const G& s, int maxDepth, int timeMs, int ttBits, const std::atomic<bool>* stop,
                         std::vector<uint64_t> history = {}, int tactics = 0)
{
    SearchParams p;
    p.maxDepth = maxDepth;
    p.timeMs = timeMs;
    p.ttBits = ttBits;
    p.exact = true;
    p.tactics = tactics;
    Searcher<G> searcher(p, stop);
    searcher.setHistory(std::move(history));
    searcher.run(s);
    Analysis a;
    a.depth = searcher.stats().depth;
    for (const RootMove& r : searcher.rootMoves())
        a.moves.push_back({ r.move, r.score });
    return a;
}

} // namespace plota
