#include "MinesweeperProgress.h"

#include "accounts/UserStore.h"
#include "game/MinesweeperSkin.h"
#include "games/MinesweeperStages.h"

#include <QCalendar>
#include <QDate>
#include <QLocale>

#include <algorithm>

namespace plota::mineprogress {

QString stageStarsKey(int stage)
{
    return QStringLiteral("mines/stars/%1").arg(stage);
}

QString stageTimeKey(int stage)
{
    return QStringLiteral("minesweeper/stage/%1").arg(stage);
}

QString dailyStarsKey(qint64 day)
{
    return QStringLiteral("mines/daily/") + QDate::fromJulianDay(day).toString(QStringLiteral("yyyyMMdd"));
}

QString dailyTimeKey(qint64 day)
{
    return QStringLiteral("minesweeper/daily/") + QDate::fromJulianDay(day).toString(QStringLiteral("yyyyMMdd"));
}

int stageStars(const UserProfile* user, int stage)
{
    return user ? std::clamp(user->progress.value(stageStarsKey(stage), 0), 0, 3) : 0;
}

int totalStars(const UserProfile* user)
{
    int sum = 0;
    for (int stage = 1; user && stage <= kMinesweeperStages; ++stage)
        sum += stageStars(user, stage);
    return sum;
}

int clearedStages(const UserProfile* user)
{
    int count = 0;
    for (int stage = 1; user && stage <= kMinesweeperStages; ++stage)
        count += stageStars(user, stage) > 0 ? 1 : 0;
    return count;
}

bool isUnlocked(const UserProfile* user, int stage)
{
    int furthest = 0;
    for (int s = kMinesweeperStages; user && s >= 1 && furthest == 0; --s)
        if (stageStars(user, s) > 0)
            furthest = s;
    return stage >= 1 && stage <= std::min(kMinesweeperStages, furthest + 3);
}

int nextStage(const UserProfile* user)
{
    for (int stage = 1; stage <= kMinesweeperStages; ++stage)
        if (stageStars(user, stage) == 0)
            return stage;
    return kMinesweeperStages;
}

int dailyStars(const UserProfile* user, qint64 day)
{
    return user ? std::clamp(user->progress.value(dailyStarsKey(day), 0), 0, 3) : 0;
}

int dailyStreak(const UserProfile* user, qint64 today)
{
    // Today's field may still be waiting: the streak then runs up to yesterday.
    qint64 day = dailyStars(user, today) > 0 ? today : today - 1;
    int streak = 0;
    while (dailyStars(user, day) > 0) {
        ++streak;
        --day;
    }
    return streak;
}

qint64 today()
{
    return QDate::currentDate().toJulianDay();
}

int weekday(qint64 day)
{
    return (QDate::fromJulianDay(day).dayOfWeek() + 1) % 7; // Qt: Monday = 1 .. Sunday = 7
}

namespace {

// The Persian interface uses the Iranian calendar.
QCalendar calendar()
{
    return QLocale().language() == QLocale::Persian ? QCalendar(QCalendar::System::Jalali) : QCalendar();
}

} // namespace

QString dayName(qint64 day, bool full)
{
    return QLocale().toString(QDate::fromJulianDay(day), full ? QStringLiteral("dddd d MMMM") : QStringLiteral("d MMMM"), calendar());
}

QString shortWeekday(qint64 day)
{
    const QLocale locale;
    const int dow = QDate::fromJulianDay(day).dayOfWeek();
    const QString text = locale.standaloneDayName(dow, QLocale::NarrowFormat);
    return text.isEmpty() ? locale.dayName(dow, QLocale::ShortFormat).left(2) : text;
}

QString dayOfMonth(qint64 day)
{
    return QLocale().toString(QDate::fromJulianDay(day).day(calendar()));
}

int chapterSkin(int chapter)
{
    static constexpr int kSkins[kMinesweeperChapters] = { MinesweeperSkin::Meadow, MinesweeperSkin::Dunes,   MinesweeperSkin::Arctic,
                                                          MinesweeperSkin::Ocean,  MinesweeperSkin::Volcano, MinesweeperSkin::Midnight };
    return kSkins[std::clamp(chapter, 0, kMinesweeperChapters - 1)];
}

QString chapterName(int chapter)
{
    return minesweeperSkinName(chapterSkin(chapter));
}

} // namespace plota::mineprogress
