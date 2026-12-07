#include "SfxBank.h"

#include "audio/Dsp.h"

#include <algorithm>
#include <cmath>

namespace plota::audio {

using namespace dsp;

namespace {

// Offline synthesis helper. All voices use smooth (sin^2) attacks and exponential decays,
// and everything is band-limited / filtered: the palette is meant to be soft and warm.
class Builder {
public:
    explicit Builder(float seconds, uint32_t seed = 1234)
        : m_buf(size_t(seconds * kRate) + 1, 0.0f)
        , m_rng(seed)
    {
    }

    static float attackShape(float t, float attack)
    {
        if (t >= attack || attack <= 0.0f)
            return 1.0f;
        const float x = std::sin(float(kPi) * 0.5f * t / attack);
        return x * x;
    }

    // Pitched tone with an exponential glide. wave: 0 sine, 1 soft triangle, 2 warm (2nd harmonic).
    void tone(float at, float f0, float f1, float glide, float attack, float tau, float gain, int wave = 0)
    {
        const int start = int(at * kRate);
        const int count = std::min(int((attack + tau * 6.5f) * kRate), int(m_buf.size()) - start);
        double phase = 0.0;
        for (int i = 0; i < count; ++i) {
            const float t = float(i) / kRate;
            const float g = glide > 0 ? std::min(1.0f, t / glide) : 1.0f;
            const float freq = f0 * std::pow(f1 / f0, g);
            phase += freq / kRate;
            float s = sine(phase);
            if (wave == 1)
                s = s - sine(phase * 3.0) / 9.0f + sine(phase * 5.0) / 25.0f;
            else if (wave == 2)
                s = s + 0.25f * sine(phase * 2.0);
            m_buf[size_t(start + i)] += s * gain * attackShape(t, attack) * std::exp(-t / tau);
        }
    }

    // Two-operator FM (electric piano for ratio 1, bells for ratio ~3.5).
    void fm(float at, float freq, float ratio, float index, float indexTau, float attack, float tau, float gain)
    {
        const int start = int(at * kRate);
        const int count = std::min(int((attack + tau * 6.5f) * kRate), int(m_buf.size()) - start);
        for (int i = 0; i < count; ++i) {
            const float t = float(i) / kRate;
            const double pc = double(freq) * t;
            const double pm = double(freq) * ratio * t;
            const float idx = index * std::exp(-t / indexTau) + 0.15f;
            const float s = sine(pc + idx * sine(pm) * 0.1591549f);
            m_buf[size_t(start + i)] += s * gain * attackShape(t, attack) * std::exp(-t / tau);
        }
    }

    // Filtered noise; the cutoff sweeps exponentially from lp0 to lp1.
    void noise(float at, float length, float attack, float tau, float gain, float lp0, float lp1, float hp = 20.0f,
               float q = 0.7f, bool bandpass = false)
    {
        const int start = int(at * kRate);
        const int count = std::min(int(length * kRate), int(m_buf.size()) - start);
        Svf svf;
        OnePole high;
        high.setCutoff(hp);
        for (int i = 0; i < count; ++i) {
            const float t = float(i) / kRate;
            const float x = float(i) / std::max(1, count);
            if ((i & 15) == 0)
                svf.set(lp0 * std::pow(lp1 / lp0, x), q);
            float low = 0, band = 0, highOut = 0;
            svf.process(m_rng.bipolar(), low, band, highOut);
            float s = bandpass ? band : low;
            s = high.highpass(s);
            const float fadeOut = std::min(1.0f, float(count - i) / (0.004f * kRate));
            m_buf[size_t(start + i)] += s * gain * attackShape(t, attack) * std::exp(-t / tau) * fadeOut;
        }
    }

