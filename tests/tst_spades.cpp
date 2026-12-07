#include "games/Spades.h"

#include <QElapsedTimer>
#include <QtTest>

#include <bit>

using namespace plota;
using namespace plota::cards;

namespace {

uint64_t cardsOf(std::initializer_list<int> list)
{
    uint64_t m = 0;
    for (int c : list)
        m |= bit(c);
    return m;
}

// Plays complete hands with the given AI level per seat; returns the finished game.
Spades playGame(const std::array<int, 4>& levels, uint64_t seed, int target, int maxHands, int* illegal)
{
    SpadesRules rules;
    rules.targetScore = target;
    Spades g(rules, seed);
    uint64_t step = 0;
    while (g.phase() != Spades::Phase::GameOver && g.handNumber() <= maxHands) {
        if (g.phase() == Spades::Phase::HandOver) {
            g.nextHand();
            continue;
        }
        const int p = g.toAct();
        const int level = levels[size_t(p)];
        if (g.phase() == Spades::Phase::Bidding) {
            const int bid = Spades::chooseBid(g, p, level, seed * 31 + ++step);
            if (!g.placeBid(bid)) {
                ++*illegal;
                g.placeBid(1);
            }
        } else {
            const int card = Spades::chooseCard(g, p, level, seed * 131 + ++step);
            if (!g.playCard(card)) {
                ++*illegal;
                g.playCard(std::countr_zero(g.legalCards()));
            }
        }
    }
    return g;
}

} // namespace

class SpadesTest : public QObject {
    Q_OBJECT

private slots:
    void cardNames()
    {
        QCOMPARE(cardName(cardOf(kSpades, 12)), QStringLiteral("A") + QChar(0x2660));
        QCOMPARE(cardName(cardOf(kHearts, 8)), QStringLiteral("10") + QChar(0x2665));
        QCOMPARE(rankName(0), QStringLiteral("2"));
    }

    void dealIsComplete()
    {
        Spades g({}, 42);
        for (int hand = 0; hand < 3; ++hand) {
            uint64_t all = 0;
            for (int p = 0; p < 4; ++p) {
                QCOMPARE(std::popcount(g.hand(p)), 13);
                QVERIFY((all & g.hand(p)) == 0);
                all |= g.hand(p);
            }
            QCOMPARE(all, kFullDeck);
            QCOMPARE(g.phase(), Spades::Phase::Bidding);
            QCOMPARE(g.toAct(), Spades::nextPlayer(g.dealer()));
            const int dealer = g.dealer();
            for (int i = 0; i < 4; ++i)
                QVERIFY(g.placeBid(3));
            for (int t = 0; t < 52; ++t)
                QVERIFY(g.playCard(std::countr_zero(g.legalCards())));
            QCOMPARE(g.phase(), Spades::Phase::HandOver);
            g.nextHand();
            QCOMPARE(g.dealer(), Spades::nextPlayer(dealer));
        }
    }

    void bidding()
    {
        SpadesRules noNil;
        noNil.allowNil = false;
        Spades g(noNil, 7);
        const int first = g.toAct();
        QVERIFY(!g.placeBid(14));
        QVERIFY(!g.placeBid(-1));
        QVERIFY(!g.placeBid(0));
        QVERIFY(g.placeBid(4));
        QCOMPARE(g.bid(first), 4);
        QCOMPARE(g.toAct(), Spades::nextPlayer(first));
        QVERIFY(g.legalCards() == 0); // no play during bidding
        QVERIFY(g.placeBid(2));
        QVERIFY(g.placeBid(3));
        QVERIFY(g.placeBid(1));
        QCOMPARE(g.phase(), Spades::Phase::Playing);
        QCOMPARE(g.toAct(), first);
        QCOMPARE(g.teamContract(Spades::teamOf(first)), 4 + 3);

        Spades n({}, 7);
        QVERIFY(n.placeBid(0)); // nil allowed by default
    }

