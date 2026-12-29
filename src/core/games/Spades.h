#pragma once

#include <QString>

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace plota {

// A standard 52-card deck. Cards are 0..51: suit * 13 + rank, rank 0 = two ... 12 = ace.
namespace cards {
enum Suit : int { kClubs = 0, kDiamonds = 1, kHearts = 2, kSpades = 3 };
constexpr int kDeckSize = 52;
constexpr int suitOf(int card) { return card / 13; }
constexpr int rankOf(int card) { return card % 13; }
constexpr int cardOf(int suit, int rank) { return suit * 13 + rank; }
constexpr uint64_t bit(int card) { return uint64_t(1) << card; }
constexpr uint64_t suitMask(int suit) { return uint64_t(0x1FFF) << (13 * suit); }
constexpr uint64_t kFullDeck = (uint64_t(1) << kDeckSize) - 1;
QString rankName(int rank);  // "2" ... "10", "J", "Q", "K", "A"
QChar suitSymbol(int suit);  // the Unicode suit sign
QString cardName(int card);  // e.g. "Q" + spade sign
} // namespace cards

struct SpadesRules {
    int targetScore = 500;
    bool allowNil = true;
    bool mercyRule = true; // a side at -200 or below loses
};

// Raw table state; also what the AI simulates (no allocations).
struct SpadesState {
    std::array<uint64_t, 4> hands {};
    std::array<int8_t, 4> bids { -1, -1, -1, -1 }; // -1 = not yet, 0 = nil
    std::array<int8_t, 4> tricks {};
    std::array<int8_t, 4> trick { -1, -1, -1, -1 }; // card each player put on the current trick
    int8_t leader = 0;
    int8_t turn = 0;
    int8_t trickSize = 0;
    int8_t tricksPlayed = 0;
    bool broken = false;   // a spade has been played this hand
    uint64_t played = 0;   // every card played this hand, including the current trick
};

struct SpadesHandSummary {
    std::array<int, 4> bids {};
    std::array<int, 4> tricks {};
    std::array<int, 2> contract {};       // combined non-nil bid of each team
    std::array<bool, 2> made {};          // contract reached
    std::array<int, 2> contractPoints {}; // +10 or -10 per bid trick
    std::array<int, 2> nilPoints {};      // +100 / -100 per nil bid
    std::array<int, 2> bags {};           // overtricks gained this hand (1 point each)
    std::array<int, 2> bagPenalty {};     // -100 for every 10 accumulated bags
    std::array<int, 2> total {};          // score change this hand
    std::array<int, 2> scoreAfter {};
    std::array<int, 2> bagsAfter {};
};

// Partnership Spades for four players. Player 0 is South, then West (1), North (2) and
// East (3) in clockwise order; South/North form team 0 and West/East team 1.
class Spades {
public:
    enum class Phase : uint8_t { Bidding, Playing, HandOver, GameOver };

    explicit Spades(const SpadesRules& rules = {}, uint64_t seed = 1);

    const SpadesRules& rules() const { return m_rules; }
    Phase phase() const { return m_phase; }
    int handNumber() const { return m_handNumber; }
    int dealer() const { return m_dealer; }
    int toAct() const; // player who must bid or play, -1 between hands
    const SpadesState& state() const { return m_s; }

    uint64_t hand(int player) const { return m_s.hands[size_t(player)]; }
    int cardsLeft(int player) const;
    int bid(int player) const { return m_s.bids[size_t(player)]; }
    int tricks(int player) const { return m_s.tricks[size_t(player)]; }
    int teamContract(int team) const; // sum of the non-nil bids placed so far
    int teamTricks(int team) const;
    int score(int team) const { return m_score[size_t(team)]; }
    int bags(int team) const { return m_bags[size_t(team)]; }
    bool spadesBroken() const { return m_s.broken; }
    int leader() const { return m_s.leader; }
    int trickSize() const { return m_s.trickSize; }
    int trickCard(int player) const { return m_s.trick[size_t(player)]; }
    int ledSuit() const;
    int tricksPlayed() const { return m_s.tricksPlayed; }
    uint64_t played() const { return m_s.played; }
    uint8_t voids(int player) const { return m_voids[size_t(player)]; }
    const std::array<int, 4>& lastTrick() const { return m_lastTrick; }
    int lastTrickWinner() const { return m_lastWinner; }
    int lastTrickLeader() const { return m_lastLeader; }
    const std::vector<SpadesHandSummary>& history() const { return m_history; }
    int winningTeam() const { return m_winner; }

    static int teamOf(int player) { return player & 1; }
    static int partnerOf(int player) { return player ^ 2; }
    static int nextPlayer(int player) { return (player + 1) & 3; }

    bool canBid(int value) const;
    bool placeBid(int value);
    uint64_t legalCards() const; // of toAct()
    bool isLegal(int card) const;
    bool playCard(int card);     // completes tricks and scores the hand automatically
    void nextHand();             // after HandOver

    // Replaces the deal (only before the first bid); used by tests and demos.
    bool setHands(const std::array<uint64_t, 4>& hands);

    static SpadesHandSummary scoreHand(const std::array<int, 4>& bids, const std::array<int, 4>& tricks,
                                       const std::array<int, 2>& scoreBefore, const std::array<int, 2>& bagsBefore);

    // AI for `player`; it only looks at that player's hand and public information.
    // Levels: 0 easy, 1 medium (rules of thumb), 2 hard (simulated deals), 3 expert and 4 master
    // (simulated bids as well, deals that fit the bids, and perfect play of the last tricks).
    static int chooseBid(const Spades& game, int player, int level, uint64_t seed);
    static int chooseCard(const Spades& game, int player, int level, uint64_t seed, const std::atomic<bool>* stop = nullptr);
    static double estimateTricks(uint64_t hand);

private:
    void startHand();
    void finishHand();

    SpadesRules m_rules;
    uint64_t m_seed;
    Phase m_phase = Phase::Bidding;
    int m_handNumber = 0;
    int m_dealer = 0;
    SpadesState m_s;
    std::array<int, 2> m_score {};
    std::array<int, 2> m_bags {};
    std::array<uint8_t, 4> m_voids {};
    std::array<uint64_t, 4> m_playedBy {}; // cards each player has shown this hand
    std::array<int, 4> m_lastTrick { -1, -1, -1, -1 };
    int m_lastWinner = -1;
    int m_lastLeader = -1;
    std::vector<SpadesHandSummary> m_history;
    int m_winner = -1;
};

} // namespace plota
