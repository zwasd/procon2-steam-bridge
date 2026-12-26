#include "switch2/protocol/motion_calibration.h"

#include "switch2/core/motion_tracker.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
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

// Holds the published example values.
std::vector<std::byte> Reply()
{
    auto reply = Bytes({0x02, 0x01, 0x01, 0x01, 0x10, 0x78, 0,    0,    0x40, 0,    0,
                        0,    0x40, 0x30, 1,    0,    0x3B, 0xE0, 0xD3, 0x41, 0xC6, 0x60,
                        0x6A, 0xBC, 0x4D, 0xD7, 0xA2, 0xBB, 0x71, 0x1E, 0xDD, 0x37});
    reply.resize(16 + 0x40, std::byte{0xFF});
    return reply;
}

TEST(MotionCalibrationTest, BuildsExactlyTheApprovedBytes)
{
    EXPECT_TRUE(std::ranges::equal(
        MakeReadRotationOffset(),
        Bytes({0x02, 0x91, 0x01, 0x01, 0, 0x08, 0, 0, 0, 0, 0, 0, 0x40, 0x30, 0x01, 0x00})));
}

TEST(MotionCalibrationTest, ParsesPublishedExample)
{
    const auto offset = ParseRotationOffsetReply(Reply());
    ASSERT_TRUE(offset.has_value());
    EXPECT_NEAR(offset->at(0), -0.0143, 0.0001);
    EXPECT_NEAR(offset->at(1), -0.0050, 0.0001);
    EXPECT_NEAR(offset->at(2), 0.0, 0.0001);
}

TEST(MotionCalibrationTest, RejectsUnusableReplies)
{
    EXPECT_FALSE(ParseRotationOffsetReply({}).has_value());

    auto otherAddress = Reply();
    otherAddress[12] = std::byte{0x80};
    EXPECT_FALSE(ParseRotationOffsetReply(otherAddress).has_value());

    auto blank = Reply(); // Blank memory is not a number.
    std::fill(blank.begin() + 16, blank.end(), std::byte{0xFF});
    EXPECT_FALSE(ParseRotationOffsetReply(blank).has_value());

    auto tooLarge = Reply();
    std::ranges::copy(Bytes({0, 0, 0x80, 0x3F}), tooLarge.begin() + 28); // 1.0
    EXPECT_FALSE(ParseRotationOffsetReply(tooLarge).has_value());
}

// Feeds samples 5 ms apart, with the given noise, and returns how far Y turned in the last second.
double DriftAfterFourSeconds(core::MotionTracker& tracker, std::int16_t reading, int noise)
{
    double start = 0.0;
    for (std::uint32_t i = 0; i < 800; ++i)
    {
        const int wobble = (static_cast<int>(i % 3) - 1) * noise;
        tracker.Add({.timestampMicroseconds = i * 5000,
                     .temperature = 1,
                     .acceleration = {0, 0, 4096},
                     .rotation = {0, static_cast<std::int16_t>(reading + wobble), 0}});
        if (i == 600)
        {
            start = std::asin(tracker.State().orientation.y);
        }
    }
    return std::abs(std::asin(tracker.State().orientation.y) - start) * 2.0 * 57.29578;
}

TEST(MotionTrackerTest, MeasuresTheOffsetWhileStill)
{
    core::MotionTracker tracker;
    tracker.SetRotationOffset({0.0, 0.01, 0.0}); // Wrong, as the stored value can be.
    EXPECT_LT(DriftAfterFourSeconds(tracker, -20, 3), 0.02);
}

TEST(MotionTrackerTest, DoesNotMistakeAHeldControllerForAStillOne)
{
    core::MotionTracker tracker;
    EXPECT_NEAR(DriftAfterFourSeconds(tracker, -20, 60), 1.22, 0.1);
}

TEST(MotionTrackerTest, DoesNotMistakeASteadyTurnForAnOffset)
{
    core::MotionTracker tracker;
    EXPECT_NEAR(DriftAfterFourSeconds(tracker, 164, 0), 10.0, 0.2);
}

TEST(MotionTrackerTest, OffsetStopsDrift)
{
    constexpr std::int16_t kStillReading = -20; // About -1.2 degrees per second.
    core::MotionTracker tracker;
    tracker.SetRotationOffset({0.0, kStillReading * 2000.0 / 32767.0 * 0.017453292, 0.0});
    for (std::uint32_t i = 0; i < 1000; ++i)
    {
        tracker.Add({.timestampMicroseconds = i * 5000,
                     .temperature = 1,
                     .acceleration = {0, 0, 4096},
                     .rotation = {0, kStillReading, 0}});
    }
    EXPECT_NEAR(tracker.State().orientation.y, 0.0, 1e-6);
    EXPECT_EQ(tracker.State().rotation, (std::array<std::int16_t, 3>{}));
}

} // namespace
} // namespace switch2::protocol
