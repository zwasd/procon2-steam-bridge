#include "switch2/core/latest_input.h"

#include <chrono>
#include <utility>

#include <gtest/gtest.h>

namespace switch2::core
{
namespace
{

using namespace std::chrono_literals;

constexpr LatestInput::Clock::time_point kStart{10s};

protocol::CommonInputReport Pressing(protocol::Button button)
{
    protocol::CommonInputReport state;
    state.buttons = std::to_underlying(button);
    return state;
}

TEST(LatestInputTest, IsEmptyAtFirst)
{
    EXPECT_FALSE(LatestInput{}.Get(kStart).has_value());
}

TEST(LatestInputTest, ReturnsTheNewestState)
{
    LatestInput input;
    input.Update(Pressing(protocol::Button::A), kStart);
    input.Update(Pressing(protocol::Button::B), kStart + 4ms);

    const auto state = input.Get(kStart + 5ms);

    ASSERT_TRUE(state.has_value());
    EXPECT_FALSE(state->IsPressed(protocol::Button::A));
    EXPECT_TRUE(state->IsPressed(protocol::Button::B));
}

TEST(LatestInputTest, ForgetsAButtonWhenReportsStop)
{
    LatestInput input;
    input.Update(Pressing(protocol::Button::A), kStart);

    EXPECT_TRUE(input.Get(kStart + LatestInput::kMaximumAge).has_value());
    EXPECT_FALSE(input.Get(kStart + LatestInput::kMaximumAge + 1ms).has_value());
}

// A report can arrive just after the reader noted the time.
TEST(LatestInputTest, AcceptsAReportNewerThanNow)
{
    LatestInput input;
    input.Update(Pressing(protocol::Button::A), kStart + 1ms);
    EXPECT_TRUE(input.Get(kStart).has_value());
}

TEST(LatestInputTest, ClearForgetsTheState)
{
    LatestInput input;
    input.Update(Pressing(protocol::Button::A), kStart);
    input.Clear();
    EXPECT_FALSE(input.Get(kStart).has_value());
}

} // namespace
} // namespace switch2::core
