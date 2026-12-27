#include "switch2/sessions/report_schedule.h"

#include <algorithm>
#include <chrono>
#include <optional>

namespace switch2::sessions
{

bool ReportSchedule::IsNew(std::optional<Clock::time_point> newest) const
{
    return newest && newest != lastSent_;
}

bool ReportSchedule::IsDue(std::optional<Clock::time_point> newest, Clock::time_point now) const
{
    return now >= (IsNew(newest) ? earliest_ : regular_);
}

std::chrono::milliseconds ReportSchedule::WaitTime(std::optional<Clock::time_point> newest,
                                                   Clock::time_point now) const
{
    // New input that is late waits for the host, which ends the wait itself.
    const auto next = IsNew(newest) && now < earliest_ ? earliest_ : regular_;
    return std::clamp(std::chrono::ceil<std::chrono::milliseconds>(next - now),
                      std::chrono::milliseconds::zero(), kInterval);
}

std::optional<ReportSchedule::Clock::duration> ReportSchedule::Sent(
    std::optional<Clock::time_point> newest, Clock::time_point now)
{
    earliest_ = now + kInterval;
    if (!newest)
    {
        // Keeps the rhythm if this was a little late. After a long delay, carries on from now.
        regular_ = std::max(regular_ + kInterval, now);
        return std::nullopt;
    }
    regular_ = now + kRepeatInterval;
    if (!IsNew(newest))
    {
        return std::nullopt;
    }
    lastSent_ = newest;
    return now - *newest;
}

void ReportSchedule::NotSent(Clock::time_point now)
{
    if (now >= regular_)
    {
        regular_ = now + kInterval;
    }
}

} // namespace switch2::sessions
