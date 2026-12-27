#pragma once

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/motion_calibration.h"
#include "switch2/protocol/stick_calibration.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace switch2::bluetooth
{

struct StickCalibrations
{
    protocol::StickCalibration left;
    protocol::StickCalibration right;
};

// Sends one command and returns the reply, once the controller has accepted it. The error is
// Timeout or CommandRejected only if it is still worth sending other commands.
using CommandSender = std::function<std::expected<std::vector<std::byte>, BluetoothError>(
    std::span<const std::byte> command)>;

// What can be asked of the controller by command. Get one from ControllerConnection::Commands.
class ControllerCommands
{
  public:
    explicit ControllerCommands(CommandSender send) : send_(std::move(send)) {}

    // Asks for buttons, sticks and motion in input reports. Fails if the controller rejects a
    // command or does not reply; the second command is sent only if the first is accepted.
    [[nodiscard]] std::expected<void, BluetoothError> EnableMotion() const;

    // Turns on the player lights chosen by the lowest four bits, and the others off.
    [[nodiscard]] std::expected<void, BluetoothError> SetPlayerLights(std::uint8_t lights) const;

    // Reads the factory calibration of both sticks. This changes nothing on the controller.
    [[nodiscard]] std::expected<StickCalibrations, BluetoothError> ReadStickCalibration() const;
    // Reads what the motion sensor reports while still. This changes nothing on the controller.
    [[nodiscard]] std::expected<protocol::RotationOffset, BluetoothError> ReadRotationOffset()
        const;
    // Reads what a USB host would read. Fails if either stick calibration is missing or unusable;
    // other parts are left out if the controller does not give them.
    [[nodiscard]] std::expected<protocol::ControllerData, BluetoothError> ReadControllerData()
        const;

    // Reads the version of the controller's firmware, such as 2.1.4.
    [[nodiscard]] std::expected<std::string, BluetoothError> ReadFirmwareVersion() const;

    // The addresses of the hosts that the controller knows. This only reads.
    [[nodiscard]] std::expected<std::vector<std::uint64_t>, BluetoothError> ReadPairedHosts() const;
    // Stores `hostAddress` in the controller, REPLACING the console it is paired with. Call this
    // only when the user has asked for exactly that. It checks the controller's answers first and
    // stores nothing if they are wrong. If the reply to the last command is lost, the error says
    // that the pairing may have been stored.
    [[nodiscard]] std::expected<void, BluetoothError> PairWith(std::uint64_t hostAddress) const;

    // Prepares the headphone jack for ControllerConnection::SendSound. Pro Controller 2 only.
    [[nodiscard]] std::expected<void, BluetoothError> StartSound() const;
    // Mutes the headphone jack again.
    [[nodiscard]] std::expected<void, BluetoothError> StopSound() const;

  private:
    CommandSender send_;
};

} // namespace switch2::bluetooth
