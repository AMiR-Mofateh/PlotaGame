#include "DemoMode.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "IGame.h"
#include "MainWindow.h"
#include "overlays/GameOver.h"
#include "overlays/GameSetup.h"
#include "pages/GamePage.h"
#include "pages/OnlinePage.h"
#include "widgets/Effects.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFontDatabase>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>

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
    const auto& games = allGames();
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
    for (GameKind kind : allGames()) {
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
