#pragma once

#include "switch2/bluetooth/connection.h"

#include <chrono>
#include <cstddef>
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
};

struct Options
{
    Command command{Command::Help};
    std::chrono::seconds duration{};   // How long to scan or capture.
    std::optional<std::size_t> device; // Position in the scan list, starting at 1.
    bluetooth::InputReportKind report{bluetooth::InputReportKind::Common};
    std::filesystem::path output; // Empty: choose a name from the current time.
    bool showAddresses{};
};

inline constexpr std::string_view kUsage =
    R"(Switch2BluetoothDiagnostic: examine a Switch 2 controller over Bluetooth LE

  scan      List nearby controllers (listens only)
  inspect   Connect and list GATT services and characteristics
  capture   Record raw input reports to a CSV file

Options:
  --seconds N        How long to scan (default 10) or capture (default 30)
  --device N         Which controller to use, if a scan finds several
  --report 05|09     Input report: 05 common (default), 09 Pro Controller 2
  --output FILE      Capture file; an existing file is never overwritten
  --show-addresses   Print full Bluetooth addresses instead of redacting them

Do not pair the controller in Windows Settings. Hold its sync button until the
lights sweep, then run a command. Press Ctrl+C to stop early.
)";

// `arguments` excludes the program name. The error is a message for the user.
[[nodiscard]] std::expected<Options, std::string> ParseOptions(
    std::span<const std::string_view> arguments);

} // namespace switch2::diagnostic
