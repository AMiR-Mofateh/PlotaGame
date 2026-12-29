#include "Uno.h"

#include <QJsonArray>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace plota::uno {

namespace {

uint64_t splitmix(uint64_t& state)
{
    uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

int wrap(int value, int n)
{
    return ((value % n) + n) % n;
}

} // namespace

// --- cards ------------------------------------------------------------------------------------

Card Card::fromCode(int code)
{
    Card c;
    c.color = int8_t(code / 16);
    c.value = int8_t(code % 16);
    return c;
}

bool Card::validCode(int code)
{
    if (code < 0)
        return false;
    const int color = code / 16;
    const int value = code % 16;
    if (value > WildDrawFour)
        return false;
    if (value >= Wild)
        return color == NoColor;
    return color >= Red && color <= Blue;
}

int cardPoints(const Card& c)
{
    if (c.isWild())
        return 50;
    if (c.isAction())
        return 20;
    return c.value;
}

std::vector<Card> standardDeck()
{
    std::vector<Card> deck;
    deck.reserve(kDeckSize);
    for (int color = 0; color < kColors; ++color) {
        deck.push_back({ int8_t(color), Zero });
        for (int value = 1; value <= DrawTwo; ++value)
            for (int copy = 0; copy < 2; ++copy)
                deck.push_back({ int8_t(color), int8_t(value) });
    }
    for (int copy = 0; copy < 4; ++copy) {
        deck.push_back({ NoColor, Wild });
        deck.push_back({ NoColor, WildDrawFour });
    }
    return deck;
}

bool isPlayable(const Card& card, const Card& top, int activeColor, int pendingDraw, bool stacking,
                const std::vector<Card>& hand)
{
    if (pendingDraw > 0) {
        // A penalty is waiting: only a stacking card avoids it (house rule).
        if (!stacking)
            return false;
        if (card.value == WildDrawFour)
            return true;
        return card.value == DrawTwo && top.value == DrawTwo;
    }
    if (card.value == Wild)
        return true;
    if (card.value == WildDrawFour) {
        // Only legal when you hold nothing of the colour in play.
        if (activeColor == NoColor)
            return true;
        for (const Card& c : hand)
            if (!c.isWild() && c.color == activeColor)
                return false;
        return true;
    }
    if (activeColor == NoColor || card.color == activeColor)
        return true;
    return !top.isWild() && card.value == top.value;
}

// --- player view --------------------------------------------------------------------------------

bool PlayerView::canPlay(int handIndex) const
{
    if (!myTurn() || handIndex < 0 || handIndex >= int(hand.size()))
        return false;
    if (phase == Phase::Drawn && handIndex != drawnIndex)
        return false;
    return isPlayable(hand[size_t(handIndex)], top, activeColor, pendingDraw, rules.stacking, hand);
}

std::vector<int> PlayerView::playable() const
{
    std::vector<int> out;
    for (int i = 0; i < int(hand.size()); ++i)
        if (canPlay(i))
            out.push_back(i);
    return out;
}

int PlayerView::nextPlayer(int steps) const
{
    return wrap(current + direction * steps, std::max(1, players));
}

// --- game ---------------------------------------------------------------------------------------

Game::Game(int players, const Rules& rules, uint64_t seed, int firstDealer)
    : m_players(std::clamp(players, kMinPlayers, kMaxPlayers))
    , m_rules(rules)
    , m_rng(seed ^ 0x5DEECE66DA3B2C1Full)
{
    m_dealer = wrap(firstDealer, m_players);
    m_hands.resize(size_t(m_players));
    m_scores.assign(size_t(m_players), 0);
    m_roundPoints.assign(size_t(m_players), 0);
    m_uno.assign(size_t(m_players), 0);
    m_lacks.assign(size_t(m_players), 0);
    deal();
}

uint64_t Game::random()
{
    return splitmix(m_rng);
}

void Game::shuffle(std::vector<Card>& cards)
{
    for (size_t i = cards.size(); i > 1; --i)
        std::swap(cards[i - 1], cards[size_t(random() % i)]);
}

int Game::next(int steps) const
{
    return wrap(m_current + m_direction * steps, m_players);
}

int Game::totalCards() const
{
    size_t n = m_draw.size() + m_discard.size();
    for (const auto& h : m_hands)
        n += h.size();
    return int(n);
}

void Game::deal()
{
    ++m_round;
    m_draw = standardDeck();
    shuffle(m_draw);
    m_discard.clear();
    for (auto& h : m_hands)
        h.clear();
    std::fill(m_uno.begin(), m_uno.end(), 0);
    std::fill(m_lacks.begin(), m_lacks.end(), 0);
    std::fill(m_roundPoints.begin(), m_roundPoints.end(), 0);
    m_direction = 1;
    m_pending = 0;
    m_vulnerable = -1;
    m_roundWinner = -1;
    m_emptyDraws = 0;
    for (int k = 0; k < kHandSize; ++k) {
        for (int i = 1; i <= m_players; ++i) {
            auto& h = m_hands[size_t(wrap(m_dealer + i, m_players))];
            h.push_back(m_draw.back());
            m_draw.pop_back();
        }
    }
    Event dealt;
    dealt.type = Event::Deal;
    dealt.player = m_dealer;
    dealt.count = kHandSize;
    push(dealt);

    // Turn up the first card; a Wild Draw Four goes back into the deck.
    for (;;) {
        const Card c = m_draw.back();
        m_draw.pop_back();
        if (c.value != WildDrawFour) {
            m_discard.push_back(c);
            break;
        }
        m_draw.insert(m_draw.begin() + std::ptrdiff_t(random() % (m_draw.size() + 1)), c);
    }
    const Card start = top();
    m_activeColor = start.isWild() ? int(NoColor) : int(start.color);
    Event shown;
    shown.type = Event::StartCard;
    shown.player = m_dealer;
    shown.card = start;
    shown.color = m_activeColor;
    push(shown);

    m_phase = Phase::Turn;
    const int first = wrap(m_dealer + 1, m_players);
    m_current = first;
    switch (start.value) {
    case Skip: {
        Event e;
        e.type = Event::Skip;
        e.target = first;
        push(e);
        m_current = wrap(first + 1, m_players);
        break;
    }
    case Reverse: {
        // The dealer starts and play goes the other way (with two players: the first is skipped).
        Event e;
        e.type = m_players == 2 ? Event::Skip : Event::Reverse;
        e.target = first;
        push(e);
        if (m_players > 2)
            m_direction = -1;
        m_current = m_dealer;
        break;
    }
    case DrawTwo: {
        Event e;
        e.type = Event::Penalty;
        e.target = first;
        e.count = drawCards(first, 2, &e.drawn);
        push(e);
        m_current = wrap(first + 1, m_players);
        break;
    }
    default:
        break;
    }
}

void Game::refill()
{
    if (m_discard.size() <= 1)
        return;
    const Card keep = m_discard.back();
    m_discard.pop_back();
    m_draw.insert(m_draw.end(), m_discard.begin(), m_discard.end());
    m_discard.assign(1, keep);
    shuffle(m_draw);
    Event e;
    e.type = Event::Reshuffle;
    e.count = int(m_draw.size());
    push(e);
}

int Game::drawCards(int player, int count, std::vector<Card>* drawn)
{
    auto& h = m_hands[size_t(player)];
    int got = 0;
    for (int k = 0; k < count; ++k) {
        if (m_draw.empty())
            refill();
        if (m_draw.empty())
            break;
        h.push_back(m_draw.back());
        if (drawn)
            drawn->push_back(m_draw.back());
        m_draw.pop_back();
        ++got;
    }
    if (h.size() > 1) {
        m_uno[size_t(player)] = 0;
        if (m_vulnerable == player)
            m_vulnerable = -1;
    }
    return got;
}

bool Game::canPlay(int player, int handIndex) const
{
    if ((m_phase != Phase::Turn && m_phase != Phase::Drawn) || player != m_current)
        return false;
    const auto& h = m_hands[size_t(player)];
    if (handIndex < 0 || handIndex >= int(h.size()))
        return false;
    if (m_phase == Phase::Drawn && handIndex != drawnIndex())
        return false;
    return isPlayable(h[size_t(handIndex)], top(), m_activeColor, m_pending, m_rules.stacking, h);
}

std::vector<int> Game::playable(int player) const
{
    std::vector<int> out;
    for (int i = 0; i < handSize(player); ++i)
        if (canPlay(player, i))
            out.push_back(i);
    return out;
}

bool Game::play(int player, int handIndex, int chosenColor, bool callUno)
{
    if (!canPlay(player, handIndex))
        return false;
    auto& h = m_hands[size_t(player)];
    const Card card = h[size_t(handIndex)];
    if (card.isWild() && (chosenColor < Red || chosenColor > Blue))
        return false;
    // Another player acting closes the window to catch a missed UNO call.
    if (m_vulnerable >= 0 && m_vulnerable != player)
        m_vulnerable = -1;
    h.erase(h.begin() + handIndex);
    m_discard.push_back(card);
    m_activeColor = card.isWild() ? chosenColor : card.color;
    m_phase = Phase::Turn;
    m_emptyDraws = 0;
    if (!card.isWild())
        m_lacks[size_t(player)] &= uint8_t(~(1 << card.color));
    Event played;
    played.type = Event::Play;
    played.player = player;
    played.card = card;
    played.color = m_activeColor;
    push(played);

    if (h.size() == 1) {
        if (callUno) {
            m_uno[size_t(player)] = 1;
            Event e;
            e.type = Event::UnoCall;
            e.player = player;
            push(e);
        } else {
            m_uno[size_t(player)] = 0;
            m_vulnerable = player;
        }
    }
    const bool out = h.empty();

    switch (card.value) {
    case Skip: {
        Event e;
        e.type = Event::Skip;
        e.player = player;
        e.target = next(1);
        push(e);
        m_current = next(2);
        break;
    }
    case Reverse:
        if (m_players == 2) {
            Event e;
            e.type = Event::Skip;
            e.player = player;
            e.target = next(1);
            push(e);
            m_current = next(2);
        } else {
            m_direction = -m_direction;
            Event e;
            e.type = Event::Reverse;
            e.player = player;
            e.count = m_direction;
            push(e);
            m_current = next(1);
        }
        break;
    case DrawTwo:
    case WildDrawFour: {
        const int amount = card.value == DrawTwo ? 2 : 4;
        if (m_rules.stacking && !out) {
            m_pending += amount; // the next player may stack or take them all
            m_current = next(1);
        } else {
            const int victim = next(1);
            const int total = m_pending + amount;
            m_pending = 0;
            Event e;
            e.type = Event::Penalty;
            e.player = player;
            e.target = victim;
            e.count = drawCards(victim, total, &e.drawn);
            m_lacks[size_t(victim)] = 0;
            push(e);
            m_current = next(2);
        }
        break;
    }
    default:
        m_current = next(1);
        break;
    }
    if (out)
        endRound(player);
    return true;
}

bool Game::draw(int player)
{
    if (m_phase != Phase::Turn || player != m_current)
        return false;
    if (m_vulnerable >= 0 && m_vulnerable != player)
        m_vulnerable = -1;
    if (m_pending > 0) {
        Event e;
        e.type = Event::Penalty;
        e.target = player;
        e.count = drawCards(player, m_pending, &e.drawn);
        m_pending = 0;
        m_lacks[size_t(player)] = 0;
        push(e);
        m_current = next(1);
        return true;
    }
    if (m_activeColor != NoColor)
        m_lacks[size_t(player)] |= uint8_t(1 << m_activeColor);
    Event e;
    e.type = Event::Draw;
    e.player = player;
    e.target = player;
    e.count = drawCards(player, 1, &e.drawn);
    push(e);
    if (e.count == 0) {
        // Nothing left to draw. If nobody can play or draw for a whole round the game is blocked.
        if (++m_emptyDraws >= m_players) {
            int best = 0;
            int bestPoints = 1 << 30;
            for (int p = 0; p < m_players; ++p) {
                int points = 0;
                for (const Card& c : m_hands[size_t(p)])
                    points += cardPoints(c);
                if (points < bestPoints) {
                    bestPoints = points;
                    best = p;
                }
            }
            endRound(best, true);
            return true;
        }
        m_current = next(1);
        return true;
    }
    m_emptyDraws = 0;
    // A playable drawn card may still be played (and only that card); otherwise the turn ends.
    m_phase = Phase::Drawn;
    if (!canPlay(player, handSize(player) - 1)) {
        m_phase = Phase::Turn;
        m_current = next(1);
    }
    return true;
}

bool Game::pass(int player)
{
    if (m_phase != Phase::Drawn || player != m_current)
        return false;
    m_phase = Phase::Turn;
    Event e;
    e.type = Event::Pass;
    e.player = player;
    push(e);
    m_current = next(1);
    return true;
}

bool Game::callUno(int player)
{
    if (player < 0 || player != m_vulnerable)
        return false;
    m_vulnerable = -1;
    m_uno[size_t(player)] = 1;
    Event e;
    e.type = Event::UnoCall;
    e.player = player;
    push(e);
    return true;
}

bool Game::catchUno(int catcher, int target)
{
    if (target < 0 || target != m_vulnerable || catcher == target || catcher < 0 || catcher >= m_players)
        return false;
    if (m_phase != Phase::Turn && m_phase != Phase::Drawn)
        return false;
    m_vulnerable = -1;
    Event e;
    e.type = Event::Caught;
    e.player = catcher;
    e.target = target;
    e.count = drawCards(target, 2, &e.drawn);
    m_lacks[size_t(target)] = 0;
    push(e);
    return true;
}

void Game::endRound(int winner, bool blocked)
{
    if (blocked) {
        Event e;
        e.type = Event::Blocked;
        e.player = winner;
        push(e);
    }
    int total = 0;
    for (int p = 0; p < m_players; ++p)
        if (p != winner)
            for (const Card& c : m_hands[size_t(p)])
                total += cardPoints(c);
    std::fill(m_roundPoints.begin(), m_roundPoints.end(), 0);
    m_roundPoints[size_t(winner)] = total;
    m_scores[size_t(winner)] += total;
    m_roundWinner = winner;
    m_vulnerable = -1;
    m_pending = 0;
    Event e;
    e.type = Event::RoundOver;
    e.player = winner;
    e.count = total;
    push(e);
    if (m_rules.targetScore <= 0 || m_scores[size_t(winner)] >= m_rules.targetScore) {
        m_phase = Phase::GameOver;
        m_gameWinner = winner;
        Event over;
        over.type = Event::GameOver;
        over.player = winner;
        push(over);
    } else {
        m_phase = Phase::RoundOver;
    }
}

bool Game::nextRound()
{
    if (m_phase != Phase::RoundOver)
        return false;
    m_dealer = wrap(m_dealer + 1, m_players);
    deal();
    return true;
}

void Game::loadState(std::vector<std::vector<Card>> hands, std::vector<Card> drawPile, std::vector<Card> discard,
                     int current, int direction, int activeColor, int pending)
{
    hands.resize(size_t(m_players));
    m_hands = std::move(hands);
    m_draw = std::move(drawPile);
    m_discard = std::move(discard);
    if (m_discard.empty())
        m_discard.push_back({ Red, Zero });
    m_current = wrap(current, m_players);
    m_direction = direction < 0 ? -1 : 1;
    m_activeColor = activeColor;
    m_pending = pending;
    m_phase = Phase::Turn;
    m_vulnerable = -1;
    m_roundWinner = -1;
    m_emptyDraws = 0;
    std::fill(m_uno.begin(), m_uno.end(), 0);
    std::fill(m_lacks.begin(), m_lacks.end(), 0);
    m_events.clear();
}

std::vector<Event> Game::takeEvents()
{
    std::vector<Event> out;
    out.swap(m_events);
    return out;
}

PlayerView Game::view(int seat) const
{
    PlayerView v;
    v.seat = seat;
    v.players = m_players;
    v.rules = m_rules;
    v.phase = m_phase;
    v.current = m_current;
    v.direction = m_direction;
    v.dealer = m_dealer;
    v.round = m_round;
    v.top = top();
    v.activeColor = m_activeColor;
    v.pendingDraw = m_pending;
    v.drawPile = int(m_draw.size());
    v.discardCount = int(m_discard.size());
    v.drawnIndex = seat == m_current ? drawnIndex() : -1;
    v.vulnerable = m_vulnerable;
    v.roundWinner = m_roundWinner;
    v.gameWinner = m_gameWinner;
    if (seat >= 0 && seat < m_players)
        v.hand = m_hands[size_t(seat)];
    v.handCounts.reserve(size_t(m_players));
    for (const auto& h : m_hands)
        v.handCounts.push_back(int(h.size()));
    v.scores = m_scores;
    v.roundPoints = m_roundPoints;
    v.unoCalled = m_uno;
    v.lacks = m_lacks;
    for (const Card& c : m_discard)
        ++v.seen[size_t(c.code())];
    return v;
}

// --- computer player --------------------------------------------------------------------------------

namespace {

struct Random {
    uint64_t state;
    double next() { return double(splitmix(state) >> 11) * (1.0 / 9007199254740992.0); }
};

int bestColor(const PlayerView& v, int skipIndex, int level, Random& rng)
{
    std::array<double, kColors> weight {};
    bool any = false;
    for (int i = 0; i < int(v.hand.size()); ++i) {
        const Card& c = v.hand[size_t(i)];
        if (i == skipIndex || c.isWild())
            continue;
        weight[size_t(c.color)] += 1.0 + cardPoints(c) / 40.0;
        any = true;
    }
    const int nextP = v.nextPlayer(1);
    if (level >= 2 && nextP < int(v.lacks.size())) {
        for (int color = 0; color < kColors; ++color)
            if (v.lacks[size_t(nextP)] & (1 << color))
                weight[size_t(color)] += any ? (weight[size_t(color)] > 0 ? 1.5 : 0.4) : 1.0;
    }
    if (level == 0 || (!any && level < 2))
        return int(rng.next() * kColors) % kColors;
    int best = int(rng.next() * kColors) % kColors;
    for (int color = 0; color < kColors; ++color)
        if (weight[size_t(color)] > weight[size_t(best)] + 1e-9)
            best = color;
    return best;
}

double rateCard(const PlayerView& v, int index, int level, int optionCount, Random& rng)
{
    const Card c = v.hand[size_t(index)];
    const int n = v.players;
    const int nextP = v.nextPlayer(1);
    const int prevP = v.nextPlayer(-1);
    const int nextCount = v.handCounts[size_t(nextP)];
    if (level == 0)
        return rng.next() * 10.0 - (c.isWild() ? 4.0 : 0.0);

    std::array<int, kColors> colorCount {};
    for (int j = 0; j < int(v.hand.size()); ++j)
        if (j != index && !v.hand[size_t(j)].isWild())
            ++colorCount[size_t(v.hand[size_t(j)].color)];

    double s = cardPoints(c) * 0.08; // shed points while it is cheap
    if (c.isWild()) {
        if (optionCount > 1)
            s -= 6.0; // keep wild cards for when they are needed
        if (c.value == WildDrawFour)
            s += nextCount <= 2 ? 14.0 : 1.0;
        if (v.hand.size() <= 3)
            s += 7.0;
    } else {
        s += colorCount[size_t(c.color)] * 1.2; // stay in a colour we hold
        if (c.value == Skip || c.value == Reverse)
            s += nextCount <= 2 ? 9.0 : 1.5;
        if (c.value == DrawTwo)
            s += nextCount <= 2 ? 11.0 : 2.5;
        if (c.isAction() && n == 2)
            s += 3.0; // another turn heads-up
    }
    if (level >= 2) {
        const int resulting = c.isWild() ? -1 : c.color;
        if (resulting >= 0 && nextP < int(v.lacks.size()) && (v.lacks[size_t(nextP)] & (1 << resulting)))
            s += 5.0;
        if (nextCount == 1 && (c.isDraw() || c.value == Skip || (c.value == Reverse && n == 2)))
            s += 12.0;
    }
    if (level >= 3 && n > 2 && c.value == Reverse) {
        // Reversing hands the turn to the previous player: avoid it if they are about to win.
        if (v.handCounts[size_t(prevP)] <= 2)
            s -= 9.0;
        else if (nextCount <= 2)
            s += 3.0;
    }
    return s + rng.next() * 0.5;
}

double unoCallChance(int level)
{
    static constexpr double kChance[5] = { 0.7, 0.92, 1.0, 1.0, 1.0 };
    return kChance[std::clamp(level, 0, 4)];
}

// ---------------------------------------------------------------- simulation

// A light copy of the round for playing it out quickly: card codes in plain arrays.
struct FastRound {
    static constexpr int kMaxHand = 96;
    int players = 2;
    int current = 0;
    int direction = 1;
    int color = NoColor;
    int topValue = Zero;
    int pending = 0;
    bool stacking = false;
    std::array<std::array<uint8_t, kMaxHand>, kMaxPlayers> hand {};
    std::array<int, kMaxPlayers> count {};
    std::array<uint8_t, kDeckSize> pile {};
    int pileCount = 0;

