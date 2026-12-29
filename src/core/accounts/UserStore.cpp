#include "UserStore.h"

#include "GameInfo.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>

#include <cmath>
#include <algorithm>
#include <utility>

namespace plota {

int UserStore::s_iterations = 60000;

namespace {

constexpr int kFormatVersion = 2;
constexpr int kMaxHistory = 300;
constexpr int kRecoveryIterations = 20000;

// A win over a computer level earns its badge, as long as nobody helped.
bool countsAsMastery(const MatchRecord& r)
{
    return r.mode == MatchMode::Ai && r.aiLevel >= 0 && r.aiLevel < kAiLevels && (r.rated || !isRatedGame(r.game));
}

QString tr(const char* text)
{
    return QCoreApplication::translate("plota::UserStore", text);
}

QByteArray randomBytes(int count)
{
    QByteArray bytes(count, Qt::Uninitialized);
    for (int i = 0; i < count; ++i)
        bytes[i] = char(QRandomGenerator::system()->bounded(256));
    return bytes;
}

QByteArray derive(const QString& secret, const QByteArray& salt, int iterations)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, secret.toUtf8(), salt,
                                              iterations, 32);
}

bool constantTimeEquals(const QByteArray& a, const QByteArray& b)
{
    if (a.size() != b.size() || a.isEmpty())
        return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

QString normalizeRecovery(const QString& code)
{
    QString out;
    for (QChar ch : code)
        if (ch.isLetterOrNumber())
            out += ch.toUpper();
    return out;
}

QString newRecoveryCode()
{
    static const char kAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    QString code;
    for (int i = 0; i < 16; ++i) {
        if (i > 0 && i % 4 == 0)
            code += QLatin1Char('-');
        code += QLatin1Char(kAlphabet[QRandomGenerator::system()->bounded(32)]);
    }
    return code;
}

const QStringList& avatarPalette()
{
    static const QStringList colors = {
        QStringLiteral("#22d3ee"), QStringLiteral("#a78bfa"), QStringLiteral("#f472b6"),
        QStringLiteral("#34d399"), QStringLiteral("#fbbf24"), QStringLiteral("#60a5fa"),
        QStringLiteral("#fb7185"), QStringLiteral("#f97316"),
    };
    return colors;
}

QJsonObject statsToJson(const GameStats& s)
{
    return QJsonObject {
        { QStringLiteral("w"), s.wins }, { QStringLiteral("l"), s.losses }, { QStringLiteral("d"), s.draws },
        { QStringLiteral("rating"), s.rating }, { QStringLiteral("streak"), s.streak },
        { QStringLiteral("best"), s.bestStreak },
    };
}

GameStats statsFromJson(const QJsonObject& o)
{
    GameStats s;
    s.wins = o.value(QStringLiteral("w")).toInt();
    s.losses = o.value(QStringLiteral("l")).toInt();
    s.draws = o.value(QStringLiteral("d")).toInt();
    s.rating = o.value(QStringLiteral("rating")).toInt(1200);
    s.streak = o.value(QStringLiteral("streak")).toInt();
    s.bestStreak = o.value(QStringLiteral("best")).toInt();
    return s;
}

QJsonObject recordToJson(const MatchRecord& r)
{
    return QJsonObject {
        { QStringLiteral("game"), r.game },
        { QStringLiteral("mode"), matchModeId(r.mode) },
        { QStringLiteral("opponent"), r.opponent },
        { QStringLiteral("side"), r.side },
        { QStringLiteral("aiLevel"), r.aiLevel },
        { QStringLiteral("result"), r.result },
        { QStringLiteral("reason"), r.reason },
        { QStringLiteral("date"), r.date.toString(Qt::ISODate) },
        { QStringLiteral("duration"), r.durationSec },
        { QStringLiteral("delta"), r.ratingDelta },
        { QStringLiteral("rated"), r.rated },
        { QStringLiteral("moves"), QJsonArray::fromStringList(r.moves) },
    };
}

MatchRecord recordFromJson(const QJsonObject& o)
{
    MatchRecord r;
    r.game = o.value(QStringLiteral("game")).toString();
    r.mode = matchModeFromId(o.value(QStringLiteral("mode")).toString());
    r.opponent = o.value(QStringLiteral("opponent")).toString();
    r.side = o.value(QStringLiteral("side")).toInt();
    r.aiLevel = o.value(QStringLiteral("aiLevel")).toInt(-1);
    r.result = o.value(QStringLiteral("result")).toString();
    r.reason = o.value(QStringLiteral("reason")).toString();
    r.date = QDateTime::fromString(o.value(QStringLiteral("date")).toString(), Qt::ISODate);
    r.durationSec = o.value(QStringLiteral("duration")).toInt();
    r.ratingDelta = o.value(QStringLiteral("delta")).toInt();
    r.rated = o.value(QStringLiteral("rated")).toBool();
    for (const QJsonValue& v : o.value(QStringLiteral("moves")).toArray())
        r.moves << v.toString();
    return r;
}

} // namespace

