// Account storage, authentication and statistics tests.
#include "accounts/UserStore.h"

#include <QTemporaryDir>
#include <QtTest>
#include <QFile>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>

using namespace plota;

class AccountsTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { UserStore::s_iterations = 1000; }

    void registerAndLogin()
    {
        QTemporaryDir dir;
        UserStore store(dir.path());
        QString error;
        const QString code = store.registerUser(QStringLiteral("amir"), QStringLiteral("Amir"),
                                                QStringLiteral("amir@example.com"), QStringLiteral("09121234567"),
                                                QStringLiteral("correct horse"), &error);
        QVERIFY2(!code.isEmpty(), qPrintable(error));
        QCOMPARE(code.size(), 19); // XXXX-XXXX-XXXX-XXXX
        QVERIFY(store.authenticate(QStringLiteral("amir"), QStringLiteral("correct horse")));
        QVERIFY(store.authenticate(QStringLiteral("AMIR"), QStringLiteral("correct horse"))); // case-insensitive name
        QVERIFY(!store.authenticate(QStringLiteral("amir"), QStringLiteral("wrong password")));
        QVERIFY(!store.authenticate(QStringLiteral("nobody"), QStringLiteral("correct horse")));

        // Plain text passwords must never be written to disk.
        QFile file(store.filePath());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!file.readAll().contains("correct horse"));
    }

    void duplicateAndValidation()
    {
        QTemporaryDir dir;
        UserStore store(dir.path());
        QString error;
        QVERIFY(!store.registerUser(QStringLiteral("sara"), {}, {}, {}, QStringLiteral("password1"), &error).isEmpty());
        QVERIFY(store.registerUser(QStringLiteral("Sara"), {}, {}, {}, QStringLiteral("password1"), &error).isEmpty());
        QVERIFY(store.registerUser(QStringLiteral("x"), {}, {}, {}, QStringLiteral("password1"), &error).isEmpty());
        QVERIFY(store.registerUser(QStringLiteral("bob"), {}, QStringLiteral("not-an-email"), {}, QStringLiteral("password1"), &error).isEmpty());
        QVERIFY(store.registerUser(QStringLiteral("bob"), {}, {}, QStringLiteral("12ab"), QStringLiteral("password1"), &error).isEmpty());
        QVERIFY(store.registerUser(QStringLiteral("bob"), {}, {}, {}, QStringLiteral("short"), &error).isEmpty());
        QVERIFY(UserStore::isValidEmail(QStringLiteral("a.b+c@mail.co")));
        QVERIFY(UserStore::isValidPhone(QStringLiteral("+989121234567")));
        QVERIFY(UserStore::passwordStrength(QStringLiteral("abc")) <= 1);
        QVERIFY(UserStore::passwordStrength(QStringLiteral("Tr0ub4dor&3xyz")) == 4);
    }

    void recoveryAndPasswordChange()
    {
        QTemporaryDir dir;
        UserStore store(dir.path());
        QString error;
        const QString code = store.registerUser(QStringLiteral("neda"), {}, {}, {}, QStringLiteral("first-pass"), &error);
        QVERIFY(!store.resetPassword(QStringLiteral("neda"), QStringLiteral("AAAA-BBBB-CCCC-DDDD"), QStringLiteral("second-pass"), &error));
        // Codes are accepted without dashes and in lower case.
        QString sloppy = code.toLower();
        sloppy.remove(QLatin1Char('-'));
        QVERIFY2(store.resetPassword(QStringLiteral("neda"), sloppy, QStringLiteral("second-pass"), &error), qPrintable(error));
        QVERIFY(!store.authenticate(QStringLiteral("neda"), QStringLiteral("first-pass")));
        UserProfile* u = store.authenticate(QStringLiteral("neda"), QStringLiteral("second-pass"));
        QVERIFY(u);
        QVERIFY(!store.changePassword(*u, QStringLiteral("nope-nope"), QStringLiteral("third-pass"), &error));
        QVERIFY(store.changePassword(*u, QStringLiteral("second-pass"), QStringLiteral("third-pass"), &error));
        QVERIFY(store.authenticate(QStringLiteral("neda"), QStringLiteral("third-pass")));
    }

    void sessionsAndPersistence()
    {
        QTemporaryDir dir;
        QString token;
        {
            UserStore store(dir.path());
            QString error;
            store.registerUser(QStringLiteral("reza"), QStringLiteral("Reza"), {}, {}, QStringLiteral("password1"), &error);
            UserProfile* u = store.find(QStringLiteral("reza"));
            QVERIFY(u);
            token = store.createSessionToken(*u);
            MatchRecord rec;
            rec.game = QStringLiteral("chess");
            rec.mode = MatchMode::Ai;
            rec.opponent = QStringLiteral("AI");
            rec.result = QStringLiteral("win");
            rec.reason = QStringLiteral("checkmate");
            rec.rated = true;
            rec.moves = { QStringLiteral("12:28:0"), QStringLiteral("52:36:0") };
            const int delta = store.recordMatch(*u, rec, 1600);
            QVERIFY(delta > 16); // beating a stronger opponent gives more than half of K
            QVERIFY(store.save());
        }
        UserStore reloaded(dir.path());
        QVERIFY(reloaded.load());
        UserProfile* u = reloaded.resumeSession(QStringLiteral("reza"), token);
        QVERIFY(u);
        QVERIFY(!reloaded.resumeSession(QStringLiteral("reza"), QStringLiteral("forged")));
        QCOMPARE(u->stats.value(QStringLiteral("chess")).wins, 1);
        QVERIFY(u->stats.value(QStringLiteral("chess")).rating > 1200);
        QCOMPARE(u->history.size(), 1);
        QCOMPARE(u->history.first().moves.size(), 2);
        QCOMPARE(u->points(), 3);
        reloaded.clearSessionToken(*u);
        QVERIFY(!reloaded.resumeSession(QStringLiteral("reza"), token));
    }

    void soloRecordsAndBestTimes()
    {
        QTemporaryDir dir;
        UserStore store(dir.path());
        QString error;
        QVERIFY(!store.registerUser(QStringLiteral("mina"), QStringLiteral("Mina"), {}, {}, QStringLiteral("password123"), &error).isEmpty());
        UserProfile* u = store.find(QStringLiteral("mina"));
        QVERIFY(u);
        MatchRecord rec;
        rec.game = QStringLiteral("minesweeper");
        rec.mode = MatchMode::Solo;
        rec.opponent = QStringLiteral("expert");
        rec.result = QStringLiteral("win");
        rec.reason = QStringLiteral("cleared");
        QCOMPARE(store.recordMatch(*u, rec, 0), 0);
        QCOMPARE(u->stats.value(QStringLiteral("minesweeper")).wins, 1);
        QCOMPARE(u->stats.value(QStringLiteral("minesweeper")).rating, 1200); // never rated
        QCOMPARE(u->points(), 0);          // solo games give no leaderboard points
        QCOMPARE(u->overallRating(), 1200); // and do not move the overall rating
        QVERIFY(store.recordBestTime(*u, QStringLiteral("minesweeper/expert"), 95000));
        QVERIFY(!store.recordBestTime(*u, QStringLiteral("minesweeper/expert"), 99000));
        QVERIFY(store.recordBestTime(*u, QStringLiteral("minesweeper/expert"), 90000));
        UserStore reloaded(dir.path());
        QVERIFY(reloaded.load());
        UserProfile* r = reloaded.find(QStringLiteral("mina"));
        QVERIFY(r);
        QCOMPARE(r->bestTime(QStringLiteral("minesweeper/expert")), 90000);
        QCOMPARE(r->bestTime(QStringLiteral("minesweeper/beginner")), 0);
        QCOMPARE(r->history.first().mode, MatchMode::Solo);
    }

    void loadsVersionTwoZeroData()
    {
        // A file written by Plota 2.0 has no "bestTimes"; it must load unchanged.
        QTemporaryDir dir;
        {
            UserStore store(dir.path());
            QString error;
            QVERIFY(!store.registerUser(QStringLiteral("omid"), QStringLiteral("Omid"), {}, {}, QStringLiteral("password123"), &error).isEmpty());
            MatchRecord rec;
            rec.game = QStringLiteral("othello");
            rec.mode = MatchMode::Ai;
            rec.result = QStringLiteral("win");
            rec.rated = true;
            store.recordMatch(*store.find(QStringLiteral("omid")), rec, 1200);
            QVERIFY(store.save());
            QFile file(store.filePath());
            QVERIFY(file.open(QIODevice::ReadOnly));
            QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
            file.close();
            QJsonArray users = root.value(QStringLiteral("users")).toArray();
            QVERIFY(!users.isEmpty());
            for (int i = 0; i < users.size(); ++i) {
                QJsonObject o = users[i].toObject();
                o.remove(QStringLiteral("bestTimes"));
                users[i] = o;
            }
            root.insert(QStringLiteral("users"), users);
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write(QJsonDocument(root).toJson());
        }
        UserStore reloaded(dir.path());
        QVERIFY(reloaded.load());
        UserProfile* u = reloaded.authenticate(QStringLiteral("omid"), QStringLiteral("password123"));
        QVERIFY(u);
        QCOMPARE(u->stats.value(QStringLiteral("othello")).wins, 1);
        QVERIFY(u->bestTimes.isEmpty());
        QCOMPARE(u->points(), 3);
    }

    void progressAndLevelBadges()
    {
        QTemporaryDir dir;
        UserStore store(dir.path());
        QString error;
        QVERIFY(!store.registerUser(QStringLiteral("badge"), QStringLiteral("Badge"), {}, {}, QStringLiteral("password123"), &error).isEmpty());
        UserProfile* user = store.find(QStringLiteral("badge"));
        QCOMPARE(user->highestLevelBeaten(QStringLiteral("chess")), -1);
        QCOMPARE(user->recommendedLevel(QStringLiteral("chess")), 0); // a gentle start
        auto play = [&](const char* game, int level, const char* result, bool rated = true) {
            MatchRecord rec;
            rec.game = QString::fromLatin1(game);
            rec.mode = MatchMode::Ai;
            rec.aiLevel = level;
            rec.result = QString::fromLatin1(result);
            rec.rated = rated;
            store.recordMatch(*user, rec, 1500);
        };
        play("chess", 1, "win", false); // with help: no badge
        QVERIFY(!user->hasBeaten(QStringLiteral("chess"), 1));
        play("chess", 1, "win");
        QVERIFY(user->hasBeaten(QStringLiteral("chess"), 1));
        QCOMPARE(user->highestLevelBeaten(QStringLiteral("chess")), 1);
        QCOMPARE(user->recommendedLevel(QStringLiteral("chess")), 2); // two wins in a row
        play("chess", 4, "loss");
        play("chess", 4, "loss");
        QCOMPARE(user->recommendedLevel(QStringLiteral("chess")), 4);
        play("chess", 4, "loss");
        QCOMPARE(user->recommendedLevel(QStringLiteral("chess")), 3); // three losses in a row
        play("uno", 2, "win", false); // UNO is never rated, a win still counts
        QVERIFY(user->hasBeaten(QStringLiteral("uno"), 2));

        QVERIFY(store.raiseProgress(*user, QStringLiteral("mines/stars/7"), 2));
        QVERIFY(!store.raiseProgress(*user, QStringLiteral("mines/stars/7"), 1)); // stars are never lost
        UserStore again(dir.path());
        QVERIFY(again.load());
        const UserProfile* loaded = again.find(QStringLiteral("badge"));
        QCOMPARE(loaded->progress.value(QStringLiteral("mines/stars/7")), 2);
        QVERIFY(loaded->hasBeaten(QStringLiteral("chess"), 1));
        QVERIFY(loaded->hasBeaten(QStringLiteral("uno"), 2));
    }

    void eloIsSymmetric()
    {
        QCOMPARE(eloDelta(1200, 1200, 1.0), 16);
        QCOMPARE(eloDelta(1200, 1200, 0.0), -16);
        QCOMPARE(eloDelta(1200, 1200, 0.5), 0);
        QVERIFY(eloDelta(1600, 1200, 1.0) < 16);
    }
};

QTEST_GUILESS_MAIN(AccountsTest)
#include "tst_accounts.moc"