    static int colorOf(uint8_t code) { return code >> 4; }
    static int valueOf(uint8_t code) { return code & 15; }

    int neighbour(int from, int steps) const { return ((from + direction * steps) % players + players) % players; }

    bool playable(int p, uint8_t code) const
    {
        const int value = valueOf(code);
        if (pending > 0) {
            if (!stacking)
                return false;
            return value == WildDrawFour || (value == DrawTwo && topValue == DrawTwo);
        }
        if (value == Wild)
            return true;
        if (value == WildDrawFour) {
            if (color == NoColor)
                return true;
            for (int i = 0; i < count[size_t(p)]; ++i)
                if (colorOf(hand[size_t(p)][size_t(i)]) == color)
                    return false;
            return true;
        }
        return color == NoColor || colorOf(code) == color || value == topValue;
    }

    void draw(int p, int n)
    {
        for (; n > 0 && pileCount > 0 && count[size_t(p)] < kMaxHand; --n)
            hand[size_t(p)][size_t(count[size_t(p)]++)] = pile[size_t(--pileCount)];
    }

    // Colour a player with this hand would rather continue in.
    int favourite(int p) const
    {
        int n[5] = {};
        for (int i = 0; i < count[size_t(p)]; ++i)
            ++n[std::min(4, colorOf(hand[size_t(p)][size_t(i)]))];
        int best = 0;
        for (int c = 1; c < kColors; ++c)
            if (n[c] > n[best])
                best = c;
        return best;
    }

