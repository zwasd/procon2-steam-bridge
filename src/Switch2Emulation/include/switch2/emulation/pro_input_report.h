#pragma once

#include "switch2/protocol/input_report.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace switch2::emulation
{

// Builds the 64-byte USB forms of the input reports, including the report ID.
// Neither carries motion yet: the packed format in report 0x09 is only partly understood.
[[nodiscard]] std::vector<std::byte> MakeCommonReport(const protocol::CommonInputReport& state);
[[nodiscard]] std::vector<std::byte> MakeProReport(const protocol::CommonInputReport& state,
                                                   std::uint8_t counter,
                                                   std::uint8_t enabledFeatures);

} // namespace switch2::emulation
