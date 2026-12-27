#include "switch2/audio/volume.h"

#include "switch2/audio/sound_buffer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace switch2::audio
{

float VolumeToGain(unsigned volume)
{
    constexpr float kDecibelsPerStep = 4.0F;
    if (volume == 0)
    {
        return 0.0F;
    }
    const auto steps = static_cast<float>(kMaximumVolume - std::min(volume, kMaximumVolume));
    return std::pow(10.0F, -steps * kDecibelsPerStep / 20.0F);
}

void ApplyGain(PacketSamples& samples, float from, float to)
{
    for (std::size_t i = 0; i < samples.size(); ++i)
    {
        const std::size_t frame = (i / kChannels) + 1;
        const float share = static_cast<float>(frame) / static_cast<float>(kPacketFrames);
        const float value = samples[i] * (from + ((to - from) * share));
        samples[i] = std::isfinite(value) ? std::clamp(value, -1.0F, 1.0F) : 0.0F;
    }
}

} // namespace switch2::audio
