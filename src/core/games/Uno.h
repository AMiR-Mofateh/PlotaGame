#pragma once

#include <QJsonObject>

#include <array>
#include <cstdint>
#include <vector>

namespace plota::uno {

// UNO with the official rules (108 cards, 2-8 players here):
//  - match the colour, number or symbol of the top card, or play a Wild;
//  - Skip, Reverse (a Skip with two players), Draw Two, Wild, Wild Draw Four (only when you hold
//    nothing of the current colour);
//  - no playable card (or you choose not to play): draw one; a playable drawn card may be played;
//  - call UNO when you go down to one card, otherwise anyone may catch you: draw two;
//  - the round winner scores the cards left in the other hands (numbers at face value, action
//    cards 20, wilds 50); the first player to reach the target score wins.
// Optional house rule: stacking (+2 on +2, +4 on +2 or +4).

enum Color : int8_t { Red = 0, Yellow = 1, Green = 2, Blue = 3, NoColor = 4 };
enum Value : int8_t {
    Zero = 0, Nine = 9, Skip = 10, Reverse = 11, DrawTwo = 12, Wild = 13, WildDrawFour = 14
};
constexpr int kColors = 4;
constexpr int kDeckSize = 108;
constexpr int kMinPlayers = 2;
constexpr int kMaxPlayers = 8;
constexpr int kHandSize = 7;

struct Card {
    int8_t color = NoColor; // NoColor for wild cards
    int8_t value = Zero;

    bool isWild() const { return value >= Wild; }
    bool isAction() const { return value >= Skip; }
    bool isDraw() const { return value == DrawTwo || value == WildDrawFour; }
    int code() const { return int(color) * 16 + int(value); }
    static Card fromCode(int code);
    static bool validCode(int code);
    bool operator==(const Card& o) const { return color == o.color && value == o.value; }
    bool operator!=(const Card& o) const { return !(*this == o); }
};

int cardPoints(const Card& c);
std::vector<Card> standardDeck(); // the 108 cards in a fixed order

struct Rules {
    int targetScore = 500; // 0 = a single round
    bool stacking = false;
};

enum class Phase : uint8_t { Turn, Drawn, RoundOver, GameOver };

// What just happened, in order (for animations, sounds and the log).
struct Event {
    enum Type : uint8_t {
        Deal, StartCard, Play, Draw, Skip, Reverse, Penalty, UnoCall, Caught, Pass, Reshuffle, RoundOver, GameOver, Blocked
    };
    Type type = Play;
    int player = -1; // who acted
    int target = -1; // who was skipped / had to draw
    int count = 0;   // cards drawn
    Card card;       // card played (Play, StartCard)
    int color = NoColor;          // colour chosen for a wild
    std::vector<Card> drawn;      // the drawn cards - only in the drawing player's own view
};

// Everything one seat is allowed to know. Computer players and network clients only ever
// see this, never the other hands.
struct PlayerView {
    int seat = 0;
    int players = 2;
    Rules rules;
    Phase phase = Phase::Turn;
    int current = 0;
    int direction = 1;
    int dealer = 0;
    int round = 1;
    Card top;
    int activeColor = NoColor; // colour to match; NoColor after a Wild starting card
    int pendingDraw = 0;       // stacked penalty waiting for the current player
    int drawPile = 0;
    int discardCount = 0;
    int drawnIndex = -1;       // in phase Drawn: the card that may still be played
    int vulnerable = -1;       // a player with one card who forgot to call UNO
    int roundWinner = -1;
    int gameWinner = -1;
    std::vector<Card> hand;
    std::vector<int> handCounts;
    std::vector<int> scores;
    std::vector<int> roundPoints;
    std::vector<uint8_t> unoCalled;
    std::vector<uint8_t> lacks; // colours each player is known not to hold (bit mask)
    // How often each card (by code) lies in the discard pile. Everyone at the table can see this;
    // it is only used by the computer players and not sent over the network.
    std::array<uint8_t, 80> seen {};

    bool myTurn() const { return (phase == Phase::Turn || phase == Phase::Drawn) && current == seat; }
    bool canPlay(int handIndex) const;
    std::vector<int> playable() const;
    int nextPlayer(int steps = 1) const;
};

bool isPlayable(const Card& card, const Card& top, int activeColor, int pendingDraw, bool stacking,
                const std::vector<Card>& hand);
// The event as `seat` may see it: cards drawn by someone else are removed.
Event visibleTo(const Event& event, int seat);

class Game {
public:
    Game(int players, const Rules& rules, uint64_t seed, int firstDealer = 0);

