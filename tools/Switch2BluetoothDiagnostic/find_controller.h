#pragma once

#include "options.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"

#include <chrono>
#include <cstddef>
#include <expected>
#include <ratio>
#include <span>
#include <string>
#include <vector>

// What several commands share.
namespace switch2::diagnostic
{

using Result = std::expected<void, std::string>;
using Milliseconds = std::chrono::duration<double, std::milli>;

[[nodiscard]] std::string FormatBytes(std::span<const std::byte> bytes);
[[nodiscard]] bluetooth::AddressDisplay AddressDisplayFor(const Options& options);

// Scans and prints what it finds.
[[nodiscard]] std::expected<std::vector<bluetooth::DiscoveredController>, std::string>
FindControllers(bluetooth::ScanOptions scan, const Options& options);
// Waits for the controller that the options name, or for the only one that is ready.
[[nodiscard]] std::expected<bluetooth::ControllerConnection, std::string> ConnectToController(
    const Options& options);
void PrintLinkParameters(const bluetooth::ControllerConnection& connection);

} // namespace switch2::diagnostic
