#include "report_statistics.h"

#include <algorithm>
#include <chrono>
#include <cstddef>

namespace switch2::diagnostic
{

ReportStatistics::ReportStatistics(TimePoint start) : start_(start), last_(start), end_(start) {}

void ReportStatistics::AddInterval(Duration interval)
{
    longestInterval_ = std::max(longestInterval_, interval);
    if (interval >= kGapThreshold)
    {
        ++gaps_;
    }
}

void ReportStatistics::Add(TimePoint receivedAt)
{
    if (first_)
    {
        AddInterval(receivedAt - last_);
    }
    else
    {
        first_ = receivedAt;
    }
    last_ = receivedAt;
    end_ = receivedAt;
    ++count_;
}

void ReportStatistics::Finish(TimePoint end)
{
    end_ = std::max(end, last_);
    if (first_)
    {
        AddInterval(end_ - last_);
    }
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

ReportStatistics::Duration ReportStatistics::DelayBeforeFirst() const
{
    return first_.value_or(end_) - start_;
}

ReportStatistics::Duration ReportStatistics::SilenceAtEnd() const
{
    return end_ - last_;
}

double ReportStatistics::ReportsPerSecond() const
{
    if (!first_ || count_ < 2 || end_ <= *first_)
    {
        return 0.0;
    }
    const std::chrono::duration<double> elapsed = end_ - *first_;
    return static_cast<double>(count_ - 1) / elapsed.count();
}

} // namespace switch2::diagnostic
