#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <array>
#include <memory>

class QTemporaryDir;

namespace plota {

enum class Sfx { Click, Place, Drop, Flip, Capture, Win, Lose, Draw, Notify, Error, Tick, Start, Card, Shuffle, Reveal, Boom, FlagSet, Count };

// Tiny sound engine: every effect is synthesised at start-up into an in-memory
// WAV and played asynchronously. Windows plays straight from memory (WinMM
// PlaySound); macOS and Linux hand a private temporary WAV file to the system's
// command-line player (afplay, or pw-play / paplay / aplay). No audio assets or
// multimedia plugins are required, which keeps the packages small.
class SoundEngine {
public:
    SoundEngine();
    ~SoundEngine();

    void setEnabled(bool enabled) { m_enabled = enabled; }
    bool isEnabled() const { return m_enabled; }
    void setVolume(int percent);
    int volume() const { return m_volume; }
    void play(Sfx effect);

private:
    void regenerate();
    void writeEffectFiles();

    std::array<QByteArray, static_cast<int>(Sfx::Count)> m_wavs;
    // Non-Windows playback: external player and the files it is given.
    QString m_player;
    QStringList m_playerArgs;
    std::unique_ptr<QTemporaryDir> m_dir;
    std::array<QString, static_cast<int>(Sfx::Count)> m_files;
    bool m_enabled = true;
    int m_volume = 70;
};

} // namespace plota
