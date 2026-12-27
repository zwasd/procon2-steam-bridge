#include "switch2/emulation/motion_packet.h"

#include "byte_writer.h"

#include "switch2/core/motion_tracker.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace switch2::emulation
{
namespace
{

constexpr double kLargest25Bit = 0x1FFFFFF;

// Three components as fractions of the largest one, which the reader knows to be 1.
struct PackedOrientation
{
    std::uint32_t index{};
    std::array<std::uint32_t, 3> others{};
};

std::uint32_t PackFraction(double value)
{
    return static_cast<std::uint32_t>(std::lround((value + 1.0) / 2.0 * kLargest25Bit));
}

PackedOrientation Pack(const core::Orientation& orientation)
{
    // SDL's order and signs: it describes the opposite turn, on the axes Z, Y and -X.
    const std::array components{orientation.w, -orientation.z, -orientation.y, orientation.x};
    std::size_t largest = 0;
    for (std::size_t i = 1; i < components.size(); ++i)
    {
        if (std::abs(components.at(i)) > std::abs(components.at(largest)))
        {
            largest = i;
        }
    }
    PackedOrientation packed{.index = static_cast<std::uint32_t>((largest + 3) % 4)};
    for (std::size_t i = 0; i < packed.others.size(); ++i)
    {
        packed.others.at(i) =
            PackFraction(components.at((largest + 1 + i) % 4) / components.at(largest));
    }
    return packed;
}

} // namespace

// Adapted from SDL's Switch 2 driver: the reverse of how it reads these packets. See
// THIRD_PARTY_NOTICES.txt.
std::vector<std::byte> MakeMotionPacket(const core::MotionState& motion, std::uint32_t elapsedTicks)
{
    const std::uint32_t elapsed = std::clamp(elapsedTicks, 1U, 0xFFFU);
    const PackedOrientation orientation = Pack(motion.orientation);
    const auto [first, second, third] = orientation.others;

    Bytes packet;
    AppendLittle16(packet, (motion.ticks & 0xFFFU) | (elapsed << 12U));
    AppendByte(packet, elapsed >> 4U);
    AppendByte(packet, 0);
    // Each component has 25 bits, with unused bits between them.
    AppendByte(packet, orientation.index);
    AppendLittle32(packet, first << 1U);
    packet.back() &= std::byte{0x03};
    AppendLittle32(packet, second);
    packet.back() = static_cast<std::byte>(((second >> 24U) & 1U) | ((third & 1U) << 7U));
    AppendLittle16(packet, third >> 1U);
    AppendByte(packet, third >> 17U);
    for (const std::int16_t value : motion.acceleration)
    {
        // The same scale as report 0x05, but in the upper half of 32 bits.
        AppendLittle16(packet, 0);
        AppendLittle16(packet, static_cast<std::uint16_t>(value));
    }
    packet.resize(kMotionPacketSize);
    return packet;
}

} // namespace switch2::emulation
