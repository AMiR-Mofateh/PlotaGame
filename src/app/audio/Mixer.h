#pragma once

#include "audio/MusicSynth.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace plota::audio {

using SampleBuffer = std::shared_ptr<const std::vector<float>>;

// Software mixer: any number of one-shot effects (with pitch, gain and pan) on top of the
// generative music, which fades in/out and cross-fades between moods. Thread-safe API;
// render() runs on the audio thread and never allocates while playing.
class MixerCore {
public:
    MixerCore();
    ~MixerCore();

    void play(const SampleBuffer& sample, float gain, float pitch, float pan);
    void setEffectsGain(float gain) { m_effectsGain.store(gain); }
    void setMusicEnabled(bool on) { m_musicOn.store(on); }
    void setMusicGain(float gain) { m_musicGain.store(gain); }
    void setMood(Mood mood) { m_mood.store(int(mood)); }
    void setSeed(uint32_t seed) { m_seed.store(seed); }

    // True when nothing is audible and nothing is pending (the output may then sleep).
    bool isIdle() const;
    int activeVoices() const { return m_activeVoices.load(); }

    // Interleaved stereo float, `frames` frames at dsp::kRate. Audio thread only.
    void render(float* stereo, int frames);

private:
    struct Voice {
        SampleBuffer data;
        double pos = 0.0;
        double step = 1.0;
        float gainL = 0.0f;
        float gainR = 0.0f;
    };
    static constexpr int kMaxVoices = 32;

    mutable std::mutex m_mutex;
    std::vector<Voice> m_incoming; // guarded by m_mutex
    std::vector<Voice> m_voices;   // audio thread
    std::vector<float> m_music;    // audio thread scratch
    std::unique_ptr<MusicSynth> m_synth;
    std::atomic<float> m_effectsGain { 0.7f };
    std::atomic<float> m_musicGain { 0.4f };
    std::atomic<bool> m_musicOn { false };
    std::atomic<int> m_mood { int(Mood::Ambient) };
    std::atomic<uint32_t> m_seed { 1 };
    std::atomic<int> m_activeVoices { 0 };
    std::atomic<bool> m_pending { false };
    std::atomic<float> m_musicLevelShared { 0.0f };
    float m_musicLevel = 0.0f; // fade position 0..1
    float m_effectsSmoothed = 0.7f;
    float m_musicGainSmoothed = 0.4f;
    bool m_primed = false; // smoothing starts from the real settings, not from defaults
};

// Pushes MixerCore output to the sound card. One implementation per platform; the factory
// returns nullptr when no suitable device exists (the app then stays silent).
class AudioOutput {
public:
    virtual ~AudioOutput() = default;
    virtual void wake() = 0; // new sound or music state: resume streaming if asleep
    virtual void stop() = 0; // close the device and join the thread
    virtual bool failed() const { return false; } // the device could not be opened
    virtual const char* name() const = 0;
    // Returns immediately: the device is opened on the audio thread (opening it can take a
    // few hundred milliseconds, which must never stall the interface).
    static std::unique_ptr<AudioOutput> create(MixerCore& core);
};

} // namespace plota::audio
