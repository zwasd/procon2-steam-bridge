#include "report_statistics.h"

#include <chrono>

#include <gtest/gtest.h>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;

constexpr ReportStatistics::TimePoint kStart{1h};

TEST(ReportStatisticsTest, MeasuresEmptyCapture)
{
    ReportStatistics statistics(kStart);
    statistics.Finish(kStart + 5s);

    EXPECT_EQ(statistics.Count(), 0U);
    EXPECT_EQ(statistics.Gaps(), 0U);
    EXPECT_EQ(statistics.DelayBeforeFirst(), 5s);
    EXPECT_EQ(statistics.ReportsPerSecond(), 0.0);
}

TEST(ReportStatisticsTest, NeedsTwoReportsForARate)
{
    ReportStatistics statistics(kStart);
    statistics.Add(kStart + 20ms);
    statistics.Finish(kStart + 30ms);

    EXPECT_EQ(statistics.Count(), 1U);
    EXPECT_EQ(statistics.DelayBeforeFirst(), 20ms);
    EXPECT_EQ(statistics.ReportsPerSecond(), 0.0);
}

TEST(ReportStatisticsTest, MeasuresSteadyRate)
{
    ReportStatistics statistics(kStart);
    for (int i = 0; i <= 100; ++i)
    {
        statistics.Add(kStart + (i * 10ms));
    }
    statistics.Finish(kStart + 1s);

    EXPECT_DOUBLE_EQ(statistics.ReportsPerSecond(), 100.0);
    EXPECT_EQ(statistics.LongestInterval(), 10ms);
    EXPECT_EQ(statistics.Gaps(), 0U);
}

TEST(ReportStatisticsTest, CountsGapsFromTheThreshold)
{
    ReportStatistics statistics(kStart);
    statistics.Add(kStart);
    statistics.Add(kStart + 49ms);
    statistics.Add(kStart + 99ms);

    EXPECT_EQ(statistics.Gaps(), 1U);
    EXPECT_EQ(statistics.LongestInterval(), 50ms);
}

TEST(ReportStatisticsTest, IncludesSilenceAtEnd)
{
    ReportStatistics statistics(kStart);
    for (int i = 0; i <= 100; ++i)
    {
        statistics.Add(kStart + (i * 10ms));
    }
    statistics.Finish(kStart + 10s);

    EXPECT_EQ(statistics.SilenceAtEnd(), 9s);
    EXPECT_EQ(statistics.LongestInterval(), 9s);
    EXPECT_EQ(statistics.Gaps(), 1U);
    EXPECT_DOUBLE_EQ(statistics.ReportsPerSecond(), 10.0);
}

TEST(ReportStatisticsTest, ToleratesReportAfterTheEnd)
{
    ReportStatistics statistics(kStart);
    statistics.Add(kStart + 10ms);
    statistics.Finish(kStart + 5ms);

    EXPECT_EQ(statistics.SilenceAtEnd(), 0ms);
}

} // namespace
} // namespace switch2::diagnostic
