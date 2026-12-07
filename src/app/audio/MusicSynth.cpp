#include "MusicSynth.h"

#include "audio/Dsp.h"

#include <array>
#include <cmath>
#include <vector>

namespace plota::audio {

using namespace dsp;

namespace {

enum Kind : uint8_t { Off, EP, Bass, Pad, Bell, Pluck, Kick, Snare, Hat, Ride, Brush };

constexpr int kVoices = 40;
constexpr int kKsMax = 2048;
constexpr int kMaxEvents = 128;

struct Voice {
    Kind kind = Off;
    float freq = 0.0f;
    float vel = 0.0f;
    double ph1 = 0.0, ph2 = 0.0, ph3 = 0.0;
    int age = 0;
    int gate = 0;
    int attack = 1;
    int maxAge = 0;
    float amp = 1.0f;
    float ampDecay = 1.0f;
    float relDecay = 1.0f;
    float idx = 0.0f;
    float idxDecay = 1.0f;
    float idxFloor = 0.0f;
    float pitch = 0.0f;
    float pitchDecay = 1.0f;
    float panL = 0.7071f, panR = 0.7071f;
    float rev = 0.2f;
    float dly = 0.0f;
    float level = 1.0f;
    OnePole lp, hp;
    Svf svf;
    Rng rng;
    int ksLen = 0, ksPos = 0;
    float ksC = 0.0f, ksX = 0.0f, ksY = 0.0f, ksDecay = 0.996f;
    std::array<float, kKsMax> ks {};
};

struct Chord {
    int bass;
    std::array<int, 4> notes;
};

struct Event {
    double at = 0.0;
    Kind kind = Off;
    float freq = 0.0f;
    float vel = 0.0f;
    float gateSec = 0.0f;
    float pan = 0.0f;
};

// --- Harmony -------------------------------------------------------------
// Focus: IVmaj9 - iii7 - ii9 - V9sus in D major, then a variation through Bm9.
const Chord kFocusChords[8] = {
    { 43, { 59, 62, 66, 69 } }, { 42, { 57, 61, 64, 69 } }, { 40, { 55, 59, 62, 66 } }, { 45, { 55, 59, 62, 64 } },
    { 43, { 59, 62, 66, 69 } }, { 42, { 57, 61, 64, 69 } }, { 47, { 57, 61, 62, 66 } }, { 45, { 57, 59, 61, 66 } },
};
const int kFocusScale[8] = { 69, 71, 74, 76, 78, 81, 83, 86 }; // D major pentatonic

// Lounge: ii9 - V13 - Imaj9 - VI7b9 in F, with a walking bass line.
const Chord kLoungeChords[4] = {
    { 43, { 58, 62, 65, 69 } }, { 48, { 58, 62, 64, 69 } }, { 41, { 57, 60, 64, 67 } }, { 38, { 54, 60, 63, 69 } },
};
const int kLoungeWalk[4][4] = { { 43, 46, 50, 47 }, { 48, 52, 50, 42 }, { 41, 45, 48, 39 }, { 38, 42, 45, 44 } };
const int kLoungeScale[7] = { 72, 74, 77, 79, 81, 84, 86 }; // F major pentatonic

// Ambient: Cmaj9 - Am9 - Fmaj7#11 - G6/9, two bars each.
const Chord kAmbientChords[4] = {
    { 36, { 52, 55, 59, 62 } }, { 33, { 55, 59, 60, 64 } }, { 41, { 57, 60, 64, 71 } }, { 43, { 57, 62, 64, 67 } },
};
const int kAmbientScale[7] = { 72, 74, 76, 79, 81, 84, 88 }; // C major pentatonic

float decayPerSample(float tauSeconds)
{
    return std::exp(-1.0f / (std::max(0.001f, tauSeconds) * kRate));
}

} // namespace

struct MusicSynth::State {
    Mood mood = Mood::Focus;
    Rng rng;
    std::array<Voice, kVoices> voices;
    double clock = 0.0;
    double stepLen = 0.0;
    double nextStep = 0.0;
    long long step = 0;
    float bpm = 74.0f;
    std::array<Event, kMaxEvents> events {};
    int eventCount = 0;
    std::array<int, 16> phrase {};
    std::array<int, 16> answer {};
    bool phraseReady = false;
    Reverb reverb;
    std::vector<float> delayL, delayR;
    int delayPosL = 0, delayPosR = 0;
    float delayFeedback = 0.35f;
    float delayMix = 0.3f;
    float reverbMix = 0.22f;
    float masterGain = 1.0f;
    OnePole delayLpL, delayLpR, masterLpL, masterLpR;
    OnePole dcL, dcR;
    double wobble = 0.0;
    float wobbleDepth = 0.0f;

