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
    void play(Sfx effect) { m_sound.play(effect); }

    // Settings -------------------------------------------------------------
    QString language() const;
    void setLanguage(const QString& code);
    bool soundEnabled() const;
    void setSoundEnabled(bool on);
    int volume() const;
    void setVolume(int percent);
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
    SoundEngine m_sound;
    bool m_offline = false;
};

inline AppContext& app() { return AppContext::instance(); }

} // namespace plota
