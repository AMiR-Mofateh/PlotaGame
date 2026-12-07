// Drives every board view with simulated mouse input and checks that the clicked
// move reaches the game session (hit-testing, selection, drag & drop, promotion,
// flipped boards).
#include "AppContext.h"
#include "GameInfo.h"
#include "game/BoardView.h"
#include "game/GameSession.h"
#include "games/Chess.h"

#include <QTemporaryDir>
#include <QtTest>

#include <random>

using namespace plota;

namespace {

SessionConfig humans(GameKind kind)
{
    SessionConfig cfg;
    cfg.kind = kind;
    cfg.mode = MatchMode::Local;
    cfg.seats[0].name = QStringLiteral("One");
    cfg.seats[1].name = QStringLiteral("Two");
    cfg.userSeat = 0;
    return cfg;
}

void click(QWidget* w, const QPointF& p)
{
    QTest::mouseMove(w, p.toPoint());
    QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier, p.toPoint());
}

// Plays `count` random legal moves by clicking on the board.
void playByClicks(BoardView* view, GameSession* session, int count, std::mt19937& rng)
{
    for (int i = 0; i < count && !session->isOver(); ++i) {
        MoveList legal;
        session->game().legalMoves(legal);
        QVERIFY(!legal.empty());
        // Chess/checkers promotions need an extra dialog step; skip them here.
        Move m;
        for (int tries = 0; tries < 20; ++tries) {
            m = legal[int(rng() % unsigned(legal.size()))];
            if (m.flag == 0 || session->kind() != GameKind::Chess)
                break;
        }
        const int before = int(session->moves().size());
        if (m.from >= 0)
            click(view, view->pointForMove(m, true));
        click(view, view->pointForMove(m, false));
        QTRY_COMPARE_WITH_TIMEOUT(int(session->moves().size()), before + 1, 2000);
        QCOMPARE(session->moves().last(), m);
    }
}

} // namespace

class BoardInputTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        app().initialize(m_dir.path());
        app().setOffline(true);
        app().setSoundEnabled(false);
        app().setAnimationSpeed(0);
    }

    void clicksBecomeMoves_data()
    {
        QTest::addColumn<int>("kind");
        QTest::addColumn<int>("perspective");
        for (GameKind kind : boardGames()) {
            QTest::newRow(gameInfo(kind).id) << int(kind) << 0;
            if (kind == GameKind::Chess || kind == GameKind::Checkers || kind == GameKind::Mancala)
                QTest::newRow(QByteArray(gameInfo(kind).id) + " flipped") << int(kind) << 1;
        }
    }

    void clicksBecomeMoves()
    {
        QFETCH(int, kind);
        QFETCH(int, perspective);
        GameSession session(humans(GameKind(kind)));
        std::unique_ptr<BoardView> view(createBoardView(GameKind(kind)));
        view->resize(720, 640);
        view->setPerspective(perspective);
        view->setSession(&session);
        view->show();
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
        session.start();
        std::mt19937 rng(uint32_t(kind * 31 + perspective));
        playByClicks(view.get(), &session, 12, rng);
    }

    void chessDragAndDropAndPromotion()
    {
        GameSession session(humans(GameKind::Chess));
        std::unique_ptr<BoardView> view(createBoardView(GameKind::Chess));
        view->resize(700, 700);
        view->setSession(&session);
        view->show();
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
        session.start();
        auto sq = [](const char* name) { return (name[1] - '1') * 8 + (name[0] - 'a'); };

        // Drag the knight g1 -> f3 (press, move past the drag threshold, release).
        const Move knight(sq("g1"), sq("f3"));
        const QPoint from = view->pointForMove(knight, true).toPoint();
        const QPoint to = view->pointForMove(knight, false).toPoint();
        QTest::mousePress(view.get(), Qt::LeftButton, Qt::NoModifier, from);
        for (const QPoint& p : { (from * 3 + to) / 4, (from + to) / 2, to }) {
            QMouseEvent move(QEvent::MouseMove, QPointF(p), view->mapToGlobal(QPointF(p)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(view.get(), &move);
        }
        QTest::mouseRelease(view.get(), Qt::LeftButton, Qt::NoModifier, to);
        QCOMPARE(session.moves().size(), 1);
        QCOMPARE(session.moves().last(), knight);

        // Reach a promotion: ...a5 bxa5... then b7 takes a8 and promotes to a knight via the chooser.
        const char* line[][2] = { { "a7", "a5" }, { "b2", "b4" }, { "b7", "b6" }, { "b4", "a5" }, { "e7", "e6" },
                                  { "a5", "b6" }, { "e6", "e5" }, { "b6", "b7" }, { "e5", "e4" } };
        for (const auto& mv : line)
            QVERIFY2(session.submitHumanMove(Move(sq(mv[0]), sq(mv[1]))), mv[0]);
        const Move promo(sq("b7"), sq("a8"), ChessPosition::Knight);
        click(view.get(), view->pointForMove(promo, true));
        click(view.get(), view->pointForMove(promo, false));
        QCOMPARE(session.moves().size(), 10); // waiting for the promotion choice
        const QPointF a8 = view->pointForMove(promo, false);
        const QPointF a7 = view->pointForMove(Move(sq("b7"), sq("a7")), false);
        click(view.get(), a8 + (a7 - a8) * 3); // 4th option: knight
        QCOMPARE(session.moves().size(), 11);
        QCOMPARE(session.moves().last(), promo);
        QCOMPARE(stateOf<ChessPosition>(session.game()).pieceAt(sq("a8")), int(ChessPosition::Knight));
    }
};

QTEST_MAIN(BoardInputTest)
#include "tst_board_input.moc"
