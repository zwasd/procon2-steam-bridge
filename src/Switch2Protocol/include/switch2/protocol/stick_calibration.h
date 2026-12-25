#pragma once

#include <array>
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

using ReadCommand = std::array<std::byte, 16>;

// Reads the factory calibration from the controller's memory. These are the only two places that
// this library can read, and it cannot write to any.
[[nodiscard]] ReadCommand MakeReadStickCalibration(Stick stick);

// Nothing if the reply has the wrong form, is for the other stick, or holds values that no
// working stick would have, such as blank memory.
[[nodiscard]] std::optional<StickCalibration> ParseStickCalibrationReply(
    Stick stick, std::span<const std::byte> reply);

} // namespace switch2::protocol
