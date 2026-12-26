#include "demo_input.h"

#include <chrono>

#include <gtest/gtest.h>

namespace switch2::cli
{
namespace
{

using namespace std::chrono_literals;

TEST(DemoInputTest, PressesAndReleasesOneButtonAfterAnother)
{
    const auto first = DemoState(0ms).input.buttons;
    const auto second = DemoState(500ms).input.buttons;
    EXPECT_NE(first, 0U);
    EXPECT_EQ(DemoState(300ms).input.buttons, 0U);
    EXPECT_NE(second, 0U);
    EXPECT_NE(first, second);
}

TEST(DemoInputTest, MovesTheSticks)
{
    EXPECT_NE(DemoState(0ms).input.leftStick.x, DemoState(2000ms).input.leftStick.x);
    EXPECT_NE(DemoState(1000ms).input.rightStick.x, DemoState(3000ms).input.rightStick.x);
}

} // namespace
} // namespace switch2::cli
