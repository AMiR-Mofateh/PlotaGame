// UNO rules, scoring, computer players and the network encoding.
#include "games/Uno.h"

#include <QtTest>

#include <map>

using namespace plota;
using namespace plota::uno;

namespace {

Card C(int color, int value)
{
    return Card { int8_t(color), int8_t(value) };
}

const Card kWild { NoColor, Wild };
const Card kFour { NoColor, WildDrawFour };

std::vector<Card> filler(int n)
{
    std::vector<Card> out;
    for (int i = 0; i < n; ++i)
        out.push_back(C(i % 4, 1 + i % 9));
    return out;
}

int wrapNext(const Game& g, int p)
{
    return (p + 1) % g.players();
}

// Plays a whole game with computer players; returns the number of actions taken.
int playOut(Game& g, const std::vector<int>& levels, uint64_t seed, bool checkViews)
{
    int actions = 0;
    uint64_t s = seed;
    while (g.phase() != Phase::GameOver && actions < 20000) {
        if (g.phase() == Phase::RoundOver) {
            g.nextRound();
            continue;
        }
        const int p = g.current();
        const PlayerView v = g.view(p);
        const Decision d = decide(v, levels[size_t(p)], ++s);
        bool ok = false;
        if (d.kind == Decision::Play) {
            if (!v.canPlay(d.index))
                return -1; // the AI chose an illegal card
            ok = g.play(p, d.index, d.color, d.callUno);
        } else if (d.kind == Decision::Draw) {
            if (!v.playable().empty() && v.phase == Phase::Drawn)
                return -1;
            ok = g.draw(p);
        } else {
            ok = g.pass(p);
        }
        if (!ok)
            return -1;
        // Someone may catch a missed UNO call.
        if (g.vulnerable() >= 0 && (s % 3) == 0)
            g.catchUno(wrapNext(g, g.vulnerable()), g.vulnerable());
        if (g.totalCards() != kDeckSize)
            return -2;
        if (checkViews) {
            for (int seat = 0; seat < g.players(); ++seat) {
                const PlayerView sv = g.view(seat);
                if (int(sv.hand.size()) != g.handSize(seat) || sv.handCounts[size_t(seat)] != g.handSize(seat))
                    return -3;
            }
        }
        g.takeEvents();
        ++actions;
    }
    return actions;
}

} // namespace

class UnoTest : public QObject {
    Q_OBJECT

private slots:
    void deckHasTheOfficial108Cards()
    {
        const std::vector<Card> deck = standardDeck();
        QCOMPARE(int(deck.size()), 108);
        std::map<std::pair<int, int>, int> count;
        int points = 0;
        for (const Card& c : deck) {
            ++count[{ c.color, c.value }];
            points += cardPoints(c);
            QVERIFY(Card::validCode(c.code()));
            QCOMPARE(Card::fromCode(c.code()), c);
        }
        for (int color = 0; color < 4; ++color) {
            QCOMPARE((count[{ color, 0 }]), 1);
            for (int value = 1; value <= DrawTwo; ++value)
                QCOMPARE((count[{ color, value }]), 2);
        }
        QCOMPARE((count[{ NoColor, Wild }]), 4);
        QCOMPARE((count[{ NoColor, WildDrawFour }]), 4);
        QCOMPARE(points, 4 * (90 + 6 * 20) + 8 * 50);
        QVERIFY(!Card::validCode(C(Red, Wild).code()));
        QVERIFY(!Card::validCode(C(NoColor, 5).code()));
        QVERIFY(!Card::validCode(-1));
    }

    void dealing()
    {
        for (uint64_t seed = 1; seed <= 300; ++seed) {
            const int n = 2 + int(seed % 7);
            Game g(n, Rules {}, seed);
            QCOMPARE(g.totalCards(), 108);
            QVERIFY(g.top().value != WildDrawFour);
            int extra = 0;
            for (int p = 0; p < n; ++p) {
                QVERIFY(g.handSize(p) == 7 || g.handSize(p) == 9);
                extra += g.handSize(p) - 7;
            }
            const Card start = g.top();
            const int first = 1 % n;
            if (start.value == DrawTwo) {
                QCOMPARE(extra, 2);
                QCOMPARE(g.handSize(first), 9);
                QCOMPARE(g.current(), (first + 1) % n);
            } else {
                QCOMPARE(extra, 0);
            }
            if (start.value == Skip)
                QCOMPARE(g.current(), (first + 1) % n);
            if (start.value == Reverse) {
                QCOMPARE(g.current(), 0); // the dealer starts
                QCOMPARE(g.direction(), n == 2 ? 1 : -1);
            }
            if (start.value == Wild)
                QCOMPARE(g.activeColor(), int(NoColor));
            if (!start.isAction())
                QCOMPARE(g.current(), first);
        }
    }

