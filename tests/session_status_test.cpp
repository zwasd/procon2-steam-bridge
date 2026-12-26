#include "switch2/sessions/session_status.h"

#include <chrono>
#include <string>

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

TEST(SessionStatusTest, KeepsTheLatestProblemUntilTheNextAttempt)
{
    SessionStatus status;
    EXPECT_EQ(status.View().state, SessionState::Waiting);
    status.Report("the controller disconnected");
    status.Inform("not a problem");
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
    status.SetPower({.level = 8});
    ASSERT_TRUE(status.View().power.has_value());
    for (int i = 0; i <= 100; ++i)
    {
        status.CountReport(3900, SessionStatus::Clock::time_point(5s + (i * 10ms)));
        status.CountDelay(i % 2 == 0 ? 1ms : 3ms);
    }
    EXPECT_EQ(status.View().longestGap, 10ms);
    EXPECT_EQ(status.View().averageDelay, 2ms);
    EXPECT_EQ(status.View().reportsPerSecond, 100U);
    EXPECT_EQ(status.View().batteryMillivolts, 3900U);
    EXPECT_EQ(status.View().firmware, "2.1.4");

    status.SetState(SessionState::Connecting);
    EXPECT_EQ(status.View().reportsPerSecond, 0U);
    EXPECT_EQ(status.View().firmware, "");
    EXPECT_FALSE(status.View().power.has_value());
    EXPECT_EQ(status.View().longestGap, 0ms);
    EXPECT_EQ(status.View().averageDelay, 0ms);
}

TEST(SessionStatusTest, PrintsMeasurementsNowAndThenButOnlyIfAsked)
{
    using namespace std::chrono_literals;
    const auto printed = [](bool prints) {
        SessionStatus status;
        if (prints)
        {
            status.PrintMessages();
        }
        testing::internal::CaptureStdout();
        for (int i = 0; i <= 1500; ++i)
        {
            const SessionStatus::Clock::time_point now(5s + (i * 10ms));
            status.CountReport(3900, now);
            status.InformAboutInput(now);
        }
        return testing::internal::GetCapturedStdout();
    };
    EXPECT_EQ(printed(false), "");
    // At 6 s, once there is a whole second to describe, and at 16 s.
    const std::string line =
        "Input: 100 reports per second, longest gap 10.0 ms, app delay 0.00 ms.\n";
    EXPECT_EQ(printed(true), line + line);
}

TEST(SessionStatusTest, RemembersWhetherWindowsHasTheController)
{
    SessionStatus status;
    EXPECT_FALSE(status.View().attached);
    status.SetAttached(true);
    EXPECT_TRUE(status.View().attached);
}

} // namespace
} // namespace switch2::sessions
