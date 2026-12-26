#include "switch2/protocol/stick_calibration.h"

#include "switch2/emulation/command_responder.h"
#include "switch2/emulation/stick_scaling.h"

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

using emulation::ScaleStick;

std::vector<std::byte> Bytes(std::initializer_list<unsigned> values)
{
    std::vector<std::byte> bytes;
    std::ranges::transform(values, std::back_inserter(bytes),
                           [](unsigned value) { return static_cast<std::byte>(value); });
    return bytes;
}

// A reply for the left stick, with the published example values.
std::vector<std::byte> LeftReply()
{
    auto reply = Bytes({0x02, 0x01, 0x01, 0x01, 0x10, 0x78, 0, 0, 0x40, 0, 0, 0, 0x80, 0x30, 1, 0});
    reply.resize(16 + 0x28);
    std::ranges::copy(Bytes({0xB3, 0x67, 0x83, 0x2E, 0x66, 0x5E, 0x3A, 0x06, 0x5F}),
                      std::back_inserter(reply));
    reply.resize(16 + 0x40, std::byte{0xFF});
    return reply;
}

constexpr StickCalibration kLeft{
    .x = {.centre = 0x7B3, .rangeAbove = 0x62E, .rangeBelow = 0x63A},
    .y = {.centre = 0x836, .rangeAbove = 0x5E6, .rangeBelow = 0x5F0},
};

TEST(StickCalibrationTest, BuildsExactlyTheApprovedBytes)
{
    EXPECT_TRUE(std::ranges::equal(
        MakeReadStickCalibration(Stick::Left),
        Bytes({0x02, 0x91, 0x01, 0x01, 0, 0x08, 0, 0, 0, 0, 0, 0, 0x80, 0x30, 0x01, 0x00})));
    EXPECT_TRUE(std::ranges::equal(
        MakeReadStickCalibration(Stick::Right),
        Bytes({0x02, 0x91, 0x01, 0x01, 0, 0x08, 0, 0, 0, 0, 0, 0, 0xC0, 0x30, 0x01, 0x00})));
}

TEST(StickCalibrationTest, ParsesPublishedExample)
{
    EXPECT_EQ(ParseStickCalibrationReply(Stick::Left, LeftReply()), kLeft);
}

TEST(StickCalibrationTest, RejectsUnusableReplies)
{
    EXPECT_FALSE(ParseStickCalibrationReply(Stick::Right, LeftReply()).has_value());
    EXPECT_FALSE(ParseStickCalibrationReply(Stick::Left, {}).has_value());

    auto shortReply = LeftReply();
    shortReply.pop_back();
    EXPECT_FALSE(ParseStickCalibrationReply(Stick::Left, shortReply).has_value());

    for (const std::byte filler : {std::byte{0x00}, std::byte{0xFF}})
    {
        auto blank = LeftReply();
        std::fill(blank.begin() + 16, blank.end(), filler);
        EXPECT_FALSE(ParseStickCalibrationReply(Stick::Left, blank).has_value());
    }
}

TEST(StickCalibrationTest, UnderstandsTheVirtualControllersOwnReply)
{
    emulation::CommandResponder responder;
    const auto reply = responder.Handle(MakeReadStickCalibration(Stick::Right));
    ASSERT_TRUE(reply.has_value());

    constexpr AxisCalibration kAxis{.centre = emulation::kStickCentre,
                                    .rangeAbove = emulation::kStickRange,
                                    .rangeBelow = emulation::kStickRange};
    EXPECT_EQ(ParseStickCalibrationReply(Stick::Right, *reply),
              (StickCalibration{.x = kAxis, .y = kAxis}));
}

TEST(StickScalingTest, MapsCentreAndEnds)
{
    const auto centre = ScaleStick({.x = 0x7B3, .y = 0x836}, kLeft);
    EXPECT_EQ(centre.x, 2048);
    EXPECT_EQ(centre.y, 2048);

    const auto corner = ScaleStick({.x = 0x7B3 + 0x62E, .y = 0x836 - 0x5F0}, kLeft);
    EXPECT_EQ(corner.x, 3548);
    EXPECT_EQ(corner.y, 548);
}

TEST(StickScalingTest, StaysWithinTwelveBits)
{
    constexpr AxisCalibration kNarrow{.centre = 2048, .rangeAbove = 700, .rangeBelow = 700};
    const auto scaled = ScaleStick({.x = 0, .y = 4095}, {.x = kNarrow, .y = kNarrow});
    EXPECT_EQ(scaled.x, 0);
    EXPECT_EQ(scaled.y, 4095);
}

TEST(StickScalingTest, LeavesAnEmptyCalibrationAlone)
{
    EXPECT_EQ(ScaleStick({.x = 123, .y = 456}, {}).x, 123);
}

} // namespace
} // namespace switch2::protocol
