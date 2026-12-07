#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <memory>
#include <vector>

namespace plota {

enum class Sfx {
    Click, Place, Drop, Flip, Capture, Win, Lose, Draw, Notify, Error, Tick, Start,
    Card, Shuffle, Reveal, Boom, FlagSet, FlagOff, Cascade, Count
};

// Background music styles (see audio::Mood).
enum class MusicMood { Focus = 0, Lounge = 1, Ambient = 2 };

// Sound effects and background music, all synthesised in code (no audio assets).
// On Windows a software mixer streams through WinMM on its own thread, so effects
// overlap smoothly and music plays underneath. On macOS / Linux effects and a rendered
// music loop are handed to the system's command-line player. Nothing is opened until the
// first sound is needed, and off-screen platforms (tests, CI) stay silent.
class SoundEngine {
public:
    SoundEngine();
    ~SoundEngine();

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }
    void setVolume(int percent);
    int volume() const { return m_volume; }
    // `pitch` is a playback-rate factor (1 = as designed), `gain` scales loudness.
    void play(Sfx effect, float pitch = 1.0f, float gain = 1.0f);
    // Optional warm-up: opens the output device in the background before the first sound.
    void prepare();

    void setMusicEnabled(bool on);
    bool musicEnabled() const { return m_musicOn; }
    void setMusicVolume(int percent);
    int musicVolume() const { return m_musicVolume; }
    void setMusicMood(MusicMood mood);
    MusicMood musicMood() const { return m_mood; }
    // Fades the music out while the window is minimised (the setting itself is kept).
    void setSuspended(bool suspended);
    bool isSuspended() const { return m_suspended; }

    // Stops the audio thread / players; call before the application object goes away.
    void shutdown();
    QString backendName() const;

    // Offline rendering, used by the tests and by --render-audio.
    static std::vector<float> renderEffect(Sfx effect);                                       // mono
    static std::vector<float> renderMusic(MusicMood mood, double seconds, uint32_t seed = 7); // stereo
    static QByteArray toWav(const std::vector<float>& samples, int channels, float gain = 1.0f);
    static const char* effectName(Sfx effect);
    static const char* moodName(MusicMood mood);
    // Writes every effect and `musicSeconds` of each music style as WAV files (--render-audio).
    static bool exportSamples(const QString& dir, double musicSeconds, QStringList* report = nullptr);

private:
    struct Backend;
    void ensureBackend();
    void applyMusicState(bool restart);
    float effectsGain() const;
    float musicGain() const;

    std::unique_ptr<Backend> d;
    bool m_enabled = true;
    int m_volume = 70;
    bool m_musicOn = false;
    int m_musicVolume = 40;
    MusicMood m_mood = MusicMood::Ambient;
    bool m_suspended = false;
    bool m_shutdown = false;
};

} // namespace plota
