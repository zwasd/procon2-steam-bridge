#pragma once

#include "switch2/protocol/input_report.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace switch2::emulation
{

// Builds the 64-byte USB forms of the input reports, including the report ID.
// `motion` is empty or comes from MakeMotionPacket.
[[nodiscard]] std::vector<std::byte> MakeCommonReport(const protocol::CommonInputReport& state,
                                                      std::uint8_t enabledFeatures);
[[nodiscard]] std::vector<std::byte> MakeProReport(const protocol::CommonInputReport& state,
                                                   std::uint8_t counter,
                                                   std::uint8_t enabledFeatures,
                                                   std::span<const std::byte> motion);

} // namespace switch2::emulation
