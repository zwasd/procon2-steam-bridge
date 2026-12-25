#include "report_statistics.h"

#include <gtest/gtest.h>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;

constexpr ReportStatistics::TimePoint kStart{1h};

TEST(ReportStatisticsTest, StartsEmpty)
{
    const ReportStatistics statistics;

    EXPECT_EQ(statistics.Count(), 0U);
    EXPECT_EQ(statistics.ReportsPerSecond(), 0.0);
}

TEST(ReportStatisticsTest, NeedsTwoReportsForARate)
{
    ReportStatistics statistics;
    statistics.Add(kStart);

    EXPECT_EQ(statistics.Count(), 1U);
    EXPECT_EQ(statistics.ReportsPerSecond(), 0.0);
}

TEST(ReportStatisticsTest, MeasuresSteadyRate)
{
    ReportStatistics statistics;
    for (int i = 0; i <= 100; ++i)
    {
        statistics.Add(kStart + (i * 10ms));
    }

    EXPECT_DOUBLE_EQ(statistics.ReportsPerSecond(), 100.0);
    EXPECT_EQ(statistics.LongestInterval(), 10ms);
    EXPECT_EQ(statistics.Gaps(), 0U);
}

TEST(ReportStatisticsTest, CountsGapsFromTheThreshold)
{
    ReportStatistics statistics;
    statistics.Add(kStart);
    statistics.Add(kStart + 49ms);
    statistics.Add(kStart + 99ms);

    EXPECT_EQ(statistics.Gaps(), 1U);
    EXPECT_EQ(statistics.LongestInterval(), 50ms);
}

} // namespace
} // namespace switch2::diagnostic
