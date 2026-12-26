#include "switch2/protocol/stick_calibration.h"

#include "byte_reader.h"
#include "memory_read.h"

#include "switch2/protocol/command.h"
#include "switch2/protocol/memory_map.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace switch2::protocol
{
namespace
{

// The order of the values comes from SDL's Switch 2 driver.
constexpr std::size_t kCalibrationOffset = 0x28;

std::uint32_t AddressOf(Stick stick)
{
    return stick == Stick::Left ? kLeftStickCalibrationAddress : kRightStickCalibrationAddress;
}

// Reads one of two 12-bit values that share three bytes.
std::uint16_t ReadPacked(std::span<const std::byte> data, std::size_t offset, bool second)
{
    const unsigned value = ReadUint16LittleEndian(data, second ? offset + 1 : offset);
    return static_cast<std::uint16_t>(second ? value >> 4U : value & 0xFFFU);
}

AxisCalibration ReadAxis(std::span<const std::byte> block, bool second)
{
    return {.centre = ReadPacked(block, kCalibrationOffset, second),
            .rangeAbove = ReadPacked(block, kCalibrationOffset + 3, second),
            .rangeBelow = ReadPacked(block, kCalibrationOffset + 6, second)};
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
    return MakeMemoryRead(AddressOf(stick));
}

std::optional<StickCalibration> ParseStickCalibration(std::span<const std::byte> block)
{
    if (block.size() < kCalibrationOffset + 9)
    {
        return std::nullopt;
    }
    const StickCalibration calibration{.x = ReadAxis(block, false), .y = ReadAxis(block, true)};
    if (!IsPlausible(calibration.x) || !IsPlausible(calibration.y))
    {
        return std::nullopt;
    }
    return calibration;
}

std::optional<StickCalibration> ParseStickCalibrationReply(Stick stick,
                                                           std::span<const std::byte> reply)
{
    const auto block = FindMemoryBlock(AddressOf(stick), reply);
    return block ? ParseStickCalibration(*block) : std::nullopt;
}

} // namespace switch2::protocol
