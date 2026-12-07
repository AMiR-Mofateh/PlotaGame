#include "Sound.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>

#include <cmath>
#include <cstring>
#include <random>
#include <vector>

#include <algorithm>
#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#endif

namespace plota {

namespace {

constexpr int kRate = 22050;

struct Tone {
    double startHz;
    double endHz;
    double durationSec;
    double gain;
    int wave;          // 0 sine, 1 triangle, 2 square, 3 noise
    double attack = 0.004;
    double release = 0.6; // fraction of the tone used for the exponential tail
};

void render(std::vector<float>& out, const Tone& t, double offsetSec, std::mt19937& rng)
{
    const int start = int(offsetSec * kRate);
    const int count = int(t.durationSec * kRate);
    if (int(out.size()) < start + count)
        out.resize(start + count, 0.0f);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    double phase = 0.0;
    for (int i = 0; i < count; ++i) {
        const double x = double(i) / count;
        const double freq = t.startHz + (t.endHz - t.startHz) * x;
        phase += 2.0 * M_PI * freq / kRate;
        double s = 0;
        switch (t.wave) {
        case 0: s = std::sin(phase); break;
        case 1: s = 2.0 / M_PI * std::asin(std::sin(phase)); break;
        case 2: s = std::sin(phase) >= 0 ? 0.6 : -0.6; break;
        default: s = noise(rng); break;
        }
        const double time = double(i) / kRate;
        double env = time < t.attack ? time / t.attack : 1.0;
        const double tailStart = 1.0 - t.release;
        if (x > tailStart)
            env *= std::exp(-5.0 * (x - tailStart) / std::max(0.01, t.release));
        out[start + i] += float(s * env * t.gain);
    }
}

QByteArray toWav(const std::vector<float>& samples, double volume)
{
    const int n = int(samples.size());
    QByteArray wav;
    wav.resize(44 + n * 2);
    char* d = wav.data();
    auto put32 = [&](int offset, quint32 v) { qToLittleEndian<quint32>(v, d + offset); };
    auto put16 = [&](int offset, quint16 v) { qToLittleEndian<quint16>(v, d + offset); };
    memcpy(d, "RIFF", 4);
    put32(4, quint32(36 + n * 2));
    memcpy(d + 8, "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, 1);
    put32(24, kRate);
    put32(28, kRate * 2);
    put16(32, 2);
    put16(34, 16);
    memcpy(d + 36, "data", 4);
    put32(40, quint32(n * 2));
    for (int i = 0; i < n; ++i) {
        const float v = std::clamp(samples[i] * float(volume), -1.0f, 1.0f);
        qToLittleEndian<qint16>(qint16(v * 32000), d + 44 + i * 2);
    }
    return wav;
}

// Off-screen and minimal platforms are used by the tests and CI: nobody is listening.
bool audioOutputAvailable()
{
    static const bool headless = [] {
        const QString platform = QGuiApplication::platformName();
        return platform == QLatin1String("offscreen") || platform == QLatin1String("minimal");
    }();
    return !headless;
}

} // namespace

SoundEngine::SoundEngine()
{
#if defined(Q_OS_MACOS)
    if (QFile::exists(QStringLiteral("/usr/bin/afplay")))
        m_player = QStringLiteral("/usr/bin/afplay");
#elif !defined(Q_OS_WIN)
    // PipeWire, PulseAudio, then plain ALSA - whichever the desktop provides.
    for (const QString& candidate : { QStringLiteral("pw-play"), QStringLiteral("paplay"), QStringLiteral("aplay") }) {
        const QString path = QStandardPaths::findExecutable(candidate);
        if (path.isEmpty())
            continue;
        m_player = path;
        if (candidate == QLatin1String("aplay"))
            m_playerArgs = { QStringLiteral("-q") };
        break;
    }
#endif
    regenerate();
}

SoundEngine::~SoundEngine() = default;

void SoundEngine::setVolume(int percent)
{
    percent = std::clamp(percent, 0, 100);
    if (percent == m_volume)
        return;
    m_volume = percent;
    regenerate();
}

void SoundEngine::regenerate()
{
    std::mt19937 rng(7);
    const double volume = std::pow(m_volume / 100.0, 1.5);
    auto build = [&](std::initializer_list<std::pair<double, Tone>> parts) {
        std::vector<float> samples;
        for (const auto& [offset, tone] : parts)
            render(samples, tone, offset, rng);
        samples.resize(samples.size() + kRate / 50, 0.0f);
        return toWav(samples, volume);
    };

    m_wavs[int(Sfx::Click)] = build({ { 0.0, { 1900, 1500, 0.025, 0.35, 0 } } });
    m_wavs[int(Sfx::Place)] = build({ { 0.0, { 520, 380, 0.07, 0.55, 1 } }, { 0.0, { 2000, 2000, 0.01, 0.10, 3 } } });
    m_wavs[int(Sfx::Drop)] = build({ { 0.0, { 260, 120, 0.13, 0.75, 0 } }, { 0.0, { 900, 900, 0.03, 0.18, 3, 0.002, 0.9 } } });
    m_wavs[int(Sfx::Flip)] = build({ { 0.0, { 700, 1500, 0.06, 0.35, 1 } } });
    m_wavs[int(Sfx::Capture)] = build({ { 0.0, { 620, 620, 0.05, 0.45, 1 } }, { 0.05, { 930, 930, 0.08, 0.45, 1 } } });
    m_wavs[int(Sfx::Win)] = build({
        { 0.00, { 523, 523, 0.12, 0.38, 1 } },
        { 0.11, { 659, 659, 0.12, 0.38, 1 } },
        { 0.22, { 784, 784, 0.12, 0.38, 1 } },
        { 0.33, { 1047, 1047, 0.38, 0.42, 1, 0.004, 0.8 } },
        { 0.33, { 523, 523, 0.38, 0.18, 0, 0.004, 0.8 } },
    });
    m_wavs[int(Sfx::Lose)] = build({
        { 0.00, { 392, 392, 0.16, 0.38, 1 } },
        { 0.16, { 330, 330, 0.16, 0.38, 1 } },
        { 0.32, { 262, 247, 0.40, 0.40, 1, 0.004, 0.8 } },
    });
    m_wavs[int(Sfx::Draw)] = build({ { 0.0, { 440, 440, 0.12, 0.35, 1 } }, { 0.16, { 440, 440, 0.2, 0.35, 1 } } });
    m_wavs[int(Sfx::Notify)] = build({ { 0.0, { 880, 880, 0.22, 0.35, 0, 0.004, 0.85 } }, { 0.0, { 1320, 1320, 0.22, 0.18, 0, 0.004, 0.85 } } });
    m_wavs[int(Sfx::Error)] = build({ { 0.0, { 170, 150, 0.14, 0.35, 2 } } });
    m_wavs[int(Sfx::Tick)] = build({ { 0.0, { 1250, 1250, 0.018, 0.3, 0 } } });
    m_wavs[int(Sfx::Start)] = build({ { 0.0, { 330, 660, 0.18, 0.4, 1 } }, { 0.12, { 660, 990, 0.16, 0.3, 1 } } });
    // Cards: a short papery snap; the shuffle is a burst of them.
    m_wavs[int(Sfx::Card)] = build({ { 0.0, { 3000, 3000, 0.045, 0.32, 3, 0.002, 0.9 } }, { 0.0, { 240, 180, 0.04, 0.25, 1 } } });
    m_wavs[int(Sfx::Shuffle)] = build({
        { 0.00, { 3000, 3000, 0.04, 0.22, 3, 0.002, 0.9 } },
        { 0.05, { 3000, 3000, 0.04, 0.22, 3, 0.002, 0.9 } },
        { 0.10, { 3000, 3000, 0.04, 0.22, 3, 0.002, 0.9 } },
        { 0.15, { 3000, 3000, 0.05, 0.25, 3, 0.002, 0.9 } },
    });
    // Minesweeper: soft pop for opening tiles, a thud for a mine, a tick for flags.
    m_wavs[int(Sfx::Reveal)] = build({ { 0.0, { 900, 1400, 0.05, 0.3, 0 } } });
    m_wavs[int(Sfx::Boom)] = build({ { 0.0, { 160, 40, 0.6, 0.8, 3, 0.002, 0.95 } }, { 0.0, { 90, 40, 0.5, 0.6, 0, 0.002, 0.9 } } });
    m_wavs[int(Sfx::FlagSet)] = build({ { 0.0, { 1400, 1000, 0.04, 0.3, 1 } } });
    writeEffectFiles();
}

void SoundEngine::writeEffectFiles()
{
    if (m_player.isEmpty())
        return;
    if (!m_dir) {
        m_dir = std::make_unique<QTemporaryDir>(QDir::tempPath() + QStringLiteral("/plota-sfx-XXXXXX"));
        if (!m_dir->isValid()) {
            m_dir.reset();
            m_player.clear();
            return;
        }
    }
    for (int i = 0; i < int(Sfx::Count); ++i) {
        // QSaveFile replaces the file atomically, so a player still reading the
        // previous version (e.g. while the volume slider moves) is unaffected.
        const QString path = m_dir->filePath(QStringLiteral("sfx-%1.wav").arg(i));
        QSaveFile file(path);
        const bool written = file.open(QIODevice::WriteOnly) && file.write(m_wavs[i]) == m_wavs[i].size() && file.commit();
        m_files[i] = written ? path : QString();
    }
}

void SoundEngine::play(Sfx effect)
{
    if (!m_enabled || m_volume == 0 || effect == Sfx::Count || !audioOutputAvailable())
        return;
#ifdef Q_OS_WIN
    const QByteArray& wav = m_wavs[int(effect)];
    PlaySoundW(reinterpret_cast<LPCWSTR>(wav.constData()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#else
    const QString& file = m_files[int(effect)];
    if (!m_player.isEmpty() && !file.isEmpty())
        QProcess::startDetached(m_player, m_playerArgs + QStringList{ file });
#endif
}

} // namespace plota
