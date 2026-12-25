#include "report_statistics.h"

#include <algorithm>

namespace switch2::diagnostic
{

void ReportStatistics::Add(TimePoint receivedAt)
{
    if (first_)
    {
        const Duration interval = receivedAt - last_;
        longestInterval_ = std::max(longestInterval_, interval);
        if (interval >= kGapThreshold)
        {
            ++gaps_;
        }
    }
    else
    {
        first_ = receivedAt;
    }
    last_ = receivedAt;
    ++count_;
}

std::size_t ReportStatistics::Count() const
{
    return count_;
}

std::size_t ReportStatistics::Gaps() const
{
    return gaps_;
}

ReportStatistics::Duration ReportStatistics::LongestInterval() const
{
    return longestInterval_;
}

double ReportStatistics::ReportsPerSecond() const
{
    if (!first_ || last_ <= *first_)
    {
        return 0.0;
    }
    const std::chrono::duration<double> elapsed = last_ - *first_;
    return static_cast<double>(count_ - 1) / elapsed.count();
}

} // namespace switch2::diagnostic
