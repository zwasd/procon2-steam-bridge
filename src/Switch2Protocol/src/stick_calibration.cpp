#include "switch2/protocol/stick_calibration.h"

#include "byte_reader.h"

namespace switch2::protocol
{
namespace
{

// Published by github.com/ndeadly/switch2_controller_research. The order of the values comes from
// SDL's Switch 2 driver.
constexpr std::size_t kLengthOffset = 8;
constexpr std::size_t kAddressOffset = 12;
constexpr std::size_t kDataOffset = 16;
constexpr std::size_t kBlockSize = 0x40;
constexpr std::size_t kCalibrationOffset = kDataOffset + 0x28;

std::uint32_t AddressOf(Stick stick)
{
    return stick == Stick::Left ? 0x13080 : 0x130C0;
}

// Reads one of two 12-bit values that share three bytes.
std::uint16_t ReadPacked(std::span<const std::byte> data, std::size_t offset, bool second)
{
    const unsigned value = ReadUint16LittleEndian(data, second ? offset + 1 : offset);
    return static_cast<std::uint16_t>(second ? value >> 4U : value & 0xFFFU);
}

AxisCalibration ReadAxis(std::span<const std::byte> reply, bool second)
{
    return {.centre = ReadPacked(reply, kCalibrationOffset, second),
            .rangeAbove = ReadPacked(reply, kCalibrationOffset + 3, second),
            .rangeBelow = ReadPacked(reply, kCalibrationOffset + 6, second)};
}

// Wide limits of our own choosing. Real sticks are near 2048, with about 1500 to either side.
bool IsPlausible(const AxisCalibration& axis)
{
    const auto isRange = [](unsigned range) { return range >= 700 && range <= 2300; };
    return axis.centre >= 1500 && axis.centre <= 2600 && isRange(axis.rangeAbove) &&
           isRange(axis.rangeBelow);
}

} // namespace

ReadCommand MakeReadStickCalibration(Stick stick)
{
    ReadCommand command{std::byte{0x02}, std::byte{0x91}, std::byte{0x01},
                        std::byte{0x01}, std::byte{0x00}, std::byte{0x08}};
    const std::uint32_t address = AddressOf(stick);
    command[12] = static_cast<std::byte>(address & 0xFFU);
    command[13] = static_cast<std::byte>((address >> 8U) & 0xFFU);
    command[14] = static_cast<std::byte>((address >> 16U) & 0xFFU);
    return command;
}

std::optional<StickCalibration> ParseStickCalibrationReply(Stick stick,
                                                           std::span<const std::byte> reply)
{
    if (reply.size() < kDataOffset + kBlockSize || reply[kLengthOffset] != std::byte{kBlockSize} ||
        ReadUint32LittleEndian(reply, kAddressOffset) != AddressOf(stick))
    {
        return std::nullopt;
    }
    const StickCalibration calibration{.x = ReadAxis(reply, false), .y = ReadAxis(reply, true)};
    if (!IsPlausible(calibration.x) || !IsPlausible(calibration.y))
    {
        return std::nullopt;
    }
    return calibration;
}

} // namespace switch2::protocol
