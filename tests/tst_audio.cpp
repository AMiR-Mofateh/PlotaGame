// Sound design and audio engine checks: every effect is clean and soft, the generative
// music stays in a sane loudness range without clipping or clicks, and the mixer mixes,
// caps its voices and fades the music in and out.
#include "Sound.h"
#include "audio/Dsp.h"
#include "audio/Mixer.h"
#include "audio/MusicSynth.h"

#include <QElapsedTimer>
#include <QtEndian>
#include <QtTest>

#include <cmath>
#include <memory>
#include <vector>

using namespace plota;

namespace {

struct Levels {
    float peak = 0.0f;
    double rms = 0.0;
    double dc = 0.0;
    bool finite = true;
};

Levels measure(const std::vector<float>& x, size_t first = 0, size_t last = size_t(-1))
{
    Levels l;
    last = std::min(last, x.size());
    double sum = 0.0;
    double sumSq = 0.0;
    for (size_t i = first; i < last; ++i) {
        const float v = x[i];
        if (!std::isfinite(v))
            l.finite = false;
        l.peak = std::max(l.peak, std::abs(v));
        sum += v;
        sumSq += double(v) * v;
    }
    const double n = double(std::max<size_t>(1, last - first));
    l.rms = std::sqrt(sumSq / n);
    l.dc = sum / n;
    return l;
}

double toDb(double v)
{
    return 20.0 * std::log10(std::max(v, 1e-12));
}

// Root-mean-square frequency from the energy of the first difference: a cheap proxy for how
// bright (sharp) a sound is. A pure tone at f gives exactly f.
double rmsFrequency(const std::vector<float>& x)
{
    double e = 0.0;
    double d = 0.0;
    for (size_t i = 1; i < x.size(); ++i) {
        e += double(x[i]) * x[i];
        const double diff = double(x[i]) - x[i - 1];
        d += diff * diff;
    }
    const double ratio = std::sqrt(d / std::max(e, 1e-18)) / 2.0;
    return dsp::kRate / M_PI * std::asin(std::min(1.0, ratio));
}

float maxStep(const std::vector<float>& stereo)
{
    float worst = 0.0f;
    for (size_t i = 2; i < stereo.size(); ++i)
        worst = std::max(worst, std::abs(stereo[i] - stereo[i - 2]));
    return worst;
}

audio::SampleBuffer sineBuffer(float freq, float seconds, float amplitude)
{
    std::vector<float> data(size_t(seconds * dsp::kRate));
    for (size_t i = 0; i < data.size(); ++i)
        data[i] = amplitude * float(std::sin(2.0 * M_PI * freq * double(i) / dsp::kRate));
    return std::make_shared<const std::vector<float>>(std::move(data));
}

} // namespace

class AudioTest : public QObject {
    Q_OBJECT

private slots:
    void effectsAreCleanAndShort()
    {
        for (int i = 0; i < int(Sfx::Count); ++i) {
            const Sfx effect = Sfx(i);
            const char* name = SoundEngine::effectName(effect);
            const std::vector<float> x = SoundEngine::renderEffect(effect);
            QVERIFY2(x.size() > 400, name);
            QVERIFY2(x.size() < size_t(2.0 * dsp::kRate), name);
            const Levels l = measure(x);
            QVERIFY2(l.finite, name);
            QVERIFY2(l.peak > 0.05f, name);
            QVERIFY2(l.peak <= 0.70f + 1e-4f, name); // headroom: nothing is louder than the explosion
            QVERIFY2(std::abs(l.dc) < 0.01, name);
            // Starts and ends at silence: no clicks when an effect begins or is cut.
            QVERIFY2(std::abs(x.front()) < 1e-3f && std::abs(x.back()) < 1e-3f, name);
        }
    }

    void minesweeperSoundsAreMellow()
    {
        // The 2.1.0 tile click was a 1.9 kHz beep (about 1.8 kHz RMS frequency). The new
        // palette keeps the frequent Minesweeper sounds well below that.
        for (Sfx effect : { Sfx::Reveal, Sfx::Cascade, Sfx::FlagSet, Sfx::FlagOff, Sfx::Error, Sfx::Boom }) {
            const double f = rmsFrequency(SoundEngine::renderEffect(effect));
            QVERIFY2(f < 1400.0, qPrintable(QStringLiteral("%1: %2 Hz").arg(QLatin1String(SoundEngine::effectName(effect))).arg(f)));
        }
        // The single-tile sound is the most frequent of all: it must be the quietest kind of tap.
        const Levels reveal = measure(SoundEngine::renderEffect(Sfx::Reveal));
        QVERIFY(reveal.peak <= 0.25f);
        QVERIFY(rmsFrequency(SoundEngine::renderEffect(Sfx::Reveal)) < 800.0);
    }

    void musicIsCleanAndLevel_data()
    {
        QTest::addColumn<int>("mood");
        QTest::newRow("focus") << int(MusicMood::Focus);
        QTest::newRow("lounge") << int(MusicMood::Lounge);
        QTest::newRow("ambient") << int(MusicMood::Ambient);
    }

