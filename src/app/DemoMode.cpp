#include "DemoMode.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "IGame.h"
#include "MainWindow.h"
#include "cards/SpadesSession.h"
#include "game/MinesweeperProgress.h"
#include "game/MinesweeperView.h"
#include "games/Minesweeper.h"
#include "games/MinesweeperStages.h"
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
            rec.aiLevel = rec.mode == MatchMode::Ai ? int(rng() % 4) : -1; // nobody has beaten the Master yet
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
                const bool won = int(rng() % 100) < d.strength - level * 14;
                rec.result = won ? QStringLiteral("win") : QStringLiteral("loss");
                rec.reason = won ? QStringLiteral("cleared") : QStringLiteral("mine");
                rec.durationSec = 20 + level * 60 + int(rng() % 120);
                rec.date = QDateTime::currentDateTime().addSecs(-qint64(level * 7 + i + 1) * 3600 * 5);
                store.recordMatch(*u, rec, 0);
                if (won) {
                    static const int kBase[kMinesweeperLevels] = { 6000, 38000, 115000, 210000, 390000 };
                    static const int kSpread[kMinesweeperLevels] = { 14000, 50000, 140000, 190000, 260000 };
                    store.recordBestTime(*u, MinesweeperPage::recordKey(level), kBase[level] + int(rng() % uint32_t(kSpread[level])));
                }
            }
        }
        // The campaign and a few daily fields.
        const int cleared = d.strength * 2 / 3;
        for (int stage = 1; stage <= cleared; ++stage) {
            MatchRecord rec;
            rec.game = QStringLiteral("minesweeper");
            rec.mode = MatchMode::Solo;
            rec.opponent = QStringLiteral("stage/%1").arg(stage);
            rec.result = QStringLiteral("win");
            rec.reason = QStringLiteral("cleared");
            rec.durationSec = minesweeperStage(stage).parSeconds;
            rec.date = QDateTime::currentDateTime().addDays(-3).addSecs(-qint64(cleared - stage) * 3600 * 9);
            store.recordMatch(*u, rec, 0);
            store.raiseProgress(*u, mineprogress::stageStarsKey(stage), stage % 5 == 4 ? 2 : (stage % 7 == 6 ? 1 : 3));
            store.recordBestTime(*u, mineprogress::stageTimeKey(stage), minesweeperStage(stage).parSeconds * 700 + int(rng() % 9000));
        }
        for (int back = 1; back <= 1 + d.strength / 15; ++back) {
            const qint64 day = mineprogress::today() - back;
            store.raiseProgress(*u, mineprogress::dailyStarsKey(day), 2 + back % 2);
            store.recordBestTime(*u, mineprogress::dailyTimeKey(day), 70000 + int(rng() % 60000));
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

// Plays a Minesweeper field with pure logic until `share` of the safe tiles is open.
void playMines(MinesweeperPage* page, double share)
{
    const Minesweeper* g = page->game();
    const int speed = app().animationSpeed();
    app().setAnimationSpeed(0); // build the position at once
    if (!g->isGenerated())
        page->revealCell(g->index(g->cols() / 2, g->rows() / 2));
    for (int guard = 0; guard < 5000 && !g->isOver() && g->revealedCount() < share * g->safeCellCount(); ++guard) {
        const MineStep step = g->explainedHint();
        if (!step.isValid())
            break;
        for (int c : step.mines)
            page->toggleFlag(c);
        for (int c : step.safe)
            page->revealCell(c);
    }
    app().setAnimationSpeed(speed);
}

void waitForField(MinesweeperPage* page)
{
    QElapsedTimer timer;
    timer.start();
    while ((page->isPreparing() || !page->game()->isGenerated()) && timer.elapsed() < 20000)
        wait(30);
    wait(500);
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
        // A campaign stage with tricky logic, built in the background and cleared with explained steps.
        std::printf("  %-10s ", "stage");
        page->startStage(23);
        waitForField(page);
        g = page->game();
        for (int guard = 0; guard < 5000 && !g->isOver(); ++guard) {
            const MineStep step = g->explainedHint();
            if (!step.isValid())
                break;
            for (int c : step.mines)
                page->toggleFlag(c);
            for (int c : step.safe)
                page->revealCell(c);
        }
        const int stars = mineprogress::stageStars(app().currentUser(), 23);
        if (g->state() != Minesweeper::State::Won || stars != 3)
            return fail("minesweeper stage");
        std::printf("ok (%d stars)\n", stars);
        wait(900);
        dismissOverlays(&window);
    }
    // The review of a lost game finds the mistake.
    {
        std::printf("  %-10s ", "review");
        leaveToHome(window);
        MatchRecord rec;
        rec.game = QStringLiteral("tictactoe");
        rec.mode = MatchMode::Ai;
        for (int to : { 0, 4, 2, 1, 3, 7 })
            rec.moves << IGame::encodeMove(Move(-1, to));
        window.gamePage()->startReplay(rec);
        window.navigate(MainWindow::Page::Game);
        QElapsedTimer timer;
        timer.start();
        while (!window.gamePage()->review()->isFinished() && timer.elapsed() < 20000)
            wait(40);
        if (window.gamePage()->review()->count(0, MoveGrade::Blunder) != 1)
            return fail("review");
        std::printf("ok (accuracy %d%% / %d%%)\n", int(window.gamePage()->review()->accuracy(0)), int(window.gamePage()->review()->accuracy(1)));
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

int runScreenshots(const QString& outputDir, const QString& language, const QString& only, const QSize& size)
{
    QDir().mkpath(outputDir);
    QTemporaryDir dir;
    app().initialize(dir.path());
    app().setLanguage(language);
    app().setOffline(true);
    app().setSoundEnabled(false);
    createDemoAccounts();
    const QStringList groups = only.split(QLatin1Char(','), Qt::SkipEmptyParts);
    const auto wanted = [&](const char* group) { return groups.isEmpty() || groups.contains(QLatin1String(group)); };

    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(size);
    window.show();
    auto shot = [&](const QString& name, int settleMs = 700) {
        wait(settleMs);
        const QString path = QDir(outputDir).filePath(name + QStringLiteral(".png"));
        window.grab().save(path);
        std::printf("saved %s\n", qPrintable(path));
    };

    if (wanted("home"))
        shot(QStringLiteral("01-sign-in"), 900);
    app().signIn(app().users().find(QStringLiteral("amir")), false);
    if (wanted("home")) {
        shot(QStringLiteral("02-home"), 900);
        window.openSetup(GameKind::Chess);
        shot(QStringLiteral("03-new-game"), 700);
        dismissOverlays(&window);
        wait(400);
    }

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
        { GameKind::UltimateTicTacToe, 26, 2, "33-ultimate" },
    };
    for (const Scene& scene : scenes) {
        if (!wanted("boards"))
            break;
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
    if (wanted("boards")) {
        const SessionConfig cfg = makeSessionConfig(GameKind::ConnectFour, MatchMode::Ai, 1, 0, 0, 0);
        window.startGame(cfg);
        GameSession* session = window.gamePage()->session();
        session->loadMoves({ Move(-1, 3), Move(-1, 2), Move(-1, 3), Move(-1, 2), Move(-1, 3), Move(-1, 4) });
        wait(300);
        session->submitHumanMove(Move(-1, 3));
        shot(QStringLiteral("12-victory"), 2200);
        dismissOverlays(&window);
        wait(400);
        leaveToHome(window);
    }

    // The coach asks before a blunder, and a finished game is looked through move by move.
    if (wanted("coach")) {
        SessionConfig cfg = makeSessionConfig(GameKind::Chess, MatchMode::Ai, 2, 0, 0, 0);
        cfg.coach = true;
        window.startGame(cfg);
        GamePage* page = window.gamePage();
        GameSession* session = page->session();
        QList<Move> moves = playout(GameKind::Chess, 20, 77, 2, 120);
        if (moves.size() % 2 != 0)
            moves.removeLast();
        session->loadMoves(moves);
        wait(1300);
        MoveList legal;
        session->game().legalMoves(legal);
        std::atomic<bool> stop(false);
        const Analysis a = session->game().analyze(900, &stop);
        for (const ScoredMove& s : a.moves) {
            // A plausible-looking mistake, not the very worst move.
            if (session->game().winChance(a.moves.front().score) - session->game().winChance(s.score) > 0.28) {
                session->submitHumanMove(s.move);
                break;
            }
        }
        shot(QStringLiteral("36-coach"), 700);

        MatchRecord rec;
        rec.game = QStringLiteral("chess");
        rec.mode = MatchMode::Ai;
        rec.opponent = QCoreApplication::translate("plota::GameSetup", "Plota AI (%1)").arg(aiLevelName(1));
        // One side plays a little stronger than the other.
        auto game = createGame(GameKind::Chess);
        for (int i = 0; i < 64 && !game->isOver(); ++i) {
            const Move m = game->think(AiParams { i % 2 == 0 ? 1 : 0, 4711u + uint32_t(i) * 7919u, 60 }, &stop);
            rec.moves << IGame::encodeMove(m);
            game->play(m);
        }
        page->startReplay(rec);
        QElapsedTimer timer;
        timer.start();
        while (page->review() && !page->review()->isFinished() && timer.elapsed() < 30000)
            wait(50);
        page->replayJump(24);
        page->nextKeyMoment();
        shot(QStringLiteral("37-analysis"), 900);
        leaveToHome(window);
    }

    if (wanted("mines")) {
        window.openSetup(GameKind::Minesweeper);
        shot(QStringLiteral("20-minesweeper-setup"), 700);
        dismissOverlays(&window);
        wait(300);

        MinesweeperPage* page = window.minesweeperPage();
        const auto start = [&](auto begin, double share, qint64 clockMs) {
            begin();
            window.navigate(MainWindow::Page::Minesweeper);
            waitForField(page);
            playMines(page, share);
            page->addDemoTime(clockMs);
        };
        // Classic: half way through an Expert field.
        start([&] { window.startMinesweeper(2, true); }, 0.5, 97300);
        shot(QStringLiteral("17-minesweeper"), 900);
        // The same field just after stepping on a mine.
        const Minesweeper* g = page->game();
        int mine = -1;
        for (int c = 0; c < g->cellCount() && mine < 0; ++c)
            if (g->isMine(c) && !g->isFlagged(c) && !g->isRevealed(c))
                mine = c;
        if (mine >= 0) {
            page->revealCell(mine);
            shot(QStringLiteral("23-minesweeper-boom"), 330);
            shot(QStringLiteral("34-minesweeper-second-chance"), 1700);
        }
        dismissOverlays(&window);
        page->closeSession();
        // Campaign: the heart at the end of the first chapter, cleared with three stars.
        start([&] { page->startStage(10); }, 0.45, 31000);
        shot(QStringLiteral("29-minesweeper-stage"), 700);
        playMines(page, 0.97);
        for (int guard = 0; guard < 200 && !page->game()->isOver(); ++guard) {
            const MineStep step = page->game()->explainedHint();
            for (int c : step.mines)
                page->toggleFlag(c);
            for (int c : step.safe)
                page->revealCell(c);
        }
        shot(QStringLiteral("24-minesweeper-win"), 620);
        shot(QStringLiteral("35-minesweeper-stars"), 3200);
        dismissOverlays(&window);
        page->closeSession();
        // An explained hint and the risk map.
        start([&] { page->startStage(24); }, 0.4, 64000);
        for (int guard = 0; guard < 400 && !page->game()->isOver(); ++guard) {
            const MineStep step = page->game()->explainedHint();
            if (step.rule == MineRule::Pair || step.rule == MineRule::Chain)
                break;
            for (int c : step.mines)
                page->toggleFlag(c);
            for (int c : step.safe)
                page->revealCell(c);
        }
        page->giveHint();
        page->giveHint(); // the first one asks whether help is welcome
        shot(QStringLiteral("30-minesweeper-hint"), 700);
        page->closeSession();
        start([&] { page->startStage(43); }, 0.35, 122000);
        page->toggleRiskMap();
        page->toggleRiskMap();
        shot(QStringLiteral("31-minesweeper-risk"), 700);
        page->closeSession();
        start([&] { page->startDaily(mineprogress::today()); }, 0.3, 41000);
        shot(QStringLiteral("32-minesweeper-daily"), 700);
        page->closeSession();
        leaveToHome(window);
    }
    if (wanted("spades")) {
        window.openSetup(GameKind::Spades);
        shot(QStringLiteral("19-spades-setup"), 700);
        dismissOverlays(&window);
        wait(300);
    }
    // Spades: bidding, the middle of a hand and the hand summary.
    if (wanted("spades")) {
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
    if (wanted("uno")) {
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
    if (wanted("online")) {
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

    if (wanted("pages")) {
        window.navigate(MainWindow::Page::Profile);
        shot(QStringLiteral("13-profile"), 900);
        window.navigate(MainWindow::Page::Leaderboard);
        shot(QStringLiteral("14-leaderboard"), 900);
        window.navigate(MainWindow::Page::Online);
        shot(QStringLiteral("15-online"), 900);
        window.navigate(MainWindow::Page::Settings);
        shot(QStringLiteral("16-settings"), 900);
    }
    return 0;
}

} // namespace plota
