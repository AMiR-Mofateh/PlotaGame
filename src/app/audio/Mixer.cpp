#include "Mixer.h"

#include "audio/Dsp.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace plota::audio {

using namespace dsp;

MixerCore::MixerCore()
{
    m_incoming.reserve(kMaxVoices);
    m_voices.reserve(kMaxVoices + 1);
    m_music.assign(4096 * 2, 0.0f);
}

MixerCore::~MixerCore() = default;

void MixerCore::play(const SampleBuffer& sample, float gain, float pitch, float pan)
{
    if (!sample || sample->size() < 2)
        return;
    Voice v;
    v.data = sample;
    v.step = std::clamp(double(pitch), 0.25, 4.0);
    const float angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * float(kPi) * 0.25f;
    // Equal-power pan, normalised so a centred sound keeps unity gain.
    v.gainL = gain * std::cos(angle) * 1.41421356f;
    v.gainR = gain * std::sin(angle) * 1.41421356f;
    std::lock_guard<std::mutex> lock(m_mutex);
    if (int(m_incoming.size()) >= kMaxVoices)
        m_incoming.erase(m_incoming.begin());
    m_incoming.push_back(std::move(v));
    m_pending.store(true);
}

bool MixerCore::isIdle() const
{
    return !m_pending.load() && m_activeVoices.load() == 0 && !m_musicOn.load() && m_musicLevelShared.load() <= 0.0f;
}

void MixerCore::render(float* out, int frames)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (Voice& v : m_incoming) {
            if (int(m_voices.size()) >= kMaxVoices)
                m_voices.erase(m_voices.begin()); // drop the oldest sound
            m_voices.push_back(std::move(v));
        }
        m_incoming.clear();
        m_pending.store(false);
    }
    std::fill(out, out + 2 * frames, 0.0f);
    if (!m_primed) {
        m_effectsSmoothed = m_effectsGain.load();
        m_musicGainSmoothed = m_musicGain.load();
        m_primed = true;
    }

    // One-shot effects with linear-interpolated resampling (pitch variation).
    for (size_t k = 0; k < m_voices.size();) {
        Voice& v = m_voices[k];
        const std::vector<float>& data = *v.data;
        const double last = double(data.size() - 1);
        for (int i = 0; i < frames && v.pos < last; ++i) {
            const int idx = int(v.pos);
            const float frac = float(v.pos - idx);
            const float s = data[size_t(idx)] + (data[size_t(idx) + 1] - data[size_t(idx)]) * frac;
            out[2 * i] += s * v.gainL;
            out[2 * i + 1] += s * v.gainR;
            v.pos += v.step;
        }
        if (v.pos >= last)
            m_voices.erase(m_voices.begin() + std::ptrdiff_t(k));
        else
            ++k;
    }
    const float fxTarget = m_effectsGain.load();
    for (int i = 0; i < frames; ++i) {
        m_effectsSmoothed += (fxTarget - m_effectsSmoothed) * 0.002f;
        out[2 * i] *= m_effectsSmoothed;
        out[2 * i + 1] *= m_effectsSmoothed;
    }

    // Music: fades in/out over ~0.8 s and restarts in the new mood after fading out.
    const bool want = m_musicOn.load();
    const Mood mood = Mood(m_mood.load());
    if (want && !m_synth) {
        m_synth = std::make_unique<MusicSynth>(mood, m_seed.load() + uint32_t(mood) * 7919u);
        m_musicLevel = 0.0f;
    }
    const bool switching = m_synth && m_synth->mood() != mood;
    const float target = (want && !switching) ? 1.0f : 0.0f;
    if (m_synth && (m_musicLevel > 0.0f || target > 0.0f)) {
        if (int(m_music.size()) < 2 * frames)
            m_music.resize(size_t(2 * frames));
        m_synth->render(m_music.data(), frames);
        const float fadeIn = 1.0f / (0.8f * kRate);
        const float fadeOut = 1.0f / (0.55f * kRate);
        const float gainTarget = m_musicGain.load();
        for (int i = 0; i < frames; ++i) {
            m_musicLevel = target > m_musicLevel ? std::min(target, m_musicLevel + fadeIn) : std::max(target, m_musicLevel - fadeOut);
            m_musicGainSmoothed += (gainTarget - m_musicGainSmoothed) * 0.0005f;
            const float g = m_musicLevel * m_musicLevel * m_musicGainSmoothed;
            out[2 * i] += m_music[size_t(2 * i)] * g;
            out[2 * i + 1] += m_music[size_t(2 * i + 1)] * g;
        }
    }
    if (m_synth && m_musicLevel <= 0.0f) {
        if (want && switching)
            m_synth = std::make_unique<MusicSynth>(mood, m_seed.load() + uint32_t(mood) * 7919u);
        else if (!want)
            m_synth.reset();
    }
    m_musicLevelShared.store(m_musicLevel);

    for (int i = 0; i < 2 * frames; ++i)
        out[i] = softClip(out[i]);
    m_activeVoices.store(int(m_voices.size()));
}

