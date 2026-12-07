#include "Sound.h"

#include "audio/Dsp.h"
#include "audio/Mixer.h"
#include "audio/MusicSynth.h"
#include "audio/SfxBank.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QTimer>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <utility>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace plota {

namespace {

// Off-screen and minimal platforms are used by the tests and CI: nobody is listening.
bool audioOutputAvailable()
{
    static const bool headless = [] {
        const QString platform = QGuiApplication::platformName();
        return platform == QLatin1String("offscreen") || platform == QLatin1String("minimal");
    }();
    return !headless;
}

constexpr double kMusicLoopSeconds = 96.0;

} // namespace

struct SoundEngine::Backend {
    std::array<audio::SampleBuffer, size_t(Sfx::Count)> bank {};
    std::array<qint64, size_t(Sfx::Count)> lastPlayed {};
    QElapsedTimer clock;
    dsp::Rng rng { 0xC0FFEEu };
    uint32_t seed = 1;

    // Windows: software mixer + streaming thread.
    std::unique_ptr<audio::MixerCore> mixer;
    std::unique_ptr<audio::AudioOutput> output;

    // Fallbacks: PlaySound (Windows without a stream) or a command-line player.
    std::array<QByteArray, size_t(Sfx::Count)> wavs {};
    std::array<float, size_t(Sfx::Count)> wavGain {};
    QString player;
    QStringList playerArgs;
    std::unique_ptr<QTemporaryDir> dir;
    std::array<QString, size_t(Sfx::Count)> files {};
    std::array<float, size_t(Sfx::Count)> fileGain {};
    QProcess* music = nullptr;
    quint64 musicToken = 0;
    bool musicPending = false;

    const audio::SampleBuffer& sample(Sfx effect)
    {
        audio::SampleBuffer& slot = bank[size_t(effect)];
        if (!slot)
            slot = std::make_shared<const std::vector<float>>(audio::renderEffect(effect));
        return slot;
    }

    bool ensureDir()
    {
        if (dir)
            return true;
        dir = std::make_unique<QTemporaryDir>(QDir::tempPath() + QStringLiteral("/plota-audio-XXXXXX"));
        if (dir->isValid())
            return true;
        dir.reset();
        return false;
    }

    void stopMusicLoop()
    {
        ++musicToken;
        musicPending = false;
        if (!music)
            return;
        music->disconnect();
        music->kill();
        music->waitForFinished(500);
        delete music;
        music = nullptr;
    }
};

SoundEngine::SoundEngine() = default;

SoundEngine::~SoundEngine()
{
    shutdown();
}

float SoundEngine::effectsGain() const
{
    return float(std::pow(m_volume / 100.0, 1.5)) * 0.95f;
}

float SoundEngine::musicGain() const
{
    return float(std::pow(m_musicVolume / 100.0, 1.5)) * 0.8f;
}

void SoundEngine::ensureBackend()
{
    if (d || m_shutdown)
        return;
    d = std::make_unique<Backend>();
    d->clock.start();
    d->seed = QRandomGenerator::global()->generate();
    if (!audioOutputAvailable())
        return;
#ifdef Q_OS_WIN
    d->mixer = std::make_unique<audio::MixerCore>();
    d->mixer->setSeed(d->seed);
    d->mixer->setEffectsGain(effectsGain());
    d->mixer->setMusicGain(musicGain());
    d->mixer->setMood(audio::Mood(int(m_mood)));
    d->mixer->setMusicEnabled(m_musicOn);
    d->output = audio::AudioOutput::create(*d->mixer);
    if (!d->output)
        d->mixer.reset(); // no streaming device: effects fall back to PlaySound, no music
#elif defined(Q_OS_MACOS)
    if (QFile::exists(QStringLiteral("/usr/bin/afplay")))
        d->player = QStringLiteral("/usr/bin/afplay");
#else
    // PipeWire, PulseAudio, then plain ALSA - whichever the desktop provides.
    for (const QString& candidate : { QStringLiteral("pw-play"), QStringLiteral("paplay"), QStringLiteral("aplay") }) {
        const QString path = QStandardPaths::findExecutable(candidate);
        if (path.isEmpty())
            continue;
        d->player = path;
        if (candidate == QLatin1String("aplay"))
            d->playerArgs = { QStringLiteral("-q") };
        break;
    }
#endif
}

