// Drives the Minesweeper and Spades pages through real mouse events.
#include "AppContext.h"
#include "cards/SpadesSession.h"
#include "cards/SpadesTable.h"
#include "game/MinesweeperView.h"
#include "games/Minesweeper.h"
#include "pages/MinesweeperPage.h"
#include "pages/SpadesPage.h"
#include "pages/UnoPage.h"
#include "cards/UnoController.h"
#include "cards/UnoTable.h"
#include "games/UnoDirector.h"
#include "widgets/Effects.h"

#include <QPushButton>
#include <QTemporaryDir>
#include <QtTest>

#include <bit>

using namespace plota;

class NewGamesUiTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        app().initialize(m_dir.path());
        app().setOffline(true);
        app().setSoundEnabled(false);
        app().setAnimationSpeed(0);
        UserStore::s_iterations = 1000;
        QString error;
        QVERIFY(!app().users().registerUser(QStringLiteral("tester"), QStringLiteral("Tester"), {}, {}, QStringLiteral("password123"), &error).isEmpty());
        app().signIn(app().users().find(QStringLiteral("tester")), false);
        QVERIFY(app().currentUser());
    }

    void minesweeperWithTheMouse()
    {
        MinesweeperPage page;
        page.resize(1200, 820);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.startNew(0, true);
        MinesweeperView* view = page.view();
        const Minesweeper* g = page.game();
        QVERIFY(!page.isMatchInProgress());

        const int first = g->index(4, 4);
        QTest::mouseClick(view, Qt::LeftButton, {}, view->pointForCell(first).toPoint());
        QVERIFY(g->isRevealed(first));
        QVERIFY(page.isMatchInProgress() || g->state() == Minesweeper::State::Won);

        // Right-click toggles a flag on a hidden tile.
        int hidden = -1;
        for (int c = 0; c < g->cellCount() && hidden < 0; ++c)
            if (!g->isRevealed(c))
                hidden = c;
        QVERIFY(hidden >= 0);
        QTest::mouseClick(view, Qt::RightButton, {}, view->pointForCell(hidden).toPoint());
        QVERIFY(g->isFlagged(hidden));
        QCOMPARE(g->minesLeft(), g->mineCount() - 1);
        QTest::mouseClick(view, Qt::LeftButton, {}, view->pointForCell(hidden).toPoint());
        QVERIFY(!g->isRevealed(hidden)); // flagged tiles are protected from clicks
        QTest::mouseClick(view, Qt::RightButton, {}, view->pointForCell(hidden).toPoint());
        QVERIFY(!g->isFlagged(hidden));

        // Chord: flag the mines around a number (ground truth), then click the number.
        int number = -1;
        for (int c = 0; c < g->cellCount() && number < 0; ++c) {
            if (!g->isRevealed(c) || g->adjacentMines(c) == 0)
                continue;
            std::array<int, 8> nb {};
            const int n = g->neighbours(c, nb);
            for (int k = 0; k < n; ++k)
                if (!g->isRevealed(nb[size_t(k)]) && !g->isMine(nb[size_t(k)]))
                    number = c;
        }
        if (number >= 0) {
            std::array<int, 8> nb {};
            const int n = g->neighbours(number, nb);
            for (int k = 0; k < n; ++k)
                if (g->isMine(nb[size_t(k)]) && !g->isFlagged(nb[size_t(k)]))
                    QTest::mouseClick(view, Qt::RightButton, {}, view->pointForCell(nb[size_t(k)]).toPoint());
            QTest::mouseClick(view, Qt::LeftButton, {}, view->pointForCell(number).toPoint());
            for (int k = 0; k < n; ++k)
                QVERIFY(g->isRevealed(nb[size_t(k)]) || g->isMine(nb[size_t(k)]));
        }

        // Finish the guess-free board with the hints, clicking like a player.
        for (int guard = 0; guard < 3000 && !g->isOver(); ++guard) {
            const auto h = g->hint();
            QVERIFY(h.has_value());
            const QPoint pos = view->pointForCell(h->cell).toPoint();
            if (h->mine || g->isFlagged(h->cell))
                QTest::mouseClick(view, Qt::RightButton, {}, pos);
            else
                QTest::mouseClick(view, Qt::LeftButton, {}, pos);
        }
        QCOMPARE(g->state(), Minesweeper::State::Won);
        const UserProfile* user = app().currentUser();
        QVERIFY(!user->history.isEmpty());
        QCOMPARE(user->history.front().game, QStringLiteral("minesweeper"));
        QCOMPARE(user->history.front().result, QStringLiteral("win"));
        QCOMPARE(user->history.front().mode, MatchMode::Solo);
        QVERIFY(user->bestTime(MinesweeperPage::recordKey(0)) > 0);
        QVERIFY(!page.isMatchInProgress());
        // The result dialog follows once the victory animation has had its moment.
        QTRY_VERIFY_WITH_TIMEOUT(!page.findChildren<Overlay*>().isEmpty(), 4000);
    }

    void minesweeperKeyboardAndPause()
    {
        MinesweeperPage page;
        page.resize(1200, 820);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.startNew(0, true);
        MinesweeperView* view = page.view();
        const Minesweeper* g = page.game();

        // The first arrow press shows the cursor, the next ones move it; Space opens.
        QVERIFY(!view->cursorVisible());
        QTest::keyClick(&page, Qt::Key_Right);
        QVERIFY(view->cursorVisible());
        const int start = view->cursorCell();
        QTest::keyClick(&page, Qt::Key_Left);
        QCOMPARE(view->cursorCell(), start - 1);
        QTest::keyClick(&page, Qt::Key_Up);
        QCOMPARE(view->cursorCell(), start - 1 - g->cols());
        QTest::keyClick(&page, Qt::Key_Space);
        QVERIFY(g->isRevealed(view->cursorCell()));
        if (g->isOver())
            QSKIP("the first click cleared the whole board");
        QVERIFY(page.isMatchInProgress());

        // Walk the cursor to a hidden tile and flag it with X (and unflag it again).
        int hidden = -1;
        for (int c = 0; c < g->cellCount() && hidden < 0; ++c)
            if (!g->isRevealed(c))
                hidden = c;
        QVERIFY(hidden >= 0);
        const int dx = g->colOf(hidden) - g->colOf(view->cursorCell());
        const int dy = g->rowOf(hidden) - g->rowOf(view->cursorCell());
        for (int i = 0; i < std::abs(dx); ++i)
            QTest::keyClick(&page, dx > 0 ? Qt::Key_Right : Qt::Key_Left);
        for (int i = 0; i < std::abs(dy); ++i)
            QTest::keyClick(&page, dy > 0 ? Qt::Key_Down : Qt::Key_Up);
        QCOMPARE(view->cursorCell(), hidden);
        QTest::keyClick(&page, Qt::Key_X);
        QVERIFY(g->isFlagged(hidden));
        QTest::keyClick(&page, Qt::Key_X);
        QVERIFY(!g->isFlagged(hidden));

        // Pause: the clock stops, the field is covered and ignores input; P resumes.
        QTest::keyClick(&page, Qt::Key_P);
        QVERIFY(page.isPaused());
        QVERIFY(view->isPaused());
        const qint64 frozen = page.elapsedMs();
        QTest::qWait(250);
        QCOMPARE(page.elapsedMs(), frozen);
        QTest::mouseClick(view, Qt::RightButton, {}, view->pointForCell(hidden).toPoint());
        QVERIFY(!g->isFlagged(hidden));
        page.revealCell(hidden);
        QVERIFY(!g->isRevealed(hidden));
        QTest::keyClick(&page, Qt::Key_P);
        QVERIFY(!page.isPaused());
        QTRY_VERIFY(page.elapsedMs() > frozen);

        // Clicking the covered field also continues the game.
        page.pause();
        QVERIFY(page.isPaused());
        QTest::mouseClick(view, Qt::LeftButton, {}, view->rect().center());
        QVERIFY(!page.isPaused());

        // Leaving with a game in progress is confirmed and recorded as a loss, as before.
        QVERIFY(page.isMatchInProgress());
    }

    void musicButtonAndShortcut()
    {
        MinesweeperPage page;
        page.resize(1200, 820);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        QPushButton* music = nullptr;
        for (QPushButton* b : page.findChildren<QPushButton*>())
            if (b->toolTip() == QStringLiteral("Music on/off (M)"))
                music = b;
        QVERIFY(music);
        const bool before = app().musicEnabled();
        QTest::mouseClick(music, Qt::LeftButton);
        QCOMPARE(app().musicEnabled(), !before);
        QTest::keyClick(&page, Qt::Key_M);
        QCOMPARE(app().musicEnabled(), before);
        // Offscreen there is no sound card: the engine must not have opened anything.
        QCOMPARE(app().sound().backendName(), QStringLiteral("idle"));
    }

    void unoWithTheMouse()
    {
        UnoPage page;
        page.resize(1300, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.startLocal(2, 0, uno::Rules { 0, false });
        LocalUnoSession* session = page.localSession();
        QVERIFY(session);
        session->setPace(0.0);
        UnoTable* table = page.table();
        QElapsedTimer timer;
        timer.start();
        bool calledUno = false;
        int clicks = 0;
        while (session->game().phase() != uno::Phase::GameOver && timer.elapsed() < 60000) {
            QTest::qWait(10);
            const uno::PlayerView& v = session->view();
            if (!v.myTurn())
                continue;
            const auto options = v.playable();
            if (!options.empty()) {
                if (v.hand.size() == 2) {
                    page.pressUno();
                    QVERIFY(page.unoArmed());
                    calledUno = true;
                }
                const int index = options.front();
                const bool wild = v.hand[size_t(index)].isWild();
                QTest::mouseClick(table, Qt::LeftButton, {}, table->pointForHandIndex(index).toPoint());
                ++clicks;
                if (wild) {
                    // The colour picker opens: choose red.
                    QPushButton* red = nullptr;
                    QTRY_VERIFY_WITH_TIMEOUT(([&] {
                        for (QPushButton* b : page.findChildren<QPushButton*>())
                            if (b->isVisible() && b->text() == QStringLiteral("Red"))
                                red = b;
                        return red != nullptr;
                    }()), 3000);
                    QTest::mouseClick(red, Qt::LeftButton);
                }
            } else if (v.phase == uno::Phase::Drawn) {
                page.keepCard();
            } else {
                QTest::mouseClick(table, Qt::LeftButton, {}, table->drawPileRect().center().toPoint());
                ++clicks;
            }
        }
        QCOMPARE(session->game().phase(), uno::Phase::GameOver);
        QVERIFY(clicks > 0);
        QCOMPARE(session->game().totalCards(), uno::kDeckSize);
        if (calledUno && session->game().gameWinner() == 0)
            QVERIFY(session->game().handSize(0) == 0);
        const UserProfile* user = app().currentUser();
        QTRY_VERIFY(!user->history.isEmpty() && user->history.front().game == QStringLiteral("uno"));
        QCOMPARE(user->history.front().result, session->game().gameWinner() == 0 ? QStringLiteral("win") : QStringLiteral("loss"));
        QVERIFY(!user->history.front().rated);
    }

    void spadesWithTheMouse()
    {
        SpadesPage page;
        page.resize(1300, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.startGame(0, 200);
        SpadesSession* s = page.session();
        s->setPace(0.0);
        QTRY_VERIFY_WITH_TIMEOUT(s->userToBid(), 15000);
        QTRY_VERIFY(page.bidPanel()->isVisible());

        // Bid 3 by clicking the button in the bidding panel.
        QPushButton* three = nullptr;
        for (QPushButton* b : page.bidPanel()->findChildren<QPushButton*>())
            if (b->text() == QStringLiteral("3"))
                three = b;
        QVERIFY(three);
        QTest::mouseClick(three, Qt::LeftButton);
        QCOMPARE(s->game().bid(0), 3);
        QVERIFY(!page.bidPanel()->isVisible());

        // Play the whole hand by clicking legal cards; illegal clicks are ignored.
        SpadesTable* table = page.table();
        int played = 0;
        while (s->game().history().empty()) {
            QTRY_VERIFY_WITH_TIMEOUT(s->userToPlay() || !s->game().history().empty(), 15000);
            if (!s->game().history().empty())
                break;
            const uint64_t hand = s->game().hand(0);
            const uint64_t legal = s->game().legalCards();
            if (const uint64_t illegal = hand & ~legal) {
                const int wrong = std::countr_zero(illegal);
                QTest::mouseClick(table, Qt::LeftButton, {}, table->pointForCard(wrong).toPoint());
                QCOMPARE(s->game().hand(0), hand); // nothing happened
            }
            const int card = std::countr_zero(legal);
            QTest::mouseClick(table, Qt::LeftButton, {}, table->pointForCard(card).toPoint());
            QVERIFY2(!(s->game().hand(0) & (uint64_t(1) << card)), "the clicked card was not played");
            ++played;
        }
        QCOMPARE(played, 13);
        QCOMPARE(s->game().history().size(), size_t(1));
        int tricks = 0;
        for (int q = 0; q < 4; ++q)
            tricks += s->game().history().front().tricks[size_t(q)];
        QCOMPARE(tricks, 13);

        // The hand summary waits for the player; "Next hand" deals again.
        QPushButton* next = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            for (QPushButton* b : page.findChildren<QPushButton*>())
                if (b->isVisible() && (b->text() == QStringLiteral("Next hand") || b->text() == QStringLiteral("See the result")))
                    next = b;
            return next != nullptr;
        }()), 5000);
        if (next->text() == QStringLiteral("Next hand")) {
            QTest::mouseClick(next, Qt::LeftButton);
            QTRY_COMPARE_WITH_TIMEOUT(s->game().handNumber(), 2, 5000);
        }

        // Leaving mid-game is a recorded loss (confirmed via the dialog's button).
        QTRY_VERIFY_WITH_TIMEOUT(page.isMatchInProgress() || s->isFinished(), 15000);
        if (!s->isFinished()) {
            const int before = int(app().currentUser()->history.size());
            page.requestExit();
            QPushButton* leave = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT(([&] {
                for (QPushButton* b : page.findChildren<QPushButton*>())
                    if (b->isVisible() && b->text() == QStringLiteral("Leave"))
                        leave = b;
                return leave != nullptr;
            }()), 5000);
            QSignalSpy exited(&page, &PlayPage::exitRequested);
            QTest::mouseClick(leave, Qt::LeftButton);
            QTRY_COMPARE(exited.count(), 1);
            QCOMPARE(int(app().currentUser()->history.size()), before + 1);
            QCOMPARE(app().currentUser()->history.front().game, QStringLiteral("spades"));
            QCOMPARE(app().currentUser()->history.front().result, QStringLiteral("loss"));
            QCOMPARE(app().currentUser()->history.front().reason, QStringLiteral("resign"));
        }
    }

private:
    QTemporaryDir m_dir;
};

QTEST_MAIN(NewGamesUiTest)
#include "tst_new_games_ui.moc"
