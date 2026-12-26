#include "switch2/protocol/controller_data.h"

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <iterator>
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

TEST(ControllerDataTest, BuildsOnlyReads)
{
    EXPECT_TRUE(std::ranges::equal(
        MakeReadHostMemory(6),
        Bytes({0x02, 0x91, 0x01, 0x01, 0, 8, 0, 0, 0, 0, 0, 0, 0x40, 0xC0, 0x1F, 0})));
    EXPECT_TRUE(
        std::ranges::equal(MakeReadFirmware(), Bytes({0x10, 0x91, 0x01, 0x01, 0, 0, 0, 0})));
    for (std::size_t i = 0; i < kHostMemoryAddresses.size(); ++i)
    {
        const auto command = MakeReadHostMemory(i);
        EXPECT_EQ(command[0], std::byte{0x02});
        EXPECT_EQ(command[3], std::byte{0x01}); // Read. Writing and erasing are 2, 3 and 5.
    }
}

TEST(ControllerDataTest, KeepsTheBlockThatWasAskedFor)
{
    auto reply = Bytes({0x02, 0x01, 0x01, 0x01, 0x10, 0x78, 0, 0, 0x40, 0, 0, 0, 0x40, 0x30, 1, 0});
    reply.resize(16 + kMemoryBlockSize, std::byte{0xAB});

    const auto block = ParseHostMemoryReply(1, reply);
    ASSERT_TRUE(block.has_value());
    EXPECT_EQ(block->back(), std::byte{0xAB});

    EXPECT_FALSE(ParseHostMemoryReply(2, reply).has_value());
    reply.pop_back();
    EXPECT_FALSE(ParseHostMemoryReply(1, reply).has_value());
}

TEST(ControllerDataTest, LimitsTheFirmwareReply)
{
    auto reply = Bytes({0x10, 0x01, 0x01, 0x01, 0x10, 0x78, 0, 0});
    EXPECT_FALSE(ParseFirmwareReply(reply).has_value());
    EXPECT_FALSE(ParseFirmwareReply({}).has_value());

    reply.resize(20, std::byte{3});
    EXPECT_EQ(ParseFirmwareReply(reply), std::vector(12, std::byte{3}));

    reply.resize(41);
    EXPECT_FALSE(ParseFirmwareReply(reply).has_value());
}

TEST(ControllerDataTest, WritesTheFirmwareVersion)
{
    EXPECT_EQ(FormatFirmwareVersion(Bytes({2, 1, 4, 2, 12})), "2.1.4");
    EXPECT_FALSE(FormatFirmwareVersion(Bytes({2, 1})).has_value());
}

} // namespace
} // namespace switch2::protocol
