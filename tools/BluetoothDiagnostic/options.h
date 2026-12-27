#pragma once

#include "switch2/bluetooth/connection.h"
#include "switch2/common/selection.h"

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace switch2::diagnostic
{

enum class Command : std::uint8_t
{
    Help,
    Scan,
    Inspect,
    Capture,
    Rumble,
    Battery,
    Sound,
    Pair,
};

struct Options
{
    Command command{Command::Help};
    std::chrono::seconds duration{}; // How long to scan or capture.
    std::optional<common::DeviceSelector> device;
    protocol::InputReportKind report{protocol::InputReportKind::Common};
    std::filesystem::path output; // Empty: choose a name from the current time.
    bool motion{};
    bool showAddresses{};
    bool replaceConsole{};
    std::filesystem::path sound; // Encoded packets, see sound_file.h.
    bool sendSound{};
};

inline constexpr std::string_view kUsage =
    R"(Switch2BluetoothDiagnostic: examine a Switch 2 controller over Bluetooth LE

  scan      List nearby controllers (listens only)
  inspect   Connect and list GATT services and characteristics
  capture   Record raw input reports to a CSV file
  rumble    Vibrate a Pro Controller 2 weakly for half a second
  battery   Read the battery level of a Pro Controller 2 a few times
  sound     Show what would be sent to play a sound file through the headphone jack of a
            Pro Controller 2. With --send, connect and play it
  pair      Show which hosts a Pro Controller 2 is paired with. With --replace-console,
            pair it with this PC instead, so that any button reconnects it

Options:
  --seconds N        How long to scan (default 10) or capture (default 30)
  --device XX        Controller to use: the last two characters of its address,
                     or the full address (all but scan)
  --report 05|09     Input report: 05 common (default), 09 Pro Controller 2 (capture)
  --motion           Turn on motion data first. This sends the controller two commands
                     (capture)
  --replace-console  Really pair. The controller forgets its console until you pair
                     it there again, for example with a USB cable (pair)
  --file FILE        Encoded sound: one packet of 480 hexadecimal digits per line (sound)
  --send             Really send the sound commands and the sound (sound)
  --output FILE      Capture file; an existing file is never overwritten (capture)
  --show-addresses   Print full Bluetooth addresses instead of redacting them

Do not pair the controller in Windows Settings. All but scan wait for you
to hold its sync button until the lights sweep, or to press any button if it is
paired with this PC. Press Ctrl+C to stop early, or
twice to stop at once.
)";

// `arguments` excludes the program name. The error is a message for the user.
[[nodiscard]] std::expected<Options, std::string> ParseOptions(
    std::span<const std::string_view> arguments);

} // namespace switch2::diagnostic
