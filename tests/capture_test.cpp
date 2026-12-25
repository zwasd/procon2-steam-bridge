#include "capture.h"
#include "report_statistics.h"

#include "switch2/protocol/input_report.h"

#include <chrono>
#include <cstddef>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;
using testing::HasSubstr;

constexpr ReportStatistics::TimePoint kStart{1h};

TEST(ReportQueueTest, ReturnsReportsInOrderThenEmpties)
{
    ReportQueue queue;
    queue.Push({.receivedAt = kStart, .data = {}});
    queue.Push({.receivedAt = kStart + 1ms, .data = {}});

    const auto reports = queue.TakeAll();

    ASSERT_EQ(reports.size(), 2U);
    EXPECT_EQ(reports[0].receivedAt, kStart);
    EXPECT_EQ(reports[1].receivedAt, kStart + 1ms);
    EXPECT_TRUE(queue.TakeAll().empty());
}

TEST(ReportQueueTest, CountsReportsBeyondCapacity)
{
    ReportQueue queue;
    for (std::size_t i = 0; i < ReportQueue::kCapacity + 3; ++i)
    {
        queue.Push({.receivedAt = kStart, .data = {}});
    }

    EXPECT_EQ(queue.Dropped(), 3U);
    EXPECT_EQ(queue.TakeAll().size(), ReportQueue::kCapacity);
}

TEST(FormatReportTest, WritesOneCsvLine)
{
    const bluetooth::InputReport report{.receivedAt = kStart + 1500us,
                                        .data = {std::byte{0x05}, std::byte{0xFF}}};

    EXPECT_EQ(FormatReport(report, kStart), "1500,2,05ff\n");
}

TEST(FormatReportTest, AcceptsEmptyReport)
{
    EXPECT_EQ(FormatReport({.receivedAt = kStart, .data = {}}, kStart), "0,0,\n");
}

TEST(PressTrackerTest, NamesOnlyNewPresses)
{
    PressTracker tracker;
    protocol::CommonInputReport report;
    report.buttons = 0x08;
    EXPECT_EQ(tracker.Update(report), "A");
    EXPECT_EQ(tracker.Update(report), "");
    report.buttons = 0x0C;
    EXPECT_EQ(tracker.Update(report), "B");
    report.buttons = 0;
    EXPECT_EQ(tracker.Update(report), "");
    report.buttons = 0x8000000A;
    EXPECT_EQ(tracker.Update(report), "X, A, unknown 0x80000000");
}

ReportStatistics HealthyStatistics()
{
    ReportStatistics statistics(kStart);
    statistics.Add(kStart + 10ms);
    statistics.Add(kStart + 20ms);
    statistics.Finish(kStart + 30ms);
    return statistics;
}

TEST(CheckCaptureTest, AcceptsHealthyCapture)
{
    EXPECT_TRUE(CheckCapture(CaptureEnd::Completed, HealthyStatistics(), 0).has_value());
    EXPECT_TRUE(CheckCapture(CaptureEnd::Stopped, HealthyStatistics(), 0).has_value());
}

TEST(CheckCaptureTest, RejectsStalledCapture)
{
    ReportStatistics statistics(kStart);
    statistics.Add(kStart + 10ms);
    statistics.Add(kStart + 20ms);
    statistics.Finish(kStart + 600s);

    const auto result = CheckCapture(CaptureEnd::Completed, statistics, 0);

    ASSERT_FALSE(result.has_value());
    EXPECT_THAT(result.error(), HasSubstr("stopped arriving"));
}

TEST(CheckCaptureTest, SeparatesSilenceFromEarlyStop)
{
    const ReportStatistics empty(kStart);

    const auto completed = CheckCapture(CaptureEnd::Completed, empty, 0);
    const auto stopped = CheckCapture(CaptureEnd::Stopped, empty, 0);

    ASSERT_FALSE(completed.has_value());
    ASSERT_FALSE(stopped.has_value());
    EXPECT_THAT(completed.error(), HasSubstr("setup command"));
    EXPECT_THAT(stopped.error(), HasSubstr("stopped before"));
}

TEST(CheckCaptureTest, RejectsOtherProblems)
{
    const auto healthy = HealthyStatistics();

    EXPECT_FALSE(CheckCapture(CaptureEnd::Disconnected, healthy, 0).has_value());
    EXPECT_FALSE(CheckCapture(CaptureEnd::FileFull, healthy, 0).has_value());
    EXPECT_FALSE(CheckCapture(CaptureEnd::FileError, healthy, 0).has_value());
    EXPECT_FALSE(CheckCapture(CaptureEnd::Completed, healthy, 1).has_value());
}

} // namespace
} // namespace switch2::diagnostic
