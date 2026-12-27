#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace switch2::protocol
{

// The caller must have checked that `data` is long enough.
inline std::uint16_t ReadUint16LittleEndian(std::span<const std::byte> data, std::size_t offset)
{
    const auto low = std::to_integer<unsigned>(data[offset]);
    const auto high = std::to_integer<unsigned>(data[offset + 1]);
    return static_cast<std::uint16_t>(low | (high << 8U));
}

inline std::uint32_t ReadUint32LittleEndian(std::span<const std::byte> data, std::size_t offset)
{
    const std::uint32_t low = ReadUint16LittleEndian(data, offset);
    const std::uint32_t high = ReadUint16LittleEndian(data, offset + 2);
    return low | (high << 16U);
}

// A Bluetooth address whose highest byte comes first.
inline std::uint64_t ReadAddress(std::span<const std::byte> bytes)
{
    std::uint64_t address = 0;
    for (const std::byte value : bytes)
    {
        address = (address << 8U) | std::to_integer<std::uint64_t>(value);
    }
    return address;
}

} // namespace switch2::protocol
