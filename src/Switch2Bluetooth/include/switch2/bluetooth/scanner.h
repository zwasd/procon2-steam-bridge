#pragma once

#include "switch2/bluetooth/types.h"

#include <chrono>
#include <expected>
#include <stop_token>
#include <vector>

namespace switch2::bluetooth
{

// Listens for Switch 2 controllers without transmitting anything. Blocks until `duration` has
// passed or a stop is requested. The caller must have initialised a multithreaded apartment.
[[nodiscard]] std::expected<std::vector<DiscoveredController>, BluetoothError> ScanForControllers(
    std::chrono::milliseconds duration, const std::stop_token& stopToken);

} // namespace switch2::bluetooth
