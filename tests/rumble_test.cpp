#include "switch2/protocol/rumble.h"

#include "switch2/core/latest_rumble.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::protocol
{
namespace
{

using namespace std::chrono_literals;

RumbleReport Expected(std::initializer_list<unsigned> motor)
{
    RumbleReport report{};
    std::size_t i = 1;
    for (const unsigned value : motor)
    {
        report.at(i) = static_cast<std::byte>(value);
        report.at(i + 16) = static_cast<std::byte>(value);
        ++i;
    }
    return report;
}

// What SDL sends over USB: the same bytes after a different first one, and longer.
std::vector<std::byte> UsbReport(std::uint8_t sequence, const Rumble& rumble)
{
    const auto bluetooth = MakeRumbleReport(sequence, rumble);
    std::vector<std::byte> report(bluetooth.begin(), bluetooth.end());
    report.resize(64);
    report.front() = std::byte{0x02};
    return report;
}

TEST(RumbleTest, BuildsExactlyTheApprovedBytes)
{
    EXPECT_EQ(MakeRumbleReport(0, MakeRumble(2899)),
              Expected({0x50, 0x87, 0xB5, 0x20, 0x51, 0x0B}));
    EXPECT_EQ(MakeRumbleReport(0, MakeRumble(0)), Expected({0x50, 0x87, 0x01, 0x20, 0x11, 0x00}));
}

TEST(RumbleTest, SequenceRepeatsAfterSixteen)
{
    const Rumble rumble = MakeRumble(0);
    EXPECT_EQ(MakeRumbleReport(15, rumble), Expected({0x5F, 0x87, 0x01, 0x20, 0x11, 0x00}));
    EXPECT_EQ(MakeRumbleReport(16, rumble), MakeRumbleReport(0, rumble));
}

TEST(RumbleTest, LimitsTheStrength)
{
    EXPECT_EQ(MakeRumbleReport(0, MakeRumble(29000)),
              Expected({0x50, 0x87, 0x15, 0x27, 0x51, 0x71}));
    EXPECT_EQ(MakeRumble(65535), MakeRumble(29000));
}

TEST(RumbleTest, OnlyZeroAmplitudeIsSilent)
{
    EXPECT_TRUE(IsSilent(MakeRumble(0)));
    EXPECT_FALSE(IsSilent(MakeRumble(64)));
    EXPECT_FALSE(IsSilent({.left = MakeRumble(0).left, .right = MakeRumble(64).right}));
}

TEST(UsbRumbleTest, KeepsEachMotorsValues)
{
    const Rumble rumble{.left = MakeRumble(2899).left, .right = MakeRumble(20000).right};
    EXPECT_EQ(ParseUsbRumbleReport(UsbReport(7, rumble)), rumble);
}

TEST(UsbRumbleTest, LimitsTheStrengthButKeepsTheFrequencies)
{
    // Every bit set in all three entries: the highest amplitudes and frequencies that fit.
    Rumble loudest;
    loudest.left.fill(std::byte{0xFF});
    loudest.left.front() = std::byte{0x70};
    loudest.right = loudest.left;

    const auto parsed = ParseUsbRumbleReport(UsbReport(0, loudest));

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(MakeRumbleReport(0, *parsed),
              Expected({0x70, 0xFF, 0x17, 0xF7, 0x7F, 0x71, 0xFF, 0x17, 0xF7, 0x7F, 0x71, 0xFF,
                        0x17, 0xF7, 0x7F, 0x71}));
}

TEST(UsbRumbleTest, KeepsAllThreeEntries)
{
    // Only the last entry of one motor vibrates.
    Rumble rumble = MakeRumble(0);
    rumble.right.front() = std::byte{0x70};
    const auto weak = MakeRumble(2899).right;
    std::ranges::copy(std::span(weak).subspan(1, 5), rumble.right.begin() + 11);

    EXPECT_EQ(ParseUsbRumbleReport(UsbReport(3, rumble)), rumble);
    EXPECT_FALSE(IsSilent(rumble));
}

TEST(UsbRumbleTest, RefusesUnknownForms)
{
    const auto good = UsbReport(0, MakeRumble(2899));
    ASSERT_TRUE(ParseUsbRumbleReport(good).has_value());

    EXPECT_FALSE(ParseUsbRumbleReport({}).has_value());
    EXPECT_FALSE(ParseUsbRumbleReport(std::span(good).first(63)).has_value());
    for (const std::size_t changed : {0, 1, 17})
    {
        auto bad = good;
        bad.at(changed) = std::byte{0x99};
        EXPECT_FALSE(ParseUsbRumbleReport(bad).has_value()) << changed;
    }
}

TEST(LatestRumbleTest, EndsWhenTheHostGoesQuiet)
{
    constexpr core::LatestRumble::Clock::time_point kStart{10s};
    core::LatestRumble latest;
    EXPECT_TRUE(IsSilent(latest.Get(kStart)));

    latest.Set(MakeRumble(2899), kStart);
    EXPECT_EQ(latest.Get(kStart + 250ms), MakeRumble(2899));
    EXPECT_TRUE(IsSilent(latest.Get(kStart + 251ms)));

    latest.Clear();
    EXPECT_TRUE(IsSilent(latest.Get(kStart)));
}

TEST(RumbleSequenceTest, RepeatsTheStopThenFallsQuiet)
{
    core::RumbleSequence sequence;
    const auto countStops = [&sequence] {
        int stops = 0;
        while (stops < 100 && sequence.Next(MakeRumble(0)))
        {
            ++stops;
        }
        return stops;
    };
    EXPECT_EQ(countStops(), 5); // A new connection.
    EXPECT_EQ(sequence.Next(MakeRumble(2899)), MakeRumbleReport(5, MakeRumble(2899)));
    EXPECT_EQ(sequence.Next(MakeRumble(2899)), MakeRumbleReport(6, MakeRumble(2899)));
    EXPECT_EQ(countStops(), 5);
}

} // namespace
} // namespace switch2::protocol
