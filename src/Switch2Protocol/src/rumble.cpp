#include "switch2/protocol/rumble.h"

#include <algorithm>

namespace switch2::protocol
{
namespace
{

// The report layout is published. The values and their packing come from SDL's driver.
constexpr std::size_t kUsbReportSize = 64;
constexpr std::byte kUsbReportId{0x02};
constexpr std::size_t kLeftMotor = 1;
constexpr std::size_t kRightMotor = 17;
constexpr std::size_t kMotorSize = 16;
constexpr unsigned kSequenceMarker = 0x50;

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

MotorRumble Pack(const Tones& tones)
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

Tones Unpack(const MotorRumble& motor)
{
    const auto at = [&motor](std::size_t i) { return std::to_integer<unsigned>(motor.at(i)); };
    return {.high = {.frequency = at(0) | ((at(1) & 0x03U) << 8U),
                     .amplitude = ((at(1) & 0xFCU) << 4U) | ((at(2) & 0x0FU) << 12U)},
            .low = {.frequency = (at(2) >> 4U) | ((at(3) & 0x3FU) << 4U),
                    .amplitude = (at(3) & 0xC0U) | (at(4) << 8U)}};
}

std::optional<MotorRumble> ParseMotor(std::span<const std::byte> bytes)
{
    const auto isZero = [](std::byte value) { return value == std::byte{0}; };
    if ((std::to_integer<unsigned>(bytes[0]) & 0xF0U) != kSequenceMarker ||
        !std::ranges::all_of(bytes.subspan(1 + MotorRumble{}.size()), isZero))
    {
        return std::nullopt;
    }
    MotorRumble motor{};
    std::ranges::copy(bytes.subspan(1, motor.size()), motor.begin());
    Tones tones = Unpack(motor);
    tones.high.amplitude = std::min<unsigned>(tones.high.amplitude, kMaximumRumbleAmplitude);
    tones.low.amplitude = std::min<unsigned>(tones.low.amplitude, kMaximumRumbleAmplitude);
    return Pack(tones);
}

} // namespace

Rumble MakeRumble(std::uint16_t amplitude)
{
    const unsigned limited = std::min(amplitude, kMaximumRumbleAmplitude);
    const MotorRumble motor = Pack({.high = {.frequency = 0x187, .amplitude = limited},
                                    .low = {.frequency = 0x112, .amplitude = limited}});
    return {.left = motor, .right = motor};
}

bool IsSilent(const Rumble& rumble)
{
    const Tones left = Unpack(rumble.left);
    const Tones right = Unpack(rumble.right);
    return (left.high.amplitude | left.low.amplitude | right.high.amplitude |
            right.low.amplitude) == 0;
}

RumbleReport MakeRumbleReport(std::uint8_t sequence, const Rumble& rumble)
{
    RumbleReport report{};
    const auto marker = static_cast<std::byte>(kSequenceMarker | (sequence & 0x0FU));
    report.at(kLeftMotor) = marker;
    report.at(kRightMotor) = marker;
    std::ranges::copy(rumble.left, std::span(report).subspan(kLeftMotor + 1).begin());
    std::ranges::copy(rumble.right, std::span(report).subspan(kRightMotor + 1).begin());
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
