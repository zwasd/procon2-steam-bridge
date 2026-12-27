#pragma once

#include "switch2/audio/sound_buffer.h"

namespace switch2::audio
{

inline constexpr unsigned kMaximumVolume = 10;
// Quiet, because the PC's sound can be loud and headphones are close to the ears.
inline constexpr unsigned kDefaultVolume = 4;

// Each step is 4 dB. Zero is silent, and the maximum leaves the sound as it is.
[[nodiscard]] float VolumeToGain(unsigned volume);

// Goes smoothly from one gain to the other, because a sudden change would click. Also keeps every
// sample within the range that the encoder accepts.
void ApplyGain(PacketSamples& samples, float from, float to);

} // namespace switch2::audio
