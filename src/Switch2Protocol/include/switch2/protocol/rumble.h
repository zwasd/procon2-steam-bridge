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

// Two frequencies and their amplitudes, packed.
using MotorRumble = std::array<std::byte, 5>;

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

// Reads the USB form of the report, including its ID, and limits the amplitudes. Accepts only what
// SDL is known to send: one set of values per motor. The meaning of the other bytes is unknown.
[[nodiscard]] std::optional<Rumble> ParseUsbRumbleReport(std::span<const std::byte> report);

} // namespace switch2::protocol
