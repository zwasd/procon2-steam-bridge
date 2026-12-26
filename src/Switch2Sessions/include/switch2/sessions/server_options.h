#pragma once

#include "switch2/common/selection.h"
#include "switch2/sessions/controller_link.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace switch2::sessions
{

// Port 3240 is the usual one, but usbipd-win may already be using it.
inline constexpr std::uint16_t kDefaultPort = 3241;

inline constexpr std::string_view kUsage =
    R"(Switch2VirtualController: a virtual Switch 2 Pro Controller for USB/IP clients

For testing. To play, start Switch2Tray instead: it finds your controllers and
remembers them. Close it first, or give this program another port.

Accepts connections from this PC only. It installs nothing. A separate USB/IP
client, such as usbip-win2, must attach the controller to Windows.

Options:
  --port N   Port to listen on (default 3241)
  --bluetooth
             Use the buttons, sticks, motion and rumble of a real Pro Controller 2,
             once it is in pairing mode, or once you press a button if it is paired
             with this PC. Only that one is accepted until a restart.
             The host sees a made-up serial number and calibration.
             Steam may turn these into mouse clicks and key presses.
  --device 01:02:03:04:05:06
             The same, but only for the controller with this address. Switch2Tray
             shows it under Settings.
  --attach   Attach the controller with usbip-win2, which must already be installed.
             With --bluetooth, this waits until the controller is connected. If the
             controller is away for 30 seconds, it is removed until it comes back.
  --native-input
             With --bluetooth, forward the controller's own reports, serial number and
             calibration. For testing only: Steam cannot read most of the motion data,
             which the controller sends in another form over Bluetooth.
  --sound    With --bluetooth, also play this PC's sound through the headphone jack
             of the controller. With --device, at the volume set in Switch2Tray.
  --demo     Press each button in turn and move the sticks. Steam may turn these
             into mouse clicks and key presses, so close other programs first.

Press Ctrl+C to stop.
)";

struct Options
{
    std::uint16_t port{kDefaultPort};
    bool demo{};
    bool bluetooth{};
    bool attach{};
    bool sound{};
    InputMode mode{InputMode::Rebuilt};
    std::optional<common::DeviceSelector> device;
    bool help{};
    bool quiet{};       // The tray shows what happens, so print nothing.
    unsigned number{1}; // Gives each controller its own serial number.
};

// `arguments` excludes the program name. The error is a message for the user.
[[nodiscard]] std::expected<Options, std::string> ParseOptions(
    std::span<const std::string_view> arguments);

} // namespace switch2::sessions
