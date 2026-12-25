#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace switch2::protocol
{

// Output report 0x02 of the Pro Controller 2, in its Bluetooth form.
using RumbleReport = std::array<std::byte, 42>;

// The strongest that SDL ever sends. The controller's own limit is unknown.
inline constexpr std::uint16_t kMaximumRumbleAmplitude = 29000;

// One motor's part of the report, with a zero counter: a marker, then three entries of five bytes.
// An entry packs two frequencies and their amplitudes. SDL uses only the first one.
using MotorRumble = std::array<std::byte, 16>;

struct Rumble
{
    MotorRumble left{};
    MotorRumble right{};

    bool operator==(const Rumble&) const = default;
};

// Vibrates both motors equally, at the two frequencies that SDL uses. An amplitude of 0 stops them,
// and higher ones than the maximum are reduced to it.
[[nodiscard]] Rumble MakeRumble(std::uint16_t amplitude);
[[nodiscard]] bool IsSilent(const Rumble& rumble);

// `sequence` must go up by one per report.
[[nodiscard]] RumbleReport MakeRumbleReport(std::uint8_t sequence, const Rumble& rumble);

// Reads the USB form of the report, including its ID, and limits every amplitude. Nothing else is
// changed, so all three entries of each motor are kept.
[[nodiscard]] std::optional<Rumble> ParseUsbRumbleReport(std::span<const std::byte> report);

} // namespace switch2::protocol
