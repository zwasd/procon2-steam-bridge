#pragma once

#include "switch2/bluetooth/types.h"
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

// A direct GATT connection. It never pairs, because these controllers disconnect when a host
// starts standard Bluetooth pairing. It writes only standard notification
// settings, the two commands that turn on motion data, the three that read calibration, and rumble.
// Commands are sent only by EnableMotion, ReadStickCalibration and ReadRotationOffset.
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

    [[nodiscard]] std::expected<void, BluetoothError> StartInput(InputReportKind kind,
                                                                 InputCallback callback);
    void StopInput() noexcept;

    // Asks for buttons, sticks and motion in input reports. Fails if the controller rejects a
    // command or does not reply; the second command is sent only if the first is accepted.
    [[nodiscard]] std::expected<void, BluetoothError> EnableMotion();

    // Reads the factory calibration of both sticks. This changes nothing on the controller.
    [[nodiscard]] std::expected<StickCalibrations, BluetoothError> ReadStickCalibration();
    // Reads what the motion sensor reports while still. This changes nothing on the controller.
    [[nodiscard]] std::expected<protocol::RotationOffset, BluetoothError> ReadRotationOffset();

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
