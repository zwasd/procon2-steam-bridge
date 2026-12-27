#pragma once

#include "switch2/protocol/rumble.h"

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>

namespace switch2::core
{

// Holds the newest vibration that the host asked for. One thread can write it while another reads.
class LatestRumble
{
  public:
    using Clock = std::chrono::steady_clock;

    // SDL repeats its request every 12 ms while it wants vibration. After this much silence the
    // host may have crashed, so the vibration ends.
    static constexpr std::chrono::milliseconds kMaximumAge{250};

    void Set(const protocol::Rumble& rumble, Clock::time_point receivedAt);
    void Clear();

    // Silent if there is no recent request.
    [[nodiscard]] protocol::Rumble Get(Clock::time_point now) const;

  private:
    mutable std::mutex mutex_;
    protocol::Rumble rumble_ = protocol::MakeRumble(0);
    Clock::time_point receivedAt_;
};

// Decides what to send to the controller, which does not confirm these reports. Stops are repeated
// in case one is lost, and then nothing is sent until the next vibration.
class RumbleSequence
{
  public:
    static constexpr int kStopReports = 5;

    // About one report per Bluetooth connection interval.
    static constexpr std::chrono::milliseconds kInterval{15};

    // Call this once per kInterval.
    [[nodiscard]] std::optional<protocol::RumbleReport> Next(const protocol::Rumble& wanted);

  private:
    int stopsLeft_{kStopReports}; // Also makes sure that a new connection starts silent.
    std::uint8_t sequence_{};
};

} // namespace switch2::core
