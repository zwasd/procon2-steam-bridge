#include "switch2/protocol/headset_audio.h"

#include "switch2/protocol/command.h"

#include <algorithm>
#include <cstddef>
#include <span>

namespace switch2::protocol
{
namespace
{

constexpr std::byte kZero{};
constexpr std::byte kBluetooth{0x01};
constexpr std::byte kAudioStream{0x17};
constexpr std::byte kAudioOutput{0x18};
// Stereo CELT, full band, one frame of 20 ms.
constexpr std::byte kPacketStart{0xFC};

HeadsetWrite MakeHalf(std::byte which, std::span<const std::byte> data)
{
    HeadsetWrite half{kZero, which, static_cast<std::byte>(data.size())};
    std::ranges::copy(data, half.begin() + 3);
    return half;
}

} // namespace

HeadsetOutputCommand MakeSetHeadsetOutput(bool on)
{
    return {kAudioOutput, kCommandRequest, kBluetooth, std::byte{0x04},          kZero,
            std::byte{1}, kZero,           kZero,      on ? std::byte{1} : kZero};
}

HeadsetModeCommand MakeSetStableHeadsetMode()
{
    return {kAudioOutput, kCommandRequest, kBluetooth, std::byte{0x03}, kZero,
            std::byte{1}, kZero,           kZero,      std::byte{0x07}};
}

HeadsetFormatCommand MakeSetHeadsetFormat()
{
    // 48000 as four bytes, two channels, and the packet size as two bytes.
    return {kAudioStream, kCommandRequest, kBluetooth,   std::byte{0x02}, kZero,
            std::byte{7}, kZero,           kZero,        std::byte{0x80}, std::byte{0xBB},
            kZero,        kZero,           std::byte{2}, std::byte{0xF0}, kZero};
}

// This and the next two functions are adapted from Pad2Link. See THIRD_PARTY_NOTICES.txt.
HeadsetPacket MakeSilentHeadsetPacket()
{
    return {kPacketStart, std::byte{0xFF}, std::byte{0xFE}};
}

bool IsHeadsetPacket(std::span<const std::byte> packet)
{
    return packet.size() == kHeadsetPacketSize && packet.front() == kPacketStart;
}

HeadsetWrites SplitHeadsetPacket(const HeadsetPacket& packet)
{
    const std::span<const std::byte> data(packet);
    return {.first = MakeHalf(std::byte{0x04}, data.first(kHeadsetPacketSize / 2)),
            .second = MakeHalf(std::byte{0x02}, data.last(kHeadsetPacketSize / 2))};
}

} // namespace switch2::protocol
