#pragma once

#include "gatt_support.h"

#include "switch2/bluetooth/types.h"

#include <cstddef>
#include <expected>
#include <stop_token>
#include <vector>

// For report 0x09, which only the Pro Controller 2 sends.
namespace switch2::bluetooth
{

// False if the controller refused. Input still works then, perhaps more slowly.
[[nodiscard]] bool RequestFullReportRate(const gatt::GattCharacteristic& characteristic,
                                         const std::stop_token& stopToken);

// Turns the report on until one has arrived.
[[nodiscard]] std::expected<std::vector<std::byte>, BluetoothError> ReceiveOneReport(
    const gatt::GattCharacteristic& characteristic, const std::stop_token& stopToken);

} // namespace switch2::bluetooth
