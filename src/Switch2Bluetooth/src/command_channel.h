#pragma once

#include "gatt_support.h"

#include <chrono>
#include <cstddef>
#include <expected>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace switch2::bluetooth
{

// When to give up on a command.
struct CommandLimits
{
    std::chrono::milliseconds sending{kGattTimeout};
    std::chrono::milliseconds reply{std::chrono::seconds(3)};
    std::stop_token stopToken;
};

// Sends commands to the controller and waits for its replies. Stops listening when destroyed.
class CommandChannel
{
  public:
    [[nodiscard]] static std::expected<CommandChannel, BluetoothError> Open(
        const gatt::GattCharacteristic& commands, const gatt::GattCharacteristic& replies,
        const std::stop_token& stopToken);

    // Returns the reply, once the controller has accepted the command.
    [[nodiscard]] std::expected<std::vector<std::byte>, BluetoothError> Send(
        std::span<const std::byte> command, const CommandLimits& limits) const;

  private:
    struct Replies;
    CommandChannel(gatt::GattCharacteristic commands, gatt::GattCharacteristic replies);
    [[nodiscard]] std::expected<std::vector<std::byte>, BluetoothError> WaitForReply(
        std::span<const std::byte> command, const CommandLimits& limits) const;

    gatt::GattCharacteristic commands_;
    gatt::GattCharacteristic replies_;
    std::shared_ptr<Replies> received_; // Shared with the Windows callback.
    gatt::GattCharacteristic::ValueChanged_revoker handler_;
};

// Bytes in hexadecimal, each after a space.
[[nodiscard]] std::string FormatBytes(std::span<const std::byte> bytes);

} // namespace switch2::bluetooth