void SoundEngine::setEnabled(bool enabled)
{
    m_enabled = enabled;
}

void SoundEngine::prepare()
{
    // Opens the output in the background and renders the most common effects ahead of time,
    // so the first click of a game sounds immediately.
    if (m_shutdown || !audioOutputAvailable() || (!m_enabled && !m_musicOn))
        return;
    ensureBackend();
    if (!d)
        return;
    // Synthesis is cheap but not free: do it on a worker thread and hand the samples over.
    QThreadPool::globalInstance()->start([this] {
        auto rendered = std::make_shared<std::vector<std::pair<Sfx, std::vector<float>>>>();
        for (Sfx effect : { Sfx::Click, Sfx::Reveal, Sfx::Cascade, Sfx::FlagSet, Sfx::FlagOff, Sfx::Place, Sfx::Card, Sfx::Error })
            rendered->emplace_back(effect, audio::renderEffect(effect));
        QMetaObject::invokeMethod(qApp, [this, rendered] {
            if (m_shutdown || !d)
                return;
            for (auto& [effect, samples] : *rendered) {
                audio::SampleBuffer& slot = d->bank[size_t(effect)];
                if (!slot)
                    slot = std::make_shared<const std::vector<float>>(std::move(samples));
            }
        });
    });
}

void SoundEngine::setVolume(int percent)
{
    m_volume = std::clamp(percent, 0, 100);
    if (d && d->mixer)
        d->mixer->setEffectsGain(effectsGain());
}

