#include "switch2/protocol/motion_calibration.h"

#include "byte_reader.h"
#include "memory_read.h"

#include "switch2/protocol/command.h"
#include "switch2/protocol/memory_map.h"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace switch2::protocol
{
namespace
{

// The meaning, order and unit of the values come from SDL's driver.
constexpr std::size_t kOffsetsStart = 4;

// Our own limit, about 11 degrees per second. We measured up to 1.2 on a real controller.
constexpr double kLargestOffset = 0.2;

} // namespace

ReadCommand MakeReadRotationOffset()
{
    return MakeMemoryRead(kRotationCalibrationAddress);
}

std::optional<RotationOffset> ParseRotationOffsetReply(std::span<const std::byte> reply)
{
    const auto block = FindMemoryBlock(kRotationCalibrationAddress, reply);
    if (!block)
    {
        return std::nullopt;
    }
    RotationOffset offset{};
    for (std::size_t axis = 0; axis < offset.size(); ++axis)
    {
        const std::uint32_t bits = ReadUint32LittleEndian(*block, kOffsetsStart + (axis * 4));
        const double value = std::bit_cast<float>(bits);
        // Written this way round, it also refuses values that are not numbers.
        if (!(std::abs(value) <= kLargestOffset))
        {
            return std::nullopt;
        }
        offset.at(axis) = value;
    }
    return offset;
}

} // namespace switch2::protocol