QString matchModeId(MatchMode mode)
{
    switch (mode) {
    case MatchMode::Ai: return QStringLiteral("ai");
    case MatchMode::Local: return QStringLiteral("local");
    case MatchMode::Online: return QStringLiteral("online");
    case MatchMode::Solo: return QStringLiteral("solo");
    }
    return QStringLiteral("ai");
}

MatchMode matchModeFromId(const QString& id)
{
    if (id == QLatin1String("local"))
        return MatchMode::Local;
    if (id == QLatin1String("online"))
        return MatchMode::Online;
    if (id == QLatin1String("solo"))
        return MatchMode::Solo;
    return MatchMode::Ai;
}

int eloDelta(int rating, int opponentRating, double score, int k)
{
    const double expected = 1.0 / (1.0 + std::pow(10.0, (opponentRating - rating) / 400.0));
    return int(std::lround(k * (score - expected)));
}

// ---------------------------------------------------------------------------

GameStats UserProfile::totals() const
{
    GameStats t;
    for (const GameStats& s : stats) {
        t.wins += s.wins;
        t.losses += s.losses;
        t.draws += s.draws;
        t.bestStreak = std::max(t.bestStreak, s.bestStreak);
    }
    t.rating = overallRating();
    return t;
}

int UserProfile::points() const
{
    int p = 0;
    for (auto it = stats.begin(); it != stats.end(); ++it)
        if (isRatedGame(it.key()))
            p += it.value().wins * 3 + it.value().draws;
    return p;
}

int UserProfile::overallRating() const
{
    int sum = 0;
    int n = 0;
    for (auto it = stats.begin(); it != stats.end(); ++it) {
        if (it.value().played() == 0 || !isRatedGame(it.key()))
            continue;
        sum += it.value().rating;
        ++n;
    }
    return n ? sum / n : 1200;
}

// ---------------------------------------------------------------------------

int UserProfile::highestLevelBeaten(const QString& game) const
{
    const int mask = progress.value(QStringLiteral("mastery/") + game);
    int best = -1;
    for (int level = 0; level < kAiLevels; ++level)
        if ((mask >> level) & 1)
            best = level;
    return best;
}

int UserProfile::recentRun(const QString& game, int aiLevel) const
{
    int run = 0;
    for (const MatchRecord& r : history) {
        if (r.game != game || r.mode != MatchMode::Ai)
            continue;
        if (r.aiLevel != aiLevel)
            break;
        const int step = r.result == QLatin1String("win") ? 1 : (r.result == QLatin1String("loss") ? -1 : 0);
        if (step == 0 || (run != 0 && (run > 0) != (step > 0)))
            break;
        run += step;
    }
    return run;
}

int UserProfile::recommendedLevel(const QString& game) const
{
    const auto last = std::find_if(history.begin(), history.end(), [&](const MatchRecord& r) {
        return r.game == game && r.mode == MatchMode::Ai && r.aiLevel >= 0 && r.aiLevel < kAiLevels;
    });
    if (last == history.end()) {
        // A new game: start gently, unless the results elsewhere speak of an experienced player.
        const GameStats all = totals();
        return all.played() >= 12 && overallRating() >= 1350 ? 1 : 0;
    }
    // Stay where the games are close; two wins in a row call for more, three losses for less.
    // At a table of many (UNO) losing is normal, so it takes a longer streak there.
    const int run = recentRun(game, last->aiLevel);
    const int patience = game == QLatin1String("uno") ? 6 : 3;
    if (run >= 2)
        return std::min(last->aiLevel + 1, kAiLevels - 1);
    if (run <= -patience)
        return std::max(last->aiLevel - 1, 0);
    return last->aiLevel;
}

UserStore::UserStore(QString dataDir)
    : m_dir(std::move(dataDir))
{
}

QString UserStore::filePath() const
{
    return QDir(m_dir).filePath(QStringLiteral("users.json"));
}