    // Puts a card down and applies its effect; the turn moves on.
    void put(int p, int index, int chosen)
    {
        const uint8_t code = hand[size_t(p)][size_t(index)];
        hand[size_t(p)][size_t(index)] = hand[size_t(p)][size_t(--count[size_t(p)])];
        const int value = valueOf(code);
        topValue = value;
        color = value >= Wild ? chosen : colorOf(code);
        int steps = 1;
        if (value == Skip) {
            steps = 2;
        } else if (value == Reverse) {
            direction = -direction;
            steps = players == 2 ? 2 : 1;
        } else if (value == DrawTwo || value == WildDrawFour) {
            const int amount = value == DrawTwo ? 2 : 4;
            if (stacking) {
                pending += amount;
            } else {
                draw(neighbour(p, 1), amount);
                steps = 2;
            }
        }
        current = neighbour(p, steps);
    }

    // One ordinary turn by habit. Returns true when the player went out.
    bool turn(Random& rng)
    {
        const int p = current;
        int best = -1;
        double bestScore = -1e9;
        const int next = neighbour(p, 1);
        const bool danger = count[size_t(next)] <= 2;
        for (int pass = 0; pass < 2 && best < 0; ++pass) {
            const int from = pass == 0 ? 0 : count[size_t(p)] - 1;
            for (int i = from; i < count[size_t(p)]; ++i) {
                const uint8_t code = hand[size_t(p)][size_t(i)];
                if (!playable(p, code))
                    continue;
                const int value = valueOf(code);
                double score = rng.next() * 2.0;
                if (value >= Wild) {
                    score += value == WildDrawFour && danger ? 14.0 : -4.0;
                    if (count[size_t(p)] <= 3)
                        score += 7.0;
                } else {
                    int same = 0;
                    for (int j = 0; j < count[size_t(p)]; ++j)
                        same += colorOf(hand[size_t(p)][size_t(j)]) == colorOf(code) ? 1 : 0;
                    score += same * 1.2 + (value >= Skip ? 1.6 + (danger ? 9.0 : 0.0) : value * 0.08);
                }
                if (score > bestScore) {
                    bestScore = score;
                    best = i;
                }
            }
            if (best >= 0)
                break;
            if (pass == 0) {
                if (pending > 0) {
                    draw(p, pending);
                    pending = 0;
                    current = next;
                    return false;
                }
                if (pileCount == 0)
                    break;
                draw(p, 1);
            }
        }
        if (best < 0) {
            current = next;
            return false;
        }
        put(p, best, favourite(p));
        return count[size_t(p)] == 0;
    }

