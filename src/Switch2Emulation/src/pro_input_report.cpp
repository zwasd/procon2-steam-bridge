#include "switch2/emulation/pro_input_report.h"

#include "byte_writer.h"
#include "switch2/emulation/descriptors.h"

#include <array>

namespace switch2::emulation
{
namespace
{

using protocol::Button;
using protocol::StickPosition;

// Report 0x09 has its own button order. The position here is the bit number.
constexpr std::array kProButtons{
    Button::B,         Button::A,    Button::Y,          Button::X,    Button::R,
    Button::Zr,        Button::Plus, Button::RightStick, Button::Down, Button::Right,
    Button::Left,      Button::Up,   Button::L,          Button::Zl,   Button::Minus,
    Button::LeftStick, Button::Home, Button::Capture,    Button::Gr,   Button::Gl,
    Button::C,
};

constexpr std::uint8_t kRumbleFeature = 0x20;
constexpr unsigned kPluggedInAndFull = 0x01U | (9U << 2U);

void AppendStick(Bytes& bytes, StickPosition stick)
{
    const unsigned x = stick.x & 0xFFFU;
    const unsigned y = stick.y & 0xFFFU;
    AppendByte(bytes, x);
    AppendByte(bytes, (x >> 8U) | (y << 4U));
    AppendByte(bytes, y >> 4U);
}

} // namespace

std::vector<std::byte> MakeCommonReport(const protocol::CommonInputReport& state)
{
    Bytes report{std::byte{0x05}};
    AppendLittle32(report, state.timestampMilliseconds);
    AppendLittle32(report, state.buttons);
    AppendZeros(report, 2);
    AppendStick(report, state.leftStick);
    AppendStick(report, state.rightStick);
    AppendZeros(report, 15);
    AppendLittle16(report, state.batteryMillivolts);
    report.resize(kPacketSize);
    return report;
}

std::vector<std::byte> MakeProReport(const protocol::CommonInputReport& state, std::uint8_t counter,
                                     std::uint8_t enabledFeatures)
{
    std::uint32_t buttons = 0;
    for (std::size_t bit = 0; bit < kProButtons.size(); ++bit)
    {
        buttons |= state.IsPressed(kProButtons.at(bit)) ? 1U << bit : 0U;
    }

    Bytes report{std::byte{0x09}};
    AppendByte(report, counter);
    AppendByte(report, kPluggedInAndFull);
    AppendLittle16(report, buttons);
    AppendByte(report, buttons >> 16U);
    AppendStick(report, state.leftStick);
    AppendStick(report, state.rightStick);
    AppendByte(report, (enabledFeatures & kRumbleFeature) != 0 ? 0x38 : 0x30);
    report.resize(kPacketSize); // Leaves the motion length at zero.
    return report;
}

} // namespace switch2::emulation
