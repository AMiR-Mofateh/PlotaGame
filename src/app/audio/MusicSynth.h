#pragma once

#include <cstdint>
#include <memory>

namespace plota::audio {

enum class Mood {
    Focus = 0,   // lo-fi: electric piano, kalimba melody, soft drums (Minesweeper)
    Lounge = 1,  // swing jazz trio feel: walking bass, ride and brushes (Spades)
    Ambient = 2, // pads and sparse bells (board games)
};
constexpr int kMoodCount = 3;

// Real-time generative music. Every call to render() continues the piece; melodies are
// re-generated from a seeded random walk so it never loops exactly. No allocations after
// construction; safe to run on the audio thread.
class MusicSynth {
public:
    MusicSynth(Mood mood, uint32_t seed);
    ~MusicSynth();

    Mood mood() const { return m_mood; }
    // Interleaved stereo output (L, R), `frames` sample frames at dsp::kRate.
    void render(float* stereo, int frames);
    double seconds() const; // position in the piece

private:
    struct State;
    Mood m_mood;
    std::unique_ptr<State> m;
};

} // namespace plota::audio
