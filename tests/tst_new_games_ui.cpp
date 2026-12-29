// Drives the pages of the newer games, the coach and the review through real input events.
#include "AppContext.h"
#include "MainWindow.h"
#include "cards/SpadesSession.h"
#include "cards/SpadesTable.h"
#include "game/MinesweeperProgress.h"
#include "game/MinesweeperView.h"
#include "games/Minesweeper.h"
#include "overlays/GameSetup.h"
#include "pages/GamePage.h"
#include "pages/HomePage.h"
#include "pages/MinesweeperPage.h"
#include "pages/MinesweeperPanel.h"
#include "pages/SpadesPage.h"
#include "pages/UnoPage.h"
#include "cards/UnoController.h"
#include "cards/UnoTable.h"
#include "games/UnoDirector.h"
#include "widgets/CoachBar.h"
#include "widgets/Effects.h"
#include "widgets/TileGrid.h"

#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScreen>
#include <QTemporaryDir>
#include <QtTest>

#include <bit>

using namespace plota;

// Compares what earlier, partial repaints left on the screen with a complete repaint of the widget.
// `tolerance` leaves room for a glow that has moved on a little in the meantime.
static int stalePixels(QWidget* widget, int tolerance = 12)
{
    QWidget* window = widget->window();
    const QRect area(widget->mapTo(window, QPoint(0, 0)), widget->size());
    const QImage shown = window->screen()
                             ->grabWindow(window->winId(), area.x(), area.y(), area.width(), area.height())
                             .toImage()
                             .convertToFormat(QImage::Format_RGB32);
    const QImage wanted = window->grab(area).toImage().convertToFormat(QImage::Format_RGB32);
    if (shown.isNull() || shown.size() != wanted.size())
        return -1;
    int stale = 0;
    for (int y = 0; y < shown.height(); ++y) {
        for (int x = 0; x < shown.width(); ++x) {
            const QRgb a = shown.pixel(x, y);
            const QRgb b = wanted.pixel(x, y);
            stale += std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b)) > tolerance;
        }
    }
    return stale;
}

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

    void minesweeperRepaintsWhatItChanges()
    {
        app().setAnimationSpeed(1);
        const auto still = qScopeGuard([] { app().setAnimationSpeed(0); });
        MinesweeperPage page;
        page.startNew(1, true); // laid out before the page gets its final size, as in the main window
        page.resize(1200, 820);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        MinesweeperView* view = page.view();
        const Minesweeper* g = page.game();
        const auto stale = [view] {
            QTest::qWait(80); // the last frame is on its way when the animation ends
            return stalePixels(view);
        };
        QTRY_VERIFY_WITH_TIMEOUT(!view->isAnimating(), 5000);
        QCOMPARE(stale(), 0);

        // An opening with flying tiles, a flag that comes and goes, and a tile that glows under the mouse.
        page.revealCell(g->index(8, 8));
        QTRY_VERIFY_WITH_TIMEOUT(!view->isAnimating(), 5000);
        QCOMPARE(stale(), 0);
        int hidden = -1;
        for (int c = 0; c < g->cellCount() && hidden < 0; ++c)
            if (!g->isRevealed(c))
                hidden = c;
        QVERIFY(hidden >= 0);
        for (int i = 0; i < 2; ++i) {
            QTest::mouseClick(view, Qt::RightButton, {}, view->pointForCell(hidden).toPoint());
            QTRY_VERIFY_WITH_TIMEOUT(!view->isAnimating(), 5000);
            QCOMPARE(stale(), 0);
        }
        QTest::mouseMove(view, view->pointForCell(hidden).toPoint());
        QTest::qWait(60);
        QTest::mouseMove(view, QPoint(2, 2));
        QTRY_VERIFY_WITH_TIMEOUT(!view->isAnimating(), 5000);
        QCOMPARE(stale(), 0);

        // A new size in the middle of an animation, and the explosion at the end.
        int mine = -1;
        for (int c = 0; c < g->cellCount() && mine < 0; ++c)
            if (g->isMine(c))
                mine = c;
        page.revealCell(mine);
        QTest::qWait(120);
        page.resize(1100, 760);
        QTRY_VERIFY_WITH_TIMEOUT(!view->isAnimating() && !page.findChildren<Overlay*>().isEmpty(), 8000);
        QTest::qWait(700);
        QCOMPARE(stale(), 0);
    }

    void cardTablesRepaintWhatTheyChange()
    {
        app().setAnimationSpeed(1);
        const auto still = qScopeGuard([] { app().setAnimationSpeed(0); });
        {
            SpadesPage page;
            page.startGame(0, 200);
            page.resize(1200, 820);
            page.show();
            QVERIFY(QTest::qWaitForWindowExposed(&page));
            SpadesSession* s = page.session();
            s->setPace(0.3);
            QTRY_VERIFY_WITH_TIMEOUT(s->userToBid(), 20000);
            QTest::qWait(2700); // the bubbles with the bids have faded
            QCOMPARE(stalePixels(page.table(), 90), 0);
            QVERIFY(s->submitBid(3));
            for (int trick = 0; trick < 3; ++trick) {
                QTRY_VERIFY_WITH_TIMEOUT(s->userToPlay(), 20000);
                QTest::qWait(700);
                QCOMPARE(stalePixels(page.table(), 90), 0);
                QVERIFY(s->submitCard(std::countr_zero(s->game().legalCards())));
            }
        }
        {
            UnoPage page;
            page.startLocal(4, 0, uno::Rules { 500, false });
            page.resize(1200, 820);
            page.show();
            QVERIFY(QTest::qWaitForWindowExposed(&page));
            LocalUnoSession* session = page.localSession();
            session->setPace(0.3);
            for (int turn = 0; turn < 2 && session->game().phase() != uno::Phase::RoundOver; ++turn) {
                QTRY_VERIFY_WITH_TIMEOUT(session->view().myTurn() && !page.table()->isAnimating(), 30000);
                QTest::qWait(1900);
                if (!session->view().myTurn())
                    break;
                QCOMPARE(stalePixels(page.table(), 90), 0);
                QTest::keyClick(&page, Qt::Key_D); // draw, and keep the card if it could be played
                QTest::qWait(700);
                if (session->view().myTurn())
                    QTest::keyClick(&page, Qt::Key_K);
            }
        }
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

    void minesweeperStageWithLivesAndStars()
    {
        MinesweeperPage page;
        page.resize(1300, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.startStage(1);
        QTRY_VERIFY_WITH_TIMEOUT(!page.isPreparing() && page.game()->isGenerated(), 10000);
        const Minesweeper* g = page.game();
        QTRY_VERIFY(g->revealedCount() > 0); // the start area opens by itself
        QVERIFY(!page.isMatchInProgress());  // ... and the clock is still waiting for the player
        QCOMPARE(page.elapsedMs(), qint64(0));
        QCOMPARE(g->livesLeft(), 3);

        // One mine costs a life, not the game.
        int mine = -1;
        for (int c = 0; c < g->cellCount() && mine < 0; ++c)
            if (g->isMine(c))
                mine = c;
        QTest::mouseClick(page.view(), Qt::LeftButton, {}, page.view()->pointForCell(mine).toPoint());
        QCOMPARE(g->livesLeft(), 2);
        QVERIFY(page.isMatchInProgress());
        QVERIFY(!page.coach()->text().isEmpty());
        solveLikeAPlayer(page);
        QCOMPARE(g->state(), Minesweeper::State::Won);
        const UserProfile* user = app().currentUser();
        QCOMPARE(mineprogress::stageStars(user, 1), 2); // cleared in time, but a mine was touched
        QCOMPARE(mineprogress::nextStage(user), 2);
        QVERIFY(user->bestTime(mineprogress::stageTimeKey(1)) > 0);
        QCOMPARE(user->history.front().opponent, QStringLiteral("stage/1"));
        QVERIFY(mineprogress::isUnlocked(user, 4));
        QVERIFY(!mineprogress::isUnlocked(user, 5));

        // The result dialog leads on to the next stage.
        QPushButton* next = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((next = visibleButton(&page, QStringLiteral("Next stage"))) != nullptr, 5000);
        QTest::mouseClick(next, Qt::LeftButton);
        QCOMPARE(page.stage(), 2);
        QCOMPARE(page.panel()->tab(), int(MinesweeperPanel::Stages));

        // Clearing it without a scratch earns all three stars; a worse run never takes them away.
        QTRY_VERIFY_WITH_TIMEOUT(!page.isPreparing() && page.game()->revealedCount() > 0, 10000);
        solveLikeAPlayer(page);
        QCOMPARE(mineprogress::stageStars(user, 2), 3);
        QCOMPARE(mineprogress::totalStars(user), 5);
    }

    void minesweeperHintsExplainAndCostStars()
    {
        MinesweeperPage page;
        page.resize(1300, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.startStage(3);
        QTRY_VERIFY_WITH_TIMEOUT(!page.isPreparing() && page.game()->revealedCount() > 0, 10000);
        const Minesweeper* g = page.game();
        page.giveHint();
        QVERIFY(!page.isAssisted()); // the first press only says what a hint costs
        QVERIFY(!page.view()->hintVisible());
        page.giveHint();
        QVERIFY(page.isAssisted());
        QVERIFY(page.view()->hintVisible());
        QVERIFY(page.coach()->primaryButton()->isVisible());
        const int before = g->revealedCount() + g->flagCount();
        QTest::mouseClick(page.coach()->primaryButton(), Qt::LeftButton); // "Do it"
        QVERIFY(g->revealedCount() + g->flagCount() > before);
        QVERIFY(!page.view()->hintVisible());

        QTest::keyClick(&page, Qt::Key_R);
        QVERIFY(page.view()->riskMapVisible());
        QTest::keyClick(&page, Qt::Key_R);
        QVERIFY(!page.view()->riskMapVisible());

        solveLikeAPlayer(page);
        QCOMPARE(g->state(), Minesweeper::State::Won);
        const UserProfile* user = app().currentUser();
        QCOMPARE(mineprogress::stageStars(user, 3), 1);
        QCOMPARE(user->bestTime(mineprogress::stageTimeKey(3)), 0); // no record with help
    }

    void minesweeperSecondChance()
    {
        MinesweeperPage page;
        page.resize(1300, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.startNew(1, true);
        const Minesweeper* g = page.game();
        page.revealCell(g->index(8, 8));
        const int bestBefore = app().currentUser()->bestTime(MinesweeperPage::recordKey(1));
        int mine = -1;
        for (int c = 0; c < g->cellCount() && mine < 0; ++c)
            if (g->isMine(c))
                mine = c;
        page.revealCell(mine);
        QCOMPARE(g->state(), Minesweeper::State::Lost);
        QCOMPARE(app().currentUser()->history.front().result, QStringLiteral("loss"));
        const int games = int(app().currentUser()->history.size());
        QPushButton* again = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((again = visibleButton(&page, QStringLiteral("Second chance"))) != nullptr, 5000);
        QTest::mouseClick(again, Qt::LeftButton);
        QCOMPARE(g->state(), Minesweeper::State::Playing);
        QVERIFY(g->wasRevived());
        solveLikeAPlayer(page);
        QCOMPARE(g->state(), Minesweeper::State::Won);
        // It stays the loss it was: no second entry, no record.
        QCOMPARE(int(app().currentUser()->history.size()), games);
        QCOMPARE(app().currentUser()->bestTime(MinesweeperPage::recordKey(1)), bestBefore);
    }

    void minesweeperDailyField()
    {
        MinesweeperPage page;
        page.resize(1300, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.openMode(MinesweeperPage::Mode::Daily);
        QTRY_VERIFY_WITH_TIMEOUT(!page.isPreparing() && page.game()->revealedCount() > 0, 20000);
        const UserProfile* user = app().currentUser();
        const qint64 today = mineprogress::today();
        QCOMPARE(mineprogress::dailyStreak(user, today), 0);
        solveLikeAPlayer(page);
        QCOMPARE(page.game()->state(), Minesweeper::State::Won);
        QVERIFY(mineprogress::dailyStars(user, today) >= 2);
        QCOMPARE(mineprogress::dailyStreak(user, today), 1);
        QVERIFY(MinesweeperPage::recordTitle(user->history.front()).contains(mineprogress::dayName(today, false)));
        // A tricky field is laid in the background; leaving meanwhile is harmless.
        page.startClassic(2, MinesweeperPage::Fiendish);
        page.revealCell(page.game()->index(5, 5));
        page.startNew(0, true);
        QTest::qWait(50);
        QVERIFY(!page.isPreparing());
        QVERIFY(!page.game()->isGenerated());
    }

    void minesweeperQuickFlags()
    {
        MinesweeperPage page;
        page.resize(1300, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        bool tried = false;
        for (int attempt = 0; attempt < 30 && !tried; ++attempt) {
            page.startNew(1, true);
            const Minesweeper* g = page.game();
            page.revealCell(g->index(8, 8));
            for (int c = 0; c < g->cellCount() && !tried; ++c) {
                if (!g->isRevealed(c) || g->adjacentMines(c) == 0)
                    continue;
                std::array<int, 8> nb {};
                const int n = g->neighbours(c, nb);
                int hidden = 0;
                for (int k = 0; k < n; ++k)
                    hidden += g->isRevealed(nb[size_t(k)]) ? 0 : 1;
                if (hidden != g->adjacentMines(c))
                    continue;
                QTest::mouseClick(page.view(), Qt::LeftButton, {}, page.view()->pointForCell(c).toPoint());
                QCOMPARE(g->flagCount(), hidden);
                tried = true;
            }
        }
        QVERIFY(tried);
    }

    void homePageSuggestsWhatToPlay()
    {
        HomePage home;
        home.resize(1200, 860);
        home.show();
        QVERIFY(QTest::qWaitForWindowExposed(&home));
        home.refresh();
        QSignalSpy daily(&home, &HomePage::dailyChosen);
        QSignalSpy stage(&home, &HomePage::stageChosen);
        QTest::mouseClick(home.suggestions(), Qt::LeftButton, {}, home.suggestions()->tileRect(0).center().toPoint());
        QTest::mouseClick(home.suggestions(), Qt::LeftButton, {}, home.suggestions()->tileRect(1).center().toPoint());
        QCOMPARE(daily.count(), 1);
        QCOMPARE(stage.count(), 1);
        QCOMPARE(stage.front().front().toInt(), mineprogress::nextStage(app().currentUser()));
    }

    void coachHoldsBackABlunder()
    {
        GamePage page;
        page.resize(1300, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        SessionConfig cfg = makeSessionConfig(GameKind::TicTacToe, MatchMode::Ai, 4, 0, 0, 0);
        cfg.coach = true;
        page.startSession(cfg);
        GameSession* s = page.session();
        QVERIFY(page.coach());
        QVERIFY(s->assisted()); // a game with a coach is not rated
        s->loadMoves({ Move(-1, 0), Move(-1, 4), Move(-1, 2), Move(-1, 1) }); // O threatens 1-4-7
        QTRY_VERIFY(s->isLocalHumanTurn());
        QVERIFY(s->submitHumanMove(Move(-1, 3)));
        QCOMPARE(int(s->moves().size()), 4); // held back
        QCOMPARE(page.coachBar()->tone(), CoachBar::Tone::Warning);
        QVERIFY(page.coachBar()->primaryButton()->isVisible());
        // The good move passes at once.
        QVERIFY(s->submitHumanMove(Move(-1, 7)));
        QVERIFY(s->moves().size() >= 5);
        QCOMPARE(s->moves()[4], Move(-1, 7));

        // Insisting is allowed.
        page.startSession(cfg);
        s = page.session();
        s->loadMoves({ Move(-1, 0), Move(-1, 4), Move(-1, 2), Move(-1, 1) });
        QVERIFY(s->submitHumanMove(Move(-1, 3)));
        QCOMPARE(int(s->moves().size()), 4);
        QTest::mouseClick(page.coachBar()->secondaryButton(), Qt::LeftButton);
        QVERIFY(s->moves().size() >= 5);
        QTRY_VERIFY_WITH_TIMEOUT(s->isOver(), 5000); // and punished
        QCOMPARE(s->resultWinner(), 1);
        page.closeSession();
    }

    void clocksOnlyShowInTimedGames()
    {
        // The main window sets the game up first and shows the page afterwards.
        for (const int minutes : { 0, 5 }) {
            GamePage page;
            page.startSession(makeSessionConfig(GameKind::Chess, MatchMode::Local, 0, 0, minutes * 60000, 0));
            page.resize(1300, 860);
            page.show();
            QVERIFY(QTest::qWaitForWindowExposed(&page));
            int clocks = 0;
            static const QRegularExpression kTime(QStringLiteral("^\\d+:\\d\\d(\\.\\d)?$"));
            for (const QLabel* label : page.findChildren<QLabel*>())
                clocks += label->isVisible() && kTime.match(label->text()).hasMatch();
            QCOMPARE(clocks, minutes ? 2 : 0);
            page.closeSession();
        }
    }

    void reviewFindsTheMistake()
    {
        GamePage page;
        page.resize(1300, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        MatchRecord rec;
        rec.game = QStringLiteral("tictactoe");
        rec.mode = MatchMode::Ai;
        rec.side = 0;
        rec.opponent = QStringLiteral("Robot");
        for (int to : { 0, 4, 2, 1, 3, 7 })
            rec.moves << IGame::encodeMove(Move(-1, to));
        page.startReplay(rec);
        QVERIFY(page.review());
        QTRY_VERIFY_WITH_TIMEOUT(page.review()->isFinished(), 20000);
        const auto& items = page.review()->items();
        QCOMPARE(int(items.size()), 6);
        QCOMPARE(items[4].grade, MoveGrade::Blunder);
        QCOMPARE(items[4].best, Move(-1, 7));
        QCOMPARE(items[5].grade, MoveGrade::Best);
        QVERIFY(page.review()->accuracy(0) < page.review()->accuracy(1));
        QCOMPARE(page.review()->curve().back(), 0.0); // the second player won
        QCOMPARE(page.replayIndex(), 0);
        QTest::keyClick(&page, Qt::Key_K);
        QCOMPARE(page.replayIndex(), 5);
        QCOMPARE(int(page.session()->moves().size()), 5);
        QCOMPARE(page.coachBar()->tone(), CoachBar::Tone::Danger);
        page.replayJump(99);
        QCOMPARE(page.replayIndex(), 6);

        // A game that was given up: the curve still reaches the last move.
        rec.moves = rec.moves.mid(0, 4);
        page.startReplay(rec);
        QTRY_VERIFY_WITH_TIMEOUT(page.review()->isFinished(), 20000);
        QCOMPARE(int(page.review()->curve().size()), 5);
        QVERIFY(page.review()->curve().back() >= 0.0);
        page.closeSession();
        QVERIFY(!page.review());
    }

    void mainWindowMakesRoomForTheGame()
    {
        MainWindow window;
        window.resize(1280, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* sidebar = window.findChild<QFrame*>(QStringLiteral("Sidebar"));
        QVERIFY(sidebar);
        const int full = sidebar->width();
        window.startMinesweeper(0, true);
        QVERIFY(sidebar->width() < full / 2);
        window.setImmersive(true);
        QVERIFY(!sidebar->isVisible());
        QVERIFY(!window.minesweeperPage()->panel()->isVisible());
        QTest::keyClick(&window, Qt::Key_Escape);
        QVERIFY(!window.isImmersive());
        QVERIFY(sidebar->isVisible());
        QVERIFY(window.minesweeperPage()->panel()->isVisible());
        window.minesweeperPage()->closeSession();
        window.navigate(MainWindow::Page::Settings);
        QCOMPARE(sidebar->width(), full);
        app().setBackdrop(3);
        QCOMPARE(app().backdrop(), 3);
        app().setBackdrop(0);
    }

private:
    static QPushButton* visibleButton(QWidget* parent, const QString& text)
    {
        for (QPushButton* b : parent->findChildren<QPushButton*>())
            if (b->isVisible() && b->text() == text)
                return b;
        return nullptr;
    }

    // Plays on with pure logic through the page, exactly like clicking the tiles.
    static void solveLikeAPlayer(MinesweeperPage& page)
    {
        const Minesweeper* g = page.game();
        for (int guard = 0; guard < 3000 && !g->isOver(); ++guard) {
            const MineStep step = g->explainedHint();
            QVERIFY(step.isValid());
            for (int c : step.mines)
                page.toggleFlag(c);
            for (int c : step.safe)
                page.revealCell(c);
        }
    }

    QTemporaryDir m_dir;
};

QTEST_MAIN(NewGamesUiTest)
#include "tst_new_games_ui.moc"