    float beats(float b) const { return b * 60.0f / bpm; }
    double ms(double milliseconds) const { return milliseconds * kRate / 1000.0; }

    void schedule(double at, Kind kind, int midi, float vel, float gateBeats, float pan)
    {
        if (eventCount >= kMaxEvents)
            return;
        Event e;
        e.at = at;
        e.kind = kind;
        e.freq = midi > 0 ? midiToHz(float(midi)) : 0.0f;
        e.vel = std::clamp(vel, 0.0f, 1.0f);
        e.gateSec = beats(gateBeats);
        e.pan = std::clamp(pan, -1.0f, 1.0f);
        int i = eventCount++;
        while (i > 0 && events[size_t(i - 1)].at > at) {
            events[size_t(i)] = events[size_t(i - 1)];
            --i;
        }
        events[size_t(i)] = e;
    }

    void generatePhrase(int scaleSize, float density)
    {
        int idx = scaleSize / 2 - 1 + rng.below(3);
        int previous = -1;
        for (int slot = 0; slot < 16; ++slot) {
            float p = density * (slot % 4 == 0 ? 1.4f : (slot % 2 == 0 ? 1.0f : 0.65f));
            if (slot >= 13)
                p *= 0.3f; // breathe at the end of the phrase
            if (!rng.chance(p)) {
                phrase[size_t(slot)] = -1;
                continue;
            }
            int move = rng.below(5) - 2;
            if (move == 0 && idx == previous)
                move = rng.chance(0.5f) ? 1 : -1;
            idx = std::clamp(idx + move, 0, scaleSize - 1);
            phrase[size_t(slot)] = idx;
            previous = idx;
        }
        // The answer repeats the phrase with a few notes moved and resolves downwards.
        answer = phrase;
        for (int k = 0; k < 2; ++k) {
            const int slot = rng.below(12);
            if (answer[size_t(slot)] >= 0)
                answer[size_t(slot)] = std::clamp(answer[size_t(slot)] + (rng.chance(0.5f) ? 1 : -1), 0, scaleSize - 1);
        }
        for (int slot = 15; slot >= 0; --slot) {
            if (answer[size_t(slot)] >= 0) {
                answer[size_t(slot)] = std::min(answer[size_t(slot)], 2);
                break;
            }
        }
        phraseReady = true;
    }

    double humanize() { return ms(rng.uniform() * 4.0); }

