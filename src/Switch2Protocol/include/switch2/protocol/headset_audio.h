#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <span>

namespace switch2::protocol
{

// Sound for the headphone jack of a Pro Controller 2 over Bluetooth, as published by Pad2Link and
// switch2-pico: stereo Opus at 48 kHz, one packet of exactly 240 bytes every 20 ms. Send only the
// commands below. Published: other audio commands without the right data crash the controller.
using HeadsetOutputCommand = std::array<std::byte, 9>;
using HeadsetModeCommand = std::array<std::byte, 9>;
using HeadsetFormatCommand = std::array<std::byte, 15>;

[[nodiscard]] HeadsetOutputCommand MakeSetHeadsetOutput(bool on);
// The mode that a console uses by default. It buffers more sound, so it tolerates delays better.
[[nodiscard]] HeadsetModeCommand MakeSetStableHeadsetMode();
[[nodiscard]] HeadsetFormatCommand MakeSetHeadsetFormat();

inline constexpr std::size_t kHeadsetPacketSize = 240;
inline constexpr std::size_t kHeadsetWriteSize = 3 + (kHeadsetPacketSize / 2);
using HeadsetPacket = std::array<std::byte, kHeadsetPacketSize>;
using HeadsetWrite = std::array<std::byte, kHeadsetWriteSize>;

inline constexpr std::chrono::milliseconds kHeadsetPacketTime{20};
// Between the two halves of a packet.
inline constexpr std::chrono::milliseconds kHeadsetSecondHalfDelay{5};
// Published: the controller needs some silence before any sound.
inline constexpr std::size_t kFirstSilentHeadsetPackets = 8;
// Published: it holds up to 155 ms of sound, which must end before its output is turned off.
inline constexpr std::size_t kLastSilentHeadsetPackets = 15;

[[nodiscard]] HeadsetPacket MakeSilentHeadsetPacket();
// Whether it starts as the only kind of packet that the controller is known to play.
[[nodiscard]] bool IsHeadsetPacket(std::span<const std::byte> packet);

// A packet is written in two halves, the second one after kHeadsetSecondHalfDelay.
struct HeadsetWrites
{
    HeadsetWrite first{};
    HeadsetWrite second{};
};
[[nodiscard]] HeadsetWrites SplitHeadsetPacket(const HeadsetPacket& packet);

} // namespace switch2::protocol
