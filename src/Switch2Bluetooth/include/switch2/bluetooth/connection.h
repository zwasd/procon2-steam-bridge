#pragma once

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/motion_calibration.h"
#include "switch2/protocol/rumble.h"
#include "switch2/protocol/stick_calibration.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace switch2::bluetooth
{

struct GattDescriptorInfo
{
    std::string uuid;
    std::uint16_t handle{};
};

struct GattCharacteristicInfo
{
    std::string uuid;
    std::uint16_t handle{};
    std::vector<std::string> properties;
    std::vector<GattDescriptorInfo> descriptors;
    std::optional<BluetoothError> error; // Set if Windows would not list the descriptors.
};

struct GattServiceInfo
{
    std::string uuid;
    std::uint16_t handle{};
    std::vector<GattCharacteristicInfo> characteristics;
    std::optional<BluetoothError> error; // Set if Windows would not list the contents.
};

struct LinkParameters
{
    std::chrono::microseconds connectionInterval{};
    std::uint16_t peripheralLatency{};
};

enum class InputReportKind : std::uint8_t
{
    Common = 0x05,        // Offered by every Switch 2 controller.
    ProController = 0x09, // Pro Controller 2 only.
};

struct InputReport
{
    std::chrono::steady_clock::time_point receivedAt;
    std::vector<std::byte> data; // Raw report, without a report ID.
};

struct StickCalibrations
{
    protocol::StickCalibration left;
    protocol::StickCalibration right;
};

// Called on a Windows thread-pool thread. It must return quickly and must not call back into
// the ControllerConnection.
using InputCallback = std::function<void(InputReport)>;

// A direct GATT connection. It never uses standard Bluetooth pairing, because these controllers
// disconnect when a host starts it. Opening it changes nothing on the controller. Every write is
// listed in docs/BLUETOOTH_PROTOCOL.md; only PairWith stores anything in the controller.
// A stop request ends any operation that is waiting for the controller.
class ControllerConnection
{
  public:
    [[nodiscard]] static std::expected<ControllerConnection, BluetoothError> Open(
        const DiscoveredController& controller, std::stop_token stopToken);

    ~ControllerConnection();
    ControllerConnection(ControllerConnection&& other) noexcept;
    ControllerConnection& operator=(ControllerConnection&& other) noexcept;
    ControllerConnection(const ControllerConnection&) = delete;
    ControllerConnection& operator=(const ControllerConnection&) = delete;

    // Failures inside one service or characteristic are recorded there. Stops after a minute.
    [[nodiscard]] std::expected<std::vector<GattServiceInfo>, BluetoothError> ListServices() const;
    [[nodiscard]] std::expected<LinkParameters, BluetoothError> CurrentLinkParameters() const;
    // False if Windows refused the request for a shorter connection interval.
    [[nodiscard]] bool FasterLinkAccepted() const;
    [[nodiscard]] bool IsPairedInWindows() const;
    // True once the link has dropped, even if Windows has since reconnected.
    [[nodiscard]] bool WasDisconnected() const;

    // For the ProController kind, this first asks for its full report rate, as the console does.
    [[nodiscard]] std::expected<void, BluetoothError> StartInput(InputReportKind kind,
                                                                 InputCallback callback);
    void StopInput() noexcept;
    // False if the controller refused the full report rate. Input still works, perhaps more slowly.
    [[nodiscard]] bool ReportRateAccepted() const;

    // Asks for buttons, sticks and motion in input reports. Fails if the controller rejects a
    // command or does not reply; the second command is sent only if the first is accepted.
    [[nodiscard]] std::expected<void, BluetoothError> EnableMotion();

    // Reads the factory calibration of both sticks. This changes nothing on the controller.
    [[nodiscard]] std::expected<StickCalibrations, BluetoothError> ReadStickCalibration();
    // Reads what the motion sensor reports while still. This changes nothing on the controller.
    [[nodiscard]] std::expected<protocol::RotationOffset, BluetoothError> ReadRotationOffset();

    // Reads what a USB host would read. Fails if either stick calibration is missing or unusable;
    // other parts are left out if the controller does not give them.
    [[nodiscard]] std::expected<protocol::ControllerData, BluetoothError> ReadControllerData();

    // Turns on the player lights chosen by the lowest four bits, and the others off.
    [[nodiscard]] std::expected<void, BluetoothError> SetPlayerLights(std::uint8_t lights);

    // The addresses of the hosts that the controller knows. This only reads.
    [[nodiscard]] std::expected<std::vector<std::uint64_t>, BluetoothError> ReadPairedHosts();
    // Stores `hostAddress` in the controller, REPLACING the console it is paired with. Call this
    // only when the user has asked for exactly that. It checks the controller's answers first and
    // stores nothing if they are wrong.
    [[nodiscard]] std::expected<void, BluetoothError> PairWith(std::uint64_t hostAddress);

    // Pro Controller 2 only; fails on others, which lack the characteristic. The controller does
    // not confirm it. Works after a stop request too, so that a vibration can always be ended.
    [[nodiscard]] std::expected<void, BluetoothError> SendRumble(
        const protocol::RumbleReport& report);

  private:
    struct Impl;
    explicit ControllerConnection(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace switch2::bluetooth
