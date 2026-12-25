#include "switch2/core/latest_input.h"

namespace switch2::core
{

void LatestInput::Update(const protocol::CommonInputReport& state, Clock::time_point receivedAt)
{
    const std::scoped_lock lock(mutex_);
    state_ = state;
    receivedAt_ = receivedAt;
}

void LatestInput::Clear()
{
    const std::scoped_lock lock(mutex_);
    state_.reset();
}

std::optional<protocol::CommonInputReport> LatestInput::Get(Clock::time_point now) const
{
    const std::scoped_lock lock(mutex_);
    if (!state_ || now - receivedAt_ > kMaximumAge)
    {
        return std::nullopt;
    }
    return state_;
}

} // namespace switch2::core