bool UserStore::load(QString* error)
{
    m_users.clear();
    QFile file(filePath());
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = parseError.errorString();
        return false;
    }
    const QJsonArray users = doc.object().value(QStringLiteral("users")).toArray();
    for (const QJsonValue& value : users) {
        const QJsonObject o = value.toObject();
        auto u = std::make_unique<UserProfile>();
        u->username = o.value(QStringLiteral("username")).toString();
        if (u->username.isEmpty())
            continue;
        u->displayName = o.value(QStringLiteral("displayName")).toString(u->username);
        u->email = o.value(QStringLiteral("email")).toString();
        u->phone = o.value(QStringLiteral("phone")).toString();
        u->avatarColor = o.value(QStringLiteral("avatarColor")).toString(avatarPalette().first());
        u->created = QDateTime::fromString(o.value(QStringLiteral("created")).toString(), Qt::ISODate);
        u->lastLogin = QDateTime::fromString(o.value(QStringLiteral("lastLogin")).toString(), Qt::ISODate);
        const QJsonObject auth = o.value(QStringLiteral("auth")).toObject();
        u->salt = QByteArray::fromBase64(auth.value(QStringLiteral("salt")).toString().toLatin1());
        u->passwordHash = QByteArray::fromBase64(auth.value(QStringLiteral("hash")).toString().toLatin1());
        u->iterations = auth.value(QStringLiteral("iterations")).toInt(s_iterations);
        u->recoverySalt = QByteArray::fromBase64(auth.value(QStringLiteral("recoverySalt")).toString().toLatin1());
        u->recoveryHash = QByteArray::fromBase64(auth.value(QStringLiteral("recoveryHash")).toString().toLatin1());
        u->sessionTokenHash = QByteArray::fromBase64(auth.value(QStringLiteral("session")).toString().toLatin1());
        const QJsonObject stats = o.value(QStringLiteral("stats")).toObject();
        for (auto it = stats.begin(); it != stats.end(); ++it)
            u->stats.insert(it.key(), statsFromJson(it.value().toObject()));
        for (const QJsonValue& h : o.value(QStringLiteral("history")).toArray())
            u->history.append(recordFromJson(h.toObject()));
        const QJsonObject bestTimes = o.value(QStringLiteral("bestTimes")).toObject();
        for (auto it = bestTimes.begin(); it != bestTimes.end(); ++it)
            if (it.value().toInt() > 0)
                u->bestTimes.insert(it.key(), it.value().toInt());
        const QJsonObject progress = o.value(QStringLiteral("progress")).toObject();
        for (auto it = progress.begin(); it != progress.end(); ++it)
            u->progress.insert(it.key(), it.value().toInt());
        if (!o.contains(QStringLiteral("progress"))) {
            // Accounts from before 2.3: earn the level badges back from the match history.
            for (const MatchRecord& r : u->history)
                if (r.result == QLatin1String("win") && countsAsMastery(r))
                    u->progress[QStringLiteral("mastery/") + r.game] |= 1 << r.aiLevel;
        }
        m_users.push_back(std::move(u));
    }
    return true;
}

