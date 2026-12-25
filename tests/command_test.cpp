#include "switch2/protocol/command.h"

#include "switch2/protocol/motion_calibration.h"

#include <algorithm>
#include <cstddef>
#include <expected>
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

TEST(CommandTest, BuildsExactlyTheApprovedBytes)
{
    const auto mask = MakeSetFeatureMask(0x07);
    const auto enable = MakeEnableFeatures(0x07);

    EXPECT_TRUE(std::ranges::equal(
        mask, Bytes({0x0C, 0x91, 0x01, 0x02, 0x00, 0x04, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00})));
    EXPECT_TRUE(std::ranges::equal(
        enable, Bytes({0x0C, 0x91, 0x01, 0x04, 0x00, 0x04, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00})));
}

TEST(CommandTest, SetsOnlyTheFourPlayerLights)
{
    const auto expected = [](unsigned lights) {
        return Bytes({0x09, 0x91, 0x01, 0x07, 0, 8, 0, 0, lights, 0, 0, 0, 0, 0, 0, 0});
    };
    EXPECT_TRUE(std::ranges::equal(MakeSetPlayerLights(0x01), expected(0x01)));
    EXPECT_TRUE(std::ranges::equal(MakeSetPlayerLights(0xFF), expected(0x0F)));
}

TEST(CommandTest, AcceptsPublishedReply)
{
    const auto reply = Bytes({0x0C, 0x01, 0x01, 0x02, 0x10, 0x78, 0x00, 0x00, 0, 0, 0, 0});

    EXPECT_TRUE(CheckReply(MakeSetFeatureMask(0x07), reply).has_value());
}

TEST(CommandTest, IgnoresRepliesToOtherCommands)
{
    const auto command = MakeSetFeatureMask(0x07);
    const auto unrelated = std::unexpected(ReplyError::Unrelated);

    EXPECT_EQ(CheckReply(command, Bytes({0x0C, 0x01, 0x01, 0x04, 0x10, 0x78, 0, 0})), unrelated);
    EXPECT_EQ(CheckReply(command, Bytes({0x0A, 0x01, 0x01, 0x02, 0x10, 0x78, 0, 0})), unrelated);
    EXPECT_EQ(CheckReply(command, command), unrelated);
    EXPECT_EQ(CheckReply(command, Bytes({0x0C, 0x01, 0x01, 0x02, 0x10, 0x78, 0})), unrelated);
    EXPECT_EQ(CheckReply(command, {}), unrelated);
}

TEST(CommandTest, IgnoresALateReplyToAnotherMemoryRead)
{
    const auto command = MakeReadRotationOffset();
    auto reply = Bytes({0x02, 0x01, 0x01, 0x01, 0x10, 0x78, 0, 0, 0x40, 0, 0, 0, 0xC0, 0x30, 1, 0});
    EXPECT_EQ(CheckReply(command, reply), std::unexpected(ReplyError::Unrelated));

    reply[12] = std::byte{0x40};
    EXPECT_TRUE(CheckReply(command, reply).has_value());
}

TEST(CommandTest, TreatsAnyOtherAcknowledgementAsRejection)
{
    EXPECT_EQ(CheckReply(MakeSetFeatureMask(0x07), Bytes({0x0C, 0x01, 0x01, 0x02, 0x10, 0, 0, 0})),
              std::unexpected(ReplyError::Rejected));
}

} // namespace
} // namespace switch2::protocol
