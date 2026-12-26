#include "switch2/protocol/input_report.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include <gtest/gtest.h>

namespace switch2::protocol
{
namespace
{

using Report = std::array<std::byte, 63>;

TEST(InputReportTest, ReadsEveryField)
{
    Report data{};
    data[0] = std::byte{0x04};
    data[1] = std::byte{0x03};
    data[2] = std::byte{0x02};
    data[3] = std::byte{0x01};
    data[10] = std::byte{0x23};
    data[11] = std::byte{0x61};
    data[12] = std::byte{0x45};
    data[13] = std::byte{0xBC};
    data[14] = std::byte{0xFA};
    data[15] = std::byte{0xDE};
    data[31] = std::byte{0xEC};
    data[32] = std::byte{0x0D};

    const auto report = ParseCommonInputReport(data);

    ASSERT_TRUE(report.has_value());
    EXPECT_EQ(report->timestampMilliseconds, 0x01020304U);
    EXPECT_EQ(report->buttons, 0U);
    EXPECT_EQ(report->leftStick.x, 0x123U);
    EXPECT_EQ(report->leftStick.y, 0x456U);
    EXPECT_EQ(report->rightStick.x, 0xABCU);
    EXPECT_EQ(report->rightStick.y, 0xDEFU);
    EXPECT_EQ(report->batteryMillivolts, 3564U);
}

TEST(InputReportTest, ReadsThePowerState)
{
    // The start of a report from a real controller on battery.
    Report data{std::byte{0x01}, std::byte{0x20}};
    data[5] = std::byte{0xD6};
    auto power = ParsePowerState(data);
    ASSERT_TRUE(power.has_value());
    EXPECT_EQ(power->level, 8U);
    EXPECT_FALSE(power->charging);
    EXPECT_FALSE(power->externalPower);

    data[1] = std::byte{0x07};
    power = ParsePowerState(data);
    ASSERT_TRUE(power.has_value());
    EXPECT_EQ(power->level, 1U);
    EXPECT_TRUE(power->charging);
    EXPECT_TRUE(power->externalPower);
}

TEST(InputReportTest, RefusesAnUnusablePowerState)
{
    Report data{std::byte{0x01}, std::byte{0x20}};
    EXPECT_FALSE(ParsePowerState(data).has_value()); // No stick positions.
    data[5] = std::byte{0xD6};
    EXPECT_FALSE(ParsePowerState(std::span(data).first(10)).has_value());
    data[1] = std::byte{0x28}; // Level 10.
    EXPECT_FALSE(ParsePowerState(data).has_value());
}

TEST(InputReportTest, ReadsMotion)
{
    Report data{};
    data[42] = std::byte{0x10};
    data[46] = std::byte{0x20};
    data[48] = std::byte{0xFF}; // Acceleration X = -1.
    data[49] = std::byte{0xFF};
    data[50] = std::byte{0x02};
    data[53] = std::byte{0x10};
    data[54] = std::byte{0x04};
    data[56] = std::byte{0x05};
    data[59] = std::byte{0x80};

    const auto report = ParseCommonInputReport(data);

    ASSERT_TRUE(report.has_value());
    EXPECT_TRUE(report->motion.IsPresent());
    EXPECT_EQ(report->motion.timestampMicroseconds, 0x10U);
    EXPECT_EQ(report->motion.temperature, 0x20);
    EXPECT_EQ(report->motion.acceleration, (std::array<std::int16_t, 3>{-1, 2, 4096}));
    EXPECT_EQ(report->motion.rotation, (std::array<std::int16_t, 3>{4, 5, -32768}));
}

TEST(InputReportTest, KnowsWhenMotionIsOff)
{
    const auto report = ParseCommonInputReport(Report{});

    ASSERT_TRUE(report.has_value());
    EXPECT_FALSE(report->motion.IsPresent());
}

TEST(InputReportTest, RejectsShortReports)
{
    const Report data{};

    EXPECT_FALSE(ParseCommonInputReport({}).has_value());
    EXPECT_FALSE(ParseCommonInputReport(std::span(data).first(62)).has_value());
}

struct ButtonCase
{
    std::size_t offset;
    std::uint8_t mask;
    Button button;
};

class ButtonTest : public testing::TestWithParam<ButtonCase>
{
};

TEST_P(ButtonTest, IsReadFromItsOwnBit)
{
    Report data{};
    data.at(GetParam().offset) = std::byte{GetParam().mask};

    const auto report = ParseCommonInputReport(data);

    ASSERT_TRUE(report.has_value());
    EXPECT_TRUE(report->IsPressed(GetParam().button));
    EXPECT_EQ(report->buttons, std::to_underlying(GetParam().button));
    EXPECT_NE(ToString(GetParam().button), "unknown");
}

INSTANTIATE_TEST_SUITE_P(
    PublishedLayout, ButtonTest,
    testing::Values(ButtonCase{4, 0x01, Button::Y}, ButtonCase{4, 0x02, Button::X},
                    ButtonCase{4, 0x04, Button::B}, ButtonCase{4, 0x08, Button::A},
                    ButtonCase{4, 0x10, Button::SrRight}, ButtonCase{4, 0x20, Button::SlRight},
                    ButtonCase{4, 0x40, Button::R}, ButtonCase{4, 0x80, Button::Zr},
                    ButtonCase{5, 0x01, Button::Minus}, ButtonCase{5, 0x02, Button::Plus},
                    ButtonCase{5, 0x04, Button::RightStick}, ButtonCase{5, 0x08, Button::LeftStick},
                    ButtonCase{5, 0x10, Button::Home}, ButtonCase{5, 0x20, Button::Capture},
                    ButtonCase{5, 0x40, Button::C}, ButtonCase{6, 0x01, Button::Down},
                    ButtonCase{6, 0x02, Button::Up}, ButtonCase{6, 0x04, Button::Right},
                    ButtonCase{6, 0x08, Button::Left}, ButtonCase{6, 0x10, Button::SrLeft},
                    ButtonCase{6, 0x20, Button::SlLeft}, ButtonCase{6, 0x40, Button::L},
                    ButtonCase{6, 0x80, Button::Zl}, ButtonCase{7, 0x01, Button::Gr},
                    ButtonCase{7, 0x02, Button::Gl}, ButtonCase{7, 0x10, Button::Headset}));

} // namespace
} // namespace switch2::protocol