    // Karplus-Strong plucked string with all-pass fine tuning (kalimba / harp like).
    void pluck(float at, float freq, float length, float gain, float brightness, float decay, float attack = 0.0015f)
    {
        const int start = int(at * kRate);
        const int count = std::min(int(length * kRate), int(m_buf.size()) - start);
        const double period = double(kRate) / freq - 0.5;
        const int n = std::max(2, int(period));
        const float frac = float(period - n);
        const float c = (1.0f - frac) / (1.0f + frac);
        std::vector<float> line(size_t(n), 0.0f);
        OnePole excite;
        excite.setCutoff(600.0f + brightness * 7000.0f);
        for (int i = 0; i < n; ++i)
            line[size_t(i)] = excite.lowpass(m_rng.bipolar());
        float apX = 0.0f, apY = 0.0f;
        int pos = 0;
        for (int i = 0; i < count; ++i) {
            const float out = line[size_t(pos)];
            const float next = line[size_t((pos + 1) % n)];
            const float avg = decay * 0.5f * (out + next);
            const float y = c * avg + apX - c * apY; // fractional delay
            apX = avg;
            apY = y;
            line[size_t(pos)] = y;
            pos = (pos + 1) % n;
            const float fadeOut = std::min(1.0f, float(count - i) / (0.01f * kRate));
            const float t = float(i) / kRate;
            m_buf[size_t(start + i)] += out * gain * attackShape(t, attack) * fadeOut;
        }
    }

    // Two-pole (12 dB/octave) low-pass over everything rendered so far: rounds off the
    // bright attack of plucked notes so they read as wood and kalimba, not as clicks.
    void lowpass(float cutoff)
    {
        OnePole a;
        OnePole b;
        a.setCutoff(cutoff);
        b.setCutoff(cutoff);
        for (float& s : m_buf)
            s = b.lowpass(a.lowpass(s));
    }

    // Gentle saturation (used for the explosion's weight).
    void drive(float amount)
    {
        for (float& s : m_buf)
            s = softClip(s * amount) / softClip(amount);
    }

