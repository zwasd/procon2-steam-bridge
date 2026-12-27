#include "switch2/core/motion_tracker.h"
#include "switch2/emulation/descriptors.h"
#include "switch2/emulation/motion_packet.h"
#include "switch2/emulation/virtual_controller.h"
#include "switch2/protocol/input_report.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

using core::MotionState;
using core::MotionTracker;
using Axes = std::array<double, 3>;

constexpr double kRawPerRadian = 32767.0 / 2000.0 * 180.0 / std::numbers::pi;

unsigned At(std::span<const std::byte> bytes, std::size_t offset)
{
    return std::to_integer<unsigned>(bytes[offset]);
}

// Reads packets the way SDL's Switch 2 driver does, including its rounding. Turning speeds are
// converted back to the controller's own axes. Adapted from SDL; see THIRD_PARTY_NOTICES.txt.
class SdlReader
{
  public:
    struct Reading
    {
        std::uint32_t sample{};
        std::uint32_t elapsed{};
        Axes radiansPerSecond{};
        Axes acceleration{};
    };

    Reading Read(std::span<const std::byte> packet)
    {
        Reading reading;
        reading.sample = At(packet, 0) | ((At(packet, 1) & 0xFU) << 8U);
        reading.elapsed = (At(packet, 1) >> 4U) | (At(packet, 2) << 4U);

        const std::size_t index = At(packet, 4) & 3U;
        std::array<double, 4> q{};
        q.at((index + 1) % 4) = 1.0;
        q.at((index + 2) % 4) = Fraction((At(packet, 5) >> 1U) | (At(packet, 6) << 7U) |
                                         (At(packet, 7) << 15U) | ((At(packet, 8) & 3U) << 23U));
        q.at((index + 3) % 4) = Fraction(At(packet, 9) | (At(packet, 10) << 8U) |
                                         (At(packet, 11) << 16U) | ((At(packet, 12) & 1U) << 24U));
        q.at(index) = Fraction((At(packet, 12) >> 7U) | (At(packet, 13) << 1U) |
                               (At(packet, 14) << 9U) | (At(packet, 15) << 17U));
        const double sign = q[0] < 0 ? -1.0 : 1.0;
        const double length = std::hypot(std::hypot(q[0], q[1]), std::hypot(q[2], q[3]));
        for (double& value : q)
        {
            value *= sign / length;
        }

        const auto& p = previous_;
        const std::array d{
            (q[0] * p[0]) + (q[1] * p[1]) + (q[2] * p[2]) + (q[3] * p[3]),
            (q[1] * p[0]) - (q[0] * p[1]) - (q[2] * p[3]) + (q[3] * p[2]),
            (q[2] * p[0]) - (q[0] * p[2]) + (q[1] * p[3]) - (q[3] * p[1]),
            (q[3] * p[0]) - (q[0] * p[3]) - (q[1] * p[2]) + (q[2] * p[1]),
        };
        previous_ = q;

        const double x = std::atan2(2 * ((d[0] * d[3]) + (d[1] * d[2])),
                                    1 - (2 * ((d[2] * d[2]) + (d[3] * d[3]))));
        const double z = -std::atan2(2 * ((d[0] * d[1]) + (d[2] * d[3])),
                                     1 - (2 * ((d[1] * d[1]) + (d[2] * d[2]))));
        const double y = -std::asin(2 * ((d[0] * d[2]) - (d[1] * d[3])));
        const std::uint32_t perSecond = 800 / reading.elapsed; // SDL drops the fraction here.
        reading.radiansPerSecond = {x * perSecond, y * perSecond, z * perSecond};
        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            const std::size_t start = 0x10 + (axis * 4);
            const std::uint32_t raw = At(packet, start) | (At(packet, start + 1) << 8U) |
                                      (At(packet, start + 2) << 16U) |
                                      (At(packet, start + 3) << 24U);
            reading.acceleration.at(axis) = static_cast<std::int32_t>(raw) * 8.0 / 0x7FFFFFFF;
        }
        return reading;
    }

  private:
    static double Fraction(std::uint32_t value)
    {
        return (static_cast<double>(value) / 0x1FFFFFF * 2.0) - 1.0;
    }

    std::array<double, 4> previous_{};
};

