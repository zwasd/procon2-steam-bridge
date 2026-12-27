#include "switch2/protocol/rumble.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace switch2::protocol
{
namespace
{

// The report layout is published. The values and their packing come from SDL's driver.
constexpr std::size_t kUsbReportSize = 64;
constexpr std::byte kUsbReportId{0x02};
constexpr std::size_t kLeftMotor = 1;
constexpr std::size_t kRightMotor = 17;
constexpr std::size_t kMotorSize = MotorRumble{}.size();
constexpr std::size_t kEntries = 3;
constexpr std::size_t kEntrySize = 5;
static_assert(kMotorSize == 1 + (kEntries * kEntrySize));
constexpr std::byte kMarker{0x50};
// Every known marker has this bit. Its other high bits may count the entries in use.
constexpr std::byte kMarkerBit{0x40};
constexpr std::byte kCounterBits{0x0F};

using Entry = std::array<std::byte, kEntrySize>;

struct Tone
{
    unsigned frequency{};
    unsigned amplitude{}; // 16 bits, but the lowest six are not sent.
};

struct Tones
{
    Tone high;
    Tone low;
};

// Adapted from EncodeHDRumble in SDL's Switch 2 driver. See THIRD_PARTY_NOTICES.txt.
Entry Pack(const Tones& tones)
{
    const auto& [high, low] = tones;
    return {
        static_cast<std::byte>(high.frequency & 0xFFU),
        static_cast<std::byte>(((high.amplitude >> 4U) & 0xFCU) | (high.frequency >> 8U)),
        static_cast<std::byte>((high.amplitude >> 12U) | ((low.frequency << 4U) & 0xF0U)),
        static_cast<std::byte>((low.amplitude & 0xC0U) | (low.frequency >> 4U)),
        static_cast<std::byte>(low.amplitude >> 8U),
    };
}

Tones Unpack(std::span<const std::byte> entry)
{
    const auto at = [entry](std::size_t i) { return std::to_integer<unsigned>(entry[i]); };
    return {.high = {.frequency = at(0) | ((at(1) & 0x03U) << 8U),
                     .amplitude = ((at(1) & 0xFCU) << 4U) | ((at(2) & 0x0FU) << 12U)},
            .low = {.frequency = (at(2) >> 4U) | ((at(3) & 0x3FU) << 4U),
                    .amplitude = (at(3) & 0xC0U) | (at(4) << 8U)}};
}

template <typename Motor> auto EntryOf(Motor& motor, std::size_t index)
{
    return std::span(motor).subspan(1 + (index * kEntrySize), kEntrySize);
}

std::optional<MotorRumble> ParseMotor(std::span<const std::byte> bytes)
{
    if ((bytes[0] & kMarkerBit) == std::byte{} || (bytes[0] & std::byte{0x80}) != std::byte{})
    {
        return std::nullopt;
    }
    MotorRumble motor{};
    std::ranges::copy(bytes, motor.begin());
    motor[0] &= ~kCounterBits;
    for (std::size_t i = 0; i < kEntries; ++i)
    {
        const auto entry = EntryOf(motor, i);
        Tones tones = Unpack(entry);
        tones.high.amplitude = std::min<unsigned>(tones.high.amplitude, kMaximumRumbleAmplitude);
        tones.low.amplitude = std::min<unsigned>(tones.low.amplitude, kMaximumRumbleAmplitude);
        std::ranges::copy(Pack(tones), entry.begin());
    }
    return motor;
}

bool IsSilent(const MotorRumble& motor)
{
    for (std::size_t i = 0; i < kEntries; ++i)
    {
        const Tones tones = Unpack(EntryOf(motor, i));
        if ((tones.high.amplitude | tones.low.amplitude) != 0)
        {
            return false;
        }
    }
    return true;
}

} // namespace

Rumble MakeRumble(std::uint16_t amplitude)
{
    const unsigned limited = std::min(amplitude, kMaximumRumbleAmplitude);
    MotorRumble motor{kMarker};
    std::ranges::copy(Pack({.high = {.frequency = 0x187, .amplitude = limited},
                            .low = {.frequency = 0x112, .amplitude = limited}}),
                      EntryOf(motor, 0).begin());
    return {.left = motor, .right = motor};
}

bool IsSilent(const Rumble& rumble)
{
    return IsSilent(rumble.left) && IsSilent(rumble.right);
}

RumbleReport MakeRumbleReport(std::uint8_t sequence, const Rumble& rumble)
{
    RumbleReport report{};
    std::ranges::copy(rumble.left, std::span(report).subspan(kLeftMotor).begin());
    std::ranges::copy(rumble.right, std::span(report).subspan(kRightMotor).begin());
    const auto counter = std::byte{sequence} & kCounterBits;
    report.at(kLeftMotor) |= counter;
    report.at(kRightMotor) |= counter;
    return report;
}

std::optional<Rumble> ParseUsbRumbleReport(std::span<const std::byte> report)
{
    if (report.size() != kUsbReportSize || report[0] != kUsbReportId)
    {
        return std::nullopt;
    }
    const auto left = ParseMotor(report.subspan(kLeftMotor, kMotorSize));
    const auto right = ParseMotor(report.subspan(kRightMotor, kMotorSize));
    if (!left || !right)
    {
        return std::nullopt;
    }
    return Rumble{.left = *left, .right = *right};
}

} // namespace switch2::protocol
