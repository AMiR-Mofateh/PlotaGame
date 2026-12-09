#include "DemoMode.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "IGame.h"
#include "MainWindow.h"
#include "cards/SpadesSession.h"
#include "games/Minesweeper.h"
#include "overlays/GameOver.h"
#include "overlays/GameSetup.h"
#include "pages/GamePage.h"
#include "pages/MinesweeperPage.h"
#include "pages/OnlinePage.h"
#include "pages/SpadesPage.h"
#include "pages/UnoPage.h"
#include "cards/UnoController.h"
#include "cards/UnoTable.h"
#include "games/Uno.h"
#include "net/GameClient.h"
#include "net/GameServer.h"
#include "widgets/Effects.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFontDatabase>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>

#include <bit>
#include <cstdio>
#include <random>

namespace plota {

namespace {

void wait(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

QList<Move> playout(GameKind kind, int plies, uint32_t seed, int level = 1, int timeMs = 60)
{
    auto game = createGame(kind);
    std::atomic<bool> stop(false);
    QList<Move> moves;
    for (int i = 0; i < plies && !game->isOver(); ++i) {
        const Move m = game->think(AiParams { level, seed + uint32_t(i) * 7919u, timeMs }, &stop);
        if (!game->isLegal(m))
            break;
        game->play(m);
        moves << m;
    }
    return moves;
}

QStringList encoded(const QList<Move>& moves)
{
    QStringList out;
    for (const Move& m : moves)
        out << IGame::encodeMove(m);
    return out;
}

void createDemoAccounts()
{
    UserStore::s_iterations = 2000;
    UserStore& store = app().users();
    struct Demo {
        const char* user;
        const char* name;
        const char* color;
        int strength; // percent of wins
        int games;
    };
    const Demo demos[] = {
        { "amir", "Amir Mofateh", "#22d3ee", 68, 46 },
        { "sara", "Sara Ahmadi", "#f472b6", 61, 38 },
        { "mahdi", "Mahdi Habibi", "#a78bfa", 57, 33 },
        { "reza", "Reza Karimi", "#34d399", 49, 27 },
        { "neda", "Neda Rahimi", "#fbbf24", 44, 21 },
    };
    std::mt19937 rng(2024);
    const auto& games = boardGames();
    for (const Demo& d : demos) {
        QString error;
        store.registerUser(QString::fromLatin1(d.user), QString::fromLatin1(d.name), QString(), QString(),
                           QStringLiteral("plota-demo-2026"), &error);
        UserProfile* u = store.find(QString::fromLatin1(d.user));
        if (!u)
            continue;
        u->avatarColor = QString::fromLatin1(d.color);
        u->created = QDateTime::currentDateTime().addDays(-120 - int(rng() % 90));
        for (int i = 0; i < d.games; ++i) {
            const GameKind kind = games[rng() % games.size()];
            MatchRecord rec;
            rec.game = QString::fromLatin1(gameInfo(kind).id);
            rec.mode = (rng() % 5 == 0) ? MatchMode::Online : MatchMode::Ai;
            rec.aiLevel = rec.mode == MatchMode::Ai ? int(rng() % 4) : -1;
            rec.opponent = rec.mode == MatchMode::Ai ? QCoreApplication::translate("plota::GameSetup", "Plota AI (%1)").arg(aiLevelName(rec.aiLevel))
                                                     : QStringLiteral("Guest %1").arg(rng() % 90 + 10);
            const int roll = int(rng() % 100);
            rec.result = roll < d.strength ? QStringLiteral("win") : (roll < d.strength + 10 ? QStringLiteral("draw") : QStringLiteral("loss"));
            rec.reason = QStringLiteral("resign");
            rec.side = int(rng() % 2);
            rec.rated = true;
            rec.date = QDateTime::currentDateTime().addSecs(-qint64(d.games - i) * 3600 * 7);
            rec.durationSec = 60 + int(rng() % 900);
            if (QLatin1String(d.user) == QLatin1String("amir") && i >= d.games - 6) {
                const QList<Move> moves = playout(kind, 24 + int(rng() % 30), uint32_t(i + 11), 1, 30);
                rec.moves = encoded(moves);
            }
            store.recordMatch(*u, rec, rec.mode == MatchMode::Ai ? aiRating(rec.aiLevel) : 1300);
        }
        // Spades against the computer and some Minesweeper records.
        const int spadesGames = 3 + int(rng() % 5);
        for (int i = 0; i < spadesGames; ++i) {
            MatchRecord rec;
            rec.game = QStringLiteral("spades");
            rec.mode = MatchMode::Ai;
            rec.aiLevel = int(rng() % 4);
            rec.opponent = QCoreApplication::translate("plota::GameSetup", "Plota AI (%1)").arg(aiLevelName(rec.aiLevel));
            rec.result = int(rng() % 100) < d.strength ? QStringLiteral("win") : QStringLiteral("loss");
            rec.reason = QStringLiteral("target");
            rec.rated = true;
            rec.date = QDateTime::currentDateTime().addSecs(-qint64(i + 1) * 3600 * 11);
            rec.durationSec = 600 + int(rng() % 900);
            store.recordMatch(*u, rec, aiRating(rec.aiLevel));
        }
        for (int level = 0; level < kMinesweeperLevels; ++level) {
            const int played = 2 + int(rng() % 5);
            for (int i = 0; i < played; ++i) {
                MatchRecord rec;
                rec.game = QStringLiteral("minesweeper");
                rec.mode = MatchMode::Solo;
                rec.aiLevel = level;
                rec.opponent = QString::fromLatin1(minesweeperLevel(level).id);
                const bool won = int(rng() % 100) < d.strength - level * 12;
                rec.result = won ? QStringLiteral("win") : QStringLiteral("loss");
                rec.reason = won ? QStringLiteral("cleared") : QStringLiteral("mine");
                rec.durationSec = 20 + level * 60 + int(rng() % 120);
                rec.date = QDateTime::currentDateTime().addSecs(-qint64(level * 7 + i + 1) * 3600 * 5);
                store.recordMatch(*u, rec, 0);
                if (won) {
                    static const int kBase[3] = { 6000, 38000, 115000 };
                    static const int kSpread[3] = { 14000, 50000, 140000 };
                    store.recordBestTime(*u, MinesweeperPage::recordKey(level), kBase[level] + int(rng() % uint32_t(kSpread[level])));
                }
            }
        }
    }
    store.save();
}

void dismissOverlays(QWidget* window)
{
    for (Overlay* o : window->findChildren<Overlay*>())
        o->dismiss(0);
    for (Confetti* c : window->findChildren<Confetti*>())
        c->deleteLater();
}

// Abandons any running match silently and returns to the game library.
void leaveToHome(MainWindow& window)
{
    window.gamePage()->closeSession();
    window.minesweeperPage()->closeSession();
    window.spadesPage()->closeSession();
    window.unoPage()->closeSession();
    dismissOverlays(&window);
    window.navigate(MainWindow::Page::Home);
    wait(250);
}

// Plays our seat at an UNO table: the first legal card (red for wilds), UNO when needed.
void playUnoTurn(UnoPage* page)
{
    UnoController* c = page->controller();
    if (!c)
        return;
    const uno::PlayerView& v = c->view();
    if (!v.myTurn())
        return;
    const auto options = v.playable();
    if (!options.empty()) {
        if (v.hand.size() == 2 && !page->unoArmed())
            page->pressUno();
        page->playCard(options.front(), uno::Red);
    } else if (v.phase == uno::Phase::Drawn) {
        page->keepCard();
    } else {
        page->drawCard();
    }
}

} // namespace

int runSmokeTest()
{
    QTemporaryDir dir;
    app().initialize(dir.path());
    app().setOffline(true);
    UserStore::s_iterations = 1000;
    auto fail = [](const char* what) {
        std::fprintf(stderr, "SMOKE TEST FAILED: %s\n", what);
        return 1;
    };
    if (!QFontDatabase::families().contains(QStringLiteral("Vazirmatn")))
        return fail("bundled font not loaded");
    QTranslator translator;
    if (!translator.load(QStringLiteral(":/i18n/plota_fa.qm")))
        return fail("Persian translation missing");
    QString error;
    if (app().users().registerUser(QStringLiteral("smoke"), QStringLiteral("Smoke Test"), {}, {}, QStringLiteral("password123"), &error).isEmpty())
        return fail("could not create an account");
    app().signIn(app().users().find(QStringLiteral("smoke")), false);
    app().setSoundEnabled(false);
    std::printf("Plota %s smoke test\n  account    ok\n", PLOTA_VERSION);

    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1280, 800);
    window.show();
    wait(200);
    std::printf("  window     ok\n");
    for (GameKind kind : boardGames()) {
        std::printf("  %-10s ", gameInfo(kind).id);
        SessionConfig cfg;
        cfg.kind = kind;
        cfg.mode = MatchMode::Ai;
        cfg.userSeat = -1;
        for (int s = 0; s < 2; ++s) {
            cfg.seats[s].kind = SeatKind::Ai;
            cfg.seats[s].aiLevel = 0;
            cfg.seats[s].name = QStringLiteral("Bot %1").arg(s + 1);
            cfg.seats[s].color = s ? QColor(0xF4, 0x72, 0xB6) : QColor(0x22, 0xD3, 0xEE);
        }
        window.startGame(cfg);
        QElapsedTimer timer;
        timer.start();
        while (window.gamePage()->session()->moves().size() < 2 && !window.gamePage()->session()->isOver() && timer.elapsed() < 8000)
            wait(50);
        if (window.gamePage()->session()->moves().size() < 2 && !window.gamePage()->session()->isOver())
            return fail(gameInfo(kind).id);
        std::printf("ok (%lld moves)\n", qlonglong(window.gamePage()->session()->moves().size()));
        dismissOverlays(&window);
    }
    // Minesweeper: an Intermediate guess-free field cleared with the built-in hints only.
    {
        std::printf("  %-10s ", "minesweeper");
        leaveToHome(window);
        window.startMinesweeper(1, true);
        wait(150);
        MinesweeperPage* page = window.minesweeperPage();
        const Minesweeper* g = page->game();
        page->revealCell(g->index(g->cols() / 2, g->rows() / 2));
        for (int guard = 0; guard < 5000 && !g->isOver(); ++guard) {
            const auto h = g->hint();
            if (!h)
                break;
            if (h->mine)
                page->toggleFlag(h->cell);
            else
                page->revealCell(h->cell);
        }
        if (g->isGuessFree() && g->state() != Minesweeper::State::Won)
            return fail("minesweeper");
        std::printf("ok (%s, 3BV %d)\n", g->state() == Minesweeper::State::Won ? "cleared" : "stuck", g->threeBV());
        wait(900);
        dismissOverlays(&window);
    }
    // Spades: the computer plays a whole hand for all four seats.
    {
        std::printf("  %-10s ", "spades");
        leaveToHome(window);
        window.startSpades(1, 300);
        SpadesSession* s = window.spadesPage()->session();
        s->setPace(0.0);
        s->setAutoPlay(true);
        QElapsedTimer timer;
        timer.start();
        while (s->game().history().empty() && timer.elapsed() < 30000)
            wait(40);
        if (s->game().history().empty())
            return fail("spades");
        const SpadesHandSummary& h = s->game().history().front();
        std::printf("ok (hand 1: %d / %d)\n", h.total[0], h.total[1]);
        window.spadesPage()->closeSession();
        dismissOverlays(&window);
    }
    // UNO: a single round against three computer players.
    {
        std::printf("  %-10s ", "uno");
        leaveToHome(window);
        window.startUno(3, 1, 0, false);
        UnoPage* page = window.unoPage();
        auto* session = page->localSession();
        if (!session)
            return fail("uno");
        session->setPace(0.0);
        QElapsedTimer timer;
        timer.start();
        int actions = 0;
        while (session->game().phase() != uno::Phase::GameOver && timer.elapsed() < 30000) {
            if (session->view().myTurn()) {
                playUnoTurn(page);
                ++actions;
            }
            wait(5);
        }
        if (session->game().phase() != uno::Phase::GameOver || session->game().totalCards() != uno::kDeckSize)
            return fail("uno");
        std::printf("ok (%d turns of ours, %s won)\n", actions, qPrintable(session->seats()[session->game().gameWinner()].name));
        wait(300);
        page->closeSession();
        dismissOverlays(&window);
    }
    std::printf("  pages      ");
    for (auto page : { MainWindow::Page::Online, MainWindow::Page::Profile, MainWindow::Page::Leaderboard, MainWindow::Page::Settings }) {
        window.navigate(page);
        wait(120);
    }
    std::printf("ok\n");
    std::printf("Smoke test passed: Plota %s\n", PLOTA_VERSION);
    return 0;
}

int runScreenshots(const QString& outputDir, const QString& language)
{
    QDir().mkpath(outputDir);
    QTemporaryDir dir;
    app().initialize(dir.path());
    app().setLanguage(language);
    app().setOffline(true);
    app().setSoundEnabled(false);
    createDemoAccounts();

    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1440, 900);
    window.show();
    auto shot = [&](const QString& name, int settleMs = 700) {
        wait(settleMs);
        const QString path = QDir(outputDir).filePath(name + QStringLiteral(".png"));
        window.grab().save(path);
        std::printf("saved %s\n", qPrintable(path));
    };

