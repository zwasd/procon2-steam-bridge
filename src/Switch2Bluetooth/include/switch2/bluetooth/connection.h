#pragma once

#include "switch2/bluetooth/controller_commands.h"
#include "switch2/bluetooth/gatt_info.h"
#include "switch2/bluetooth/types.h"
#include "switch2/protocol/headset_audio.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <stop_token>
#include <vector>

namespace switch2::bluetooth
{

struct LinkParameters
{
    std::chrono::microseconds connectionInterval{};
    std::uint16_t peripheralLatency{};
};

struct InputReport
{
    std::chrono::steady_clock::time_point receivedAt;
    std::vector<std::byte> data; // Raw report, without a report ID.
};

// Called on a Windows thread-pool thread. It must return quickly and must not call back into
// the ControllerConnection.
using InputCallback = std::function<void(InputReport)>;

// A direct GATT connection. It never uses standard Bluetooth pairing, because these controllers
// disconnect when a host starts it. Opening it changes nothing on the controller. Every write is
// listed in docs/BLUETOOTH_PROTOCOL.md; only ControllerCommands::PairWith stores anything in the
// controller. A stop request ends any operation that is waiting for the controller.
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
    [[nodiscard]] std::expected<void, BluetoothError> StartInput(protocol::InputReportKind kind,
                                                                 InputCallback callback);
    void StopInput() noexcept;
    // False if the controller refused the full report rate. Input still works, perhaps more slowly.
    [[nodiscard]] bool ReportRateAccepted() const;

    // Everything that is asked by command. It must not be used after this connection has closed.
    [[nodiscard]] ControllerCommands Commands();
    // The same, but a stop request does not end these. Only for turning something off again. Gives
    // up sooner, because the user is waiting for the end.
    [[nodiscard]] ControllerCommands FinalCommands();

    // Pro Controller 2 only; fails on others, which lack the characteristic. The controller does
    // not confirm it. Works after a stop request too, so that a vibration can always be ended.
    [[nodiscard]] std::expected<void, BluetoothError> SendRumble(
        const protocol::RumbleReport& report);

    // Pro Controller 2 only. Turns on report 0x09 until one has arrived, for its battery state,
    // because the controller refuses to have it read. Other input stays on. Can take over a second.
    // Fails if StartInput already uses that report.
    [[nodiscard]] std::expected<std::vector<std::byte>, BluetoothError> ReceiveProReport();

    // Call this before the first SendSound, because it takes a while. Changes nothing.
    [[nodiscard]] std::expected<void, BluetoothError> PrepareSound();
    // Sends half a packet of sound to the headphone jack, after ControllerCommands::StartSound. It
    // does not wait, because the next half may be due before this one has left. Fails if an earlier
    // half failed or too many are still waiting. Another thread may use this and WaitingSounds
    // while one uses the rest, once PrepareSound has returned.
    [[nodiscard]] std::expected<void, BluetoothError> SendSound(const protocol::HeadsetWrite& half);
    // How many halves Windows has not sent yet. The error says that an earlier one failed.
    [[nodiscard]] std::expected<std::size_t, BluetoothError> WaitingSounds();

  private:
    struct Impl;
    explicit ControllerConnection(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace switch2::bluetooth
