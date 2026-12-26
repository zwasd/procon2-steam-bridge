#pragma once

#include <cstddef>
#include <span>

namespace switch2::fuzz
{

// Each takes any bytes at all, as if they came from outside the program. They end the program if a
// result breaks a rule that the rest of the code relies on.

// Advertisements and input reports, up to the reports that the virtual controller makes from them.
void BluetoothReports(std::span<const std::byte> data);

// Replies to commands, including the calibration and pairing data in them.
void BluetoothReplies(std::span<const std::byte> data);

// The file that lists the controllers used before.
void SavedControllers(std::span<const std::byte> data);

// Everything that a USB/IP client sends. The first byte chooses how the rest is split up, and
// whether the client has already attached the controller.
void UsbipClient(std::span<const std::byte> data);

} // namespace switch2::fuzz