#ifdef _WIN32

namespace {

// Streams the mixer to the default device with WinMM. Four 512-frame buffers give
// ~45 ms of latency; when nothing is playing the thread sleeps and no audio is sent.
// Everything that touches the device - including the slow waveOutOpen - runs on the
// audio thread, so the interface never waits for the sound card.
class WinMMOutput final : public AudioOutput {
public:
    explicit WinMMOutput(MixerCore& core)
        : m_core(core)
    {
    }
    ~WinMMOutput() override { stop(); }

    bool start()
    {
        m_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!m_event)
            return false;
        m_running = true;
        m_thread = std::thread([this] { run(); });
        return true;
    }

    void wake() override
    {
        {
            std::lock_guard<std::mutex> lock(m_wakeMutex);
            m_woken = true;
        }
        m_wakeCv.notify_one();
    }

    void stop() override
    {
        if (!m_thread.joinable())
            return;
        m_running = false;
        wake();
        SetEvent(m_event);
        m_thread.join();
        CloseHandle(m_event);
        m_event = nullptr;
    }

    bool failed() const override { return m_failed.load(); }
    const char* name() const override { return "WinMM"; }

private:
    static constexpr int kBuffers = 4;
    static constexpr int kFrames = 512;

    bool open()
    {
        WAVEFORMATEX format {};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 2;
        format.nSamplesPerSec = kRate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 4;
        format.nAvgBytesPerSec = kRate * 4;
        if (waveOutOpen(&m_out, WAVE_MAPPER, &format, DWORD_PTR(m_event), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            m_out = nullptr;
            return false;
        }
        for (int i = 0; i < kBuffers; ++i) {
            m_data[i].assign(size_t(kFrames * 2), 0);
            m_header[i] = WAVEHDR {};
            m_header[i].lpData = reinterpret_cast<LPSTR>(m_data[i].data());
            m_header[i].dwBufferLength = DWORD(kFrames * 4);
            waveOutPrepareHeader(m_out, &m_header[i], sizeof(WAVEHDR));
        }
        m_mix.assign(size_t(kFrames * 2), 0.0f);
        return true;
    }

    void close()
    {
        if (!m_out)
            return;
        waveOutReset(m_out);
        for (int i = 0; i < kBuffers; ++i)
            waveOutUnprepareHeader(m_out, &m_header[i], sizeof(WAVEHDR));
        waveOutClose(m_out);
        m_out = nullptr;
    }

    void run()
    {
        enableFlushToZero();
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        if (!open()) {
            m_failed = true;
            return;
        }
        bool inFlight[kBuffers] = {};
        while (m_running) {
            bool anyInFlight = false;
            for (int i = 0; i < kBuffers; ++i) {
                if (inFlight[i] && (m_header[i].dwFlags & WHDR_DONE))
                    inFlight[i] = false;
                anyInFlight |= inFlight[i];
            }
            if (!anyInFlight && m_core.isIdle()) {
                std::unique_lock<std::mutex> lock(m_wakeMutex);
                m_wakeCv.wait_for(lock, std::chrono::milliseconds(500), [this] { return m_woken || !m_running; });
                m_woken = false;
                continue;
            }
            for (int i = 0; i < kBuffers && m_running; ++i) {
                if (inFlight[i])
                    continue;
                m_core.render(m_mix.data(), kFrames);
                int16_t* pcm = m_data[i].data();
                for (int k = 0; k < kFrames * 2; ++k)
                    pcm[k] = int16_t(std::lrint(std::clamp(m_mix[size_t(k)], -1.0f, 1.0f) * 32767.0f));
                m_header[i].dwFlags &= ~DWORD(WHDR_DONE);
                if (waveOutWrite(m_out, &m_header[i], sizeof(WAVEHDR)) == MMSYSERR_NOERROR)
                    inFlight[i] = true;
            }
            WaitForSingleObject(m_event, 40);
        }
        close();
    }

    MixerCore& m_core;
    HWAVEOUT m_out = nullptr;
    HANDLE m_event = nullptr;
    WAVEHDR m_header[kBuffers] {};
    std::vector<int16_t> m_data[kBuffers];
    std::vector<float> m_mix;
    std::thread m_thread;
    std::atomic<bool> m_running { false };
    std::atomic<bool> m_failed { false };
    std::mutex m_wakeMutex;
    std::condition_variable m_wakeCv;
    bool m_woken = false;
};

} // namespace

std::unique_ptr<AudioOutput> AudioOutput::create(MixerCore& core)
{
    auto output = std::make_unique<WinMMOutput>(core);
    if (!output->start())
        return nullptr;
    return output;
}

#else

std::unique_ptr<AudioOutput> AudioOutput::create(MixerCore&)
{
    return nullptr; // macOS / Linux use the command-line player fallback in SoundEngine
}

#endif

} // namespace plota::audio
