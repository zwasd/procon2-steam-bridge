#pragma once

#include "switch2/core/controller_state.h"

#include <chrono>
#include <mutex>
#include <optional>

namespace switch2::core
{

// Holds the newest controller state. One thread can write it while another reads it.
class LatestInput
{
  public:
    using Clock = std::chrono::steady_clock;

    // A connected controller sends reports all the time, at most 50 ms apart in our captures.
    // After this much silence its last state is no longer trusted.
    static constexpr std::chrono::milliseconds kMaximumAge{250};

    void Update(const ControllerState& state, Clock::time_point receivedAt);
    void Clear();

    // Nothing if there is no recent state, so that a lost connection cannot hold a button down.
    [[nodiscard]] std::optional<ControllerState> Get(Clock::time_point now) const;

    // When the newest state arrived, however long ago.
    [[nodiscard]] std::optional<Clock::time_point> ReceivedAt() const;

  private:
    mutable std::mutex mutex_;
    std::optional<ControllerState> state_;
    Clock::time_point receivedAt_;
};

} // namespace switch2::core
