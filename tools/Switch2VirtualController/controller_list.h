#pragma once

#include "switch2/bluetooth/types.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::emulation
{

// The Pro Controllers seen by a scan, as a numbered menu. A controller keeps its number while it is
// listed, so that a key press cannot choose another one by accident.
class ControllerList
{
  public:
    using Clock = std::chrono::steady_clock;

    static constexpr std::size_t kMaximumEntries = 9; // One key for each.
    // A controller that was not seen for this long has stopped asking for a connection.
    static constexpr std::chrono::seconds kReadyTime{5};
    // After this long its number may go to another controller.
    static constexpr std::chrono::seconds kKeepTime{60};

    // Ignores other models, which the virtual controller cannot imitate.
    void Add(const bluetooth::DiscoveredController& controller, Clock::time_point now);

    // The address of the controller with this number, ready or not. Nothing for any other key.
    [[nodiscard]] std::optional<std::uint64_t> Choose(char key) const;

    // `ownAddress` is this PC's Bluetooth address, or zero if it is unknown. `problem` is shown if
    // it is not empty.
    [[nodiscard]] std::string Format(std::uint64_t ownAddress, std::string_view problem,
                                     Clock::time_point now) const;

  private:
    struct Entry
    {
        bluetooth::DiscoveredController controller;
        Clock::time_point lastSeen;
    };
    std::vector<Entry> entries_;
};

} // namespace switch2::emulation
