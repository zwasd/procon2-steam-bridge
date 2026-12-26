#pragma once

#include "switch2/core/motion_tracker.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace switch2::emulation
{

inline constexpr std::size_t kMotionPacketSize = 30;

// Builds the motion part of input report 0x09, in the layout that SDL's Switch 2 driver reads.
// Fields that SDL ignores have an unknown meaning, and are zero here.
// `elapsedTicks` counts from the previous packet. It is kept within 1 to 4095, because SDL divides
// by it.
[[nodiscard]] std::vector<std::byte> MakeMotionPacket(const core::MotionState& motion,
                                                      std::uint32_t elapsedTicks);

} // namespace switch2::emulation
