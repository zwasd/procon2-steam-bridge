#include "switch2/sessions/report_schedule.h"

#include <chrono>
#include <optional>

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

using namespace std::chrono_literals;

constexpr ReportSchedule::Clock::time_point kStart{10s};

TEST(ReportScheduleTest, SendsNewInputAtOnce)
{
    ReportSchedule schedule(kStart);
    EXPECT_EQ(schedule.Sent(kStart, kStart), 0ms);
    EXPECT_FALSE(schedule.IsDue(kStart, kStart + 1ms));
    EXPECT_TRUE(schedule.IsDue(kStart + 1ms, kStart + 1ms));
    EXPECT_EQ(schedule.Sent(kStart + 1ms, kStart + 3ms), 2ms);
    EXPECT_FALSE(schedule.IsDue(kStart + 1ms, kStart + 3ms));
}

TEST(ReportScheduleTest, RepeatsOldInputRegularly)
{
    ReportSchedule schedule(kStart);
    EXPECT_TRUE(schedule.IsDue(std::nullopt, kStart));
    EXPECT_EQ(schedule.Sent(std::nullopt, kStart), std::nullopt);
    EXPECT_EQ(schedule.WaitTime(kStart + 1ms), 3ms);
    EXPECT_FALSE(schedule.IsDue(std::nullopt, kStart + 3ms));
    EXPECT_TRUE(schedule.IsDue(std::nullopt, kStart + 4ms));
    EXPECT_EQ(schedule.WaitTime(kStart + 9ms), 0ms);
    schedule.Sent(std::nullopt, kStart + 5ms); // A little late, so the next one is not.
    EXPECT_EQ(schedule.WaitTime(kStart + 5ms), 3ms);
    schedule.Sent(std::nullopt, kStart + 50ms);
    EXPECT_EQ(schedule.WaitTime(kStart + 50ms), 0ms);
}

TEST(ReportScheduleTest, KeepsNewInputDueUntilTheHostIsReady)
{
    ReportSchedule schedule(kStart);
    schedule.NotSent(kStart);
    EXPECT_EQ(schedule.WaitTime(kStart), 4ms); // Does not spin.
    EXPECT_TRUE(schedule.IsDue(kStart, kStart + 1ms));
    schedule.NotSent(kStart + 1ms);
    EXPECT_EQ(schedule.WaitTime(kStart + 1ms), 3ms);
    EXPECT_EQ(schedule.Sent(kStart, kStart + 2ms), 2ms);
}

} // namespace
} // namespace switch2::sessions