    std::vector<float> finish(float peak)
    {
        // Remove DC, trim the silent tail, normalise and fade the last few milliseconds.
        OnePole dc;
        dc.setCutoff(18.0f);
        for (float& s : m_buf)
            s = dc.highpass(s);
        float maxAbs = 0.0f;
        for (float s : m_buf)
            maxAbs = std::max(maxAbs, std::abs(s));
        if (maxAbs <= 0.0f)
            return { 0.0f };
        int last = int(m_buf.size()) - 1;
        while (last > 0 && std::abs(m_buf[size_t(last)]) < maxAbs * 0.0008f)
            --last;
        m_buf.resize(size_t(last + 1));
        const float scale = peak / maxAbs;
        const int fade = std::min(int(m_buf.size()), int(0.006f * kRate));
        for (size_t i = 0; i < m_buf.size(); ++i) {
            float g = scale;
            const int fromEnd = int(m_buf.size() - 1 - i);
            if (fromEnd < fade)
                g *= float(fromEnd) / fade;
            m_buf[i] *= g;
        }
        m_buf.front() = 0.0f;
        return std::move(m_buf);
    }

private:
    std::vector<float> m_buf;
    Rng m_rng;
};

} // namespace

std::vector<float> renderEffect(Sfx effect)
{
    switch (effect) {
    case Sfx::Click: { // soft wooden tick for buttons and selections
        Builder b(0.08f, 11);
        b.tone(0.0f, 640.0f, 470.0f, 0.03f, 0.0015f, 0.011f, 1.0f, 0);
        b.noise(0.0f, 0.012f, 0.0005f, 0.003f, 0.2f, 2400.0f, 1500.0f);
        return b.finish(0.18f);
    }
    case Sfx::Place: { // a piece set down on a wooden board
        Builder b(0.25f, 12);
        b.tone(0.0f, 300.0f, 225.0f, 0.06f, 0.002f, 0.035f, 1.0f, 2);
        b.tone(0.0f, 760.0f, 600.0f, 0.03f, 0.001f, 0.012f, 0.22f, 0);
        b.noise(0.0f, 0.02f, 0.0005f, 0.006f, 0.3f, 1800.0f, 900.0f);
        return b.finish(0.4f);
    }
    case Sfx::Drop: { // a disc falling into the Connect Four rack
        Builder b(0.4f, 13);
        b.tone(0.0f, 170.0f, 85.0f, 0.12f, 0.002f, 0.07f, 1.0f, 2);
        b.noise(0.0f, 0.06f, 0.001f, 0.015f, 0.35f, 900.0f, 300.0f);
        return b.finish(0.48f);
    }
    case Sfx::Flip: { // a soft swish
        Builder b(0.2f, 14);
        b.noise(0.0f, 0.12f, 0.015f, 0.03f, 1.0f, 900.0f, 2400.0f, 300.0f, 1.1f, true);
        b.tone(0.01f, 520.0f, 700.0f, 0.05f, 0.004f, 0.02f, 0.25f, 0);
        return b.finish(0.28f);
    }
    case Sfx::Capture: { // two plucked notes
        Builder b(0.8f, 15);
        b.pluck(0.0f, 392.0f, 0.6f, 1.0f, 0.45f, 0.996f, 0.003f);
        b.pluck(0.07f, 523.25f, 0.6f, 0.9f, 0.45f, 0.996f, 0.003f);
        b.lowpass(2600.0f);
        return b.finish(0.4f);
    }
    case Sfx::Win: { // bright electric-piano arpeggio with a bell on top
        Builder b(1.8f, 16);
        const float notes[] = { 72, 76, 79, 84 };
        for (int i = 0; i < 4; ++i)
            b.fm(0.09f * i, midiToHz(notes[i]), 1.0f, 1.3f, 0.18f, 0.003f, 0.55f, 0.8f);
        b.fm(0.36f, midiToHz(88), 3.5f, 1.2f, 0.3f, 0.004f, 0.8f, 0.22f);
        return b.finish(0.48f);
    }
    case Sfx::Lose: { // gentle falling minor line
        Builder b(1.6f, 17);
        const float notes[] = { 69, 65, 62 };
        for (int i = 0; i < 3; ++i)
            b.fm(0.16f * i, midiToHz(notes[i]), 1.0f, 0.9f, 0.2f, 0.004f, 0.6f, 0.8f);
        return b.finish(0.4f);
    }
    case Sfx::Draw: {
        Builder b(1.2f, 18);
        b.fm(0.0f, midiToHz(67), 1.0f, 1.0f, 0.2f, 0.004f, 0.55f, 0.7f);
        b.fm(0.05f, midiToHz(74), 1.0f, 1.0f, 0.2f, 0.004f, 0.55f, 0.6f);
        return b.finish(0.36f);
    }
    case Sfx::Notify: { // soft chime
        Builder b(1.2f, 19);
        b.fm(0.0f, midiToHz(88), 3.5f, 1.4f, 0.12f, 0.002f, 0.45f, 0.45f);
        b.fm(0.0f, midiToHz(76), 1.0f, 0.8f, 0.2f, 0.003f, 0.5f, 0.6f);
        return b.finish(0.3f);
    }
    case Sfx::Error: { // muted double bump instead of a buzzer
        Builder b(0.32f, 20);
        b.tone(0.0f, 230.0f, 170.0f, 0.08f, 0.003f, 0.045f, 1.0f, 1);
        b.tone(0.07f, 205.0f, 150.0f, 0.08f, 0.003f, 0.045f, 0.75f, 1);
        return b.finish(0.28f);
    }
    case Sfx::Tick: { // quiet clock tick
        Builder b(0.06f, 21);
        b.tone(0.0f, 1150.0f, 1100.0f, 0.01f, 0.0008f, 0.006f, 1.0f, 0);
        b.noise(0.0f, 0.01f, 0.0003f, 0.002f, 0.25f, 3000.0f, 2000.0f);
        return b.finish(0.14f);
    }
    case Sfx::Start: {
        Builder b(1.0f, 22);
        const float notes[] = { 67, 72, 76 };
        for (int i = 0; i < 3; ++i)
            b.fm(0.07f * i, midiToHz(notes[i]), 1.0f, 1.1f, 0.15f, 0.003f, 0.35f, 0.8f);
        return b.finish(0.36f);
    }
    case Sfx::Card: { // paper flick
        Builder b(0.12f, 23);
        b.noise(0.0f, 0.06f, 0.002f, 0.014f, 1.0f, 2600.0f, 2000.0f, 500.0f, 0.9f, true);
        b.tone(0.0f, 150.0f, 95.0f, 0.03f, 0.001f, 0.012f, 0.3f, 0);
        return b.finish(0.3f);
    }
    case Sfx::Shuffle: {
        Builder b(0.5f, 24);
        Rng rng(77);
        for (int k = 0; k < 7; ++k)
            b.noise(k * 0.045f + rng.uniform() * 0.01f, 0.05f, 0.002f, 0.012f, 0.8f + 0.2f * rng.uniform(),
                    2200.0f + 600.0f * rng.uniform(), 1800.0f, 500.0f, 0.9f, true);
        return b.finish(0.3f);
    }
    case Sfx::Reveal: { // Minesweeper: soft wooden "tok" of a single tile
        Builder b(0.15f, 25);
        b.tone(0.0f, 540.0f, 390.0f, 0.05f, 0.0025f, 0.022f, 1.0f, 2);
        b.noise(0.0f, 0.01f, 0.001f, 0.003f, 0.08f, 1300.0f, 900.0f);
        b.lowpass(2200.0f);
        return b.finish(0.22f);
    }
    case Sfx::Cascade: { // Minesweeper: an area opens - an airy swell under a mellow kalimba fifth (D5 + A5)
        Builder b(0.9f, 26);
        b.noise(0.0f, 0.4f, 0.07f, 0.1f, 0.42f, 320.0f, 1200.0f, 120.0f, 0.7f, false);
        b.pluck(0.02f, midiToHz(74), 0.75f, 0.8f, 0.22f, 0.996f, 0.006f);
        b.pluck(0.085f, midiToHz(81), 0.65f, 0.45f, 0.2f, 0.996f, 0.006f);
        b.lowpass(2400.0f);
        return b.finish(0.2f);
    }
    case Sfx::Boom: { // deep, rounded explosion: low-passed rumble + sub drop, no hiss
        Builder b(1.6f, 27);
        b.noise(0.0f, 1.3f, 0.003f, 0.32f, 1.0f, 1500.0f, 100.0f, 25.0f, 0.7f, false);
        b.tone(0.0f, 88.0f, 30.0f, 0.5f, 0.004f, 0.38f, 0.9f, 2);
        b.noise(0.0f, 0.08f, 0.001f, 0.018f, 0.45f, 2600.0f, 900.0f);
        b.drive(1.6f);
        return b.finish(0.68f);
    }
    case Sfx::FlagSet: { // a soft plucked "tunk" with a light cloth flutter
        Builder b(0.45f, 28);
        b.pluck(0.0f, midiToHz(76), 0.35f, 1.0f, 0.25f, 0.993f, 0.003f);
        b.noise(0.0f, 0.05f, 0.008f, 0.014f, 0.12f, 1400.0f, 700.0f, 300.0f, 0.8f, true);
        b.lowpass(2000.0f);
        return b.finish(0.17f);
    }
    case Sfx::FlagOff: { // the same pluck, lower and shorter
        Builder b(0.35f, 29);
        b.pluck(0.0f, midiToHz(71), 0.28f, 0.8f, 0.22f, 0.99f, 0.003f);
        b.lowpass(1800.0f);
        return b.finish(0.17f);
    }
    case Sfx::Count:
        break;
    }
    return { 0.0f };
}

float effectVariation(Sfx effect)
{
    switch (effect) {
    case Sfx::Click: return 0.03f;
    case Sfx::Place: return 0.035f;
    case Sfx::Drop: return 0.03f;
    case Sfx::Flip: return 0.04f;
    case Sfx::Capture: return 0.02f;
    case Sfx::Card: return 0.05f;
    case Sfx::Reveal: return 0.05f;
    case Sfx::FlagSet: return 0.03f;
    case Sfx::FlagOff: return 0.03f;
    default: return 0.0f;
    }
}

int effectMinIntervalMs(Sfx effect)
{
    switch (effect) {
    case Sfx::Click: return 25;
    case Sfx::Card: return 25;
    case Sfx::Reveal: return 30;
    case Sfx::FlagSet: return 30;
    case Sfx::FlagOff: return 30;
    case Sfx::Cascade: return 90;
    case Sfx::Tick: return 50;
    default: return 0;
    }
}

} // namespace plota::audio