    void legalCardsAndTricks()
    {
        Spades g({}, 1);
        // South: all clubs and 0..? Build four 13-card hands by suit for a clear scenario.
        std::array<uint64_t, 4> hands {};
        // South: 7 hearts + 6 spades; West: 13 clubs; North: 13 diamonds; East: 6 hearts + 7 spades.
        for (int r = 0; r < 13; ++r) {
            hands[1] |= bit(cardOf(kClubs, r));
            hands[2] |= bit(cardOf(kDiamonds, r));
        }
        for (int r = 0; r < 7; ++r)
            hands[0] |= bit(cardOf(kHearts, r));
        for (int r = 7; r < 13; ++r)
            hands[3] |= bit(cardOf(kHearts, r));
        for (int r = 0; r < 6; ++r)
            hands[0] |= bit(cardOf(kSpades, r));
        for (int r = 6; r < 13; ++r)
            hands[3] |= bit(cardOf(kSpades, r));
        QVERIFY(g.setHands(hands));
        while (g.phase() == Spades::Phase::Bidding)
            QVERIFY(g.placeBid(3));
        // Make South the leader by playing until South leads; instead check rules wherever we are.
        const int leader = g.toAct();
        const uint64_t legal = g.legalCards();
        if (leader == 0 || leader == 3)
            QVERIFY((legal & suitMask(kSpades)) == 0); // spades not broken: cannot lead them
        else
            QCOMPARE(legal, g.hand(leader)); // a one-suit hand leads anything
        QVERIFY(!g.spadesBroken());
        QVERIFY(g.playCard(std::countr_zero(legal)));
        const int led = g.ledSuit();
        const int next = g.toAct();
        const uint64_t follow = g.hand(next) & suitMask(led);
        if (follow)
            QCOMPARE(g.legalCards(), follow);
        else
            QCOMPARE(g.legalCards(), g.hand(next));
    }

    void trickWinnerAndSpadesBreak()
    {
        // Find a seed where East deals, so South leads the first trick.
        uint64_t seed = 1;
        while (Spades({}, seed).dealer() != 3)
            ++seed;
        Spades g({}, seed);
        std::array<uint64_t, 4> hands {};
        hands[0] = cardsOf({ cardOf(kHearts, 2), cardOf(kHearts, 3), cardOf(kHearts, 4), cardOf(kHearts, 5), cardOf(kHearts, 6),
                             cardOf(kClubs, 0), cardOf(kClubs, 1), cardOf(kClubs, 2), cardOf(kClubs, 3), cardOf(kClubs, 4),
                             cardOf(kClubs, 5), cardOf(kClubs, 6), cardOf(kClubs, 7) });
        hands[1] = cardsOf({ cardOf(kSpades, 0), cardOf(kSpades, 1), cardOf(kSpades, 2), cardOf(kSpades, 3), cardOf(kSpades, 4),
                             cardOf(kSpades, 5), cardOf(kSpades, 6), cardOf(kClubs, 8), cardOf(kClubs, 9), cardOf(kClubs, 10),
                             cardOf(kClubs, 11), cardOf(kClubs, 12), cardOf(kDiamonds, 0) });
        hands[2] = cardsOf({ cardOf(kHearts, 12), cardOf(kHearts, 11), cardOf(kHearts, 10), cardOf(kHearts, 9), cardOf(kHearts, 8),
                             cardOf(kDiamonds, 1), cardOf(kDiamonds, 2), cardOf(kDiamonds, 3), cardOf(kDiamonds, 4), cardOf(kDiamonds, 5),
                             cardOf(kDiamonds, 6), cardOf(kDiamonds, 7), cardOf(kDiamonds, 8) });
        hands[3] = kFullDeck & ~(hands[0] | hands[1] | hands[2]);
        QCOMPARE(std::popcount(hands[3]), 13);
        QVERIFY(g.setHands(hands));
        while (g.phase() == Spades::Phase::Bidding)
            QVERIFY(g.placeBid(2));
        QCOMPARE(g.toAct(), 0);
        QVERIFY(!g.isLegal(cardOf(kSpades, 7)));   // not South's card
        QVERIFY(g.playCard(cardOf(kHearts, 6)));
        QCOMPARE(g.ledSuit(), int(kHearts));
        QVERIFY(!g.isLegal(cardOf(kHearts, 12)));  // West does not hold it
        QVERIFY(g.playCard(cardOf(kSpades, 0)));   // West is void in hearts and trumps
        QVERIFY(g.spadesBroken());
        QVERIFY(g.voids(1) & (1 << kHearts));
        QVERIFY(!g.isLegal(cardOf(kDiamonds, 1))); // North must follow hearts
        QVERIFY(g.playCard(cardOf(kHearts, 12)));
        QCOMPARE(g.legalCards(), g.hand(3) & suitMask(kHearts));
        QVERIFY(g.playCard(std::countr_zero(g.legalCards())));
        QCOMPARE(g.lastTrickWinner(), 1); // the two of spades beats the ace of hearts
        QCOMPARE(g.lastTrick()[1], cardOf(kSpades, 0));
        QCOMPARE(g.tricks(1), 1);
        QCOMPARE(g.toAct(), 1);
        QCOMPARE(g.trickSize(), 0);
    }