    void musicIsCleanAndLevel()
    {
        QFETCH(int, mood);
        const double seconds = 24.0;
        QElapsedTimer timer;
        timer.start();
        const std::vector<float> x = SoundEngine::renderMusic(MusicMood(mood), seconds, 3);
        const qint64 ms = std::max<qint64>(1, timer.elapsed());
        qInfo("%s: %.0f s rendered in %lld ms (%.0fx real time)", SoundEngine::moodName(MusicMood(mood)), seconds, ms, seconds * 1000.0 / ms);
        QCOMPARE(x.size(), size_t(seconds * dsp::kRate) * 2);
        const Levels l = measure(x);
        QVERIFY(l.finite);
        QVERIFY2(l.peak < 0.95f, "music must never clip");
        QVERIFY2(toDb(l.rms) > -30.0 && toDb(l.rms) < -15.0, qPrintable(QString::number(toDb(l.rms))));
        QVERIFY(std::abs(l.dc) < 0.005);
        QVERIFY2(maxStep(x) < 0.25f, "no clicks or discontinuities");
        // After the intro the music keeps going: no dead air in any two-second window.
        const size_t window = size_t(2 * dsp::kRate) * 2;
        for (size_t start = size_t(4 * dsp::kRate) * 2; start + window <= x.size(); start += window)
            QVERIFY(toDb(measure(x, start, start + window).rms) > -45.0);
        // Rendering must be far cheaper than real time (it runs on the audio thread).
        QVERIFY2(seconds * 1000.0 / ms > 10.0, "music synthesis is too slow");
    }

    void musicIsGenerativeButReproducible()
    {
        const std::vector<float> a = SoundEngine::renderMusic(MusicMood::Focus, 6.0, 11);
        const std::vector<float> b = SoundEngine::renderMusic(MusicMood::Focus, 6.0, 11);
        const std::vector<float> c = SoundEngine::renderMusic(MusicMood::Focus, 6.0, 12);
        QVERIFY(a == b);
        QVERIFY(a != c);
    }

    void mixerMixesCapsAndFades()
    {
        audio::MixerCore mixer;
        mixer.setEffectsGain(1.0f);
        mixer.setMusicGain(0.5f);
        std::vector<float> out(512 * 2, 1.0f);
        mixer.render(out.data(), 512);
        QVERIFY(mixer.isIdle());
        QCOMPARE(measure(out).peak, 0.0f);

        // One effect plays to its end and is released.
        const audio::SampleBuffer tone = sineBuffer(440.0f, 0.1f, 0.5f);
        mixer.play(tone, 1.0f, 1.0f, 0.0f);
        QVERIFY(!mixer.isIdle());
        float loudest = 0.0f;
        for (int i = 0; i < 4; ++i) {
            mixer.render(out.data(), 512);
            loudest = std::max(loudest, measure(out).peak);
        }
        QVERIFY(loudest > 0.25f && loudest < 0.6f);
        QCOMPARE(mixer.activeVoices(), 1);
        for (int i = 0; i < 12; ++i)
            mixer.render(out.data(), 512);
        QCOMPARE(mixer.activeVoices(), 0);
        QVERIFY(mixer.isIdle());

        // Too many overlapping effects: the oldest are dropped, the output never clips.
        for (int i = 0; i < 80; ++i)
            mixer.play(tone, 1.0f, 1.0f + 0.01f * i, (i % 3) - 1.0f);
        mixer.render(out.data(), 512);
        QVERIFY(mixer.activeVoices() <= 32);
        QVERIFY(measure(out).peak <= 1.0f);

        // Music fades in smoothly and out again when switched off.
        for (int i = 0; i < 20; ++i)
            mixer.render(out.data(), 512); // let the effects finish
        mixer.setMood(audio::Mood::Focus);
        mixer.setMusicEnabled(true);
        mixer.render(out.data(), 512);
        const float start = measure(out).peak;
        double later = 0.0;
        for (int i = 0; i < 260; ++i) { // ~3 s
            mixer.render(out.data(), 512);
            later = std::max(later, measure(out).rms);
        }
        QVERIFY(start < 0.02f);
        QVERIFY(later > 0.01);
        mixer.setMusicEnabled(false);
        for (int i = 0; i < 100; ++i) // ~1.2 s fade-out
            mixer.render(out.data(), 512);
        QVERIFY(measure(out).peak < 1e-4f);
        QVERIFY(mixer.isIdle());
    }

    void moodChangeCrossesOverWithoutClicks()
    {
        audio::MixerCore mixer;
        mixer.setMusicGain(1.0f);
        mixer.setMood(audio::Mood::Lounge);
        mixer.setMusicEnabled(true);
        std::vector<float> block(512 * 2);
        std::vector<float> all;
        for (int i = 0; i < 300; ++i) {
            if (i == 150)
                mixer.setMood(audio::Mood::Ambient);
            mixer.render(block.data(), 512);
            all.insert(all.end(), block.begin(), block.end());
        }
        QVERIFY(maxStep(all) < 0.3f);
        QVERIFY(measure(all, all.size() - 512 * 2 * 40).rms > 0.002); // the new mood is playing
    }

    void wavHeaderIsValid()
    {
        const QByteArray wav = SoundEngine::toWav({ 0.0f, 0.5f, -0.5f, 1.5f }, 1);
        QCOMPARE(wav.size(), 44 + 8);
        QCOMPARE(wav.left(4), QByteArray("RIFF"));
        QCOMPARE(wav.mid(8, 8), QByteArray("WAVEfmt "));
        QCOMPARE(qFromLittleEndian<quint32>(wav.constData() + 24), quint32(dsp::kRate));
        QCOMPARE(qFromLittleEndian<qint16>(wav.constData() + 44 + 6), qint16(32767)); // clamped
    }

    void engineStaysSilentOffscreen()
    {
        // Tests and CI run without a sound card: nothing may be opened or started.
        SoundEngine engine;
        engine.setMusicEnabled(true);
        engine.play(Sfx::Win);
        engine.prepare();
        QCOMPARE(engine.backendName(), QStringLiteral("idle"));
        engine.shutdown();
        engine.play(Sfx::Click); // harmless after shutdown
    }
};

QTEST_MAIN(AudioTest)
#include "tst_audio.moc"
