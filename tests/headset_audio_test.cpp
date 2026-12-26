#include "switch2/protocol/headset_audio.h"

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <span>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::protocol
{
namespace
{

std::vector<std::byte> Bytes(std::initializer_list<unsigned> values)
{
    std::vector<std::byte> bytes;
    std::ranges::transform(values, std::back_inserter(bytes),
                           [](unsigned value) { return static_cast<std::byte>(value); });
    return bytes;
}

// Any other audio command could crash the controller.
TEST(HeadsetAudioTest, BuildsExactlyThePublishedCommands)
{
    EXPECT_TRUE(std::ranges::equal(MakeSetHeadsetOutput(true),
                                   Bytes({0x18, 0x91, 0x01, 0x04, 0, 1, 0, 0, 0x01})));
    EXPECT_TRUE(std::ranges::equal(MakeSetHeadsetOutput(false),
                                   Bytes({0x18, 0x91, 0x01, 0x04, 0, 1, 0, 0, 0x00})));
    EXPECT_TRUE(std::ranges::equal(MakeSetStableHeadsetMode(),
                                   Bytes({0x18, 0x91, 0x01, 0x03, 0, 1, 0, 0, 0x07})));
    EXPECT_TRUE(std::ranges::equal(
        MakeSetHeadsetFormat(),
        Bytes({0x17, 0x91, 0x01, 0x02, 0, 7, 0, 0, 0x80, 0xBB, 0, 0, 0x02, 0xF0, 0})));
}

TEST(HeadsetAudioTest, SplitsAPacketInTwo)
{
    auto packet = MakeSilentHeadsetPacket();
    packet[119] = std::byte{0x11};
    packet[120] = std::byte{0x22};
    packet[239] = std::byte{0x33};
    const auto [first, second] = SplitHeadsetPacket(packet);

    EXPECT_TRUE(
        std::ranges::equal(std::span(first).first(6), Bytes({0x00, 0x04, 0x78, 0xFC, 0xFF, 0xFE})));
    EXPECT_EQ(first.back(), std::byte{0x11});
    EXPECT_TRUE(std::ranges::equal(std::span(second).first(4), Bytes({0x00, 0x02, 0x78, 0x22})));
    EXPECT_EQ(second.back(), std::byte{0x33});
}

TEST(HeadsetAudioTest, AcceptsOnlyThePublishedKindOfPacket)
{
    auto packet = MakeSilentHeadsetPacket();
    EXPECT_TRUE(IsHeadsetPacket(packet));
    EXPECT_FALSE(IsHeadsetPacket(std::span(packet).first(239)));
    EXPECT_FALSE(IsHeadsetPacket({}));
    packet[0] = std::byte{0xF8}; // Mono.
    EXPECT_FALSE(IsHeadsetPacket(packet));
}

} // namespace
} // namespace switch2::protocol
