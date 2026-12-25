#pragma once

#include "gatt_support.h"

#include <cstddef>
#include <expected>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace switch2::bluetooth
{

// Sends commands to the controller and waits for its replies. Stops listening when destroyed.
class CommandChannel
{
  public:
    [[nodiscard]] static std::expected<CommandChannel, BluetoothError> Open(
        const gatt::GattCharacteristic& commands, const gatt::GattCharacteristic& replies,
        std::stop_token stopToken);

    // Returns the reply, once the controller has accepted the command.
    [[nodiscard]] std::expected<std::vector<std::byte>, BluetoothError> Send(
        std::span<const std::byte> command) const;

  private:
    struct Replies;
    CommandChannel(gatt::GattCharacteristic commands, gatt::GattCharacteristic replies,
                   std::stop_token stopToken);
    [[nodiscard]] std::expected<std::vector<std::byte>, BluetoothError> WaitForReply(
        std::span<const std::byte> command) const;

    gatt::GattCharacteristic commands_;
    gatt::GattCharacteristic replies_;
    std::stop_token stopToken_;
    std::shared_ptr<Replies> received_; // Shared with the Windows callback.
    gatt::GattCharacteristic::ValueChanged_revoker handler_;
};

// Bytes in hexadecimal, each after a space.
[[nodiscard]] std::string FormatBytes(std::span<const std::byte> bytes);

} // namespace switch2::bluetooth
