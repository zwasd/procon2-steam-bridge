#pragma once

#include "switch2/protocol/command.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace switch2::protocol
{

struct AxisCalibration
{
    std::uint16_t centre{};
    std::uint16_t rangeAbove{}; // Distance from the centre to the highest position.
    std::uint16_t rangeBelow{};

    bool operator==(const AxisCalibration&) const = default;
};

struct StickCalibration
{
    AxisCalibration x;
    AxisCalibration y;

    bool operator==(const StickCalibration&) const = default;
};

enum class Stick : std::uint8_t
{
    Left,
    Right,
};

// Reads the factory calibration from the controller's memory.
[[nodiscard]] ReadCommand MakeReadStickCalibration(Stick stick);

// `block` is the 64 bytes at the stick's address. Nothing if they hold values that no working stick
// would have, such as blank memory.
[[nodiscard]] std::optional<StickCalibration> ParseStickCalibration(
    std::span<const std::byte> block);

// Nothing if the reply has the wrong form, is for the other stick, or holds values that no
// working stick would have, such as blank memory.
[[nodiscard]] std::optional<StickCalibration> ParseStickCalibrationReply(
    Stick stick, std::span<const std::byte> reply);

} // namespace switch2::protocol
