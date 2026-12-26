#pragma once

#include "switch2/protocol/input_report.h"

#include <optional>

namespace switch2::emulation
{

// The controller only tells ten levels apart, so this moves in steps of about 11.
[[nodiscard]] unsigned BatteryPercent(const protocol::PowerState& power);

// Whether to charge the controller soon. Never while it has external power.
[[nodiscard]] bool IsBatteryLow(const protocol::PowerState& power);

// Decides when to tell the user about one controller's battery: once when it becomes low, and once
// more when it is almost empty.
class BatteryWarning
{
  public:
    // True if the user should be told now. Call this as often as you like. Without a state, such as
    // while reconnecting, nothing changes.
    [[nodiscard]] bool Update(const std::optional<protocol::PowerState>& power);

  private:
    std::optional<unsigned> warnedLevel_; // The lowest level that the user was told about.
};

} // namespace switch2::emulation
