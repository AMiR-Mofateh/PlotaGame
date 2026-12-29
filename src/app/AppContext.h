#pragma once

#include "Sound.h"
#include "accounts/UserStore.h"

#include <QObject>
#include <QSettings>

#include <memory>

namespace plota {

// Application-wide services: accounts, settings, sound and the signed-in user.
class AppContext : public QObject {
    Q_OBJECT

public:
    static AppContext& instance();

    void initialize(const QString& dataDirOverride = {});
    QString dataDir() const { return m_dataDir; }

    UserStore& users() { return *m_users; }
    UserProfile* currentUser() const { return m_user; }
    void signIn(UserProfile* user, bool remember);
    void signOut();
    bool tryResumeSession();

    SoundEngine& sound() { return m_sound; }
    void play(Sfx effect, float pitch = 1.0f, float gain = 1.0f) { m_sound.play(effect, pitch, gain); }

    // Settings -------------------------------------------------------------
    QString language() const;
    void setLanguage(const QString& code);
    bool soundEnabled() const;
    void setSoundEnabled(bool on);
    int volume() const;
    void setVolume(int percent);
    bool musicEnabled() const;
    void setMusicEnabled(bool on);
    int musicVolume() const;
    void setMusicVolume(int percent, bool persist = true);
    int musicStyle() const; // -1 = match the current game, otherwise a MusicMood
    void setMusicStyle(int style);
    int cardTheme() const; // look of the 52-card deck (cardart::Theme)
    void setCardTheme(int theme);
    int backdrop() const; // background style of the whole app (theme::paintBackdrop)
    void setBackdrop(int style);
    bool coachEnabled() const; // the coach watches games against the computer
    void setCoachEnabled(bool on);
    // The screen's natural music (Minesweeper: lo-fi, Spades: jazz, elsewhere: ambient).
    void setMusicContext(MusicMood mood);
    static QString musicStyleName(int style);
    bool showLegalHints() const;
    void setShowLegalHints(bool on);
    bool confirmResign() const;
    void setConfirmResign(bool on);
    int animationSpeed() const; // 0 = off, 1 = normal, 2 = fast
    void setAnimationSpeed(int speed);
    qreal animationFactor() const; // multiply durations by this (0 = instant)
    QVariant value(const QString& key, const QVariant& fallback = {}) const;
    void setValue(const QString& key, const QVariant& v);

    void notifyStatsChanged() { emit statsChanged(); }

    // Demo / smoke-test mode: never open network sockets (avoids firewall prompts).
    void setOffline(bool on) { m_offline = on; }
    bool isOffline() const { return m_offline; }

signals:
    void userChanged();
    void statsChanged();
    void settingsChanged();

private:
    AppContext() = default;

    QString m_dataDir;
    std::unique_ptr<UserStore> m_users;
    std::unique_ptr<QSettings> m_settings;
    UserProfile* m_user = nullptr;
    void applyMusicMood();

    SoundEngine m_sound;
    MusicMood m_musicContext = MusicMood::Ambient;
    bool m_offline = false;
};

inline AppContext& app() { return AppContext::instance(); }

} // namespace plota
