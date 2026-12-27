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

TEST(ReportScheduleTest, SendsNewInputAtOnceAfterAPause)
{
    ReportSchedule schedule(kStart);
    EXPECT_EQ(schedule.Sent(kStart, kStart), 0ms);
    EXPECT_FALSE(schedule.IsDue(kStart, kStart + 5ms));
    EXPECT_TRUE(schedule.IsDue(kStart + 5ms, kStart + 5ms));
    EXPECT_EQ(schedule.Sent(kStart + 5ms, kStart + 6ms), 1ms);
    EXPECT_FALSE(schedule.IsDue(kStart + 5ms, kStart + 6ms));
}

TEST(ReportScheduleTest, MakesNewInputWaitForItsTurn)
{
    ReportSchedule schedule(kStart);
    schedule.Sent(kStart, kStart);
    EXPECT_FALSE(schedule.IsDue(kStart + 1ms, kStart + 1ms));
    EXPECT_EQ(schedule.WaitTime(kStart + 1ms, kStart + 1ms), 3ms);
    EXPECT_TRUE(schedule.IsDue(kStart + 3ms, kStart + 4ms));
}

TEST(ReportScheduleTest, RepeatsOldInputLessOften)
{
    ReportSchedule schedule(kStart);
    schedule.Sent(kStart, kStart);
    EXPECT_EQ(schedule.WaitTime(kStart, kStart), 4ms);
    EXPECT_FALSE(schedule.IsDue(kStart, kStart + 15ms));
    EXPECT_TRUE(schedule.IsDue(kStart, kStart + 16ms));
    EXPECT_EQ(schedule.Sent(kStart, kStart + 16ms), std::nullopt);
    EXPECT_FALSE(schedule.IsDue(kStart, kStart + 31ms));
}

// Seven reports, 2 ms apart, in every Bluetooth interval of 15 ms, as a real controller sends them.
TEST(ReportScheduleTest, NeverSendsMoreThanTheDescriptorsPromise)
{
    ReportSchedule schedule(kStart);
    std::optional<ReportSchedule::Clock::time_point> newest;
    int sent = 0;
    for (auto time = 0ms; time < 3s; ++time)
    {
        const auto now = kStart + time;
        if (const auto phase = time % 15ms; phase < 14ms && phase % 2ms == 0ms)
        {
            newest = now;
        }
        if (schedule.IsDue(newest, now))
        {
            EXPECT_LT(schedule.Sent(newest, now).value_or(0ms), ReportSchedule::kInterval);
            ++sent;
        }
    }
    EXPECT_LE(sent, 3s / ReportSchedule::kInterval);
    EXPECT_GE(sent, 500);
}

TEST(ReportScheduleTest, SendsRegularlyWithoutKnownInput)
{
    ReportSchedule schedule(kStart);
    EXPECT_TRUE(schedule.IsDue(std::nullopt, kStart));
    EXPECT_EQ(schedule.Sent(std::nullopt, kStart), std::nullopt);
    EXPECT_EQ(schedule.WaitTime(std::nullopt, kStart + 1ms), 3ms);
    EXPECT_FALSE(schedule.IsDue(std::nullopt, kStart + 3ms));
    EXPECT_TRUE(schedule.IsDue(std::nullopt, kStart + 4ms));
    EXPECT_EQ(schedule.WaitTime(std::nullopt, kStart + 9ms), 0ms);
    schedule.Sent(std::nullopt, kStart + 5ms); // A little late, so the next one is not.
    EXPECT_EQ(schedule.WaitTime(std::nullopt, kStart + 5ms), 3ms);
    schedule.Sent(std::nullopt, kStart + 50ms);
    EXPECT_EQ(schedule.WaitTime(std::nullopt, kStart + 50ms), 0ms);
}

TEST(ReportScheduleTest, KeepsNewInputDueUntilTheHostIsReady)
{
    ReportSchedule schedule(kStart);
    schedule.NotSent(kStart);
    EXPECT_EQ(schedule.WaitTime(kStart, kStart), 4ms); // Does not spin.
    EXPECT_TRUE(schedule.IsDue(kStart, kStart + 1ms));
    schedule.NotSent(kStart + 1ms);
    EXPECT_EQ(schedule.WaitTime(kStart, kStart + 1ms), 3ms);
    EXPECT_EQ(schedule.Sent(kStart, kStart + 2ms), 2ms);
}

} // namespace
} // namespace switch2::sessions
