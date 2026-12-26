#include "switch2/sessions/attach_schedule.h"

#include <chrono>

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

using namespace std::chrono_literals;

constexpr AttachSchedule::Clock::time_point kStart{10s};
constexpr auto kGrace = AttachSchedule::kGracePeriod;

TEST(AttachScheduleTest, WaitsForTheFirstConnection)
{
    AttachSchedule schedule;
    EXPECT_TRUE(schedule.IsGone());
    schedule.Update(false, kStart);
    schedule.Update(false, kStart + 1h);
    EXPECT_TRUE(schedule.IsGone());
    EXPECT_FALSE(schedule.TakeAttach());

    schedule.Update(true, kStart + 1h);
    EXPECT_FALSE(schedule.IsGone());
    EXPECT_TRUE(schedule.TakeAttach());
}

TEST(AttachScheduleTest, AttachesOnlyOnceWhileConnected)
{
    AttachSchedule schedule;
    schedule.Update(true, kStart);
    EXPECT_TRUE(schedule.TakeAttach());
    schedule.Update(true, kStart + 1h);
    EXPECT_FALSE(schedule.TakeAttach());
}

TEST(AttachScheduleTest, StaysThroughAShortLoss)
{
    AttachSchedule schedule;
    schedule.Update(true, kStart);
    EXPECT_TRUE(schedule.TakeAttach());
    schedule.Update(false, kStart + kGrace - 1ms);
    EXPECT_FALSE(schedule.IsGone());
    schedule.Update(true, kStart + kGrace - 1ms);
    EXPECT_FALSE(schedule.TakeAttach());

    // The time away counts from the latest input, not from the first loss.
    schedule.Update(false, kStart + kGrace + 1s);
    EXPECT_FALSE(schedule.IsGone());
}

TEST(AttachScheduleTest, LeavesAfterALongLossAndComesBack)
{
    AttachSchedule schedule;
    schedule.Update(true, kStart);
    EXPECT_TRUE(schedule.TakeAttach());
    schedule.Update(false, kStart + kGrace);
    EXPECT_TRUE(schedule.IsGone());
    EXPECT_FALSE(schedule.TakeAttach());

    schedule.Update(true, kStart + kGrace + 1s);
    EXPECT_FALSE(schedule.IsGone());
    EXPECT_TRUE(schedule.TakeAttach());
}

TEST(AttachScheduleTest, ForgetsAnAttachThatIsTooLate)
{
    AttachSchedule schedule;
    schedule.Update(true, kStart);
    schedule.Update(false, kStart + kGrace);
    EXPECT_FALSE(schedule.TakeAttach());
}

} // namespace
} // namespace switch2::sessions
