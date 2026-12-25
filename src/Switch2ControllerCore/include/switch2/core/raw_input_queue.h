#pragma once

#include "switch2/protocol/input_report.h"

#include <chrono>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <vector>

namespace switch2::core
{

// An input report exactly as the controller sent it.
struct RawInput
{
    protocol::InputReportKind kind{protocol::InputReportKind::Common};
    std::vector<std::byte> body; // Without the report ID.
};

// Passes reports on in order and once each, because motion data describes the time since the last
// report. One thread can write it while another reads.
class RawInputQueue
{
  public:
    using Clock = std::chrono::steady_clock;

    // The same limit, for the same reason, as in LatestInput.
    static constexpr std::chrono::milliseconds kMaximumAge{250};
    // Bluetooth delivers a few reports at a time. More would only add delay, so the oldest go.
    static constexpr std::size_t kMaximumReports = 4;

    void Push(RawInput report, Clock::time_point receivedAt);
    void Clear();

    [[nodiscard]] std::optional<RawInput> Take();
    // True if nothing has arrived lately, so the controller must be treated as gone.
    [[nodiscard]] bool IsSilent(Clock::time_point now) const;

  private:
    mutable std::mutex mutex_;
    std::deque<RawInput> reports_;
    std::optional<Clock::time_point> lastReceivedAt_;
};

} // namespace switch2::core
