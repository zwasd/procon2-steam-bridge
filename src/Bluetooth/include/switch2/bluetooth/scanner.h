#pragma once

#include "switch2/bluetooth/types.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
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

struct ScanOptions
{
    std::chrono::milliseconds duration{};
    std::function<void()> onStarted; // Called once the radio listens, if set.
    // Called for every advertisement, one at a time, on a Windows thread-pool thread. Returning
    // true ends the scan after `settleTime`, which leaves time to notice other controllers.
    std::function<bool(const DiscoveredController&)> onAdvertisement;
    std::chrono::milliseconds settleTime{};
    // Asked about every 10 ms on the calling thread, if set. Returning false ends the scan at once.
    std::function<bool()> isNeeded;
};

// Listens for Switch 2 controllers without transmitting anything. Blocks until the scan ends or a
// stop is requested. The caller must have initialised a multithreaded apartment.
[[nodiscard]] std::expected<ScanResult, BluetoothError> ScanForControllers(
    ScanOptions options, const std::stop_token& stopToken);

// This PC's own Bluetooth address, which a paired controller looks for. Do not log it by default.
[[nodiscard]] std::expected<std::uint64_t, BluetoothError> AdapterAddress();

} // namespace switch2::bluetooth