    void scoring()
    {
        // Contract made with one overtrick.
        auto r = Spades::scoreHand({ 4, 2, 3, 4 }, { 4, 2, 4, 3 }, { 0, 0 }, { 0, 0 });
        QCOMPARE(r.contract[0], 7);
        QVERIFY(r.made[0]);
        QCOMPARE(r.total[0], 71);
        QCOMPARE(r.bagsAfter[0], 1);
        QVERIFY(!r.made[1]);
        QCOMPARE(r.total[1], -60);
        // Nil made, partner makes 3.
        r = Spades::scoreHand({ 0, 5, 3, 5 }, { 0, 5, 3, 5 }, { 100, 50 }, { 2, 0 });
        QCOMPARE(r.nilPoints[0], 100);
        QCOMPARE(r.total[0], 130);
        QCOMPARE(r.scoreAfter[0], 230);
        // Nil failed: its tricks become bags and do not help the partner.
        r = Spades::scoreHand({ 0, 3, 4, 4 }, { 2, 3, 4, 4 }, { 0, 0 }, { 0, 0 });
        QCOMPARE(r.nilPoints[0], -100);
        QCOMPARE(r.contractPoints[0], 40);
        QCOMPARE(r.bags[0], 2);
        QCOMPARE(r.total[0], -58);
        // Ten bags cost 100 points.
        r = Spades::scoreHand({ 2, 4, 2, 4 }, { 4, 4, 1, 4 }, { 0, 0 }, { 8, 0 });
        QCOMPARE(r.bags[0], 1);
        r = Spades::scoreHand({ 2, 3, 2, 3 }, { 4, 2, 3, 4 }, { 0, 0 }, { 8, 0 });
        QCOMPARE(r.bags[0], 3);
        QCOMPARE(r.bagPenalty[0], -100);
        QCOMPARE(r.bagsAfter[0], 1);
        QCOMPARE(r.total[0], 40 + 3 - 100);
        // Double nil: no contract.
        r = Spades::scoreHand({ 0, 6, 0, 6 }, { 0, 7, 1, 5 }, { 0, 0 }, { 0, 0 });
        QCOMPARE(r.total[0], 100 - 100 + 1);
        QCOMPARE(r.total[1], 120);
    }

    void gameEnds()
    {
        for (int level = 0; level < 4; ++level) {
            QElapsedTimer t;
            t.start();
            int illegal = 0;
            const Spades g = playGame({ level, level, level, level }, 100 + uint64_t(level), 300, 60, &illegal);
            QCOMPARE(illegal, 0);
            QCOMPARE(g.phase(), Spades::Phase::GameOver);
            QVERIFY(g.winningTeam() == 0 || g.winningTeam() == 1);
            int sum0 = 0;
            int sum1 = 0;
            for (const SpadesHandSummary& h : g.history()) {
                sum0 += h.total[0];
                sum1 += h.total[1];
                int tricks = 0;
                for (int q = 0; q < 4; ++q)
                    tricks += h.tricks[size_t(q)];
                QCOMPARE(tricks, 13);
            }
            QCOMPARE(sum0, g.score(0));
            QCOMPARE(sum1, g.score(1));
            qInfo("level %d: %d hands, %d : %d, %lld ms", level, int(g.history().size()), g.score(0), g.score(1), qlonglong(t.elapsed()));
        }
    }

