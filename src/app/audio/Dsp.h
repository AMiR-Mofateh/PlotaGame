#pragma once

// Small, allocation-free DSP building blocks shared by the sound effects and the music.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#if defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
#include <xmmintrin.h>
#define PLOTA_HAS_SSE 1
#endif

namespace plota::dsp {

constexpr int kRate = 44100;
constexpr double kPi = 3.14159265358979323846;
constexpr float kAntiDenormal = 1e-18f;

// Flush denormals to zero on this thread (decaying filters otherwise get very slow on x86).
inline void enableFlushToZero()
{
#ifdef PLOTA_HAS_SSE
    _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
}

// Sine from a 4096-entry table with linear interpolation. `cycles` is the phase in turns.
class SineTable {
public:
    static const SineTable& instance()
    {
        static const SineTable table;
        return table;
    }
    float at(double cycles) const
    {
        const double wrapped = cycles - std::floor(cycles);
        const double x = wrapped * kSize;
        const int i = int(x);
        const float frac = float(x - i);
        return m_table[size_t(i)] + (m_table[size_t(i) + 1] - m_table[size_t(i)]) * frac;
    }

private:
    static constexpr int kSize = 4096;
    SineTable()
    {
        for (int i = 0; i <= kSize; ++i)
            m_table[size_t(i)] = float(std::sin(2.0 * kPi * i / kSize));
    }
    std::array<float, kSize + 1> m_table {};
};

inline float sine(double cycles)
{
    return SineTable::instance().at(cycles);
}

inline float midiToHz(float note)
{
    return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f);
}

// Smooth saturation without the harshness of hard clipping.
inline float softClip(float x)
{
    x = std::clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

// xorshift32: cheap deterministic noise.
struct Rng {
    uint32_t state = 0x9E3779B9u;
    explicit Rng(uint32_t seed = 0x9E3779B9u) : state(seed ? seed : 0x9E3779B9u) {}
    uint32_t next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float uniform() { return float(next() >> 8) * (1.0f / 16777216.0f); } // [0,1)
    float bipolar() { return uniform() * 2.0f - 1.0f; }
    int below(int n) { return n > 0 ? int(next() % uint32_t(n)) : 0; }
    bool chance(float p) { return uniform() < p; }
};

// One-pole low-pass / high-pass.
struct OnePole {
    float a = 1.0f;
    float y = 0.0f;
    void setCutoff(float hz) { a = 1.0f - std::exp(float(-2.0 * kPi) * std::clamp(hz, 1.0f, kRate * 0.49f) / kRate); }
    float lowpass(float x)
    {
        y += a * (x - y) + kAntiDenormal;
        return y;
    }
    float highpass(float x) { return x - lowpass(x); }
};

// Topology-preserving state variable filter (Zavalishin); stable under fast cutoff sweeps.
struct Svf {
    float ic1 = 0.0f, ic2 = 0.0f;
    float g = 0.1f, k = 1.4f, a1 = 0, a2 = 0, a3 = 0;
    void set(float hz, float q)
    {
        g = std::tan(float(kPi) * std::clamp(hz, 10.0f, kRate * 0.45f) / kRate);
        k = 1.0f / std::max(0.3f, q);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    // Returns {low, band, high}.
    void process(float x, float& low, float& band, float& high)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1 + kAntiDenormal;
        ic2 = 2.0f * v2 - ic2 + kAntiDenormal;
        low = v2;
        band = v1;
        high = x - k * v1 - v2;
    }
};

// Lightweight Schroeder/Freeverb-style stereo reverb.
class Reverb {
public:
    Reverb()
    {
        static const int kComb[kCombs] = { 1116, 1188, 1277, 1356 };
        static const int kAllpass[kAllpasses] = { 556, 441 };
        for (int c = 0; c < 2; ++c) {
            const int spread = c == 0 ? 0 : 23;
            for (int i = 0; i < kCombs; ++i)
                m_combLen[c][size_t(i)] = kComb[i] + spread;
            for (int i = 0; i < kAllpasses; ++i)
                m_apLen[c][size_t(i)] = kAllpass[i] + spread;
        }
    }
    void setRoom(float feedback, float damping)
    {
        m_feedback = feedback;
        m_damp = damping;
    }
    void process(float inL, float inR, float& outL, float& outR)
    {
        const float input[2] = { inL, inR };
        float out[2] = { 0.0f, 0.0f };
        for (int c = 0; c < 2; ++c) {
            const float x = input[c] * 0.25f;
            for (int i = 0; i < kCombs; ++i) {
                auto& buf = m_comb[c][size_t(i)];
                int& pos = m_combPos[c][size_t(i)];
                const float y = buf[size_t(pos)];
                float& store = m_combStore[c][size_t(i)];
                store = y * (1.0f - m_damp) + store * m_damp + kAntiDenormal;
                buf[size_t(pos)] = x + store * m_feedback;
                if (++pos >= m_combLen[c][size_t(i)])
                    pos = 0;
                out[c] += y;
            }
            for (int i = 0; i < kAllpasses; ++i) {
                auto& buf = m_ap[c][size_t(i)];
                int& pos = m_apPos[c][size_t(i)];
                const float b = buf[size_t(pos)];
                const float y = -out[c] + b;
                buf[size_t(pos)] = out[c] + b * 0.5f + kAntiDenormal;
                if (++pos >= m_apLen[c][size_t(i)])
                    pos = 0;
                out[c] = y;
            }
        }
        outL = out[0];
        outR = out[1];
    }

private:
    static constexpr int kCombs = 4;
    static constexpr int kAllpasses = 2;
    static constexpr int kMaxLen = 1400;
    std::array<std::array<std::array<float, kMaxLen>, kCombs>, 2> m_comb {};
    std::array<std::array<std::array<float, kMaxLen>, kAllpasses>, 2> m_ap {};
    std::array<std::array<int, kCombs>, 2> m_combLen {}, m_combPos {};
    std::array<std::array<float, kCombs>, 2> m_combStore {};
    std::array<std::array<int, kAllpasses>, 2> m_apLen {}, m_apPos {};
    float m_feedback = 0.8f;
    float m_damp = 0.35f;
};

} // namespace plota::dsp
