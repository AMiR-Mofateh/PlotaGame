#include "AppContext.h"

#include "Theme.h"
#include "widgets/CardArt.h"

#include <QDateTime>
#include <QDir>
#include <QStandardPaths>
#include <algorithm>

namespace plota {

AppContext& AppContext::instance()
{
    static AppContext ctx;
    return ctx;
}

void AppContext::initialize(const QString& dataDirOverride)
{
    m_dataDir = dataDirOverride.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                                          : dataDirOverride;
    QDir().mkpath(m_dataDir);
    m_settings = std::make_unique<QSettings>(QDir(m_dataDir).filePath(QStringLiteral("settings.ini")),
                                             QSettings::IniFormat);
    m_users = std::make_unique<UserStore>(m_dataDir);
    m_users->load();
    m_user = nullptr;
    m_sound.setEnabled(soundEnabled());
    m_sound.setVolume(volume());
    m_sound.setMusicVolume(musicVolume());
    applyMusicMood();
    m_sound.setMusicEnabled(musicEnabled());
    cardart::setTheme(cardTheme());
}

void AppContext::signIn(UserProfile* user, bool remember)
{
    m_user = user;
    if (user) {
        user->lastLogin = QDateTime::currentDateTime();
        if (remember) {
            const QString token = m_users->createSessionToken(*user);
            setValue(QStringLiteral("session/user"), user->username);
            setValue(QStringLiteral("session/token"), token);
        } else {
            m_users->save();
            setValue(QStringLiteral("session/user"), QString());
            setValue(QStringLiteral("session/token"), QString());
        }
    }
    emit userChanged();
}

void AppContext::signOut()
{
    if (m_user)
        m_users->clearSessionToken(*m_user);
    setValue(QStringLiteral("session/user"), QString());
    setValue(QStringLiteral("session/token"), QString());
    m_user = nullptr;
    emit userChanged();
}

bool AppContext::tryResumeSession()
{
    const QString name = value(QStringLiteral("session/user")).toString();
    const QString token = value(QStringLiteral("session/token")).toString();
    if (name.isEmpty() || token.isEmpty())
        return false;
    UserProfile* user = m_users->resumeSession(name, token);
    if (!user)
        return false;
    m_user = user;
    user->lastLogin = QDateTime::currentDateTime();
    m_users->save();
    emit userChanged();
    return true;
}

QVariant AppContext::value(const QString& key, const QVariant& fallback) const
{
    return m_settings ? m_settings->value(key, fallback) : fallback;
}

void AppContext::setValue(const QString& key, const QVariant& v)
{
    if (!m_settings)
        return;
    m_settings->setValue(key, v);
    m_settings->sync();
}

QString AppContext::language() const
{
    return value(QStringLiteral("ui/language"), QStringLiteral("en")).toString();
}

void AppContext::setLanguage(const QString& code)
{
    setValue(QStringLiteral("ui/language"), code);
    emit settingsChanged();
}

bool AppContext::soundEnabled() const
{
    return value(QStringLiteral("sound/enabled"), true).toBool();
}

void AppContext::setSoundEnabled(bool on)
{
    setValue(QStringLiteral("sound/enabled"), on);
    m_sound.setEnabled(on);
    emit settingsChanged();
}

int AppContext::volume() const
{
    return value(QStringLiteral("sound/volume"), 70).toInt();
}

void AppContext::setVolume(int percent)
{
    setValue(QStringLiteral("sound/volume"), percent);
    m_sound.setVolume(percent);
    emit settingsChanged();
}

bool AppContext::musicEnabled() const
{
    return value(QStringLiteral("music/enabled"), false).toBool();
}

void AppContext::setMusicEnabled(bool on)
{
    setValue(QStringLiteral("music/enabled"), on);
    m_sound.setMusicEnabled(on);
    emit settingsChanged();
}

int AppContext::musicVolume() const
{
    return std::clamp(value(QStringLiteral("music/volume"), 40).toInt(), 0, 100);
}

void AppContext::setMusicVolume(int percent, bool persist)
{
    m_sound.setMusicVolume(percent);
    if (!persist)
        return;
    setValue(QStringLiteral("music/volume"), std::clamp(percent, 0, 100));
    emit settingsChanged();
}

int AppContext::musicStyle() const
{
    const int style = value(QStringLiteral("music/style"), -1).toInt();
    return style >= 0 && style <= int(MusicMood::Ambient) ? style : -1;
}

void AppContext::setMusicStyle(int style)
{
    setValue(QStringLiteral("music/style"), style >= 0 && style <= int(MusicMood::Ambient) ? style : -1);
    applyMusicMood();
    emit settingsChanged();
}

void AppContext::setMusicContext(MusicMood mood)
{
    m_musicContext = mood;
    applyMusicMood();
}

void AppContext::applyMusicMood()
{
    const int style = musicStyle();
    m_sound.setMusicMood(style >= 0 ? MusicMood(style) : m_musicContext);
}

QString AppContext::musicStyleName(int style)
{
    switch (style) {
    case int(MusicMood::Focus): return tr("Lo-fi focus");
    case int(MusicMood::Lounge): return tr("Jazz lounge");
    case int(MusicMood::Ambient): return tr("Ambient");
    default: return tr("Match the game");
    }
}

int AppContext::cardTheme() const
{
    return std::clamp(value(QStringLiteral("cards/theme"), int(cardart::Classic)).toInt(), 0, cardart::kThemeCount - 1);
}

void AppContext::setCardTheme(int theme)
{
    theme = std::clamp(theme, 0, cardart::kThemeCount - 1);
    setValue(QStringLiteral("cards/theme"), theme);
    cardart::setTheme(theme);
    emit settingsChanged();
}

int AppContext::backdrop() const
{
    return std::clamp(value(QStringLiteral("ui/backdrop"), 0).toInt(), 0, theme::kBackdrops - 1);
}

void AppContext::setBackdrop(int style)
{
    setValue(QStringLiteral("ui/backdrop"), std::clamp(style, 0, theme::kBackdrops - 1));
    emit settingsChanged();
}

bool AppContext::coachEnabled() const
{
    return value(QStringLiteral("game/coach"), false).toBool();
}

void AppContext::setCoachEnabled(bool on)
{
    setValue(QStringLiteral("game/coach"), on);
    emit settingsChanged();
}

bool AppContext::showLegalHints() const
{
    return value(QStringLiteral("game/legalHints"), true).toBool();
}

void AppContext::setShowLegalHints(bool on)
{
    setValue(QStringLiteral("game/legalHints"), on);
    emit settingsChanged();
}

bool AppContext::confirmResign() const
{
    return value(QStringLiteral("game/confirmResign"), true).toBool();
}

void AppContext::setConfirmResign(bool on)
{
    setValue(QStringLiteral("game/confirmResign"), on);
    emit settingsChanged();
}

int AppContext::animationSpeed() const
{
    return std::clamp(value(QStringLiteral("ui/animationSpeed"), 1).toInt(), 0, 2);
}

void AppContext::setAnimationSpeed(int speed)
{
    setValue(QStringLiteral("ui/animationSpeed"), std::clamp(speed, 0, 2));
    emit settingsChanged();
}

qreal AppContext::animationFactor() const
{
    switch (animationSpeed()) {
    case 0: return 0.0;
    case 2: return 0.55;
    default: return 1.0;
    }
}

} // namespace plota
