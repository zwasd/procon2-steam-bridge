#include "switch2/core/controller_state.h"
#include "switch2/core/latest_input.h"
#include "switch2/protocol/input_report.h"

#include <chrono>
#include <utility>

#include <gtest/gtest.h>

namespace switch2::core
{
namespace
{

using namespace std::chrono_literals;

constexpr LatestInput::Clock::time_point kStart{10s};

ControllerState Pressing(protocol::Button button)
{
    ControllerState state;
    state.input.buttons = std::to_underlying(button);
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
    EXPECT_FALSE(state->input.IsPressed(protocol::Button::A));
    EXPECT_TRUE(state->input.IsPressed(protocol::Button::B));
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
    EXPECT_FALSE(input.ReceivedAt().has_value());
}

TEST(LatestInputTest, RemembersWhenTheNewestStateArrived)
{
    LatestInput input;
    EXPECT_FALSE(input.ReceivedAt().has_value());
    input.Update(Pressing(protocol::Button::A), kStart);
    input.Update(Pressing(protocol::Button::A), kStart + 4ms);
    EXPECT_EQ(input.ReceivedAt(), kStart + 4ms);
}

} // namespace
} // namespace switch2::core