    int points(int p) const
    {
        int sum = 0;
        for (int i = 0; i < count[size_t(p)]; ++i) {
            const int value = valueOf(hand[size_t(p)][size_t(i)]);
            sum += value >= Wild ? 50 : (value >= Skip ? 20 : value);
        }
        return sum;
    }
};

// Deals the cards nobody has shown yet to the other players and the draw pile.
bool dealUnseen(const PlayerView& v, FastRound& r, Random& rng)
{
    std::array<int, 80> left {};
    for (const Card& c : standardDeck())
        ++left[size_t(c.code())];
    for (const Card& c : v.hand)
        --left[size_t(c.code())];
    bool haveDiscards = false;
    for (size_t i = 0; i < left.size(); ++i) {
        left[i] -= v.seen[i];
        haveDiscards |= v.seen[i] > 0;
    }
    if (!haveDiscards)
        --left[size_t(v.top.code())];
    std::array<uint8_t, kDeckSize> pool {};
    int n = 0;
    for (size_t i = 0; i < left.size(); ++i)
        for (int k = 0; k < left[i] && n < kDeckSize; ++k)
            pool[size_t(n++)] = uint8_t(i);
    for (int i = n - 1; i > 0; --i)
        std::swap(pool[size_t(i)], pool[size_t(rng.next() * (i + 1))]);

    r = FastRound();
    r.players = v.players;
    r.current = v.current;
    r.direction = v.direction;
    r.color = v.activeColor;
    r.topValue = v.top.value;
    r.pending = v.pendingDraw;
    r.stacking = v.rules.stacking;
    for (const Card& c : v.hand)
        r.hand[size_t(v.seat)][size_t(r.count[size_t(v.seat)]++)] = uint8_t(c.code());
    for (int p = 0; p < v.players; ++p) {
        if (p == v.seat)
            continue;
        const int lacks = p < int(v.lacks.size()) ? v.lacks[size_t(p)] : 0;
        for (int need = v.handCounts[size_t(p)]; need > 0; --need) {
            if (n == 0)
                return false;
            // Skip over colours this player is known not to hold.
            int pick = n - 1;
            while (pick > 0 && FastRound::colorOf(pool[size_t(pick)]) < kColors && ((lacks >> FastRound::colorOf(pool[size_t(pick)])) & 1))
                --pick;
            r.hand[size_t(p)][size_t(r.count[size_t(p)]++)] = pool[size_t(pick)];
            pool[size_t(pick)] = pool[size_t(--n)];
        }
    }
    r.pileCount = n;
    std::copy(pool.begin(), pool.begin() + n, r.pile.begin());
    return true;
}

Decision simulate(const PlayerView& v, int worlds, uint64_t seed, const std::vector<int>& options, const Decision& habit)
{
    struct Option {
        Decision decision;
        double total = 0.0;
    };
    std::vector<Option> list;
    auto add = [&](Decision::Kind kind, int index, int color) {
        Decision d;
        d.kind = kind;
        d.index = index;
        d.color = color;
        list.push_back({ d, 0.0 });
    };
    std::array<bool, 80> known {};
    bool onlyWild = true;
    for (int i : options) {
        const Card c = v.hand[size_t(i)];
        if (known[size_t(c.code())])
            continue;
        known[size_t(c.code())] = true;
        onlyWild &= c.isWild();
        if (c.isWild()) {
            std::array<int, kColors> n {};
            for (const Card& h : v.hand)
                if (!h.isWild())
                    ++n[size_t(h.color)];
            for (int color = 0; color < kColors; ++color)
                if (n[size_t(color)] > 0 || int(v.hand.size()) <= 2 || color == habit.color)
                    add(Decision::Play, i, color);
        } else {
            add(Decision::Play, i, NoColor);
        }
    }
    if (v.phase == Phase::Drawn)
        add(Decision::Pass, -1, NoColor);
    else if (onlyWild || v.pendingDraw > 0)
        add(Decision::Draw, -1, NoColor); // keeping a strong card for later can be better
    if (list.size() <= 1)
        return habit;

    Random deal { seed ^ 0xD1B54A32D192ED03ull };
    for (int w = 0; w < worlds; ++w) {
        FastRound base;
        if (!dealUnseen(v, base, deal))
            return habit;
        const uint64_t playSeed = splitmix(deal.state);
        for (Option& o : list) {
            FastRound r = base;
            Random rng { playSeed };
            bool out = false;
            const int me = v.seat;
            if (o.decision.kind == Decision::Play) {
                const uint8_t code = uint8_t(v.hand[size_t(o.decision.index)].code());
                int index = 0;
                while (index < r.count[size_t(me)] && r.hand[size_t(me)][size_t(index)] != code)
                    ++index;
                r.put(me, index, o.decision.color == NoColor ? r.favourite(me) : o.decision.color);
                out = r.count[size_t(me)] == 0;
            } else if (o.decision.kind == Decision::Pass) {
                r.current = r.neighbour(me, 1);
            } else if (r.pending > 0) {
                r.draw(me, r.pending);
                r.pending = 0;
                r.current = r.neighbour(me, 1);
            } else {
                r.draw(me, 1);
                const int last = r.count[size_t(me)] - 1;
                const uint8_t code = r.hand[size_t(me)][size_t(last)];
                if (r.playable(me, code) && FastRound::valueOf(code) < Wild)
                    r.put(me, last, NoColor);
                else
                    r.current = r.neighbour(me, 1);
            }
            int winner = out ? me : -1;
            for (int t = 0; t < 250 && winner < 0; ++t) {
                const int p = r.current;
                if (r.turn(rng))
                    winner = p;
            }
            if (winner == me) {
                int points = 0;
                for (int p = 0; p < r.players; ++p)
                    points += r.points(p);
                o.total += 100.0 + 0.4 * points;
            } else {
                o.total -= 0.3 * r.points(me);
            }
        }
    }
    const Option* best = &list.front();
    for (const Option& o : list)
        if (o.total > best->total + 1e-9)
            best = &o;
    return best->decision;
}

} // namespace

double catchChance(int level)
{
    static constexpr double kChance[5] = { 0.25, 0.55, 0.8, 0.95, 1.0 };
    return kChance[std::clamp(level, 0, 4)];
}

Decision decide(const PlayerView& v, int level, uint64_t seed)
{
    level = std::clamp(level, 0, 4);
    Random rng { seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull };
    Decision d;
    if (!v.myTurn())
        return d;
    const std::vector<int> options = v.playable();
    if (v.phase == Phase::Drawn) {
        if (options.empty() || (level == 0 && rng.next() < 0.2)) {
            d.kind = Decision::Pass;
            return d;
        }
        d.kind = Decision::Play;
        d.index = v.drawnIndex;
    } else {
        if (options.empty()) {
            d.kind = Decision::Draw;
            return d;
        }
        double best = -1e9;
        for (int index : options) {
            const double score = rateCard(v, index, level, int(options.size()), rng);
            if (score > best) {
                best = score;
                d.index = index;
            }
        }
        d.kind = Decision::Play;
    }
    if (v.hand[size_t(d.index)].isWild())
        d.color = bestColor(v, d.index, level, rng);
    if (level >= kThinkingLevel)
        d = simulate(v, level == 3 ? 300 : 2500, seed, options, d);
    if (d.kind == Decision::Play && v.hand.size() == 2)
        d.callUno = rng.next() < unoCallChance(level);
    return d;
}

Event visibleTo(const Event& e, int seat)
{
    const int drawer = e.type == Event::Draw ? e.player : e.target;
    if (e.drawn.empty() || drawer == seat)
        return e;
    Event hidden = e;
    hidden.drawn.clear();
    return hidden;
}

// --- JSON -------------------------------------------------------------------------------------------

namespace {

QJsonArray cardsToJson(const std::vector<Card>& cards)
{
    QJsonArray a;
    for (const Card& c : cards)
        a.append(c.code());
    return a;
}

bool cardsFromJson(const QJsonValue& value, std::vector<Card>& out, int limit = kDeckSize)
{
    const QJsonArray a = value.toArray();
    if (a.size() > limit)
        return false;
    out.clear();
    for (const QJsonValue& v : a) {
        const int code = v.toInt(-1);
        if (!Card::validCode(code))
            return false;
        out.push_back(Card::fromCode(code));
    }
    return true;
}

template <typename T>
QJsonArray intsToJson(const std::vector<T>& values)
{
    QJsonArray a;
    for (T v : values)
        a.append(int(v));
    return a;
}

template <typename T>
bool intsFromJson(const QJsonValue& value, std::vector<T>& out, int expected)
{
    const QJsonArray a = value.toArray();
    if (a.size() != expected)
        return false;
    out.clear();
    for (const QJsonValue& v : a)
        out.push_back(T(v.toInt()));
    return true;
}

} // namespace

QJsonObject rulesToJson(const Rules& rules)
{
    return QJsonObject { { QStringLiteral("target"), rules.targetScore }, { QStringLiteral("stack"), rules.stacking } };
}

Rules rulesFromJson(const QJsonObject& json)
{
    Rules r;
    const int target = json.value(QStringLiteral("target")).toInt(500);
    r.targetScore = target <= 0 ? 0 : std::clamp(target, 50, 2000);
    r.stacking = json.value(QStringLiteral("stack")).toBool(false);
    return r;
}

QJsonObject viewToJson(const PlayerView& v)
{
    return QJsonObject {
        { QStringLiteral("seat"), v.seat },
        { QStringLiteral("n"), v.players },
        { QStringLiteral("rules"), rulesToJson(v.rules) },
        { QStringLiteral("phase"), int(v.phase) },
        { QStringLiteral("cur"), v.current },
        { QStringLiteral("dir"), v.direction },
        { QStringLiteral("dealer"), v.dealer },
        { QStringLiteral("round"), v.round },
        { QStringLiteral("top"), v.top.code() },
        { QStringLiteral("color"), v.activeColor },
        { QStringLiteral("pending"), v.pendingDraw },
        { QStringLiteral("pile"), v.drawPile },
        { QStringLiteral("discard"), v.discardCount },
        { QStringLiteral("drawn"), v.drawnIndex },
        { QStringLiteral("vuln"), v.vulnerable },
        { QStringLiteral("rwin"), v.roundWinner },
        { QStringLiteral("gwin"), v.gameWinner },
        { QStringLiteral("hand"), cardsToJson(v.hand) },
        { QStringLiteral("counts"), intsToJson(v.handCounts) },
        { QStringLiteral("scores"), intsToJson(v.scores) },
        { QStringLiteral("rpts"), intsToJson(v.roundPoints) },
        { QStringLiteral("uno"), intsToJson(v.unoCalled) },
        { QStringLiteral("lacks"), intsToJson(v.lacks) },
    };
}

bool viewFromJson(const QJsonObject& json, PlayerView& v)
{
    PlayerView out;
    out.players = json.value(QStringLiteral("n")).toInt();
    if (out.players < kMinPlayers || out.players > kMaxPlayers)
        return false;
    const int n = out.players;
    auto seatOk = [n](int s, bool allowNone) { return (allowNone && s == -1) || (s >= 0 && s < n); };
    out.seat = json.value(QStringLiteral("seat")).toInt(-1);
    out.rules = rulesFromJson(json.value(QStringLiteral("rules")).toObject());
    const int phase = json.value(QStringLiteral("phase")).toInt(-1);
    if (phase < 0 || phase > int(Phase::GameOver))
        return false;
    out.phase = Phase(phase);
    out.current = json.value(QStringLiteral("cur")).toInt(-1);
    out.direction = json.value(QStringLiteral("dir")).toInt(1) < 0 ? -1 : 1;
    out.dealer = json.value(QStringLiteral("dealer")).toInt(-1);
    out.round = std::max(1, json.value(QStringLiteral("round")).toInt(1));
    const int top = json.value(QStringLiteral("top")).toInt(-1);
    if (!Card::validCode(top))
        return false;
    out.top = Card::fromCode(top);
    out.activeColor = std::clamp(json.value(QStringLiteral("color")).toInt(NoColor), 0, int(NoColor));
    out.pendingDraw = std::clamp(json.value(QStringLiteral("pending")).toInt(), 0, kDeckSize);
    out.drawPile = std::clamp(json.value(QStringLiteral("pile")).toInt(), 0, kDeckSize);
    out.discardCount = std::clamp(json.value(QStringLiteral("discard")).toInt(1), 0, kDeckSize);
    out.vulnerable = json.value(QStringLiteral("vuln")).toInt(-1);
    out.roundWinner = json.value(QStringLiteral("rwin")).toInt(-1);
    out.gameWinner = json.value(QStringLiteral("gwin")).toInt(-1);
    if (!seatOk(out.seat, false) || !seatOk(out.current, false) || !seatOk(out.dealer, false) ||
        !seatOk(out.vulnerable, true) || !seatOk(out.roundWinner, true) || !seatOk(out.gameWinner, true))
        return false;
    if (!cardsFromJson(json.value(QStringLiteral("hand")), out.hand))
        return false;
    out.drawnIndex = json.value(QStringLiteral("drawn")).toInt(-1);
    if (out.drawnIndex < -1 || out.drawnIndex >= int(out.hand.size()))
        return false;
    if (!intsFromJson(json.value(QStringLiteral("counts")), out.handCounts, n) ||
        !intsFromJson(json.value(QStringLiteral("scores")), out.scores, n) ||
        !intsFromJson(json.value(QStringLiteral("rpts")), out.roundPoints, n) ||
        !intsFromJson(json.value(QStringLiteral("uno")), out.unoCalled, n) ||
        !intsFromJson(json.value(QStringLiteral("lacks")), out.lacks, n))
        return false;
    v = std::move(out);
    return true;
}

QJsonObject eventToJson(const Event& e)
{
    QJsonObject o {
        { QStringLiteral("k"), int(e.type) },
        { QStringLiteral("p"), e.player },
        { QStringLiteral("tg"), e.target },
        { QStringLiteral("n"), e.count },
        { QStringLiteral("c"), e.card.code() },
        { QStringLiteral("col"), e.color },
    };
    if (!e.drawn.empty())
        o.insert(QStringLiteral("d"), cardsToJson(e.drawn));
    return o;
}

Event eventFromJson(const QJsonObject& json)
{
    Event e;
    e.type = Event::Type(std::clamp(json.value(QStringLiteral("k")).toInt(), 0, int(Event::Blocked)));
    e.player = json.value(QStringLiteral("p")).toInt(-1);
    e.target = json.value(QStringLiteral("tg")).toInt(-1);
    e.count = std::clamp(json.value(QStringLiteral("n")).toInt(), -1, kDeckSize * 20);
    const int code = json.value(QStringLiteral("c")).toInt(-1);
    if (Card::validCode(code))
        e.card = Card::fromCode(code);
    e.color = std::clamp(json.value(QStringLiteral("col")).toInt(NoColor), 0, int(NoColor));
    cardsFromJson(json.value(QStringLiteral("d")), e.drawn);
    return e;
}

} // namespace plota::uno
