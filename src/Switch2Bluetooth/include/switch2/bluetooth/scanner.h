#pragma once

#include "switch2/bluetooth/types.h"

#include <chrono>
#include <cstddef>
#include <expected>
#include <stop_token>
#include <vector>

namespace switch2::bluetooth
{

// Anyone nearby can send fake advertisements, so the result list has a limit.
inline constexpr std::size_t kMaximumScanResults = 99;

struct ScanResult
{
    std::vector<DiscoveredController> controllers;
    bool truncated{}; // More controllers were seen than the limit allows.
};

// Listens for Switch 2 controllers without transmitting anything. Blocks until `duration` has
// passed or a stop is requested. The caller must have initialised a multithreaded apartment.
[[nodiscard]] std::expected<ScanResult, BluetoothError> ScanForControllers(
    std::chrono::milliseconds duration, const std::stop_token& stopToken);

} // namespace switch2::bluetooth