    void matchingRules()
    {
        const std::vector<Card> hand { C(Red, 5), C(Blue, 7), kFour };
        QVERIFY(isPlayable(C(Red, 9), C(Red, 3), Red, 0, false, hand));         // colour
        QVERIFY(isPlayable(C(Blue, 3), C(Red, 3), Red, 0, false, hand));        // number
        QVERIFY(isPlayable(C(Green, Skip), C(Red, Skip), Red, 0, false, hand));  // symbol
        QVERIFY(!isPlayable(C(Green, 4), C(Red, 3), Red, 0, false, hand));
        QVERIFY(isPlayable(kWild, C(Red, 3), Red, 0, false, hand));
        // Wild Draw Four only without a card of the current colour.
        QVERIFY(!isPlayable(kFour, C(Red, 3), Red, 0, false, hand));
        QVERIFY(isPlayable(kFour, C(Green, 3), Green, 0, false, hand));
        // After a wild the chosen colour counts, not the number on it.
        QVERIFY(isPlayable(C(Yellow, 1), kWild, Yellow, 0, false, hand));
        QVERIFY(!isPlayable(C(Red, 1), kWild, Yellow, 0, false, hand));
        // A wild starting card accepts anything.
        QVERIFY(isPlayable(C(Green, 4), kWild, NoColor, 0, false, hand));
        // Penalties: nothing without stacking; +2 on +2 and +4 on anything with it.
        QVERIFY(!isPlayable(C(Red, DrawTwo), C(Blue, DrawTwo), Blue, 2, false, hand));
        QVERIFY(isPlayable(C(Red, DrawTwo), C(Blue, DrawTwo), Blue, 2, true, hand));
        QVERIFY(isPlayable(kFour, C(Blue, DrawTwo), Blue, 2, true, hand));
        QVERIFY(!isPlayable(C(Red, DrawTwo), kFour, Blue, 4, true, hand));
        QVERIFY(!isPlayable(C(Blue, 5), C(Blue, DrawTwo), Blue, 2, true, hand));
    }