protocol::MotionSample Sample(std::uint32_t microseconds, const Axes& radiansPerSecond)
{
    protocol::MotionSample sample{
        .timestampMicroseconds = microseconds, .temperature = 1, .acceleration = {0, 0, 4096}};
    for (std::size_t axis = 0; axis < 3; ++axis)
    {
        sample.rotation.at(axis) =
            static_cast<std::int16_t>(std::lround(radiansPerSecond.at(axis) * kRawPerRadian));
    }
    return sample;
}

class TurningTest : public testing::TestWithParam<Axes>
{
};

// Turns far enough that each part of the orientation is the largest at some point.
TEST_P(TurningTest, SdlReadsTheSameTurningSpeed)
{
    MotionTracker tracker;
    SdlReader reader;
    tracker.Add(Sample(0, GetParam()));
    static_cast<void>(reader.Read(MakeMotionPacket(tracker.State(), 1)));

    for (std::uint32_t step = 1; step <= 1000; ++step)
    {
        tracker.Add(Sample(step * 5000, GetParam()));
        const auto reading = reader.Read(MakeMotionPacket(tracker.State(), 4));

        ASSERT_EQ(reading.elapsed, 4U);
        ASSERT_EQ(reading.sample, (step * 4) & 0xFFFU);
        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            ASSERT_NEAR(reading.radiansPerSecond.at(axis), GetParam().at(axis), 0.03)
                << "axis " << axis << ", step " << step;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(EachAxis, TurningTest,
                         testing::Values(Axes{0, 0, 0}, Axes{2, 0, 0}, Axes{-2, 0, 0},
                                         Axes{0, 2, 0}, Axes{0, -2, 0}, Axes{0, 0, 2},
                                         Axes{0, 0, -2}, Axes{1.5, -1, 0.5}));

// Around a single axis, the order in which turns are combined makes no difference. Here it does.
TEST(TurningSequenceTest, SdlReadsTheSameSpeedWhenTheAxisChanges)
{
    MotionTracker tracker;
    SdlReader reader;
    std::uint32_t time = 0;
    tracker.Add(Sample(time, {}));
    static_cast<void>(reader.Read(MakeMotionPacket(tracker.State(), 1)));

    Axes previous{};
    for (const Axes& speed : {Axes{2, 0, 0}, Axes{0, 2, 0}, Axes{0, 0, 2}, Axes{-1, 1, 0.5}})
    {
        for (int step = 0; step < 150; ++step)
        {
            time += 5000;
            tracker.Add(Sample(time, speed));
            const auto reading = reader.Read(MakeMotionPacket(tracker.State(), 4));
            for (std::size_t axis = 0; axis < 3; ++axis)
            {
                // The tracker uses the average of the last two samples.
                ASSERT_NEAR(reading.radiansPerSecond.at(axis),
                            (previous.at(axis) + speed.at(axis)) / 2.0, 0.03)
                    << "axis " << axis << ", step " << step;
            }
            previous = speed;
        }
    }
}

TEST(MotionPacketTest, KeepsAcceleration)
{
    SdlReader reader;
    const auto packet =
        MakeMotionPacket({.isPresent = true, .acceleration = {-4096, 2048, 4096}}, 1);
    const auto reading = reader.Read(packet);

    ASSERT_EQ(packet.size(), kMotionPacketSize);
    EXPECT_NEAR(reading.acceleration[0], -1.0, 0.001);
    EXPECT_NEAR(reading.acceleration[1], 0.5, 0.001);
    EXPECT_NEAR(reading.acceleration[2], 1.0, 0.001);
}

// SDL divides by this value.
TEST(MotionPacketTest, NeverSendsAZeroTimeStep)
{
    SdlReader reader;
    EXPECT_EQ(reader.Read(MakeMotionPacket({}, 0)).elapsed, 1U);
    EXPECT_EQ(reader.Read(MakeMotionPacket({}, 4096)).elapsed, 4095U);
    EXPECT_EQ(reader.Read(MakeMotionPacket({}, 0xFFFFFFFF)).elapsed, 4095U);
}

TEST(MotionTrackerTest, IgnoresAbsentSamples)
{
    MotionTracker tracker;
    tracker.Add({});
    EXPECT_FALSE(tracker.State().isPresent);
}

TEST(MotionTrackerTest, CarriesOnWhenTheClockWraps)
{
    MotionTracker tracker;
    tracker.Add(Sample(0xFFFFFFFF - 1249, {}));
    tracker.Add(Sample(1250, {}));
    EXPECT_EQ(tracker.State().ticks, 2U);
}

TEST(MotionTrackerTest, KeepsPartsOfATick)
{
    MotionTracker tracker;
    for (std::uint32_t i = 0; i <= 5; ++i)
    {
        tracker.Add(Sample(i * 1000, {}));
    }
    EXPECT_EQ(tracker.State().ticks, 4U);
}

TEST(MotionTrackerTest, DoesNotGuessTheTurnAcrossAGapOrRestart)
{
    MotionTracker tracker;
    tracker.Add(Sample(0, {5, 0, 0}));
    tracker.Add(Sample(500'000, {5, 0, 0}));
    EXPECT_EQ(tracker.State().orientation.w, 1.0);
    EXPECT_EQ(tracker.State().ticks, 400U);

    tracker.Restart();
    tracker.Add(Sample(510'000, {5, 0, 0}));
    EXPECT_EQ(tracker.State().orientation.w, 1.0);
    EXPECT_EQ(tracker.State().ticks, 400U);
}

class VirtualMotionTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        Send({0x0C, 0x91, 0, 0x02, 0, 4, 0, 0, 0x27, 0, 0, 0});
        Send({0x03, 0x91, 0, 0x0D, 0, 8, 0, 0, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF});
        SetTicks(100);
    }

    void EnableFeatures(unsigned features)
    {
        Send({0x0C, 0x91, 0, 0x04, 0, 4, 0, 0, features, 0, 0, 0});
    }

    void SetTicks(std::uint32_t ticks)
    {
        controller_.SetState({.input = {}, .motion = {.isPresent = true, .ticks = ticks}});
    }

    // The motion length, and the time step if there is motion.
    std::pair<unsigned, unsigned> Next()
    {
        const auto report = controller_.NextInputReport();
        if (!report || report->size() != 64)
        {
            return {999, 999};
        }
        const unsigned length = At(*report, 15);
        return {length, length == 0 ? 0 : (At(*report, 17) >> 4U) | (At(*report, 18) << 4U)};
    }

  private:
    void Send(std::initializer_list<unsigned> values)
    {
        std::vector<std::byte> bytes;
        std::ranges::transform(values, std::back_inserter(bytes),
                               [](unsigned value) { return static_cast<std::byte>(value); });
        ASSERT_TRUE(controller_.HandleOut(kCommandEndpoint, bytes));
    }

    VirtualController controller_;
};

TEST_F(VirtualMotionTest, SendsEachSampleOnce)
{
    EnableFeatures(0x27);
    EXPECT_EQ(Next(), std::pair(30U, 1U));
    EXPECT_EQ(Next(), std::pair(0U, 0U));
    SetTicks(106);
    EXPECT_EQ(Next(), std::pair(30U, 6U));
}

TEST_F(VirtualMotionTest, HostCanTurnMotionOff)
{
    EXPECT_EQ(Next().first, 0U);
    EnableFeatures(0x27);
    EXPECT_EQ(Next().first, 30U);
    EnableFeatures(0x23);
    SetTicks(200);
    EXPECT_EQ(Next().first, 0U);
}

} // namespace
} // namespace switch2::emulation
