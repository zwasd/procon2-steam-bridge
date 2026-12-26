#pragma once

#include "switch2/bluetooth/scanner.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace switch2::common
{

// Identifies a controller by address, because its position in a scan can change.
struct DeviceSelector
{
    std::uint64_t address{};
    bool lastByteOnly{}; // `address` holds only the last byte, as shown in redacted output.
};

// Accepts "5F" or "01:02:03:04:05:5F".
[[nodiscard]] std::expected<DeviceSelector, std::string> ParseDeviceSelector(std::string_view text);

// True for a controller that the selector, if any, allows, and that is in pairing mode or looking
// for this PC. `ownAddress` is this PC's Bluetooth address, or zero to accept only pairing mode.
[[nodiscard]] bool IsReadyToConnect(const bluetooth::DiscoveredController& controller,
                                    const std::optional<DeviceSelector>& selector,
                                    std::uint64_t ownAddress = 0);

// The same, but only for the model that the virtual controller imitates.
[[nodiscard]] bool IsProControllerReady(const bluetooth::DiscoveredController& controller,
                                        const std::optional<DeviceSelector>& selector,
                                        std::uint64_t ownAddress = 0);

// Scans until `isReady` accepts a controller, or for half a minute. It is one of the two above.
using ReadyCheck = bool (*)(const bluetooth::DiscoveredController&,
                            const std::optional<DeviceSelector>&, std::uint64_t);
[[nodiscard]] bluetooth::ScanOptions ScanUntilReady(ReadyCheck isReady,
                                                    const std::optional<DeviceSelector>& selector,
                                                    std::uint64_t ownAddress);

// Without a selector, accepts only a single controller that is ready in the same sense, so that a
// neighbour's controller looking for its own console is never used by accident.
[[nodiscard]] std::expected<bluetooth::DiscoveredController, std::string> ChooseController(
    std::span<const bluetooth::DiscoveredController> found,
    const std::optional<DeviceSelector>& selector, std::uint64_t ownAddress = 0);

} // namespace switch2::common
