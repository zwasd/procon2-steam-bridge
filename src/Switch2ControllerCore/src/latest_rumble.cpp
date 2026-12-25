#include "switch2/core/latest_rumble.h"

#include "switch2/protocol/rumble.h"

#include <mutex>
#include <optional>

namespace switch2::core
{

void LatestRumble::Set(const protocol::Rumble& rumble, Clock::time_point receivedAt)
{
    const std::scoped_lock lock(mutex_);
    rumble_ = rumble;
    receivedAt_ = receivedAt;
}

void LatestRumble::Clear()
{
    const std::scoped_lock lock(mutex_);
    rumble_ = protocol::MakeRumble(0);
}

protocol::Rumble LatestRumble::Get(Clock::time_point now) const
{
    const std::scoped_lock lock(mutex_);
    return now - receivedAt_ > kMaximumAge ? protocol::MakeRumble(0) : rumble_;
}

std::optional<protocol::RumbleReport> RumbleSequence::Next(const protocol::Rumble& wanted)
{
    if (!protocol::IsSilent(wanted))
    {
        stopsLeft_ = kStopReports;
    }
    else if (stopsLeft_ == 0)
    {
        return std::nullopt;
    }
    else
    {
        --stopsLeft_;
    }
    return protocol::MakeRumbleReport(sequence_++, wanted);
}

} // namespace switch2::core
