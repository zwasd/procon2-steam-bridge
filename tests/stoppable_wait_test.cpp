#include "switch2/common/stoppable_wait.h"

#include <chrono>
#include <stop_token>

#include <gtest/gtest.h>

namespace switch2::common
{
namespace
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

TEST(StoppableWaitTest, WaitsForTheWholeTime)
{
    const auto start = Clock::now();
    WaitFor(20ms, {});
    EXPECT_GE(Clock::now() - start, 20ms);
}

TEST(StoppableWaitTest, EndsAtOnceAfterAStopRequest)
{
    std::stop_source source;
    source.request_stop();
    const auto start = Clock::now();
    WaitFor(1min, source.get_token());
    EXPECT_LT(Clock::now() - start, 30s);
}

} // namespace
} // namespace switch2::common