    void focusStep(long long bar, int s, double t)
    {
        const int ci = int(bar % 8);
        const Chord& c = kFocusChords[ci];
        const bool intro = bar < 2;
        const bool breakdown = (bar % 16) >= 14;
        if (s % 2 == 1)
            t += 0.16 * stepLen; // lazy lo-fi swing
        // Electric piano: rolled chord on the one, a soft re-strike later in the bar.
        if (s == 0) {
            for (int i = 0; i < 4; ++i)
                schedule(t + ms(18.0 * i) + humanize(), EP, c.notes[size_t(i)], 0.55f + rng.uniform() * 0.1f, 3.3f, -0.3f + 0.2f * i);
        }
        if (s == (bar % 2 == 0 ? 10 : 6) && rng.chance(0.55f)) {
            schedule(t + humanize(), EP, c.notes[2], 0.36f, 0.8f, 0.1f);
            schedule(t + ms(14.0) + humanize(), EP, c.notes[3], 0.33f, 0.8f, 0.3f);
        }
        if (bar >= 1) {
            if (s == 0)
                schedule(t, Bass, c.bass, 0.85f, 1.7f, 0.0f);
            if (s == 10 && rng.chance(0.65f))
                schedule(t, Bass, c.bass + (rng.chance(0.5f) ? 7 : 12), 0.55f, 0.45f, 0.0f);
            if (s == 14 && rng.chance(0.25f))
                schedule(t, Bass, kFocusChords[(ci + 1) % 8].bass + (rng.chance(0.5f) ? -1 : 2), 0.45f, 0.25f, 0.0f);
        }
        if (!intro && !breakdown) {
            if (s == 0 || s == 10 || (s == 7 && rng.chance(0.3f)))
                schedule(t, Kick, 0, s == 0 ? 0.9f : 0.7f, 0.5f, 0.0f);
            if (s == 4 || s == 12)
                schedule(t + humanize(), Snare, 0, 0.75f, 0.3f, -0.05f);
            if (s % 2 == 0)
                schedule(t + humanize(), Hat, 0, s % 4 == 0 ? 0.5f : 0.32f, 0.1f, 0.3f);
            else if (rng.chance(0.12f))
                schedule(t, Hat, 0, 0.18f, 0.1f, 0.3f);
        }
        if (!intro && s % 2 == 0) {
            if (s == 0 && bar % 8 == 2 && (!phraseReady || rng.chance(0.6f)))
                generatePhrase(8, 0.34f);
            if (!phraseReady)
                generatePhrase(8, 0.34f);
            const int slot = int((bar % 2) * 8 + s / 2);
            const auto& p = (bar % 4 < 2) ? phrase : answer;
            const int idx = p[size_t(slot)];
            if (idx >= 0)
                schedule(t + humanize(), Pluck, kFocusScale[idx], 0.55f + rng.uniform() * 0.25f, 1.0f, -0.25f + 0.5f * rng.uniform());
        }
    }

    void loungeStep(long long bar, int s, double t)
    {
        const int ci = int(bar % 4);
        const Chord& c = kLoungeChords[ci];
        if (s % 4 == 2)
            t += 0.66 * stepLen; // swung eighth notes
        // Comping: Charleston rhythm with variations.
        if (s == 0 && rng.chance(0.85f)) {
            for (int i = 0; i < 4; ++i)
                schedule(t + ms(8.0 * i) + humanize(), EP, c.notes[size_t(i)], 0.42f, 0.35f, -0.25f + 0.15f * i);
        }
        if (s == 6) {
            for (int i = 0; i < 4; ++i)
                schedule(t + ms(6.0 * i) + humanize(), EP, c.notes[size_t(i)], 0.47f, 0.5f, -0.25f + 0.15f * i);
        }
        if (s == 14 && rng.chance(0.3f)) {
            const Chord& next = kLoungeChords[(ci + 1) % 4];
            for (int i = 0; i < 4; ++i)
                schedule(t + ms(6.0 * i), EP, next.notes[size_t(i)], 0.38f, 0.5f, -0.25f + 0.15f * i);
        }
        // Walking bass on every beat.
        if (s % 4 == 0) {
            const int beat = s / 4;
            int note = kLoungeWalk[ci][beat];
            if (beat == 2 && rng.chance(0.3f))
                note += 12;
            schedule(t + humanize(), Bass, note, beat == 0 ? 0.8f : 0.62f, 0.95f, -0.05f);
        }
        // Ride "ding, ding-a-ding", brushes on 2 and 4, feathered kick.
        if (s % 4 == 0)
            schedule(t, Ride, 0, s % 8 == 0 ? 0.34f : 0.3f, 1.0f, 0.35f);
        if (s == 6 || s == 14)
            schedule(t, Ride, 0, 0.22f, 1.0f, 0.35f);
        if (s == 4 || s == 12)
            schedule(t + humanize(), Brush, 0, 0.4f, 0.4f, -0.2f);
        if (s == 0 || s == 8)
            schedule(t, Kick, 0, 0.22f, 0.4f, 0.0f);
        // Melody answers the comping every other two bars.
        if (s % 2 == 0 && bar >= 2) {
            if (s == 0 && bar % 4 == 0)
                generatePhrase(7, 0.24f);
            if (phraseReady && bar % 4 < 2) {
                const int slot = int((bar % 2) * 8 + s / 2);
                const int idx = phrase[size_t(slot)];
                if (idx >= 0)
                    schedule(t + humanize(), EP, kLoungeScale[idx], 0.5f + rng.uniform() * 0.2f, 0.6f, 0.2f);
            }
        }
    }

