#include "Spades.h"

#include "GameTypes.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace plota {

using namespace cards;

QString cards::rankName(int rank)
{
    static const char* const kNames[13] = { "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A" };
    return QString::fromLatin1(kNames[std::clamp(rank, 0, 12)]);
}

QChar cards::suitSymbol(int suit)
{
    static const char16_t kSymbols[4] = { 0x2663, 0x2666, 0x2665, 0x2660 };
    return QChar(kSymbols[std::clamp(suit, 0, 3)]);
}

QString cards::cardName(int card)
{
    if (card < 0 || card >= kDeckSize)
        return QString();
    return rankName(rankOf(card)) + suitSymbol(suitOf(card));
}

namespace {

uint64_t nextRandom(uint64_t& state)
{
    uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

int popcnt(uint64_t x) { return std::popcount(x); }
int lowestCard(uint64_t x) { return std::countr_zero(x); }
int highestCard(uint64_t x) { return 63 - std::countl_zero(x); }

int nthCard(uint64_t mask, int n)
{
    for (; n > 0; --n)
        mask &= mask - 1;
    return lowestCard(mask);
}

bool beats(int card, int best)
{
    if (suitOf(card) == suitOf(best))
        return rankOf(card) > rankOf(best);
    return suitOf(card) == kSpades;
}

uint64_t legalFor(const SpadesState& s, int p)
{
    const uint64_t hand = s.hands[size_t(p)];
    if (s.trickSize == 0) {
        if (!s.broken) {
            const uint64_t side = hand & ~suitMask(kSpades);
            if (side)
                return side;
        }
        return hand;
    }
    const int led = suitOf(s.trick[size_t(s.leader)]);
    const uint64_t follow = hand & suitMask(led);
    return follow ? follow : hand;
}

struct TrickStatus {
    int player;
    int card;
};

TrickStatus currentWinner(const SpadesState& s)
{
    TrickStatus best { s.leader, s.trick[size_t(s.leader)] };
    for (int i = 1; i < s.trickSize; ++i) {
        const int q = (s.leader + i) & 3;
        const int c = s.trick[size_t(q)];
        if (beats(c, best.card))
            best = { q, c };
    }
    return best;
}

// Plays `card` for s.turn; resolves the trick when it is complete.
void applyCard(SpadesState& s, int card)
{
    const int p = s.turn;
    s.hands[size_t(p)] &= ~bit(card);
    s.trick[size_t(p)] = int8_t(card);
    ++s.trickSize;
    s.played |= bit(card);
    if (suitOf(card) == kSpades)
        s.broken = true;
    if (s.trickSize == 4) {
        const int winner = currentWinner(s).player;
        ++s.tricks[size_t(winner)];
        ++s.tricksPlayed;
        s.trick = { -1, -1, -1, -1 };
        s.trickSize = 0;
        s.leader = int8_t(winner);
        s.turn = int8_t(winner);
    } else {
        s.turn = int8_t((p + 1) & 3);
    }
}

// Card with the lowest rank in `mask`; non-spades first when `avoidSpades` is set.
int lowestRank(uint64_t mask, bool avoidSpades)
{
    if (avoidSpades && (mask & ~suitMask(kSpades)))
        mask &= ~suitMask(kSpades);
    int best = -1;
    for (uint64_t m = mask; m; m &= m - 1) {
        const int c = lowestCard(m);
        if (best < 0 || rankOf(c) < rankOf(best))
            best = c;
    }
    return best;
}

int highestRank(uint64_t mask, bool avoidSpades)
{
    if (avoidSpades && (mask & ~suitMask(kSpades)))
        mask &= ~suitMask(kSpades);
    int best = -1;
    for (uint64_t m = mask; m; m &= m - 1) {
        const int c = lowestCard(m);
        if (best < 0 || rankOf(c) >= rankOf(best))
            best = c;
    }
    return best;
}

// Heuristic card play used directly by the easier levels and for the Monte Carlo rollouts.
// Only s.hands[p], the cards already played and the bids are consulted.
int policyCard(const SpadesState& s, int p, const std::array<int, 2>& bagsBefore, uint64_t& rng, int noisePercent)
{
    const uint64_t legal = legalFor(s, p);
    if (popcnt(legal) <= 1)
        return legal ? lowestCard(legal) : -1;
    if (noisePercent > 0 && int(nextRandom(rng) % 100) < noisePercent)
        return nthCard(legal, int(nextRandom(rng) % uint64_t(popcnt(legal))));

    const uint64_t mine = s.hands[size_t(p)];
    const uint64_t unseen = kFullDeck & ~(s.played | mine);
    const int team = p & 1;
    const int partner = p ^ 2;
    auto liveNil = [&](int q) { return s.bids[size_t(q)] == 0 && s.tricks[size_t(q)] == 0; };
    const bool selfNil = s.bids[size_t(p)] == 0;
    const bool partnerNil = liveNil(partner);
    int contract = 0;
    int won = 0;
    int oppContract = 0;
    int oppWon = 0;
    for (int q = 0; q < 4; ++q) {
        if (s.bids[size_t(q)] <= 0)
            continue;
        if ((q & 1) == team) {
            contract += s.bids[size_t(q)];
            won += s.tricks[size_t(q)];
        } else {
            oppContract += s.bids[size_t(q)];
            oppWon += s.tricks[size_t(q)];
        }
    }
    const int need = contract - won;
    const int oppNeed = oppContract - oppWon;
    const int tricksLeft = 13 - s.tricksPlayed;
    const bool nearBagLimit = bagsBefore[size_t(team)] + std::max(0, won - contract) >= 6;
    const bool wantTricks = !selfNil && (need > 0 || (oppNeed > 0 && oppNeed <= tricksLeft && !nearBagLimit));

    auto isMaster = [&](int card) {
        const uint64_t higher = suitMask(suitOf(card)) & ~((bit(card) << 1) - 1);
        return (unseen & higher) == 0;
    };
    auto suitLength = [&](int suit) { return popcnt(mine & suitMask(suit)); };
    // Throw-away card when void in the led suit: low side cards from short suits, keep spades and winners.
    auto discard = [&](uint64_t mask) {
        uint64_t side = mask & ~suitMask(kSpades);
        if (!side)
            return lowestRank(mask, false);
        int best = -1;
        int bestScore = 1 << 20;
        for (uint64_t m = side; m; m &= m - 1) {
            const int c = lowestCard(m);
            const int score = suitLength(suitOf(c)) * 3 + rankOf(c) + (isMaster(c) ? 20 : 0);
            if (score < bestScore) {
                bestScore = score;
                best = c;
            }
        }
        return best;
    };

    if (s.trickSize == 0) {
        const uint64_t side = legal & ~suitMask(kSpades);
        if (selfNil)
            return lowestRank(legal, true);
        if (partnerNil) {
            uint64_t masters = 0;
            for (uint64_t m = legal; m; m &= m - 1)
                if (isMaster(lowestCard(m)))
                    masters |= bit(lowestCard(m));
            if (masters)
                return highestRank(masters, true);
            return highestRank(side ? side : legal, false);
        }
        if (liveNil(p ^ 1) || liveNil(p ^ 3))
            return lowestRank(side ? side : legal, true);
        if (wantTricks) {
            uint64_t masters = 0;
            for (uint64_t m = side; m; m &= m - 1)
                if (isMaster(lowestCard(m)))
                    masters |= bit(lowestCard(m));
            if (masters)
                return highestRank(masters, false);
            const uint64_t spadesLegal = legal & suitMask(kSpades);
            if (spadesLegal && isMaster(highestCard(spadesLegal)) && suitLength(kSpades) >= 3)
                return highestCard(spadesLegal);
            if (suitLength(kSpades) >= 2) {
                int singleton = -1;
                for (int su = 0; su < 3; ++su) {
                    const uint64_t m = legal & suitMask(su);
                    if (popcnt(m) == 1 && !isMaster(lowestCard(m)) && (singleton < 0 || rankOf(lowestCard(m)) < rankOf(singleton)))
                        singleton = lowestCard(m);
                }
                if (singleton >= 0)
                    return singleton;
            }
        }
        if (side) {
            int bestSuit = -1;
            for (int su = 0; su < 3; ++su)
                if ((side & suitMask(su)) && (bestSuit < 0 || suitLength(su) > suitLength(bestSuit)))
                    bestSuit = su;
            return lowestRank(side & suitMask(bestSuit), false);
        }
        return lowestCard(legal);
    }

    const TrickStatus cur = currentWinner(s);
    const bool isLast = s.trickSize == 3;
    const int led = suitOf(s.trick[size_t(s.leader)]);
    const bool following = (legal & suitMask(led)) != 0;
    uint64_t winners = 0;
    for (uint64_t m = legal; m; m &= m - 1)
        if (beats(lowestCard(m), cur.card))
            winners |= bit(lowestCard(m));
    const uint64_t losers = legal & ~winners;
    auto playLow = [&](uint64_t mask) { return following ? lowestRank(mask, false) : discard(mask); };

    if (selfNil) {
        if (losers)
            return highestRank(losers, false);
        return highestRank(winners, false);
    }
    if (partnerNil && cur.player == partner) {
        if (winners)
            return lowestRank(winners, true); // any winner rescues the nil
        return lowestRank(losers, false);
    }
    if ((cur.player & 1) != team && liveNil(cur.player)) {
        if (losers)
            return highestRank(losers, true); // let the nil bidder keep the trick
        return lowestRank(winners, true);
    }
    if (cur.player == partner) {
        const bool partnerSafe = isLast || isMaster(cur.card);
        if (partnerSafe || !wantTricks) {
            if (losers)
                return playLow(losers);
            return lowestRank(winners, true);
        }
        for (uint64_t m = winners; m; m &= m - 1)
            if (suitOf(lowestCard(m)) == led && isMaster(lowestCard(m)))
                return lowestCard(m);
        if (losers)
            return playLow(losers);
        return lowestRank(winners, true);
    }
    if (wantTricks && winners) {
        if (isLast)
            return lowestRank(winners, true);
        if (following) {
            for (uint64_t m = winners; m; m &= m - 1)
                if (isMaster(lowestCard(m)))
                    return lowestCard(m);
            if (s.trickSize == 1 && losers)
                return lowestRank(losers, false); // second hand low
            return highestRank(winners, false);   // third hand high
        }
        const uint64_t trumps = winners & suitMask(kSpades);
        return lowestRank(trumps ? trumps : winners, false);
    }
    if (losers)
        return playLow(losers);
    return lowestRank(winners, true);
}

// Probability-free estimate of the risk of a nil bid (lower is safer).
double nilRisk(uint64_t hand)
{
    const uint64_t spades = hand & suitMask(kSpades);
    if (spades & (bit(cardOf(kSpades, 12)) | bit(cardOf(kSpades, 11)) | bit(cardOf(kSpades, 10))))
        return 99.0;
    double risk = 0.0;
    const int ns = popcnt(spades);
    if (ns >= 4)
        risk += 1.5 * (ns - 3);
    for (uint64_t m = spades; m; m &= m - 1) {
        const int r = rankOf(lowestCard(m));
        risk += r >= 9 ? 1.5 : (r >= 7 ? 0.6 : 0.1);
    }
    for (int su = 0; su < 3; ++su) {
        const uint64_t m0 = hand & suitMask(su);
        const int n = popcnt(m0);
        for (uint64_t m = m0; m; m &= m - 1) {
            const int r = rankOf(lowestCard(m));
            if (r == 12)
                risk += n >= 5 ? 2.2 : 3.0;
            else if (r == 11)
                risk += n >= 4 ? 1.0 : 2.0;
            else if (r == 10)
                risk += n >= 3 ? 0.6 : 1.4;
            else if (r == 9)
                risk += n >= 3 ? 0.3 : 0.8;
        }
    }
    return risk;
}

bool sampleHands(SpadesState& world, int player, const std::array<uint8_t, 4>& voids, uint64_t& rng)
{
    const uint64_t unknown = kFullDeck & ~(world.played | world.hands[size_t(player)]);
    std::array<int, 4> need {};
    for (int q = 0; q < 4; ++q) {
        if (q == player)
            continue;
        need[size_t(q)] = popcnt(world.hands[size_t(q)]);
    }
    std::array<int, 39> pool {};
    int n = 0;
    for (uint64_t m = unknown; m && n < 39; m &= m - 1)
        pool[size_t(n++)] = lowestCard(m);
    int total = 0;
    for (int q = 0; q < 4; ++q)
        total += need[size_t(q)];
    if (total != n)
        return false;
    for (int attempt = 0; attempt < 40; ++attempt) {
        for (int i = n - 1; i > 0; --i)
            std::swap(pool[size_t(i)], pool[size_t(nextRandom(rng) % uint64_t(i + 1))]);
        std::array<uint64_t, 4> hands {};
        std::array<int, 4> left = need;
        const bool ignoreVoids = attempt >= 30;
        bool ok = true;
        for (int i = 0; i < n && ok; ++i) {
            const int card = pool[size_t(i)];
            const int su = suitOf(card);
            int weight = 0;
            for (int q = 0; q < 4; ++q)
                if (q != player && left[size_t(q)] > 0 && (ignoreVoids || !(voids[size_t(q)] & (1 << su))))
                    weight += left[size_t(q)];
            if (weight == 0) {
                ok = false;
                break;
            }
            int r = int(nextRandom(rng) % uint64_t(weight));
            for (int q = 0; q < 4; ++q) {
                if (q == player || left[size_t(q)] == 0 || (!ignoreVoids && (voids[size_t(q)] & (1 << su))))
                    continue;
                if (r < left[size_t(q)]) {
                    hands[size_t(q)] |= bit(card);
                    --left[size_t(q)];
                    break;
                }
                r -= left[size_t(q)];
            }
        }
        if (!ok)
            continue;
        for (int q = 0; q < 4; ++q)
            if (q != player)
                world.hands[size_t(q)] = hands[size_t(q)];
        return true;
    }
    return false;
}

// How badly a deal fits what the others announced: somebody who bid four should hold about four tricks.
double bidMismatch(const SpadesState& world, int player, const std::array<uint64_t, 4>& playedBy)
{
    double penalty = 0.0;
    for (int q = 0; q < 4; ++q) {
        const int bid = world.bids[size_t(q)];
        if (q == player || bid < 0)
            continue;
        const double tricks = Spades::estimateTricks(world.hands[size_t(q)] | playedBy[size_t(q)]);
        const double gap = bid == 0 ? std::max(0.0, tricks - 1.0) * 1.6 : tricks - bid;
        penalty += gap * gap;
    }
    return penalty;
}

// Draws a deal of the unseen cards; the best match with the bids out of `tries` samples is kept.
bool sampleLikelyHands(SpadesState& world, int player, const std::array<uint8_t, 4>& voids, const std::array<uint64_t, 4>& playedBy,
                       int tries, uint64_t& rng)
{
    const SpadesState start = world;
    double best = 1e18;
    bool found = false;
    for (int i = 0; i < tries; ++i) {
        SpadesState candidate = start;
        if (!sampleHands(candidate, player, voids, rng))
            continue;
        const double penalty = tries > 1 ? bidMismatch(candidate, player, playedBy) : 0.0;
        if (!found || penalty < best) {
            best = penalty;
            world = candidate;
            found = true;
        }
    }
    return found;
}

// Legal cards that are not interchangeable: cards separated only by cards we hold or that
// have been played behave identically, so only the lowest of each run is evaluated.
std::vector<int> distinctCandidates(uint64_t legal, uint64_t known)
{
    std::vector<int> out;
    for (int su = 0; su < 4; ++su) {
        int previous = -1;
        for (int r = 0; r < 13; ++r) {
            const int card = cardOf(su, r);
            if (!(legal & bit(card)))
                continue;
            bool equivalent = previous >= 0;
            for (int between = previous + 1; equivalent && between < card; ++between)
                if (!(known & bit(between)))
                    equivalent = false;
            if (!equivalent)
                out.push_back(card);
            previous = card;
        }
    }
    return out;
}

double evaluateHand(const SpadesState& s, int team, const std::array<int, 2>& score, const std::array<int, 2>& bags)
{
    std::array<int, 4> bids {};
    std::array<int, 4> tricks {};
    for (int q = 0; q < 4; ++q) {
        bids[size_t(q)] = std::max<int>(0, s.bids[size_t(q)]);
        tricks[size_t(q)] = s.tricks[size_t(q)];
    }
    const SpadesHandSummary r = Spades::scoreHand(bids, tricks, score, bags);
    return double(r.total[size_t(team)] - r.total[size_t(team ^ 1)]);
}

// Exact play of the last tricks with all hands known: alpha-beta on the score of the whole hand.
double solveOpen(const SpadesState& s, int team, const std::array<int, 2>& score, const std::array<int, 2>& bags, double alpha, double beta,
                 int& budget)
{
    if (s.tricksPlayed == 13)
        return evaluateHand(s, team, score, bags);
    const int p = s.turn;
    const uint64_t legal = legalFor(s, p);
    const bool mine = (p & 1) == team;
    if (--budget < 0) {
        // Out of budget: finish with the usual card play.
        SpadesState sim = s;
        uint64_t rng = 1;
        while (sim.tricksPlayed < 13) {
            const int card = policyCard(sim, sim.turn, bags, rng, 0);
            if (card < 0)
                break;
            applyCard(sim, card);
        }
        return evaluateHand(sim, team, score, bags);
    }
    double best = mine ? -1e9 : 1e9;
    // High cards first: they decide tricks and cause cut-offs.
    std::array<int, 24> cards {}; // at most 13 are used
    int n = 0;
    const uint64_t known = s.hands[size_t(p)] | s.played;
    int previous = -1;
    for (uint64_t m = legal; m; m &= m - 1) {
        const int c = lowestCard(m);
        bool equivalent = previous >= 0 && suitOf(previous) == suitOf(c);
        for (int between = previous + 1; equivalent && between < c; ++between)
            equivalent = (known & bit(between)) != 0;
        previous = c;
        if (!equivalent)
            cards[size_t(n++)] = c;
    }
    std::sort(cards.begin(), cards.begin() + n, [](int a, int b) { return rankOf(a) > rankOf(b); });
    for (int i = 0; i < n; ++i) {
        SpadesState next = s;
        applyCard(next, cards[size_t(i)]);
        const double v = solveOpen(next, team, score, bags, alpha, beta, budget);
        if (mine) {
            best = std::max(best, v);
            alpha = std::max(alpha, v);
        } else {
            best = std::min(best, v);
            beta = std::min(beta, v);
        }
        if (alpha >= beta)
            break;
    }
    return best;
}

double playOut(SpadesState sim, int team, const std::array<int, 2>& score, const std::array<int, 2>& bags, uint64_t rng, int noise)
{
    while (sim.tricksPlayed < 13) {
        const int card = policyCard(sim, sim.turn, bags, rng, noise);
        if (card < 0)
            break;
        applyCard(sim, card);
    }
    return evaluateHand(sim, team, score, bags);
}

} // namespace

// ------------------------------------------------------------------ Spades

Spades::Spades(const SpadesRules& rules, uint64_t seed)
    : m_rules(rules)
    , m_seed(seed)
{
    m_rules.targetScore = std::clamp(m_rules.targetScore, 100, 1000);
    uint64_t r = seed ^ 0xA0761D6478BD642FULL;
    m_dealer = int(nextRandom(r) % 4);
    startHand();
}

void Spades::startHand()
{
    ++m_handNumber;
    m_s = SpadesState();
    std::array<int, kDeckSize> deck {};
    for (int i = 0; i < kDeckSize; ++i)
        deck[size_t(i)] = i;
    uint64_t r = m_seed ^ (0x9E3779B97F4A7C15ULL * uint64_t(m_handNumber));
    for (int i = kDeckSize - 1; i > 0; --i)
        std::swap(deck[size_t(i)], deck[size_t(nextRandom(r) % uint64_t(i + 1))]);
    for (int i = 0; i < kDeckSize; ++i)
        m_s.hands[size_t(i % 4)] |= bit(deck[size_t(i)]);
    m_voids = {};
    m_playedBy = {};
    m_lastTrick = { -1, -1, -1, -1 };
    m_lastWinner = -1;
    m_lastLeader = -1;
    m_s.turn = int8_t(nextPlayer(m_dealer));
    m_s.leader = m_s.turn;
    m_phase = Phase::Bidding;
}

int Spades::toAct() const
{
    return (m_phase == Phase::Bidding || m_phase == Phase::Playing) ? m_s.turn : -1;
}

int Spades::cardsLeft(int player) const
{
    return popcnt(m_s.hands[size_t(player)]);
}

int Spades::teamContract(int team) const
{
    int sum = 0;
    for (int q = team; q < 4; q += 2)
        sum += std::max<int>(0, m_s.bids[size_t(q)]);
    return sum;
}

int Spades::teamTricks(int team) const
{
    return m_s.tricks[size_t(team)] + m_s.tricks[size_t(team + 2)];
}

int Spades::ledSuit() const
{
    return m_s.trickSize > 0 ? suitOf(m_s.trick[size_t(m_s.leader)]) : -1;
}

bool Spades::canBid(int value) const
{
    if (m_phase != Phase::Bidding)
        return false;
    if (value == 0)
        return m_rules.allowNil;
    return value >= 1 && value <= 13;
}

bool Spades::placeBid(int value)
{
    if (!canBid(value))
        return false;
    m_s.bids[size_t(m_s.turn)] = int8_t(value);
    m_s.turn = int8_t(nextPlayer(m_s.turn));
    if (std::all_of(m_s.bids.begin(), m_s.bids.end(), [](int8_t b) { return b >= 0; })) {
        m_phase = Phase::Playing;
        m_s.turn = int8_t(nextPlayer(m_dealer));
        m_s.leader = m_s.turn;
    }
    return true;
}

uint64_t Spades::legalCards() const
{
    if (m_phase != Phase::Playing)
        return 0;
    return legalFor(m_s, m_s.turn);
}

bool Spades::isLegal(int card) const
{
    return card >= 0 && card < kDeckSize && (legalCards() & bit(card)) != 0;
}

bool Spades::playCard(int card)
{
    if (!isLegal(card))
        return false;
    const int p = m_s.turn;
    if (m_s.trickSize > 0 && suitOf(card) != ledSuit())
        m_voids[size_t(p)] |= uint8_t(1 << ledSuit());
    m_playedBy[size_t(p)] |= bit(card);
    if (m_s.trickSize == 3) {
        m_lastTrick = { m_s.trick[0], m_s.trick[1], m_s.trick[2], m_s.trick[3] };
        m_lastTrick[size_t(p)] = card;
        m_lastLeader = m_s.leader;
    }
    applyCard(m_s, card);
    if (m_s.trickSize == 0) {
        m_lastWinner = m_s.leader;
        if (m_s.tricksPlayed == 13)
            finishHand();
    }
    return true;
}

SpadesHandSummary Spades::scoreHand(const std::array<int, 4>& bids, const std::array<int, 4>& tricks,
                                    const std::array<int, 2>& scoreBefore, const std::array<int, 2>& bagsBefore)
{
    SpadesHandSummary r;
    r.bids = bids;
    r.tricks = tricks;
    for (int t = 0; t < 2; ++t) {
        int contract = 0;
        int counted = 0;
        int bags = 0;
        int nilPoints = 0;
        for (int q = t; q < 4; q += 2) {
            if (bids[size_t(q)] > 0) {
                contract += bids[size_t(q)];
                counted += tricks[size_t(q)];
            } else if (tricks[size_t(q)] == 0) {
                nilPoints += 100;
            } else {
                nilPoints -= 100;
                bags += tricks[size_t(q)]; // a failed nil bidder's tricks are overtricks
            }
        }
        int contractPoints = 0;
        bool made = true;
        if (contract > 0) {
            if (counted >= contract) {
                contractPoints = 10 * contract;
                bags += counted - contract;
            } else {
                contractPoints = -10 * contract;
                made = false;
            }
        }
        int bagsAfter = bagsBefore[size_t(t)] + bags;
        int penalty = 0;
        while (bagsAfter >= 10) {
            bagsAfter -= 10;
            penalty -= 100;
        }
        r.contract[size_t(t)] = contract;
        r.made[size_t(t)] = made;
        r.contractPoints[size_t(t)] = contractPoints;
        r.nilPoints[size_t(t)] = nilPoints;
        r.bags[size_t(t)] = bags;
        r.bagPenalty[size_t(t)] = penalty;
        r.total[size_t(t)] = contractPoints + nilPoints + bags + penalty;
        r.scoreAfter[size_t(t)] = scoreBefore[size_t(t)] + r.total[size_t(t)];
        r.bagsAfter[size_t(t)] = bagsAfter;
    }
    return r;
}

void Spades::finishHand()
{
    std::array<int, 4> bids {};
    std::array<int, 4> tricks {};
    for (int q = 0; q < 4; ++q) {
        bids[size_t(q)] = m_s.bids[size_t(q)];
        tricks[size_t(q)] = m_s.tricks[size_t(q)];
    }
    const SpadesHandSummary r = scoreHand(bids, tricks, m_score, m_bags);
    m_score = r.scoreAfter;
    m_bags = r.bagsAfter;
    m_history.push_back(r);
    m_phase = Phase::HandOver;

    const int target = m_rules.targetScore;
    const bool reached0 = m_score[0] >= target;
    const bool reached1 = m_score[1] >= target;
    const bool sunk0 = m_rules.mercyRule && m_score[0] <= -200;
    const bool sunk1 = m_rules.mercyRule && m_score[1] <= -200;
    if (!(reached0 || reached1 || sunk0 || sunk1))
        return;
    if (sunk0 != sunk1)
        m_winner = sunk0 ? 1 : 0;
    else if (m_score[0] != m_score[1])
        m_winner = m_score[0] > m_score[1] ? 0 : 1;
    else
        return; // dead heat: play another hand
    m_phase = Phase::GameOver;
}

void Spades::nextHand()
{
    if (m_phase != Phase::HandOver)
        return;
    m_dealer = nextPlayer(m_dealer);
    startHand();
}

bool Spades::setHands(const std::array<uint64_t, 4>& hands)
{
    if (m_phase != Phase::Bidding || std::any_of(m_s.bids.begin(), m_s.bids.end(), [](int8_t b) { return b >= 0; }))
        return false;
    uint64_t all = 0;
    for (uint64_t h : hands) {
        if (popcnt(h) != 13 || (all & h))
            return false;
        all |= h;
    }
    m_s.hands = hands;
    return true;
}

// ---------------------------------------------------------------------- AI

double Spades::estimateTricks(uint64_t hand)
{
    auto has = [&](int suit, int rank) { return (hand & bit(cardOf(suit, rank))) != 0; };
    const int ns = popcnt(hand & suitMask(kSpades));
    double est = 0.0;
    if (has(kSpades, 12))
        est += 1.0;
    if (has(kSpades, 11))
        est += ns >= 2 ? 0.95 : 0.4;
    if (has(kSpades, 10))
        est += ns >= 3 ? 0.8 : (ns == 2 ? 0.3 : 0.1);
    if (has(kSpades, 9))
        est += ns >= 4 ? 0.5 : (ns == 3 ? 0.2 : 0.0);
    if (ns >= 4)
        est += (ns - 3) * 0.75;
    for (int su = 0; su < 3; ++su) {
        const int n = popcnt(hand & suitMask(su));
        const bool ace = has(su, 12);
        const bool king = has(su, 11);
        if (ace)
            est += n <= 5 ? 0.95 : 0.75;
        if (king)
            est += n >= 2 ? (ace ? 0.85 : 0.65) : 0.2;
        if (has(su, 10))
            est += n >= 3 ? ((ace || king) ? 0.45 : 0.25) : 0.05;
        if (ns >= 2) {
            if (n == 0)
                est += 0.8;
            else if (n == 1)
                est += 0.45;
            else if (n == 2 && ns >= 3)
                est += 0.15;
        }
    }
    return est;
}

namespace {

// The rule-of-thumb bid: expected tricks, rounded with a few adjustments.
int heuristicBid(uint64_t hand, const std::array<int8_t, 4>& bids, int player, const SpadesRules& rules, const std::array<int, 2>& score,
                 const std::array<int, 2>& bags, int level)
{
    const int team = player & 1;
    const int partnerBid = bids[size_t(player ^ 2)];
    const double est = Spades::estimateTricks(hand);
    int bid = std::clamp(int(std::floor(est + 0.45)), 1, 13);
    if (rules.allowNil && level >= 1 && partnerBid != 0) {
        double threshold = level == 1 ? 1.0 : (level == 2 ? 1.8 : 2.3);
        if (score[size_t(team)] + 150 < score[size_t(team ^ 1)])
            threshold += 0.6; // behind: worth the risk
        if (est < 1.6 && nilRisk(hand) <= threshold)
            return 0;
    }
    if (level >= 2) {
        if (partnerBid > 0 && partnerBid + bid > 13)
            bid = std::max(1, 13 - partnerBid);
        if (partnerBid == 0)
            bid = std::min(13, bid + (est - std::floor(est) > 0.3 ? 1 : 0)); // cover for a nil partner
        int others = 0;
        for (int q = 0; q < 4; ++q)
            if (q != player && bids[size_t(q)] > 0)
                others += bids[size_t(q)];
        if (others + bid > 14 && bid > 1 && est - std::floor(est) < 0.6)
            --bid;
        if (bags[size_t(team)] >= 7 && est - std::floor(est) > 0.3)
            bid = std::min(13, bid + 1); // avoid overtricks when close to the bag penalty
    }
    return std::clamp(bid, 1, 13);
}

} // namespace

int Spades::chooseBid(const Spades& game, int player, int level, uint64_t seed)
{
    const uint64_t hand = game.hand(player);
    uint64_t rng = seed ^ 0x2545F4914F6CDD1DULL;
    if (level <= 0) {
        const double est = estimateTricks(hand) + (int(nextRandom(rng) % 3) - 1) * 0.9;
        return std::clamp(int(std::floor(est + 0.45)), 1, 13);
    }
    const int usual = heuristicBid(hand, game.m_s.bids, player, game.m_rules, game.m_score, game.m_bags, std::min(level, 3));
    if (level <= 2)
        return usual;

    // Expert and Master: play the hand out many times for every reasonable bid.
    std::vector<int> options;
    const int centre = usual > 0 ? usual : std::max(1, int(std::floor(estimateTricks(hand) + 0.45)));
    for (int b = std::max(1, centre - 1); b <= std::min(13, centre + 2); ++b)
        options.push_back(b);
    if (game.m_rules.allowNil && (usual == 0 || nilRisk(hand) <= 3.6))
        options.push_back(0);
    std::vector<double> total(options.size(), 0.0);
    const int samples = level == 3 ? 250 : 900;
    const int team = teamOf(player);
    for (int n = 0; n < samples; ++n) {
        SpadesState world = game.m_s;
        if (!sampleLikelyHands(world, player, game.m_voids, game.m_playedBy, level == 3 ? 2 : 4, rng))
            continue;
        const uint64_t rollout = nextRandom(rng);
        for (size_t i = 0; i < options.size(); ++i) {
            SpadesState sim = world;
            sim.bids[size_t(player)] = int8_t(options[i]);
            for (int q = nextPlayer(player); q != player; q = nextPlayer(q))
                if (sim.bids[size_t(q)] < 0)
                    sim.bids[size_t(q)] = int8_t(heuristicBid(sim.hands[size_t(q)], sim.bids, q, game.m_rules, game.m_score, game.m_bags, 2));
            sim.turn = int8_t(nextPlayer(game.m_dealer));
            sim.leader = sim.turn;
            total[i] += playOut(sim, team, game.m_score, game.m_bags, rollout, 0);
        }
    }
    size_t best = 0;
    for (size_t i = 1; i < options.size(); ++i)
        if (total[i] > total[best] + 1e-9)
            best = i;
    return options[best];
}

int Spades::chooseCard(const Spades& game, int player, int level, uint64_t seed, const std::atomic<bool>* stop)
{
    if (game.phase() != Phase::Playing || game.toAct() != player)
        return -1;
    const SpadesState& real = game.m_s;
    const uint64_t legal = legalFor(real, player);
    if (legal == 0)
        return -1;
    if (popcnt(legal) == 1)
        return lowestCard(legal);
    uint64_t rng = seed ^ 0x5DEECE66DULL;
    if (level <= 1)
        return policyCard(real, player, game.m_bags, rng, level <= 0 ? 35 : 0);

    const std::vector<int> candidates = distinctCandidates(legal, real.hands[size_t(player)] | real.played);
    if (candidates.size() == 1)
        return candidates.front();
    const int team = teamOf(player);
    const int tricksLeft = 13 - real.tricksPlayed;
    // Few cards left: every sampled deal is played out perfectly instead of by habit.
    static constexpr int kExactTricks[kAiLevelCount] = { 0, 0, 3, 4, 5 };
    const bool exact = tricksLeft <= kExactTricks[std::clamp(level, 0, kAiLevelCount - 1)];
    static constexpr int kSamples[kAiLevelCount] = { 0, 0, 120, 600, 1800 };
    static constexpr int kExactSamples[kAiLevelCount] = { 0, 0, 40, 120, 240 };
    const int lv = std::clamp(level, 0, kAiLevelCount - 1);
    const int samples = exact ? kExactSamples[lv] : kSamples[lv];
    const int tries = level == 2 ? 1 : (level == 3 ? 3 : 5);
    std::vector<double> total(candidates.size(), 0.0);
    int done = 0;
    for (int n = 0; n < samples; ++n) {
        if (stop && stop->load())
            break;
        SpadesState world = real;
        if (!sampleLikelyHands(world, player, game.m_voids, game.m_playedBy, tries, rng))
            continue;
        const uint64_t rolloutSeed = nextRandom(rng);
        for (size_t i = 0; i < candidates.size(); ++i) {
            SpadesState sim = world;
            applyCard(sim, candidates[i]);
            if (exact) {
                int budget = 6000;
                total[i] += solveOpen(sim, team, game.m_score, game.m_bags, -1e9, 1e9, budget);
            } else {
                total[i] += playOut(sim, team, game.m_score, game.m_bags, rolloutSeed, 0);
            }
        }
        ++done;
    }
    if (done == 0)
        return policyCard(real, player, game.m_bags, rng, 0);
    size_t best = 0;
    for (size_t i = 1; i < candidates.size(); ++i)
        if (total[i] > total[best] + 1e-9)
            best = i;
    return candidates[best];
}

} // namespace plota