    int players() const { return m_players; }
    const Rules& rules() const { return m_rules; }
    Phase phase() const { return m_phase; }
    int current() const { return m_current; }
    int direction() const { return m_direction; }
    int dealer() const { return m_dealer; }
    int round() const { return m_round; }
    Card top() const { return m_discard.back(); }
    int activeColor() const { return m_activeColor; }
    int pendingDraw() const { return m_pending; }
    int drawPileSize() const { return int(m_draw.size()); }
    int discardSize() const { return int(m_discard.size()); }
    const std::vector<Card>& hand(int p) const { return m_hands[size_t(p)]; }
    int handSize(int p) const { return int(m_hands[size_t(p)].size()); }
    int score(int p) const { return m_scores[size_t(p)]; }
    int vulnerable() const { return m_vulnerable; }
    bool unoCalled(int p) const { return m_uno[size_t(p)] != 0; }
    int roundWinner() const { return m_roundWinner; }
    int gameWinner() const { return m_gameWinner; }
    const std::vector<int>& roundPoints() const { return m_roundPoints; }
    int drawnIndex() const { return m_phase == Phase::Drawn ? handSize(m_current) - 1 : -1; }
    int totalCards() const; // conservation check (always 108)

    bool canPlay(int player, int handIndex) const;
    std::vector<int> playable(int player) const;
    PlayerView view(int seat) const;

    // Actions; each returns false (and changes nothing) when it is not allowed.
    bool play(int player, int handIndex, int chosenColor = NoColor, bool callUno = false);
    bool draw(int player);
    bool pass(int player);      // keep the card just drawn
    bool callUno(int player);   // late call by a player who forgot (before being caught)
    bool catchUno(int catcher, int target);
    bool nextRound();           // RoundOver -> deal the next round

    std::vector<Event> takeEvents();

    // Sets up an exact position (tests): hands, piles (back() is the top), turn and colour.
    void loadState(std::vector<std::vector<Card>> hands, std::vector<Card> drawPile, std::vector<Card> discard,
                   int current, int direction, int activeColor, int pending = 0);

private:
    void deal();
    int next(int steps = 1) const;
    int drawCards(int player, int count, std::vector<Card>* drawn = nullptr);
    void refill();
    void endRound(int winner, bool blocked = false);
    void push(Event e) { m_events.push_back(std::move(e)); }
    uint64_t random();
    void shuffle(std::vector<Card>& cards);

    int m_players;
    Rules m_rules;
    uint64_t m_rng;
    Phase m_phase = Phase::Turn;
    int m_current = 0;
    int m_direction = 1;
    int m_dealer = 0;
    int m_round = 0;
    int m_activeColor = NoColor;
    int m_pending = 0;
    int m_vulnerable = -1;
    int m_roundWinner = -1;
    int m_gameWinner = -1;
    int m_emptyDraws = 0; // consecutive turns where nobody could draw (blocked game guard)
    std::vector<Card> m_draw;
    std::vector<Card> m_discard;
    std::vector<std::vector<Card>> m_hands;
    std::vector<int> m_scores;
    std::vector<int> m_roundPoints;
    std::vector<uint8_t> m_uno;
    std::vector<uint8_t> m_lacks;
    std::vector<Event> m_events;
};

// Computer player. Decides from a PlayerView only.
struct Decision {
    enum Kind : uint8_t { Play, Draw, Pass } kind = Draw;
    int index = -1;
    int color = NoColor;
    bool callUno = false;
};
// Levels 0-2 use rules of thumb; 3 (expert) and 4 (master) also deal the unseen cards at random
// many times and play every option out. That takes a few dozen milliseconds: call it from a thread.
Decision decide(const PlayerView& view, int level, uint64_t seed);
constexpr int kThinkingLevel = 3; // from here on decide() simulates
// Chance that a computer player notices a missed UNO call and catches it.
double catchChance(int level);

// Network encoding.
QJsonObject viewToJson(const PlayerView& view);
bool viewFromJson(const QJsonObject& json, PlayerView& view);
QJsonObject eventToJson(const Event& event);
Event eventFromJson(const QJsonObject& json);
QJsonObject rulesToJson(const Rules& rules);
Rules rulesFromJson(const QJsonObject& json);

} // namespace plota::uno