    void ambientStep(long long bar, int s, double t)
    {
        const int ci = int((bar / 2) % 4);
        const Chord& c = kAmbientChords[ci];
        if (bar % 2 == 0 && s == 0) {
            for (int i = 0; i < 4; ++i)
                schedule(t + ms(70.0 * i), Pad, c.notes[size_t(i)], 0.55f, 7.6f, -0.45f + 0.3f * i);
            schedule(t, Bass, c.bass, 0.55f, 7.0f, 0.0f);
        }
        if (s % 2 == 0 && rng.chance(s % 8 == 0 ? 0.22f : 0.12f))
            schedule(t + humanize(), Bell, kAmbientScale[rng.below(7)], 0.35f + rng.uniform() * 0.25f, 3.0f, rng.bipolar() * 0.6f);
    }

    void onStep()
    {
        const long long bar = step / 16;
        const int s = int(step % 16);
        switch (mood) {
        case Mood::Focus: focusStep(bar, s, nextStep); break;
        case Mood::Lounge: loungeStep(bar, s, nextStep); break;
        case Mood::Ambient: ambientStep(bar, s, nextStep); break;
        }
    }

    Voice& allocateVoice()
    {
        Voice* quietest = &voices[0];
        float lowest = 1e9f;
        for (Voice& v : voices) {
            if (v.kind == Off)
                return v;
            const float loudness = v.amp * v.level * v.vel;
            if (loudness < lowest) {
                lowest = loudness;
                quietest = &v;
            }
        }
        return *quietest;
    }

