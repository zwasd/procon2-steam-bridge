#pragma once

#include "switch2/bluetooth/types.h"

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>

namespace switch2::emulation
{

// Lets several controllers share one scan. Each session says which controller it waits for, and
// the scan pauses while one of them connects, so that the two never compete for the radio.
class WantedControllers
{
  public:
    // This PC's Bluetooth address, or zero if it is unknown.
    void SetOwnAddress(std::uint64_t address);

    // For the scan. True if a session was waiting for this controller, which is then connecting.
    [[nodiscard]] bool Report(const bluetooth::DiscoveredController& controller);
    [[nodiscard]] bool IsConnecting() const;

    // For a session. Starts waiting, and returns the controller once the scan has seen it ready.
    // Only what is seen after the first call counts.
    [[nodiscard]] std::optional<bluetooth::DiscoveredController> Find(std::uint64_t address);
    // Call this once connected, after a failure, or to stop waiting.
    void Release(std::uint64_t address);

  private:
    mutable std::mutex mutex_;
    std::uint64_t ownAddress_{};
    std::map<std::uint64_t, std::optional<bluetooth::DiscoveredController>> wanted_;
};

} // namespace switch2::emulation
