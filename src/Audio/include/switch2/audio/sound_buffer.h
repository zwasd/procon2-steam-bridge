#pragma once

#include <array>
#include <cstddef>
#include <mutex>
#include <span>
#include <vector>

namespace switch2::audio
{

inline constexpr unsigned kSampleRate = 48000;
inline constexpr std::size_t kChannels = 2;
// One packet for the controller: 20 ms. A frame is one sample for each channel.
inline constexpr std::size_t kPacketFrames = kSampleRate / 50;
using PacketSamples = std::array<float, kPacketFrames * kChannels>;

// Holds captured sound until the next packet is due. One thread can write while another reads.
class SoundBuffer
{
  public:
    // Reading starts once this much is there (40 ms), because the sound arrives irregularly.
    static constexpr std::size_t kTargetFrames = 2 * kPacketFrames;
    // More than this (100 ms) is only delay, so the oldest sound is dropped.
    static constexpr std::size_t kMaximumFrames = 5 * kPacketFrames;

    // Left and right samples in turn.
    void Write(std::span<const float> samples);
    // The next 20 ms, or silence if there is not enough. The PC's sound clock and ours differ a
    // little, so this takes slightly more or less when the buffer fills up or runs low.
    [[nodiscard]] PacketSamples Read();

  private:
    std::mutex mutex_;
    std::vector<float> samples_;
    bool reading_{};
};

} // namespace switch2::audio