bool UserStore::save(QString* error) const
{
    QDir().mkpath(m_dir);
    QJsonArray users;
    for (const auto& u : m_users) {
        QJsonObject stats;
        for (auto it = u->stats.begin(); it != u->stats.end(); ++it)
            stats.insert(it.key(), statsToJson(it.value()));
        QJsonArray history;
        for (const MatchRecord& r : u->history)
            history.append(recordToJson(r));
        QJsonObject bestTimes;
        for (auto it = u->bestTimes.begin(); it != u->bestTimes.end(); ++it)
            bestTimes.insert(it.key(), it.value());
        QJsonObject progress;
        for (auto it = u->progress.begin(); it != u->progress.end(); ++it)
            progress.insert(it.key(), it.value());
        const QJsonObject auth {
            { QStringLiteral("salt"), QString::fromLatin1(u->salt.toBase64()) },
            { QStringLiteral("hash"), QString::fromLatin1(u->passwordHash.toBase64()) },
            { QStringLiteral("iterations"), u->iterations },
            { QStringLiteral("recoverySalt"), QString::fromLatin1(u->recoverySalt.toBase64()) },
            { QStringLiteral("recoveryHash"), QString::fromLatin1(u->recoveryHash.toBase64()) },
            { QStringLiteral("session"), QString::fromLatin1(u->sessionTokenHash.toBase64()) },
        };
        users.append(QJsonObject {
            { QStringLiteral("username"), u->username },
            { QStringLiteral("displayName"), u->displayName },
            { QStringLiteral("email"), u->email },
            { QStringLiteral("phone"), u->phone },
            { QStringLiteral("avatarColor"), u->avatarColor },
            { QStringLiteral("created"), u->created.toString(Qt::ISODate) },
            { QStringLiteral("lastLogin"), u->lastLogin.toString(Qt::ISODate) },
            { QStringLiteral("auth"), auth },
            { QStringLiteral("stats"), stats },
            { QStringLiteral("history"), history },
            { QStringLiteral("bestTimes"), bestTimes },
            { QStringLiteral("progress"), progress },
        });
    }
    const QJsonObject root {
        { QStringLiteral("format"), kFormatVersion },
        { QStringLiteral("app"), QStringLiteral("PlotaGame") },
        { QStringLiteral("users"), users },
    };

    QSaveFile file(filePath());
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

UserProfile* UserStore::find(const QString& username) const
{
    for (const auto& u : m_users)
        if (u->username.compare(username.trimmed(), Qt::CaseInsensitive) == 0)
            return u.get();
    return nullptr;
}

QString UserStore::registerUser(const QString& username, const QString& displayName, const QString& email,
                                const QString& phone, const QString& password, QString* error)
{
    auto fail = [&](const QString& message) {
        if (error)
            *error = message;
        return QString();
    };
    const QString name = username.trimmed();
    if (!isValidUsername(name))
        return fail(tr("Usernames must be 3-20 characters: letters, digits, '_' or '.', starting with a letter."));
    if (find(name))
        return fail(tr("This username is already taken."));
    if (!email.trimmed().isEmpty() && !isValidEmail(email.trimmed()))
        return fail(tr("Please enter a valid email address."));
    if (!phone.trimmed().isEmpty() && !isValidPhone(phone.trimmed()))
        return fail(tr("Please enter a valid phone number (10-14 digits)."));
    if (password.size() < 8)
        return fail(tr("Passwords must be at least 8 characters long."));

    auto u = std::make_unique<UserProfile>();
    u->username = name;
    u->displayName = displayName.trimmed().isEmpty() ? name : displayName.trimmed().left(40);
    u->email = email.trimmed();
    u->phone = phone.trimmed();
    u->avatarColor = avatarPalette()[int(qHash(name.toLower()) % size_t(avatarPalette().size()))];
    u->created = QDateTime::currentDateTime();
    u->salt = randomBytes(16);
    u->iterations = s_iterations;
    u->passwordHash = derive(password, u->salt, u->iterations);
    UserProfile* raw = u.get();
    m_users.push_back(std::move(u));
    const QString code = regenerateRecoveryCode(*raw);
    QString saveError;
    if (!save(&saveError)) {
        m_users.pop_back();
        return fail(tr("Could not save the account: %1").arg(saveError));
    }
    return code;
}

UserProfile* UserStore::authenticate(const QString& username, const QString& password) const
{
    UserProfile* u = find(username);
    if (!u || u->salt.isEmpty())
        return nullptr;
    const QByteArray hash = derive(password, u->salt, u->iterations > 0 ? u->iterations : s_iterations);
    return constantTimeEquals(hash, u->passwordHash) ? u : nullptr;
}

bool UserStore::resetPassword(const QString& username, const QString& recoveryCode, const QString& newPassword,
                              QString* error)
{
    UserProfile* u = find(username);
    const QByteArray hash = u ? derive(normalizeRecovery(recoveryCode), u->recoverySalt, kRecoveryIterations)
                              : QByteArray();
    if (!u || !constantTimeEquals(hash, u->recoveryHash)) {
        if (error)
            *error = tr("The username or recovery code is incorrect.");
        return false;
    }
    if (newPassword.size() < 8) {
        if (error)
            *error = tr("Passwords must be at least 8 characters long.");
        return false;
    }
    u->salt = randomBytes(16);
    u->iterations = s_iterations;
    u->passwordHash = derive(newPassword, u->salt, u->iterations);
    u->sessionTokenHash.clear();
    return save(error);
}

bool UserStore::changePassword(UserProfile& user, const QString& current, const QString& next, QString* error)
{
    if (!constantTimeEquals(derive(current, user.salt, user.iterations), user.passwordHash)) {
        if (error)
            *error = tr("Your current password is incorrect.");
        return false;
    }
    if (next.size() < 8) {
        if (error)
            *error = tr("Passwords must be at least 8 characters long.");
        return false;
    }
    user.salt = randomBytes(16);
    user.iterations = s_iterations;
    user.passwordHash = derive(next, user.salt, user.iterations);
    return save(error);
}

QString UserStore::regenerateRecoveryCode(UserProfile& user)
{
    const QString code = newRecoveryCode();
    user.recoverySalt = randomBytes(16);
    user.recoveryHash = derive(normalizeRecovery(code), user.recoverySalt, kRecoveryIterations);
    return code;
}

QString UserStore::createSessionToken(UserProfile& user)
{
    const QByteArray token = randomBytes(32).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    user.sessionTokenHash = QCryptographicHash::hash(token, QCryptographicHash::Sha256);
    save();
    return QString::fromLatin1(token);
}

UserProfile* UserStore::resumeSession(const QString& username, const QString& token) const
{
    UserProfile* u = find(username);
    if (!u || token.isEmpty() || u->sessionTokenHash.isEmpty())
        return nullptr;
    const QByteArray hash = QCryptographicHash::hash(token.toLatin1(), QCryptographicHash::Sha256);
    return constantTimeEquals(hash, u->sessionTokenHash) ? u : nullptr;
}

void UserStore::clearSessionToken(UserProfile& user)
{
    user.sessionTokenHash.clear();
    save();
}

int UserStore::recordMatch(UserProfile& user, MatchRecord record, int opponentRating)
{
    if (!record.date.isValid())
        record.date = QDateTime::currentDateTime();
    if (record.mode == MatchMode::Local) {
        // Hot-seat games are kept in the history but do not affect ratings or the leaderboard.
        record.rated = false;
        record.ratingDelta = 0;
        user.history.prepend(record);
        while (user.history.size() > kMaxHistory)
            user.history.removeLast();
        save();
        return 0;
    }
    GameStats& st = user.stats[record.game];
    const double score = record.result == QLatin1String("win") ? 1.0
                       : record.result == QLatin1String("draw") ? 0.5 : 0.0;
    int delta = 0;
    if (record.rated) {
        delta = eloDelta(st.rating, opponentRating, score);
        st.rating = std::max(100, st.rating + delta);
    }
    record.ratingDelta = delta;
    if (record.result == QLatin1String("win")) {
        if (countsAsMastery(record))
            user.progress[QStringLiteral("mastery/") + record.game] |= 1 << record.aiLevel;
        ++st.wins;
        ++st.streak;
        st.bestStreak = std::max(st.bestStreak, st.streak);
    } else if (record.result == QLatin1String("draw")) {
        ++st.draws;
        st.streak = 0;
    } else {
        ++st.losses;
        st.streak = 0;
    }
    if (!record.date.isValid())
        record.date = QDateTime::currentDateTime();
    user.history.prepend(record);
    while (user.history.size() > kMaxHistory)
        user.history.removeLast();
    save();
    return delta;
}

bool UserStore::recordBestTime(UserProfile& user, const QString& key, int ms)
{
    if (ms <= 0)
        return false;
    const int previous = user.bestTimes.value(key, 0);
    if (previous > 0 && previous <= ms)
        return false;
    user.bestTimes.insert(key, ms);
    save();
    return true;
}

bool UserStore::raiseProgress(UserProfile& user, const QString& key, int value)
{
    if (user.progress.value(key, 0) >= value)
        return false;
    user.progress.insert(key, value);
    save();
    return true;
}

void UserStore::resetStats(UserProfile& user)
{
    user.progress.clear();
    user.stats.clear();
    user.history.clear();
    user.bestTimes.clear();
    save();
}

bool UserStore::isValidUsername(const QString& s)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z][A-Za-z0-9_.]{2,19}$"));
    return re.match(s).hasMatch();
}

bool UserStore::isValidEmail(const QString& s)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}$"));
    return re.match(s).hasMatch();
}

bool UserStore::isValidPhone(const QString& s)
{
    static const QRegularExpression re(QStringLiteral("^\\+?[0-9]{10,14}$"));
    return re.match(s).hasMatch();
}

int UserStore::passwordStrength(const QString& s)
{
    if (s.isEmpty())
        return 0;
    int score = 0;
    if (s.size() >= 8)
        ++score;
    if (s.size() >= 12)
        ++score;
    bool lower = false, upper = false, digit = false, symbol = false;
    for (QChar ch : s) {
        if (ch.isLower())
            lower = true;
        else if (ch.isUpper())
            upper = true;
        else if (ch.isDigit())
            digit = true;
        else
            symbol = true;
    }
    if (lower && upper)
        ++score;
    if (digit)
        ++score;
    if (symbol)
        ++score;
    if (s.size() < 8)
        score = std::min(score, 1);
    return std::clamp(score, 0, 4);
}

} // namespace plota