void SoundEngine::play(Sfx effect, float pitch, float gain)
{
    if (!m_enabled || m_volume == 0 || effect == Sfx::Count || m_shutdown || !audioOutputAvailable())
        return;
    ensureBackend();
    if (!d)
        return;
    const qint64 now = d->clock.elapsed() + 1;
    qint64& last = d->lastPlayed[size_t(effect)];
    const int minGap = audio::effectMinIntervalMs(effect);
    if (minGap > 0 && last > 0 && now - last < minGap)
        return; // merge rapid repeats instead of stacking them
    last = now;
    pitch *= 1.0f + audio::effectVariation(effect) * d->rng.bipolar();
    const audio::SampleBuffer& buffer = d->sample(effect);
    if (d->mixer && d->output && !d->output->failed()) {
        d->mixer->play(buffer, gain, pitch, 0.0f);
        d->output->wake();
        return;
    }
    const float fileLevel = effectsGain() * gain;
#ifdef Q_OS_WIN
    QByteArray& wav = d->wavs[size_t(effect)];
    if (wav.isEmpty() || std::abs(d->wavGain[size_t(effect)] - fileLevel) > 0.001f) {
        wav = toWav(*buffer, 1, fileLevel);
        d->wavGain[size_t(effect)] = fileLevel;
    }
    PlaySoundW(reinterpret_cast<LPCWSTR>(wav.constData()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#else
    if (d->player.isEmpty() || !d->ensureDir())
        return;
    QString& file = d->files[size_t(effect)];
    if (file.isEmpty() || std::abs(d->fileGain[size_t(effect)] - fileLevel) > 0.001f) {
        // QSaveFile replaces atomically, so a player still reading the old file is unaffected.
        const QString path = d->dir->filePath(QStringLiteral("sfx-%1.wav").arg(int(effect)));
        QSaveFile out(path);
        const QByteArray wav = toWav(*buffer, 1, fileLevel);
        if (!(out.open(QIODevice::WriteOnly) && out.write(wav) == wav.size() && out.commit()))
            return;
        file = path;
        d->fileGain[size_t(effect)] = fileLevel;
    }
    QProcess::startDetached(d->player, d->playerArgs + QStringList { file });
#endif
}

void SoundEngine::setMusicEnabled(bool on)
{
    m_musicOn = on;
    applyMusicState(false);
}

void SoundEngine::setSuspended(bool suspended)
{
    if (m_suspended == suspended)
        return;
    m_suspended = suspended;
    applyMusicState(false);
}

void SoundEngine::setMusicVolume(int percent)
{
    percent = std::clamp(percent, 0, 100);
    if (percent == m_musicVolume)
        return;
    m_musicVolume = percent;
    if (d && d->mixer) {
        d->mixer->setMusicGain(musicGain());
        return;
    }
    if (d && (d->music || d->musicPending))
        applyMusicState(true); // re-render the loop at the new level (debounced)
}

void SoundEngine::setMusicMood(MusicMood mood)
{
    if (mood == m_mood)
        return;
    m_mood = mood;
    if (d && d->mixer) {
        d->mixer->setMood(audio::Mood(int(mood)));
        if (d->output)
            d->output->wake();
        return;
    }
    if (d && (d->music || d->musicPending))
        applyMusicState(true);
}

void SoundEngine::applyMusicState(bool restart)
{
    const bool on = m_musicOn && !m_suspended;
    if (m_shutdown || !audioOutputAvailable() || (!on && !d))
        return;
    ensureBackend();
    if (!d)
        return;
    if (d->mixer && d->output) {
        d->mixer->setMusicEnabled(on);
        d->output->wake();
        return;
    }
#ifdef Q_OS_WIN
    Q_UNUSED(restart);
#else
    if (!on) {
        d->stopMusicLoop();
        return;
    }
    if ((d->music || d->musicPending) && !restart)
        return; // already playing (or being prepared)
    if (d->player.isEmpty() || !d->ensureDir())
        return;
    d->stopMusicLoop();
    d->musicPending = true;
    // Mood or volume changes arrive in bursts (slider drags, page switches): wait for them
    // to settle, then render a long loop off the UI thread and let the system player repeat it.
    const quint64 token = d->musicToken;
    QTimer::singleShot(restart ? 450 : 0, qApp, [this, token] {
        if (m_shutdown || !d || d->musicToken != token)
            return;
        const QString path = d->dir->filePath(QStringLiteral("music-%1.wav").arg(token));
        const MusicMood mood = m_mood;
        const float level = musicGain();
        const uint32_t seed = d->seed;
        QThreadPool::globalInstance()->start([this, path, mood, level, seed, token] {
            std::vector<float> music = renderMusic(mood, kMusicLoopSeconds, seed);
            // Fade the ends so the restart of the loop is a gentle breath, not a cut.
            const size_t frames = music.size() / 2;
            const size_t fadeIn = size_t(1.5 * dsp::kRate);
            const size_t fadeOut = size_t(4.0 * dsp::kRate);
            for (size_t i = 0; i < frames; ++i) {
                float g = 1.0f;
                if (i < fadeIn)
                    g = float(i) / float(fadeIn);
                if (frames - i < fadeOut)
                    g = std::min(g, float(frames - i) / float(fadeOut));
                music[2 * i] *= g;
                music[2 * i + 1] *= g;
            }
            const QByteArray wav = toWav(music, 2, level);
            QSaveFile out(path);
            const bool written = out.open(QIODevice::WriteOnly) && out.write(wav) == wav.size() && out.commit();
            QMetaObject::invokeMethod(qApp, [this, path, token, written] {
                if (m_shutdown || !d || d->musicToken != token)
                    return;
                d->musicPending = false;
                if (!written || !m_musicOn || m_suspended)
                    return;
                d->music = new QProcess;
                QObject::connect(d->music, &QProcess::finished, qApp, [this, path, token] {
                    if (!m_shutdown && d && d->music && d->musicToken == token && m_musicOn && !m_suspended)
                        d->music->start(d->player, d->playerArgs + QStringList { path });
                });
                d->music->start(d->player, d->playerArgs + QStringList { path });
            });
        });
    });
#endif
}

void SoundEngine::shutdown()
{
    if (m_shutdown)
        return;
    m_shutdown = true;
    if (!d)
        return;
    if (d->output)
        d->output->stop();
    d->output.reset();
    d->mixer.reset();
    d->stopMusicLoop();
#ifdef Q_OS_WIN
    PlaySoundW(nullptr, nullptr, 0);
#endif
}

QString SoundEngine::backendName() const
{
    if (!d)
        return QStringLiteral("idle");
    if (d->output && !d->output->failed())
        return QString::fromLatin1(d->output->name());
#ifdef Q_OS_WIN
    return audioOutputAvailable() ? QStringLiteral("PlaySound") : QStringLiteral("silent");
#else
    return d->player.isEmpty() ? QStringLiteral("silent") : d->player;
#endif
}

std::vector<float> SoundEngine::renderEffect(Sfx effect)
{
    return audio::renderEffect(effect);
}

std::vector<float> SoundEngine::renderMusic(MusicMood mood, double seconds, uint32_t seed)
{
    dsp::enableFlushToZero();
    audio::MusicSynth synth(audio::Mood(int(mood)), seed);
    const int frames = int(seconds * dsp::kRate);
    std::vector<float> out(size_t(frames) * 2, 0.0f);
    for (int done = 0; done < frames;) {
        const int n = std::min(1024, frames - done);
        synth.render(out.data() + size_t(done) * 2, n);
        done += n;
    }
    return out;
}

const char* SoundEngine::effectName(Sfx effect)
{
    switch (effect) {
    case Sfx::Click: return "click";
    case Sfx::Place: return "place";
    case Sfx::Drop: return "drop";
    case Sfx::Flip: return "flip";
    case Sfx::Capture: return "capture";
    case Sfx::Win: return "win";
    case Sfx::Lose: return "lose";
    case Sfx::Draw: return "draw";
    case Sfx::Notify: return "notify";
    case Sfx::Error: return "error";
    case Sfx::Tick: return "tick";
    case Sfx::Start: return "start";
    case Sfx::Card: return "card";
    case Sfx::Shuffle: return "shuffle";
    case Sfx::Reveal: return "reveal";
    case Sfx::Boom: return "boom";
    case Sfx::FlagSet: return "flag-set";
    case Sfx::FlagOff: return "flag-off";
    case Sfx::Cascade: return "cascade";
    case Sfx::Count: break;
    }
    return "unknown";
}

const char* SoundEngine::moodName(MusicMood mood)
{
    switch (mood) {
    case MusicMood::Focus: return "focus";
    case MusicMood::Lounge: return "lounge";
    case MusicMood::Ambient: return "ambient";
    }
    return "unknown";
}

bool SoundEngine::exportSamples(const QString& dir, double musicSeconds, QStringList* report)
{
    if (!QDir().mkpath(dir))
        return false;
    auto write = [&](const QString& name, const QByteArray& wav) {
        QSaveFile out(QDir(dir).filePath(name));
        return out.open(QIODevice::WriteOnly) && out.write(wav) == wav.size() && out.commit();
    };
    bool ok = true;
    for (int i = 0; i < int(Sfx::Count); ++i) {
        const Sfx effect = Sfx(i);
        ok &= write(QStringLiteral("sfx-%1.wav").arg(QLatin1String(effectName(effect))), toWav(renderEffect(effect), 1));
    }
    for (MusicMood mood : { MusicMood::Focus, MusicMood::Lounge, MusicMood::Ambient }) {
        QElapsedTimer timer;
        timer.start();
        const std::vector<float> music = renderMusic(mood, musicSeconds);
        const qint64 ms = std::max<qint64>(1, timer.elapsed());
        const QString name = QStringLiteral("music-%1.wav").arg(QLatin1String(moodName(mood)));
        ok &= write(name, toWav(music, 2));
        if (report)
            report->append(QStringLiteral("%1: %2 s rendered in %3 ms (%4x real time)")
                               .arg(name)
                               .arg(musicSeconds, 0, 'f', 1)
                               .arg(ms)
                               .arg(musicSeconds * 1000.0 / ms, 0, 'f', 0));
    }
    return ok;
}

QByteArray SoundEngine::toWav(const std::vector<float>& samples, int channels, float gain)
{
    const int n = int(samples.size());
    QByteArray wav;
    wav.resize(44 + n * 2);
    char* p = wav.data();
    auto put32 = [&](int offset, quint32 v) { qToLittleEndian<quint32>(v, p + offset); };
    auto put16 = [&](int offset, quint16 v) { qToLittleEndian<quint16>(v, p + offset); };
    std::memcpy(p, "RIFF", 4);
    put32(4, quint32(36 + n * 2));
    std::memcpy(p + 8, "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, quint16(channels));
    put32(24, quint32(dsp::kRate));
    put32(28, quint32(dsp::kRate * channels * 2));
    put16(32, quint16(channels * 2));
    put16(34, 16);
    std::memcpy(p + 36, "data", 4);
    put32(40, quint32(n * 2));
    for (int i = 0; i < n; ++i) {
        const float v = std::clamp(samples[size_t(i)] * gain, -1.0f, 1.0f);
        qToLittleEndian<qint16>(qint16(std::lrint(v * 32767.0f)), p + 44 + i * 2);
    }
    return wav;
}

} // namespace plota
