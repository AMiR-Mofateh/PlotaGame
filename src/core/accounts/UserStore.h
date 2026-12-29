#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <memory>
#include <vector>

namespace plota {

struct GameStats {
    int wins = 0;
    int losses = 0;
    int draws = 0;
    int rating = 1200;
    int streak = 0;     // current winning streak
    int bestStreak = 0;

    int played() const { return wins + losses + draws; }
};

enum class MatchMode { Ai, Local, Online, Solo };

QString matchModeId(MatchMode mode);
MatchMode matchModeFromId(const QString& id);

struct MatchRecord {
    QString game;            // GameInfo::id
    MatchMode mode = MatchMode::Ai;
    QString opponent;
    int side = 0;            // seat the user played (0 moves first)
    int aiLevel = -1;
    QString result;          // "win", "loss" or "draw"
    QString reason;          // end reason key
    QDateTime date;
    int durationSec = 0;
    int ratingDelta = 0;
    bool rated = false;
    QStringList moves;       // encoded moves (IGame::encodeMove) for replays
};

struct UserProfile {
    QString username;
    QString displayName;
    QString email;
    QString phone;
    QString avatarColor;
    QDateTime created;
    QDateTime lastLogin;
    QMap<QString, GameStats> stats; // key: GameInfo::id
    QList<MatchRecord> history;     // newest first
    QMap<QString, int> bestTimes;   // personal records in ms, e.g. "minesweeper/expert"
    // Things that only grow: stars per stage ("mines/stars/12"), and for every game the computer
    // levels that were beaten as a bit mask ("mastery/chess").
    QMap<QString, int> progress;

    // Credentials (never stored in plain text).
    QByteArray salt;
    QByteArray passwordHash;
    int iterations = 0;
    QByteArray recoverySalt;
    QByteArray recoveryHash;
    QByteArray sessionTokenHash;

    GameStats totals() const;
    int points() const;        // leaderboard points: 3 per win, 1 per draw (rated games only)
    int overallRating() const; // mean rating of the rated games that were played
    int bestTime(const QString& key) const { return bestTimes.value(key, 0); } // 0 = none
    bool hasBeaten(const QString& game, int aiLevel) const { return (progress.value(QStringLiteral("mastery/") + game) >> aiLevel) & 1; }
    int highestLevelBeaten(const QString& game) const; // -1 = none
    // Games in a row won (> 0) or lost (< 0) against one computer level, newest first.
    int recentRun(const QString& game, int aiLevel) const;
    // The computer level that should give a close game next.
    int recommendedLevel(const QString& game) const;
};

// Persistent local accounts with salted PBKDF2-SHA256 password hashes,
// recovery codes, "remember me" tokens, statistics and match history.
class UserStore {
public:
    explicit UserStore(QString dataDir);

    QString filePath() const;
    bool load(QString* error = nullptr);
    bool save(QString* error = nullptr) const;

    const std::vector<std::unique_ptr<UserProfile>>& users() const { return m_users; }
    UserProfile* find(const QString& username) const;

    // On success returns the one-time recovery code (and the account is saved).
    QString registerUser(const QString& username, const QString& displayName, const QString& email,
                         const QString& phone, const QString& password, QString* error);
    UserProfile* authenticate(const QString& username, const QString& password) const;
    bool resetPassword(const QString& username, const QString& recoveryCode, const QString& newPassword,
                       QString* error);
    bool changePassword(UserProfile& user, const QString& current, const QString& next, QString* error);
    QString regenerateRecoveryCode(UserProfile& user);

    QString createSessionToken(UserProfile& user);
    UserProfile* resumeSession(const QString& username, const QString& token) const;
    void clearSessionToken(UserProfile& user);

    // Updates statistics, rating and history. Returns the rating change.
    int recordMatch(UserProfile& user, MatchRecord record, int opponentRating);
    // Stores `ms` if it beats the user's record for `key`; returns true for a new record.
    bool recordBestTime(UserProfile& user, const QString& key, int ms);
    // Raises a progress value; returns true when it was lower before.
    bool raiseProgress(UserProfile& user, const QString& key, int value);
    void resetStats(UserProfile& user);

    static bool isValidUsername(const QString& s);
    static bool isValidEmail(const QString& s);
    static bool isValidPhone(const QString& s);
    static int passwordStrength(const QString& s); // 0 (weak) .. 4 (strong)

    static int s_iterations; // PBKDF2 iterations for new hashes (lowered by the unit tests)

private:
    QString m_dir;
    std::vector<std::unique_ptr<UserProfile>> m_users;
};

int eloDelta(int rating, int opponentRating, double score, int k = 32);

} // namespace plota
