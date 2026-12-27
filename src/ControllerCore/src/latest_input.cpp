#include "switch2/core/latest_input.h"

#include "switch2/core/controller_state.h"

#include <mutex>
#include <optional>

namespace switch2::core
{

void LatestInput::Update(const ControllerState& state, Clock::time_point receivedAt)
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

std::optional<ControllerState> LatestInput::Get(Clock::time_point now) const
{
    const std::scoped_lock lock(mutex_);
    if (!state_ || now - receivedAt_ > kMaximumAge)
    {
        return std::nullopt;
    }
    return state_;
}

std::optional<LatestInput::Clock::time_point> LatestInput::ReceivedAt() const
{
    const std::scoped_lock lock(mutex_);
    return state_.transform([this](const ControllerState& /*state*/) { return receivedAt_; });
}

} // namespace switch2::core
