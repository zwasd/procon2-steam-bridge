#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>

namespace switch2::protocol
{

// The input reports a Pro Controller 2 can send. Values are the report IDs.
enum class InputReportKind : std::uint8_t
{
    Common = 0x05,        // Offered by every Switch 2 controller.
    ProController = 0x09, // Pro Controller 2 only.
};

// Values are bits in the button field of input report 0x05.
enum class Button : std::uint32_t
{
    Y = 1U << 0U,
    X = 1U << 1U,
    B = 1U << 2U,
    A = 1U << 3U,
    SrRight = 1U << 4U, // SR and SL exist only on Joy-Cons.
    SlRight = 1U << 5U,
    R = 1U << 6U,
    Zr = 1U << 7U,
    Minus = 1U << 8U,
    Plus = 1U << 9U,
    RightStick = 1U << 10U,
    LeftStick = 1U << 11U,
    Home = 1U << 12U,
    Capture = 1U << 13U,
    C = 1U << 14U,
    Down = 1U << 16U,
    Up = 1U << 17U,
    Right = 1U << 18U,
    Left = 1U << 19U,
    SrLeft = 1U << 20U,
    SlLeft = 1U << 21U,
    L = 1U << 22U,
    Zl = 1U << 23U,
    Gr = 1U << 24U,
    Gl = 1U << 25U,
    Headset = 1U << 28U, // A headset is connected; not a button.
};

// Raw 12-bit position, 0 to 4095. The centre and range differ between controllers.
struct StickPosition
{
    std::uint16_t x{};
    std::uint16_t y{};
};

// Raw sensor values. All zero until the controller is asked for motion.
struct MotionSample
{
    std::uint32_t timestampMicroseconds{};
    std::int16_t temperature{};
    std::array<std::int16_t, 3> acceleration{}; // X, Y, Z.
    std::array<std::int16_t, 3> rotation{};     // X, Y, Z.

    [[nodiscard]] bool IsPresent() const;
};

struct CommonInputReport
{
    std::uint32_t timestampMilliseconds{}; // The controller's own clock.
    std::uint32_t buttons{};               // Includes any bits we do not recognise.
    StickPosition leftStick;
    StickPosition rightStick;
    std::uint16_t batteryMillivolts{};
    MotionSample motion;

    [[nodiscard]] bool IsPressed(Button button) const;
};

enum class InputReportError : std::uint8_t
{
    Truncated,
};

// Parses input report 0x05, which every Switch 2 controller can send. `data` excludes the report
// ID, as Bluetooth does.
[[nodiscard]] std::expected<CommonInputReport, InputReportError> ParseCommonInputReport(
    std::span<const std::byte> data);

// Whether report 0x09 of the Pro Controller 2 carries packed motion data. It is not in every
// report.
[[nodiscard]] bool ProReportHasMotion(std::span<const std::byte> data);

struct PowerState
{
    static constexpr unsigned kFullLevel = 9;

    unsigned level{}; // 0 to kFullLevel.
    bool charging{};
    bool externalPower{};
};

// Reads the battery's state from report 0x09. Nothing if the report is too short, empty or makes no
// sense.
[[nodiscard]] std::optional<PowerState> ParsePowerState(std::span<const std::byte> data);

// "unknown" for a value that is not exactly one known button.
[[nodiscard]] std::string_view ToString(Button button);

} // namespace switch2::protocol
