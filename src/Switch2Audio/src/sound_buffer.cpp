#include "switch2/audio/sound_buffer.h"

#include <algorithm>
#include <cstddef>

#include <mutex>
#include <span>
#include <vector>

namespace switch2::audio
{
namespace
{

// At most 0.2% faster or slower, which cannot be heard.
constexpr std::size_t kCorrectionFrames = 2;
// The fill level moves this much by itself, because sound is written about 10 ms at a time.
constexpr std::size_t kToleranceFrames = kPacketFrames / 2;

std::ptrdiff_t SamplesOf(std::size_t frames)
{
    return static_cast<std::ptrdiff_t>(frames * kChannels);
}

// Stretches or shortens the first `count` frames to one packet. Needs one frame more than `count`.
PacketSamples Resample(std::span<const float> samples, std::size_t count)
{
    PacketSamples packet{};
    for (std::size_t frame = 0; frame < kPacketFrames; ++frame)
    {
        const std::size_t position = frame * count;
        const std::size_t before = position / kPacketFrames;
        const float share =
            static_cast<float>(position % kPacketFrames) / static_cast<float>(kPacketFrames);
        for (std::size_t channel = 0; channel < kChannels; ++channel)
        {
            const float first = samples[(before * kChannels) + channel];
            const float second = samples[((before + 1) * kChannels) + channel];
            packet[(frame * kChannels) + channel] = first + ((second - first) * share);
        }
    }
    return packet;
}

// The sound ended or was interrupted, so fade out what is left. An abrupt end would click.
PacketSamples FadeOut(std::span<const float> samples)
{
    PacketSamples packet{};
    const std::size_t frames = std::min(samples.size() / kChannels, kPacketFrames);
    for (std::size_t i = 0; i < frames * kChannels; ++i)
    {
        const std::size_t left = frames - (i / kChannels);
        packet[i] = samples[i] * static_cast<float>(left) / static_cast<float>(frames);
    }
    return packet;
}

} // namespace

void SoundBuffer::Write(std::span<const float> samples)
{
    const std::scoped_lock lock(mutex_);
    // Only whole frames, or left and right would change places.
    samples_.append_range(samples.first(samples.size() - (samples.size() % kChannels)));
    if (const std::size_t frames = samples_.size() / kChannels; frames > kMaximumFrames)
    {
        samples_.erase(samples_.begin(), samples_.begin() + SamplesOf(frames - kTargetFrames));
    }
}

PacketSamples SoundBuffer::Read()
{
    const std::scoped_lock lock(mutex_);
    const std::size_t frames = samples_.size() / kChannels;
    if (!reading_ && frames < kTargetFrames)
    {
        return {};
    }
    reading_ = true;
    std::size_t count = kPacketFrames;
    if (frames > kTargetFrames + kToleranceFrames)
    {
        count += kCorrectionFrames;
    }
    else if (frames < kTargetFrames - kToleranceFrames)
    {
        count -= kCorrectionFrames;
    }
    if (frames <= count)
    {
        const auto rest = FadeOut(samples_);
        samples_.clear();
        reading_ = false;
        return rest;
    }
    const auto packet = Resample(samples_, count);
    samples_.erase(samples_.begin(), samples_.begin() + SamplesOf(count));
    return packet;
}

} // namespace switch2::audio
