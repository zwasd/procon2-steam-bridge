#include "session_status.h"

#include <chrono>

#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

TEST(SessionStatusTest, KeepsTheLatestProblemUntilTheNextAttempt)
{
    SessionStatus status;
    EXPECT_EQ(status.View().state, SessionState::Waiting);
    status.Report("the controller disconnected");
    status.Inform("not shown in the menu");
    status.SetState(SessionState::Waiting);
    EXPECT_EQ(status.View().problem, "the controller disconnected");

    status.SetState(SessionState::Connecting);
    EXPECT_EQ(status.View().problem, "");
    status.Warn("motion may drift");
    status.SetState(SessionState::Connected);
    EXPECT_EQ(status.View().problem, "motion may drift");
    EXPECT_EQ(status.View().state, SessionState::Connected);
}

TEST(SessionStatusTest, MeasuresTheReportRateAndForgetsItOnReconnection)
{
    using namespace std::chrono_literals;
    SessionStatus status;
    status.SetFirmware("2.1.4");
    for (int i = 0; i <= 100; ++i)
    {
        status.CountReport(3900, SessionStatus::Clock::time_point(5s + (i * 10ms)));
    }
    EXPECT_EQ(status.View().reportsPerSecond, 100U);
    EXPECT_EQ(status.View().batteryMillivolts, 3900U);
    EXPECT_EQ(status.View().firmware, "2.1.4");

    status.SetState(SessionState::Connecting);
    EXPECT_EQ(status.View().reportsPerSecond, 0U);
    EXPECT_EQ(status.View().firmware, "");
}

TEST(SessionStatusTest, RemembersWhetherWindowsHasTheController)
{
    SessionStatus status;
    EXPECT_FALSE(status.View().attached);
    status.SetAttached(true);
    EXPECT_TRUE(status.View().attached);
}

} // namespace
} // namespace switch2::emulation
