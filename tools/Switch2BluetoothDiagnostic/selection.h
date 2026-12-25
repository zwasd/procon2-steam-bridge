#pragma once

#include "switch2/bluetooth/types.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace switch2::diagnostic
{

// Identifies a controller by address, because its position in a scan can change.
struct DeviceSelector
{
    std::uint64_t address{};
    bool lastByteOnly{}; // `address` holds only the last byte, as shown in redacted output.
};

// Accepts "5F" or "01:02:03:04:05:5F".
[[nodiscard]] std::expected<DeviceSelector, std::string> ParseDeviceSelector(std::string_view text);

// True for a controller in pairing mode that the selector, if any, allows.
[[nodiscard]] bool IsReadyToConnect(const bluetooth::DiscoveredController& controller,
                                    const std::optional<DeviceSelector>& selector);

// The same, but only for the model that the virtual controller imitates.
[[nodiscard]] bool IsProControllerReady(const bluetooth::DiscoveredController& controller,
                                        const std::optional<DeviceSelector>& selector);

// Without a selector, accepts only a single controller that is in pairing mode, so that a
// neighbour's controller looking for its own console is never used by accident.
[[nodiscard]] std::expected<bluetooth::DiscoveredController, std::string> ChooseController(
    std::span<const bluetooth::DiscoveredController> found,
    const std::optional<DeviceSelector>& selector);

} // namespace switch2::diagnostic
