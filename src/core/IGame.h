#pragma once

#include "GameTypes.h"

#include <QString>

#include <atomic>
#include <memory>

namespace plota {

// Type-erased game interface used by the UI, the network server and replays.
// The concrete rules live in value types (see games/) that the AI searches
// without any heap allocation; GameAdapter<G> bridges them to this interface.
class IGame {
public:
    virtual ~IGame() = default;

    virtual GameKind kind() const = 0;
    virtual std::unique_ptr<IGame> clone() const = 0;

    virtual int toMove() const = 0;
    virtual void legalMoves(MoveList& out) const = 0;
    virtual void play(const Move& m) = 0;  // precondition: isLegal(m)
    virtual Status status() const = 0;
    virtual int winner() const = 0;        // 0 / 1 when status() == Win
    virtual QString endReason() const = 0; // machine readable key, e.g. "checkmate"
    virtual QString notation(const Move& m) const = 0; // human readable, call before play()
    virtual int score(int player) const { Q_UNUSED(player); return -1; } // discs, boxes, ...; -1 = n/a
    virtual uint64_t hash() const = 0;
    virtual Move think(const AiParams& params, const std::atomic<bool>* stop) const = 0;
    // Scores every legal move within about `timeMs` (hints, the coach and the game review).
    virtual Analysis analyze(int timeMs, const std::atomic<bool>* stop) const = 0;
    // Chance (0..1, a draw counts half) that the player to move wins, given a search score.
    virtual double winChance(int score) const = 0;
    virtual int plyCount() const = 0;

    bool isLegal(const Move& m) const;
    bool isOver() const { return status() != Status::Ongoing; }

    // Stable wire / save format: "from:to:flag".
    static QString encodeMove(const Move& m);
    // Parses and validates against the legal moves of the current position.
    bool decodeMove(const QString& text, Move& out) const;
};

// Logistic curve: `scale` is the score at which a player wins about 73% of the time.
double scoreToChance(int score, double scale);

template <class G>
class GameAdapter : public IGame {
public:
    GameAdapter() = default;
    explicit GameAdapter(const G& state) : s(state) {}

    GameKind kind() const override { return G::kKind; }
    std::unique_ptr<IGame> clone() const override { return std::make_unique<GameAdapter<G>>(*this); }
    int toMove() const override { return s.toMove(); }
    void legalMoves(MoveList& out) const override
    {
        out.clear();
        if (status() == Status::Ongoing)
            s.generate(out);
    }
    void play(const Move& m) override
    {
        s.play(m);
        ++m_ply;
    }
    Status status() const override { return s.status(); }
    int winner() const override { return s.winner(); }
    QString endReason() const override { return s.endReason(); }
    QString notation(const Move& m) const override { return s.notation(m); }
    int score(int player) const override { return s.score(player); }
    uint64_t hash() const override { return s.hash(); }
    Move think(const AiParams& params, const std::atomic<bool>* stop) const override
    {
        return G::think(s, params, stop);
    }
    Analysis analyze(int timeMs, const std::atomic<bool>* stop) const override { return G::analyze(s, timeMs, stop); }
    double winChance(int score) const override { return scoreToChance(score, G::kEvalScale); }
    int plyCount() const override { return m_ply; }

    const G& state() const { return s; }

protected:
    G s;
    int m_ply = 0;
};

// Access the concrete rules object behind an IGame (the caller knows the kind).
template <class G>
const G& stateOf(const IGame& game)
{
    Q_ASSERT(game.kind() == G::kKind);
    return static_cast<const GameAdapter<G>&>(game).state();
}

std::unique_ptr<IGame> createGame(GameKind kind);

} // namespace plota
