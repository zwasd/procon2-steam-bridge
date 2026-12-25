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

} // namespace switch2::protocol