    void skipReverseAndDrawTwo()
    {
        Game g(3, Rules {}, 1);
        g.loadState({ { C(Red, Skip), C(Red, 1) }, filler(3), filler(3) }, filler(20), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.play(0, 0));
        QCOMPARE(g.current(), 2); // player 1 skipped

        g.loadState({ { C(Red, Reverse), C(Red, 1) }, filler(3), filler(3) }, filler(20), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.play(0, 0));
        QCOMPARE(g.direction(), -1);
        QCOMPARE(g.current(), 2);

        g.loadState({ { C(Red, DrawTwo), C(Red, 1) }, filler(3), filler(3) }, filler(20), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.play(0, 0));
        QCOMPARE(g.handSize(1), 5);
        QCOMPARE(g.current(), 2);

        // Two players: Reverse works like Skip, so the same player goes again.
        Game two(2, Rules {}, 2);
        two.loadState({ { C(Red, Reverse), C(Red, 1) }, filler(3) }, filler(20), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(two.play(0, 0));
        QCOMPARE(two.current(), 0);
        QCOMPARE(two.direction(), 1);
    }

    void wildDrawFour()
    {
        Game g(3, Rules {}, 3);
        g.loadState({ { kFour, C(Red, 2), C(Blue, 2) }, filler(3), filler(3) }, filler(20), { C(Green, 4) }, 0, 1, Green);
        QVERIFY(!g.play(0, 0, NoColor)); // a colour must be chosen
        QVERIFY(g.play(0, 0, Blue));
        QCOMPARE(g.activeColor(), int(Blue));
        QCOMPARE(g.handSize(1), 7);
        QCOMPARE(g.current(), 2);
        g.loadState({ { kFour, C(Green, 2) }, filler(3), filler(3) }, filler(20), { C(Green, 4) }, 0, 1, Green);
        QVERIFY(!g.canPlay(0, 0)); // holds green: not allowed
    }

    void drawingAndTheDrawnCard()
    {
        Game g(3, Rules {}, 4);
        // The drawn card (top of the draw pile = back) is playable: it may be played or kept.
        g.loadState({ { C(Blue, 1), C(Yellow, 2) }, filler(3), filler(3) }, { C(Green, 9), C(Red, 7) }, { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.draw(0));
        QCOMPARE(g.phase(), Phase::Drawn);
        QCOMPARE(g.current(), 0);
        QVERIFY(!g.play(0, 0)); // only the drawn card may be played
        QVERIFY(g.pass(0));
        QCOMPARE(g.current(), 1);
        QCOMPARE(g.handSize(0), 3);
        // Unplayable drawn card: the turn passes at once.
        g.loadState({ { C(Blue, 1) }, filler(3), filler(3) }, { C(Green, 9) }, { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.draw(0));
        QCOMPARE(g.phase(), Phase::Turn);
        QCOMPARE(g.current(), 1);
        g.loadState({ { C(Blue, 1) }, filler(3), filler(3) }, { C(Red, 9) }, { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.draw(0));
        QVERIFY(g.play(0, 1));
        QCOMPARE(g.current(), 1);
    }

    void unoCallsAndCatches()
    {
        Game g(3, Rules {}, 5);
        g.loadState({ { C(Red, 1), C(Red, 2) }, filler(3), filler(3) }, filler(20), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.play(0, 0, NoColor, false)); // forgot to call UNO
        QCOMPARE(g.vulnerable(), 0);
        QVERIFY(!g.catchUno(0, 0));
        QVERIFY(g.catchUno(2, 0));
        QCOMPARE(g.handSize(0), 3);
        QCOMPARE(g.vulnerable(), -1);

        g.loadState({ { C(Red, 1), C(Red, 2) }, filler(3), filler(3) }, filler(20), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.play(0, 0, NoColor, true));
        QVERIFY(g.unoCalled(0));
        QVERIFY(!g.catchUno(1, 0));

        // A late call before anyone catches is fine; the next player's action closes the window.
        g.loadState({ { C(Red, 1), C(Red, 2) }, { C(Red, 3), C(Red, 5) }, filler(3) }, filler(20), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.play(0, 0));
        QVERIFY(g.callUno(0));
        QVERIFY(!g.catchUno(1, 0));
        g.loadState({ { C(Red, 1), C(Red, 2) }, { C(Red, 3), C(Red, 5) }, filler(3) }, filler(20), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.play(0, 0));
        QVERIFY(g.play(1, 0, NoColor, true));
        QVERIFY(!g.catchUno(2, 0));
    }

    void scoringAndRounds()
    {
        Rules rules;
        rules.targetScore = 100;
        Game g(3, rules, 6);
        g.loadState({ { C(Red, 1) }, { C(Blue, 7), kWild }, { C(Green, Skip), C(Yellow, 3) } }, filler(20), { C(Red, 4) }, 0, 1, Red);
        g.callUno(0);
        QVERIFY(g.play(0, 0));
        QCOMPARE(g.phase(), Phase::RoundOver);
        QCOMPARE(g.roundWinner(), 0);
        QCOMPARE(g.score(0), 7 + 50 + 20 + 3);
        const int dealer = g.dealer();
        QVERIFY(g.nextRound());
        QCOMPARE(g.dealer(), (dealer + 1) % 3);
        QCOMPARE(g.totalCards(), 108);
        QCOMPARE(g.phase(), Phase::Turn);
        // Reaching the target ends the game.
        g.loadState({ { C(Red, 1) }, { kWild }, { kWild } }, filler(20), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.play(0, 0));
        QCOMPARE(g.phase(), Phase::GameOver);
        QCOMPARE(g.gameWinner(), 0);
        // Going out on a Draw Two still makes the next player draw (the cards count).
        Game h(2, Rules { 0, false }, 7);
        h.loadState({ { C(Red, DrawTwo) }, { C(Blue, 1) } }, { C(Green, 2), C(Green, 3) }, { C(Red, 4) }, 0, 1, Red);
        QVERIFY(h.play(0, 0));
        QCOMPARE(h.handSize(1), 3);
        QCOMPARE(h.score(0), 1 + 2 + 3);
        QCOMPARE(h.phase(), Phase::GameOver); // single-round game
    }

    void stacking()
    {
        Rules rules;
        rules.stacking = true;
        Game g(3, rules, 8);
        g.loadState({ { C(Red, DrawTwo), C(Red, 1) }, { C(Blue, DrawTwo), C(Blue, 1) }, filler(3) }, filler(30), { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.play(0, 0));
        QCOMPARE(g.pendingDraw(), 2);
        QVERIFY(!g.canPlay(1, 1)); // a normal card does not answer a penalty
        QVERIFY(g.play(1, 0));
        QCOMPARE(g.pendingDraw(), 4);
        QVERIFY(g.draw(2));
        QCOMPARE(g.handSize(2), 7);
        QCOMPARE(g.pendingDraw(), 0);
        QCOMPARE(g.current(), 0); // the turn was lost
    }

    void reshuffleKeepsTheTopCard()
    {
        Game g(2, Rules {}, 9);
        g.loadState({ { C(Blue, 1), C(Blue, 2) }, filler(3) }, {}, { C(Green, 5), C(Yellow, 6), C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.draw(0));
        QCOMPARE(g.top(), C(Red, 4));
        QCOMPARE(g.discardSize(), 1);
        QCOMPARE(g.handSize(0), 3);
        bool reshuffled = false;
        for (const Event& e : g.takeEvents())
            reshuffled |= e.type == Event::Reshuffle;
        QVERIFY(reshuffled);
    }

    void blockedGameEnds()
    {
        Game g(2, Rules { 0, false }, 10);
        g.loadState({ { C(Blue, 1) }, { C(Green, 9) } }, {}, { C(Red, 4) }, 0, 1, Red);
        QVERIFY(g.draw(0));
        QVERIFY(g.draw(1));
        QCOMPARE(g.phase(), Phase::GameOver);
        QCOMPARE(g.gameWinner(), 0); // fewer points in hand
    }

    void computerGamesFinishLegally()
    {
        for (uint64_t seed = 1; seed <= 120; ++seed) {
            const int n = 2 + int(seed % 7);
            Rules rules;
            rules.targetScore = seed % 3 == 0 ? 0 : 200;
            rules.stacking = seed % 2 == 0;
            Game g(n, rules, seed * 7919);
            std::vector<int> levels;
            for (int p = 0; p < n; ++p)
                levels.push_back(int((seed + uint64_t(p)) % 4));
            const int actions = playOut(g, levels, seed, seed % 10 == 0);
            QVERIFY2(actions > 0, qPrintable(QStringLiteral("seed %1 -> %2").arg(seed).arg(actions)));
            QCOMPARE(g.phase(), Phase::GameOver);
            QVERIFY(g.score(g.gameWinner()) >= std::max(0, rules.targetScore) || rules.targetScore == 0);
        }
    }

    void computerPlayersCannotSeeOtherHands()
    {
        Game g(4, Rules {}, 11);
        for (int seat = 0; seat < 4; ++seat) {
            PlayerView v = g.view(seat);
            QCOMPARE(int(v.hand.size()), g.handSize(seat));
            for (int other = 0; other < 4; ++other)
                QCOMPARE(v.handCounts[size_t(other)], g.handSize(other));
        }
        // Same view, same decision, whatever the other hands hold.
        PlayerView v = g.view(g.current());
        const Decision a = decide(v, 2, 99);
        const Decision b = decide(v, 2, 99);
        QCOMPARE(int(a.kind), int(b.kind));
        QCOMPARE(a.index, b.index);
        QCOMPARE(a.color, b.color);
    }

    void strongerComputersWinMoreOften()
    {
        int expertWins = 0;
        const int games = 160;
        for (int i = 0; i < games; ++i) {
            Game g(2, Rules { 0, false }, uint64_t(1000 + i), i % 2);
            const int actions = playOut(g, { 3, 0 }, uint64_t(i), false);
            QVERIFY(actions > 0);
            expertWins += g.gameWinner() == 0 ? 1 : 0;
        }
        qInfo("expert vs easy: %d / %d single rounds", expertWins, games);
        QVERIFY(expertWins > games / 2);
    }

    void networkEncoding()
    {
        Game g(5, Rules { 300, true }, 12);
        const PlayerView v = g.view(2);
        PlayerView back;
        QVERIFY(viewFromJson(viewToJson(v), back));
        QCOMPARE(back.seat, 2);
        QCOMPARE(back.players, 5);
        QCOMPARE(back.rules.targetScore, 300);
        QVERIFY(back.rules.stacking);
        QCOMPARE(back.top, v.top);
        QCOMPARE(int(back.hand.size()), int(v.hand.size()));
        for (size_t i = 0; i < v.hand.size(); ++i)
            QCOMPARE(back.hand[i], v.hand[i]);
        QCOMPARE(back.handCounts, v.handCounts);
        QJsonObject broken = viewToJson(v);
        broken.insert(QStringLiteral("counts"), QJsonArray { 1, 2 });
        QVERIFY(!viewFromJson(broken, back));
        broken = viewToJson(v);
        broken.insert(QStringLiteral("hand"), QJsonArray { 999 });
        QVERIFY(!viewFromJson(broken, back));

        Event e;
        e.type = Event::Penalty;
        e.player = 1;
        e.target = 3;
        e.count = 2;
        e.drawn = { C(Red, 1), kWild };
        const Event round = eventFromJson(eventToJson(e));
        QCOMPARE(int(round.type), int(Event::Penalty));
        QCOMPARE(round.target, 3);
        QCOMPARE(int(round.drawn.size()), 2);
        QVERIFY(visibleTo(e, 1).drawn.empty()); // only the drawing player sees the cards
        QCOMPARE(int(visibleTo(e, 3).drawn.size()), 2);
    }
};

QTEST_GUILESS_MAIN(UnoTest)
#include "tst_uno.moc"