    shot(QStringLiteral("01-sign-in"), 900);
    app().signIn(app().users().find(QStringLiteral("amir")), false);
    shot(QStringLiteral("02-home"), 900);

    window.openSetup(GameKind::Chess);
    shot(QStringLiteral("03-new-game"), 700);
    dismissOverlays(&window);
    wait(400);

    struct Scene {
        GameKind kind;
        int plies;
        int level;
        const char* name;
    };
    const Scene scenes[] = {
        { GameKind::Chess, 18, 2, "04-chess" },
        { GameKind::ConnectFour, 12, 1, "05-connect-four" },
        { GameKind::Othello, 22, 1, "06-othello" },
        { GameKind::Checkers, 16, 1, "07-checkers" },
        { GameKind::Gomoku, 16, 2, "08-gomoku" },
        { GameKind::DotsAndBoxes, 34, 1, "09-dots-and-boxes" },
        { GameKind::Mancala, 10, 1, "10-mancala" },
        { GameKind::TicTacToe, 4, 0, "11-tic-tac-toe" },
    };
    for (const Scene& scene : scenes) {
        const SessionConfig cfg = makeSessionConfig(scene.kind, MatchMode::Ai, 2, 0, scene.kind == GameKind::Chess ? 300000 : 0,
                                                    scene.kind == GameKind::Chess ? 2000 : 0);
        window.startGame(cfg);
        GameSession* session = window.gamePage()->session();
        QList<Move> moves = playout(scene.kind, scene.plies, 1234, scene.level, 120);
        // Make sure it is the human's turn for a natural "Your turn" screen.
        auto probe = createGame(scene.kind);
        for (const Move& m : moves)
            probe->play(m);
        if (!probe->isOver() && probe->toMove() != 0 && !moves.isEmpty())
            moves.removeLast();
        session->loadMoves(moves);
        shot(QString::fromLatin1(scene.name), 900);
    }

