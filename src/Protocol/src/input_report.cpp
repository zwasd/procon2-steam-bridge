#include "switch2/protocol/input_report.h"

#include "byte_reader.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace switch2::protocol
{
namespace
{

// Published by github.com/ndeadly/switch2_controller_research. docs/BLUETOOTH_PROTOCOL.md lists
// what we have confirmed.
constexpr std::size_t kReportSize = 63;
constexpr std::size_t kTimestampOffset = 0;
constexpr std::size_t kButtonsOffset = 4;
constexpr std::size_t kLeftStickOffset = 10;
constexpr std::size_t kRightStickOffset = 13;
constexpr std::size_t kBatteryOffset = 31;
constexpr std::size_t kMotionOffset = 42;

// Two 12-bit values packed into three bytes.
StickPosition ReadStick(std::span<const std::byte> data, std::size_t offset)
{
    const unsigned low = ReadUint16LittleEndian(data, offset);
    const unsigned high = ReadUint16LittleEndian(data, offset + 1);
    return {.x = static_cast<std::uint16_t>(low & 0xFFFU),
            .y = static_cast<std::uint16_t>(high >> 4U)};
}

std::int16_t ReadInt16LittleEndian(std::span<const std::byte> data, std::size_t offset)
{
    return static_cast<std::int16_t>(ReadUint16LittleEndian(data, offset));
}

MotionSample ReadMotion(std::span<const std::byte> data)
{
    return {.timestampMicroseconds = ReadUint32LittleEndian(data, 0),
            .temperature = ReadInt16LittleEndian(data, 4),
            .acceleration = {ReadInt16LittleEndian(data, 6), ReadInt16LittleEndian(data, 8),
                             ReadInt16LittleEndian(data, 10)},
            .rotation = {ReadInt16LittleEndian(data, 12), ReadInt16LittleEndian(data, 14),
                         ReadInt16LittleEndian(data, 16)}};
}

} // namespace

bool MotionSample::IsPresent() const
{
    // Gravity means that a working accelerometer never reads zero on every axis for long.
    return acceleration != std::array<std::int16_t, 3>{};
}

bool CommonInputReport::IsPressed(Button button) const
{
    return (buttons & std::to_underlying(button)) != 0;
}

std::expected<CommonInputReport, InputReportError> ParseCommonInputReport(
    std::span<const std::byte> data)
{
    if (data.size() < kReportSize)
    {
        return std::unexpected(InputReportError::Truncated);
    }
    return CommonInputReport{.timestampMilliseconds =
                                 ReadUint32LittleEndian(data, kTimestampOffset),
                             .buttons = ReadUint32LittleEndian(data, kButtonsOffset),
                             .leftStick = ReadStick(data, kLeftStickOffset),
                             .rightStick = ReadStick(data, kRightStickOffset),
                             .batteryMillivolts = ReadUint16LittleEndian(data, kBatteryOffset),
                             .motion = ReadMotion(data.subspan(kMotionOffset))};
}

bool ProReportHasMotion(std::span<const std::byte> data)
{
    constexpr std::size_t kMotionLengthOffset = 14; // Published.
    return data.size() > kMotionLengthOffset && data[kMotionLengthOffset] != std::byte{0};
}

std::optional<PowerState> ParsePowerState(std::span<const std::byte> data)
{
    // Published. The same offsets as in the USB report, but without the report ID.
    constexpr std::size_t kPowerOffset = 1;
    constexpr std::size_t kSticksOffset = 5;
    constexpr std::size_t kSticksSize = 6;
    if (data.size() < kSticksOffset + kSticksSize)
    {
        return std::nullopt;
    }
    // Both sticks fully down and left means that the controller has not filled in the report.
    if (std::ranges::all_of(data.subspan(kSticksOffset, kSticksSize),
                            [](std::byte value) { return value == std::byte{}; }))
    {
        return std::nullopt;
    }
    const auto power = std::to_integer<unsigned>(data[kPowerOffset]);
    const PowerState state{.level = (power >> 2U) & 0x0FU,
                           .charging = (power & 0x02U) != 0,
                           .externalPower = (power & 0x01U) != 0};
    return state.level <= PowerState::kFullLevel ? std::optional(state) : std::nullopt;
}

std::string_view ToString(Button button)
{
    switch (button)
    {
    case Button::Y:
        return "Y";
    case Button::X:
        return "X";
    case Button::B:
        return "B";
    case Button::A:
        return "A";
    case Button::SrRight:
        return "SR (right)";
    case Button::SlRight:
        return "SL (right)";
    case Button::R:
        return "R";
    case Button::Zr:
        return "ZR";
    case Button::Minus:
        return "Minus";
    case Button::Plus:
        return "Plus";
    case Button::RightStick:
        return "Right stick";
    case Button::LeftStick:
        return "Left stick";
    case Button::Home:
        return "Home";
    case Button::Capture:
        return "Capture";
    case Button::C:
        return "C";
    case Button::Down:
        return "Down";
    case Button::Up:
        return "Up";
    case Button::Right:
        return "Right";
    case Button::Left:
        return "Left";
    case Button::SrLeft:
        return "SR (left)";
    case Button::SlLeft:
        return "SL (left)";
    case Button::L:
        return "L";
    case Button::Zl:
        return "ZL";
    case Button::Gr:
        return "GR";
    case Button::Gl:
        return "GL";
    case Button::Headset:
        return "Headset";
    }
    return "unknown";
}

} // namespace switch2::protocol
