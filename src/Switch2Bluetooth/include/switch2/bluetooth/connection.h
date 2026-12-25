#pragma once

#include "switch2/bluetooth/types.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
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

// Called on a Windows thread-pool thread. It must return quickly and must not call back into
// the ControllerConnection.
using InputCallback = std::function<void(InputReport)>;

// A direct GATT connection. It never pairs, because these controllers disconnect when a host
// starts standard Bluetooth pairing. The only value it writes to the controller is the standard
// notification setting for the chosen input report.
class ControllerConnection
{
  public:
    [[nodiscard]] static std::expected<ControllerConnection, BluetoothError> Open(
        const DiscoveredController& controller);

    ~ControllerConnection();
    ControllerConnection(ControllerConnection&& other) noexcept;
    ControllerConnection& operator=(ControllerConnection&& other) noexcept;
    ControllerConnection(const ControllerConnection&) = delete;
    ControllerConnection& operator=(const ControllerConnection&) = delete;

    [[nodiscard]] std::expected<std::vector<GattServiceInfo>, BluetoothError> ListServices() const;
    [[nodiscard]] std::expected<LinkParameters, BluetoothError> CurrentLinkParameters() const;
    [[nodiscard]] bool IsPairedInWindows() const;
    // True once the link has dropped, even if Windows has since reconnected.
    [[nodiscard]] bool WasDisconnected() const;

    [[nodiscard]] std::expected<void, BluetoothError> StartInput(InputReportKind kind,
                                                                 InputCallback callback);
    void StopInput() noexcept;

  private:
    struct Impl;
    explicit ControllerConnection(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace switch2::bluetooth