    void aiDoesNotPeek()
    {
        // Same own hand and public state, different hidden hands -> identical decisions.
        for (uint64_t seed = 1; seed <= 6; ++seed) {
            Spades a({}, seed);
            std::array<uint64_t, 4> hands { a.hand(0), a.hand(1), a.hand(2), a.hand(3) };
            const int me = a.toAct();
            const int left = Spades::nextPlayer(me);
            const int right = Spades::nextPlayer(Spades::nextPlayer(left));
            // Swap one card of the same suit... any card between the other two hidden hands.
            const int c1 = std::countr_zero(hands[size_t(left)]);
            const int c2 = std::countr_zero(hands[size_t(right)]);
            std::array<uint64_t, 4> swapped = hands;
            swapped[size_t(left)] = (swapped[size_t(left)] & ~bit(c1)) | bit(c2);
            swapped[size_t(right)] = (swapped[size_t(right)] & ~bit(c2)) | bit(c1);
            Spades b({}, seed);
            QVERIFY(b.setHands(swapped));
            QCOMPARE(Spades::chooseBid(a, me, 3, 99), Spades::chooseBid(b, me, 3, 99));
            for (int i = 0; i < 4; ++i) {
                QVERIFY(a.placeBid(3));
                QVERIFY(b.placeBid(3));
            }
            QCOMPARE(a.toAct(), b.toAct());
            const int p = a.toAct();
            if (p == left || p == right)
                continue; // the swapped cards belong to the player to move
            for (int level = 0; level < 4; ++level)
                QCOMPARE(Spades::chooseCard(a, p, level, 1234), Spades::chooseCard(b, p, level, 1234));
        }
    }

    void biddingIsRealistic()
    {
        // With every seat at the same level, most contracts should be made without piling up bags.
        for (int level = 1; level <= 3; ++level) {
            int contracts = 0;
            int made = 0;
            int bags = 0;
            int nils = 0;
            int nilsMade = 0;
            int illegal = 0;
            for (uint64_t seed = 1; seed <= 6; ++seed) {
                const Spades g = playGame({ level, level, level, level }, 900 + seed, 1000, 6, &illegal);
                for (const SpadesHandSummary& h : g.history()) {
                    for (int t = 0; t < 2; ++t) {
                        if (h.contract[size_t(t)] > 0) {
                            ++contracts;
                            made += h.made[size_t(t)] ? 1 : 0;
                        }
                        bags += h.bags[size_t(t)];
                    }
                    for (int q = 0; q < 4; ++q) {
                        if (h.bids[size_t(q)] == 0) {
                            ++nils;
                            nilsMade += h.tricks[size_t(q)] == 0 ? 1 : 0;
                        }
                    }
                }
            }
            QCOMPARE(illegal, 0);
            const double rate = contracts ? double(made) / contracts : 0.0;
            qInfo("level %d: %d/%d contracts made (%.0f%%), %.2f bags per team-hand, nil %d/%d", level, made, contracts,
                  rate * 100, contracts ? double(bags) / contracts : 0.0, nilsMade, nils);
            QVERIFY(rate >= 0.55);
            QVERIFY(double(bags) / contracts <= 3.0);
        }
    }

    void levelsAreOrdered()
    {
        auto duel = [](int strong, int weak) {
            long long diff = 0;
            int illegal = 0;
            for (uint64_t seed = 1; seed <= 4; ++seed) {
                const Spades a = playGame({ strong, weak, strong, weak }, 700 + seed, 1000, 6, &illegal);
                const Spades b = playGame({ weak, strong, weak, strong }, 700 + seed, 1000, 6, &illegal);
                diff += (a.score(0) - a.score(1)) + (b.score(1) - b.score(0)); // same deals, seats swapped
            }
            return diff;
        };
        const long long hardVsMedium = duel(2, 1);
        const long long expertVsHard = duel(3, 2);
        qInfo("hard vs medium: %lld, expert vs hard: %lld", hardVsMedium, expertVsHard);
        QVERIFY(hardVsMedium > 0);
    }

    void strongerAiScoresMore()
    {
        // Team 0 (South/North) plays at Expert, team 1 at Easy, over many hands.
        long long diff = 0;
        int illegal = 0;
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            const Spades g = playGame({ 3, 0, 3, 0 }, 500 + seed, 500, 8, &illegal);
            diff += g.score(0) - g.score(1);
        }
        QCOMPARE(illegal, 0);
        qInfo("expert vs easy score difference: %lld", diff);
        QVERIFY(diff > 0);
    }
};

QTEST_GUILESS_MAIN(SpadesTest)
#include "tst_spades.moc"
