#pragma once

#include <QString>

namespace plota {

struct UserProfile;

// The player's way through the Minesweeper campaign and the daily fields. Stars and times live in
// the user's profile; these helpers know the keys and the rules around them.
namespace mineprogress {

QString stageStarsKey(int stage);
QString stageTimeKey(int stage);
QString dailyStarsKey(qint64 day);
QString dailyTimeKey(qint64 day);

int stageStars(const UserProfile* user, int stage); // 0..3
int totalStars(const UserProfile* user);
int clearedStages(const UserProfile* user);
bool isUnlocked(const UserProfile* user, int stage); // two hard stages may be skipped
int nextStage(const UserProfile* user);              // the first unlocked stage without a star

int dailyStars(const UserProfile* user, qint64 day);
int dailyStreak(const UserProfile* user, qint64 today); // days in a row up to today or yesterday
constexpr int kOpenDays = 7;                             // missed fields can be caught up for a week

qint64 today();            // Julian day
int weekday(qint64 day);   // 0 = Saturday .. 6 = Friday
QString dayName(qint64 day, bool full); // in the calendar of the app language (Jalali in Persian)
QString shortWeekday(qint64 day);
QString dayOfMonth(qint64 day);

int chapterSkin(int chapter);
QString chapterName(int chapter);

} // namespace mineprogress

} // namespace plota
