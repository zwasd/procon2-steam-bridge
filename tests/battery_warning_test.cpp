#include "switch2/sessions/battery_warning.h"

#include <optional>

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

TEST(BatteryWarningTest, TurnsTheLevelIntoAPercentage)
{
    EXPECT_EQ(BatteryPercent({.level = 0}), 0U);
    EXPECT_EQ(BatteryPercent({.level = 1}), 11U);
    EXPECT_EQ(BatteryPercent({.level = 8}), 89U);
    EXPECT_EQ(BatteryPercent({.level = 9}), 100U);
}

TEST(BatteryWarningTest, IsLowOnlyWithoutExternalPower)
{
    EXPECT_TRUE(IsBatteryLow({.level = 1}));
    EXPECT_FALSE(IsBatteryLow({.level = 2}));
    EXPECT_FALSE(IsBatteryLow({.level = 1, .charging = true}));
    EXPECT_FALSE(IsBatteryLow({.level = 1, .externalPower = true}));
}

TEST(BatteryWarningTest, WarnsOnceWhenLowAndOnceWhenAlmostEmpty)
{
    BatteryWarning warning;
    EXPECT_FALSE(warning.Update(std::nullopt));
    EXPECT_FALSE(warning.Update({{.level = 2}}));
    EXPECT_TRUE(warning.Update({{.level = 1}}));
    EXPECT_FALSE(warning.Update({{.level = 1}}));
    EXPECT_TRUE(warning.Update({{.level = 0}}));
    EXPECT_FALSE(warning.Update({{.level = 0}}));
    EXPECT_FALSE(warning.Update({{.level = 1}}));
}

TEST(BatteryWarningTest, DoesNotRepeatForASmallChangeOrAReconnection)
{
    BatteryWarning warning;
    EXPECT_TRUE(warning.Update({{.level = 1}}));
    EXPECT_FALSE(warning.Update({{.level = 2}}));
    EXPECT_FALSE(warning.Update({{.level = 1}}));
    EXPECT_FALSE(warning.Update(std::nullopt));
    EXPECT_FALSE(warning.Update({{.level = 1}}));
}

TEST(BatteryWarningTest, WarnsAgainAfterCharging)
{
    BatteryWarning warning;
    EXPECT_TRUE(warning.Update({{.level = 1}}));
    EXPECT_FALSE(warning.Update({{.level = 1, .charging = true}}));
    EXPECT_TRUE(warning.Update({{.level = 1}}));
    EXPECT_FALSE(warning.Update({{.level = 3}}));
    EXPECT_TRUE(warning.Update({{.level = 1}}));
}

} // namespace
} // namespace switch2::sessions
