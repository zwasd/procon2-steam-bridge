#include "switch2/core/raw_input_queue.h"

#include <mutex>
#include <optional>
#include <utility>

namespace switch2::core
{

void RawInputQueue::Push(RawInput report, Clock::time_point receivedAt)
{
    const std::scoped_lock lock(mutex_);
    if (reports_.size() >= kMaximumReports)
    {
        reports_.pop_front();
    }
    reports_.push_back(std::move(report));
    lastReceivedAt_ = receivedAt;
}

void RawInputQueue::Clear()
{
    const std::scoped_lock lock(mutex_);
    reports_.clear();
    lastReceivedAt_.reset();
}

std::optional<RawInput> RawInputQueue::Take()
{
    const std::scoped_lock lock(mutex_);
    if (reports_.empty())
    {
        return std::nullopt;
    }
    RawInput report = std::move(reports_.front());
    reports_.pop_front();
    return report;
}

bool RawInputQueue::IsSilent(Clock::time_point now) const
{
    const std::scoped_lock lock(mutex_);
    return !lastReceivedAt_ || now - *lastReceivedAt_ > kMaximumAge;
}

} // namespace switch2::core
