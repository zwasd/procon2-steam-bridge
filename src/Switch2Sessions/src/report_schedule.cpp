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
    return IsNew(newest) || now >= next_;
}

std::chrono::milliseconds ReportSchedule::WaitTime(Clock::time_point now) const
{
    return std::clamp(std::chrono::ceil<std::chrono::milliseconds>(next_ - now),
                      std::chrono::milliseconds::zero(), kInterval);
}

std::optional<ReportSchedule::Clock::duration> ReportSchedule::Sent(
    std::optional<Clock::time_point> newest, Clock::time_point now)
{
    if (!newest || !IsNew(newest))
    {
        // Keeps the rhythm if this was a little late. After a long delay, carries on from now.
        next_ = std::max(next_ + kInterval, now);
        return std::nullopt;
    }
    next_ = now + kInterval;
    lastSent_ = newest;
    return now - *newest;
}

void ReportSchedule::NotSent(Clock::time_point now)
{
    if (now >= next_)
    {
        next_ = now + kInterval;
    }
}

} // namespace switch2::sessions
