#pragma once

#include "gatt_support.h"
#include "switch2/bluetooth/connection.h"

#include <span>
#include <stop_token>
#include <vector>

namespace switch2::bluetooth
{

// Describes everything that the services offer. Failures are recorded where they happened. Stops
// after a minute, however many items the device claims to have.
[[nodiscard]] std::vector<GattServiceInfo> DescribeServices(
    std::span<const gatt::GattDeviceService> services, const std::stop_token& stopToken);

} // namespace switch2::bluetooth
