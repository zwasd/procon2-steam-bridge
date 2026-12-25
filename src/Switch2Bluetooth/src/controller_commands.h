#pragma once

#include "command_channel.h"
#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/link_monitor.h"

#include <cstdint>
#include <expected>
#include <vector>

namespace switch2::bluetooth
{

// What can be asked of the controller through its command channel. ControllerConnection's public
// functions with the same names describe each one.

[[nodiscard]] std::expected<void, BluetoothError> EnableMotion(const CommandChannel& channel);
[[nodiscard]] std::expected<StickCalibrations, BluetoothError> ReadStickCalibration(
    const CommandChannel& channel);
[[nodiscard]] std::expected<protocol::RotationOffset, BluetoothError> ReadRotationOffset(
    const CommandChannel& channel);
// Gives up as soon as `link` drops, instead of waiting for each remaining reply.
[[nodiscard]] std::expected<protocol::ControllerData, BluetoothError> ReadControllerData(
    const CommandChannel& channel, const LinkMonitor& link);
[[nodiscard]] std::expected<void, BluetoothError> SetPlayerLights(const CommandChannel& channel,
                                                                  std::uint8_t lights);
[[nodiscard]] std::expected<std::vector<std::uint64_t>, BluetoothError> ReadPairedHosts(
    const CommandChannel& channel);
[[nodiscard]] std::expected<void, BluetoothError> PairWith(const CommandChannel& channel,
                                                           std::uint64_t hostAddress);

} // namespace switch2::bluetooth
