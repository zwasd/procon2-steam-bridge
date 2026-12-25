#pragma once

#include "switch2/protocol/input_report.h"
#include "switch2/protocol/stick_calibration.h"

#include <cstdint>

namespace switch2::emulation
{

// The calibration that the virtual controller reports, the same for every axis.
inline constexpr std::uint16_t kStickCentre = 2048;
inline constexpr std::uint16_t kStickRange = 1500;

// Converts a real stick's position to one that means the same for the virtual controller. A host
// may read the calibration before the real controller connects, so it cannot be changed instead.
[[nodiscard]] protocol::StickPosition ScaleStick(protocol::StickPosition position,
                                                 const protocol::StickCalibration& calibration);

} // namespace switch2::emulation