    void start(const Event& e)
    {
        Voice& v = allocateVoice();
        v.kind = e.kind;
        v.freq = e.freq;
        v.vel = e.vel;
        v.ph1 = v.ph2 = v.ph3 = 0.0;
        v.age = 0;
        v.gate = int(e.gateSec * kRate);
        v.amp = 1.0f;
        v.idx = 0.0f;
        v.idxDecay = 1.0f;
        v.idxFloor = 0.0f;
        v.pitch = 0.0f;
        v.pitchDecay = 1.0f;
        v.dly = 0.0f;
        v.lp = OnePole();
        v.hp = OnePole();
        v.svf = Svf();
        v.rng = Rng(rng.next());
        const float angle = (e.pan + 1.0f) * float(kPi) * 0.25f;
        v.panL = std::cos(angle);
        v.panR = std::sin(angle);
        float release = 0.2f;
        switch (e.kind) {
        case EP:
            v.attack = int(0.003f * kRate);
            v.ampDecay = decayPerSample(1.4f);
            release = 0.18f;
            v.idx = 1.4f * e.vel + 0.5f;
            v.idxDecay = decayPerSample(0.25f);
            v.idxFloor = 0.3f;
            v.level = 0.17f;
            v.rev = 0.3f;
            v.dly = mood == Mood::Lounge ? 0.08f : 0.04f;
            v.lp.setCutoff(4200.0f);
            break;
        case Bass:
            v.attack = int(0.006f * kRate);
            v.ampDecay = decayPerSample(mood == Mood::Ambient ? 4.0f : 1.1f);
            release = 0.09f;
            v.level = 0.36f;
            v.rev = 0.04f;
            v.lp.setCutoff(650.0f);
            break;
        case Pad:
            v.attack = int(1.4f * kRate);
            v.ampDecay = 1.0f;
            release = 1.8f;
            v.level = 0.05f;
            v.rev = 0.5f;
            v.lp.setCutoff(1400.0f);
            break;
        case Bell:
            v.attack = int(0.006f * kRate);
            v.ampDecay = decayPerSample(2.2f);
            release = 0.8f;
            v.idx = 1.3f; // soft strike: the bright partials fade within a fraction of a second
            v.idxDecay = decayPerSample(0.22f);
            v.level = 0.07f;
            v.rev = 0.55f;
            v.dly = 0.45f;
            break;
        case Pluck: {
            v.attack = int(0.0015f * kRate);
            v.ampDecay = 1.0f;
            release = 0.25f;
            v.level = 0.27f;
            v.rev = 0.3f;
            v.dly = 0.32f;
            const double period = double(kRate) / std::max(40.0f, e.freq) - 0.5;
            v.ksLen = std::clamp(int(period), 2, kKsMax);
            const float frac = float(period - v.ksLen);
            v.ksC = (1.0f - frac) / (1.0f + frac);
            v.ksX = v.ksY = 0.0f;
            v.ksPos = 0;
            v.ksDecay = 0.9965f;
            OnePole excite;
            excite.setCutoff(3600.0f);
            for (int i = 0; i < v.ksLen; ++i)
                v.ks[size_t(i)] = excite.lowpass(v.rng.bipolar());
            break;
        }
        case Kick:
            v.freq = 48.0f;
            v.pitch = 70.0f;
            v.pitchDecay = decayPerSample(0.03f);
            v.attack = int(0.001f * kRate);
            v.ampDecay = decayPerSample(0.17f);
            release = 0.1f;
            v.level = 0.5f;
            v.rev = 0.02f;
            break;
        case Snare:
            v.attack = int(0.001f * kRate);
            v.ampDecay = decayPerSample(0.07f);
            release = 0.05f;
            v.level = 0.13f;
            v.rev = 0.12f;
            v.svf.set(1800.0f, 0.8f);
            v.hp.setCutoff(500.0f);
            v.lp.setCutoff(5000.0f);
            break;
        case Hat:
            v.attack = int(0.0005f * kRate);
            v.ampDecay = decayPerSample(0.02f);
            release = 0.02f;
            v.level = 0.05f;
            v.rev = 0.05f;
            v.hp.setCutoff(7000.0f);
            v.lp.setCutoff(9000.0f);
            break;
        case Ride:
            v.attack = int(0.001f * kRate);
            v.ampDecay = decayPerSample(0.45f); // the wash
            release = 0.3f;
            v.idx = 1.0f; // level of the metallic ping, which dies away quickly
            v.idxDecay = decayPerSample(0.09f);
            v.level = 0.035f;
            v.rev = 0.15f;
            v.hp.setCutoff(5500.0f);
            v.lp.setCutoff(9500.0f);
            break;
        case Brush:
            v.attack = int(0.012f * kRate);
            v.ampDecay = decayPerSample(0.11f);
            release = 0.08f;
            v.level = 0.09f;
            v.rev = 0.15f;
            v.hp.setCutoff(900.0f);
            v.lp.setCutoff(3500.0f);
            break;
        case Off:
            break;
        }
        v.attack = std::max(1, v.attack);
        v.relDecay = decayPerSample(release);
        v.maxAge = v.gate + int((release * 7.0f + 0.5f) * kRate);
    }