    // A finished game with the result dialog.
    {
        const SessionConfig cfg = makeSessionConfig(GameKind::ConnectFour, MatchMode::Ai, 1, 0, 0, 0);
        window.startGame(cfg);
        GameSession* session = window.gamePage()->session();
        session->loadMoves({ Move(-1, 3), Move(-1, 2), Move(-1, 3), Move(-1, 2), Move(-1, 3), Move(-1, 4) });
        wait(300);
        session->submitHumanMove(Move(-1, 3));
        shot(QStringLiteral("12-victory"), 2200);
        dismissOverlays(&window);
        wait(400);
    }

    leaveToHome(window);
    window.openSetup(GameKind::Spades);
    shot(QStringLiteral("19-spades-setup"), 700);
    dismissOverlays(&window);
    wait(300);
    window.openSetup(GameKind::Minesweeper);
    shot(QStringLiteral("20-minesweeper-setup"), 700);
    dismissOverlays(&window);
    wait(300);

    // Minesweeper half way through an Intermediate board.
    {
        window.startMinesweeper(1, true);
        MinesweeperPage* page = window.minesweeperPage();
        const Minesweeper* g = page->game();
        page->revealCell(g->index(g->cols() / 2, g->rows() / 2));
        const int target = g->safeCellCount() * 55 / 100;
        for (int guard = 0; guard < 5000 && !g->isOver() && g->revealedCount() < target; ++guard) {
            const auto h = g->hint();
            if (!h)
                break;
            if (h->mine || guard % 3 == 0) {
                // Flag the mines the solver knows about so the board shows some flags.
                for (const auto& d : g->deductions())
                    if (d.mine && !g->isFlagged(d.cell))
                        page->toggleFlag(d.cell);
            }
            if (!h->mine)
                page->revealCell(h->cell);
        }
        page->addDemoTime(47300);
        shot(QStringLiteral("17-minesweeper"), 1200);

        // The same board a quarter of a second after stepping on a mine: blast, shock wave
        // and the chain reaction starting.
        int mine = -1;
        for (int c = 0; c < g->cellCount() && mine < 0; ++c)
            if (g->isMine(c) && !g->isFlagged(c) && !g->isRevealed(c))
                mine = c;
        if (mine >= 0) {
            page->revealCell(mine);
            shot(QStringLiteral("23-minesweeper-boom"), 330);
        }
        wait(1700);
        dismissOverlays(&window);

        // A cleared board mid-celebration: flags dropping in, sparkles and fireworks.
        window.startMinesweeper(1, true);
        wait(900);
        const Minesweeper* won = page->game();
        auto solve = [&](int leaveSafe) {
            for (int guard = 0; guard < 5000 && !won->isOver(); ++guard) {
                if (won->isGenerated() && won->safeCellCount() - won->revealedCount() <= leaveSafe)
                    return;
                const auto h = won->hint();
                if (!h)
                    return;
                if (h->mine)
                    page->toggleFlag(h->cell);
                else
                    page->revealCell(h->cell);
            }
        };
        const int speed = app().animationSpeed();
        app().setAnimationSpeed(0); // build the position instantly, animate only the finish
        page->revealCell(won->index(won->cols() / 2, won->rows() / 2));
        solve(1);
        app().setAnimationSpeed(speed);
        page->addDemoTime(74300);
        wait(250);
        solve(0);
        if (won->state() == Minesweeper::State::Won)
            shot(QStringLiteral("24-minesweeper-win"), 560);
        wait(1500);
        dismissOverlays(&window);
        leaveToHome(window);
    }
    // Spades: bidding, the middle of a hand and the hand summary.
    {
        window.startSpades(2, 300);
        SpadesSession* s = window.spadesPage()->session();
        QElapsedTimer timer;
        timer.start();
        while (!s->userToBid() && timer.elapsed() < 30000)
            wait(30);
        shot(QStringLiteral("21-spades-bid"), 700);
        s->setPace(0.0);
        s->submitBid(Spades::chooseBid(s->game(), s->userSeat(), 2, 7));
        s->setAutoPlay(true);
        timer.restart();
        while (s->game().tricksPlayed() < 4 && timer.elapsed() < 30000)
            wait(30);
        s->setAutoPlay(false);
        s->setPace(1.0);
        timer.restart();
        while (!s->userToPlay() && timer.elapsed() < 30000)
            wait(30);
        shot(QStringLiteral("18-spades"), 900);
        s->setPace(0.0);
        timer.restart();
        while (s->game().history().empty() && timer.elapsed() < 60000) {
            if (s->userToPlay())
                s->submitCard(std::countr_zero(s->game().legalCards()));
            wait(20);
        }
        shot(QStringLiteral("22-spades-summary"), 900);
        leaveToHome(window);
    }
    // UNO: the new-game dialog and a table on our turn.
    {
        dismissOverlays(&window);
        wait(300);
        window.openSetup(GameKind::Uno);
        shot(QStringLiteral("25-uno-setup"), 700);
        dismissOverlays(&window);
        wait(300);
        window.startUno(4, 1, 200, false);
        UnoPage* page = window.unoPage();
        LocalUnoSession* session = page->localSession();
        QElapsedTimer timer;
        timer.start();
        int ourTurns = 0;
        while (session && timer.elapsed() < 45000) {
            const uno::PlayerView& v = session->view();
            if (v.phase == uno::Phase::RoundOver) {
                dismissOverlays(&window);
                session->nextRound();
            } else if (v.myTurn() && !page->table()->isAnimating()) {
                if (ourTurns >= 3 && v.playable().size() >= 2 && v.hand.size() >= 5)
                    break;
                playUnoTurn(page);
                ++ourTurns;
            }
            wait(40);
        }
        shot(QStringLiteral("26-uno"), 700);
        leaveToHome(window);
    }
    // UNO online: a table on a local server, filled up with computer players.
    {
        GameServer server;
        QString serverError;
        UserProfile* user = app().currentUser();
        if (user && server.start(0, QStringLiteral("Plota LAN party"), false, &serverError, QHostAddress::LocalHost)) {
            window.navigate(MainWindow::Page::Online);
            window.client()->connectToServer(QStringLiteral("127.0.0.1"), server.port(), user->displayName, user->overallRating(),
                                             user->avatarColor);
            QElapsedTimer timer;
            timer.start();
            while (!window.client()->isConnected() && timer.elapsed() < 5000)
                wait(30);
            window.onlinePage()->preselectGame(GameKind::Uno);
            window.client()->createUnoRoom(5, 200, false);
            wait(400);
            for (int k = 0; k < 3; ++k) {
                window.client()->addBot(k == 0 ? 2 : 1);
                wait(150);
            }
            shot(QStringLiteral("27-uno-lobby"), 700);
            window.client()->beginGame();
            timer.restart();
            while (timer.elapsed() < 30000) {
                UnoController* c = window.unoPage()->controller();
                if (window.currentPage() == MainWindow::Page::Uno && c && c->isOnline() && c->isReady() && c->view().myTurn() &&
                    !window.unoPage()->table()->isAnimating())
                    break;
                wait(40);
            }
            shot(QStringLiteral("28-uno-online"), 800);
            window.unoPage()->closeSession();
            window.client()->disconnectFromServer();
            wait(200);
            server.stop();
        }
        leaveToHome(window);
    }

    window.navigate(MainWindow::Page::Profile);
    shot(QStringLiteral("13-profile"), 900);
    window.navigate(MainWindow::Page::Leaderboard);
    shot(QStringLiteral("14-leaderboard"), 900);
    window.navigate(MainWindow::Page::Online);
    shot(QStringLiteral("15-online"), 900);
    window.navigate(MainWindow::Page::Settings);
    shot(QStringLiteral("16-settings"), 900);
    return 0;
}

} // namespace plota
