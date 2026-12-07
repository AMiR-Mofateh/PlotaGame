#pragma once

#include "Sound.h"

#include <vector>

namespace plota::audio {

// Renders a sound effect: mono float samples at dsp::kRate, peak-normalised to the
// effect's own loudness target, starting and ending at silence (no clicks).
std::vector<float> renderEffect(Sfx effect);

// Random pitch spread (fraction, e.g. 0.04 = +/-4 %) so repeated sounds do not grate.
float effectVariation(Sfx effect);

// Triggers of the same effect closer together than this are merged.
int effectMinIntervalMs(Sfx effect);

} // namespace plota::audio