    float renderVoice(Voice& v, float pitchMod)
    {
        float env = 1.0f;
        if (v.age < v.attack) {
            const float x = float(v.age) / float(v.attack);
            env = x * x * (3.0f - 2.0f * x);
        }
        v.amp *= v.age >= v.gate ? v.relDecay : v.ampDecay;
        float s = 0.0f;
        switch (v.kind) {
        case EP: {
            const double inc = double(v.freq) * pitchMod / kRate;
            v.ph1 += inc;
            v.ph2 += inc;
            s = sine(v.ph1 + v.idx * 0.1591549f * sine(v.ph2));
            v.idx = (v.idx - v.idxFloor) * v.idxDecay + v.idxFloor;
            s *= 1.0f - 0.05f * (0.5f + 0.5f * sine(double(v.age) * 4.8 / kRate));
            s = v.lp.lowpass(s);
            break;
        }
        case Bass: {
            v.ph1 += double(v.freq) * pitchMod / kRate;
            s = v.lp.lowpass(softClip((sine(v.ph1) + 0.28f * sine(v.ph1 * 2.0)) * 1.1f));
            break;
        }
        case Pad: {
            const double base = double(v.freq) * pitchMod / kRate;
            v.ph1 += base;
            v.ph2 += base * 1.0035;
            v.ph3 += base * 0.9968;
            auto osc = [](double p) { return sine(p) + 0.45f * sine(p * 2.0) + 0.25f * sine(p * 3.0); };
            s = v.lp.lowpass((osc(v.ph1) + osc(v.ph2) + osc(v.ph3)) * 0.33f);
            break;
        }
        case Bell:
            v.ph1 += double(v.freq) / kRate;
            v.ph2 += double(v.freq) * 3.5 / kRate;
            s = sine(v.ph1 + v.idx * 0.1591549f * sine(v.ph2));
            v.idx *= v.idxDecay;
            break;
        case Pluck: {
            const float out = v.ks[size_t(v.ksPos)];
            const int next = v.ksPos + 1 < v.ksLen ? v.ksPos + 1 : 0;
            const float avg = v.ksDecay * 0.5f * (out + v.ks[size_t(next)]);
            const float y = v.ksC * avg + v.ksX - v.ksC * v.ksY + kAntiDenormal;
            v.ksX = avg;
            v.ksY = y;
            v.ks[size_t(v.ksPos)] = y;
            v.ksPos = next;
            s = out;
            break;
        }
        case Kick:
            v.pitch *= v.pitchDecay;
            v.ph1 += double(v.freq + v.pitch) / kRate;
            s = sine(v.ph1);
            break;
        case Snare: {
            float low = 0, band = 0, high = 0;
            v.svf.process(v.rng.bipolar(), low, band, high);
            v.ph1 += 185.0 / kRate;
            const float body = std::max(0.0f, 1.0f - float(v.age) / (0.05f * kRate));
            s = v.lp.lowpass(v.hp.highpass(band * 1.2f + 0.5f * sine(v.ph1) * body));
            break;
        }
        case Hat:
        case Brush:
            s = v.lp.lowpass(v.hp.highpass(v.rng.bipolar()));
            break;
        case Ride: {
            // Band-limited noise wash plus three inharmonic partials with a short decay, so
            // no steady whistle builds up from beat to beat.
            v.ph1 += 2960.0 / kRate;
            v.ph2 += 4190.0 / kRate;
            v.ph3 += 5370.0 / kRate;
            const float ping = (sine(v.ph1) + 0.7f * sine(v.ph2) + 0.5f * sine(v.ph3)) * 0.45f * v.idx;
            v.idx *= v.idxDecay;
            s = v.lp.lowpass(v.hp.highpass(v.rng.bipolar())) * 0.9f + ping;
            break;
        }
        case Off:
            return 0.0f;
        }
        ++v.age;
        const float out = s * env * v.amp * v.level * v.vel;
        if ((v.age > v.attack && v.amp < 0.001f) || v.age > v.maxAge)
            v.kind = Off;
        return out;
    }
};

MusicSynth::MusicSynth(Mood mood, uint32_t seed)
    : m_mood(mood)
    , m(std::make_unique<State>())
{
    m->mood = mood;
    m->rng = Rng(seed * 2654435761u + 12345u);
    switch (mood) {
    case Mood::Focus:
        m->bpm = 74.0f;
        m->delayFeedback = 0.33f;
        m->delayMix = 0.28f;
        m->reverbMix = 0.2f;
        m->wobbleDepth = 0.0016f; // gentle tape wobble
        m->masterLpL.setCutoff(6500.0f);
        m->masterLpR.setCutoff(6500.0f);
        m->masterGain = 1.0f;
        break;
    case Mood::Lounge:
        m->bpm = 104.0f;
        m->delayFeedback = 0.25f;
        m->delayMix = 0.18f;
        m->reverbMix = 0.18f;
        m->masterLpL.setCutoff(9000.0f);
        m->masterLpR.setCutoff(9000.0f);
        m->masterGain = 1.0f;
        break;
    case Mood::Ambient:
        m->bpm = 58.0f;
        m->delayFeedback = 0.45f;
        m->delayMix = 0.35f;
        m->reverbMix = 0.32f;
        m->masterLpL.setCutoff(7000.0f);
        m->masterLpR.setCutoff(7000.0f);
        m->masterGain = 1.55f;
        break;
    }
    m->stepLen = kRate * 60.0 / m->bpm / 4.0;
    m->reverb.setRoom(0.82f, 0.4f);
    const int beat = int(kRate * 60.0 / m->bpm);
    m->delayL.assign(size_t(beat * 3 / 4) + 1, 0.0f); // dotted eighth
    m->delayR.assign(size_t(beat) + 1, 0.0f);         // quarter
    m->delayLpL.setCutoff(2800.0f);
    m->delayLpR.setCutoff(2800.0f);
    m->dcL.setCutoff(20.0f);
    m->dcR.setCutoff(20.0f);
}

MusicSynth::~MusicSynth() = default;

double MusicSynth::seconds() const
{
    return m->clock / kRate;
}

void MusicSynth::render(float* stereo, int frames)
{
    State& s = *m;
    for (int i = 0; i < frames; ++i) {
        while (s.clock >= s.nextStep) {
            s.onStep();
            ++s.step;
            s.nextStep += s.stepLen;
        }
        while (s.eventCount > 0 && s.events[0].at <= s.clock) {
            s.start(s.events[0]);
            for (int k = 1; k < s.eventCount; ++k)
                s.events[size_t(k - 1)] = s.events[size_t(k)];
            --s.eventCount;
        }
        s.wobble += 1.0 / kRate;
        const float pitchMod = 1.0f + s.wobbleDepth * sine(s.wobble * 0.35);
        float dryL = 0.0f, dryR = 0.0f, revL = 0.0f, revR = 0.0f, dlyL = 0.0f, dlyR = 0.0f;
        for (Voice& v : s.voices) {
            if (v.kind == Off)
                continue;
            const float x = s.renderVoice(v, pitchMod);
            const float l = x * v.panL;
            const float r = x * v.panR;
            dryL += l;
            dryR += r;
            revL += l * v.rev;
            revR += r * v.rev;
            dlyL += l * v.dly;
            dlyR += r * v.dly;
        }
        // Ping-pong delay with a darkening feedback path.
        const float dL = s.delayL[size_t(s.delayPosL)];
        const float dR = s.delayR[size_t(s.delayPosR)];
        s.delayL[size_t(s.delayPosL)] = dlyL + s.delayLpL.lowpass(dR) * s.delayFeedback;
        s.delayR[size_t(s.delayPosR)] = dlyR + s.delayLpR.lowpass(dL) * s.delayFeedback;
        if (++s.delayPosL >= int(s.delayL.size()))
            s.delayPosL = 0;
        if (++s.delayPosR >= int(s.delayR.size()))
            s.delayPosR = 0;
        float wetL = 0.0f, wetR = 0.0f;
        s.reverb.process(revL + dL * 0.3f, revR + dR * 0.3f, wetL, wetR);
        float outL = dryL + dL * s.delayMix + wetL * s.reverbMix;
        float outR = dryR + dR * s.delayMix + wetR * s.reverbMix;
        outL = s.dcL.highpass(s.masterLpL.lowpass(outL)) * s.masterGain;
        outR = s.dcR.highpass(s.masterLpR.lowpass(outR)) * s.masterGain;
        stereo[2 * i] = softClip(outL);
        stereo[2 * i + 1] = softClip(outR);
        s.clock += 1.0;
    }
}

} // namespace plota::audio
