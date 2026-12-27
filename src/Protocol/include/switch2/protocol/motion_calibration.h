#pragma once

#include "switch2/protocol/command.h"

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace switch2::protocol
{

// What the motion sensor reports while still, in radians per second for X, Y and Z.
using RotationOffset = std::array<double, 3>;

// Reads the factory calibration from the controller's memory.
[[nodiscard]] ReadCommand MakeReadRotationOffset();

// Nothing if the reply has the wrong form or holds values too large for an offset.
[[nodiscard]] std::optional<RotationOffset> ParseRotationOffsetReply(
    std::span<const std::byte> reply);

} // namespace switch2::protocol
